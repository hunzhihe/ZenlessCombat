# -*- coding: utf-8 -*-
"""
ZenlessCombat · 曲线色带图集烘焙脚本（纯 Python，不依赖 UE / PIL）
=====================================================================
把原版 CartoonCelShader 的「Mermaid Day 5 条 ColorRamp 曲线」烘焙成一张线性 RGB 贴图：

    Resources/T_CelCurveRamp.png   （256 x 80，5 行槽位，每槽 16 行重复，RGB8 线性）

数据来源（逆向自原版包，非拷贝资产）：
  /Game/Asset/CartoonCelShader/Textures/ColorCurves/Mermaid/Mermaid_Day_Slot{1..5}_Curve_0{1..5}
  （CurveLinearColor 的 FloatCurves[0..2] = R/G/B 关键帧，Linear 插值，两端口外推为 Constant）
  关键帧读取方式：CUE4Parse 解析原版 pak（见 D:/Refs/curve_dump）。

采样约定（与材质 manifest 中 Cel_CurveUV* 节点一致）：
  U = 曲线输入 x（0..1，光照系数），V = (slot + 0.5) / 5  → 正好落在槽位中心行。
  每个槽位占 16 行相同像素，避免双线性过滤在槽位边界串行；贴图导入时关闭 mip（NoMipmaps）并 Clamp。

归一化（NORMALIZE=True，2027-01-01 按目标效果图校准）：
  每条曲线整体除以它在 x=1 处的值（光照端），使“全亮 = 白(1,1,1) 乘底色”，
  只保留阴影相对色调（如 slot0 阴影≈(0.50,0.50,0.59) 冷调、slot1≈(0.89,0.79,0.84) 暖调）。
  原因：直接按原版曲线绝对值相乘会把亮面压到 0.81~1.0 并带绿偏，皮肤/白衣发灰绿，与目标图不符。
  另做阴影去饱和（SHADOW_DESAT=0.40）：朝亮度轴混合 40%，把 slot0 的蓝紫偏移（R0.50/G0.49/B0.58 → 白衣阴影发紫）
  与 slot1 的粉偏压到接近目标图的中性灰阴影。
  再做阴影提亮（SHADOW_GAMMA=0.45，x^0.45，亮端=1 不变）：目标图夹克阴影是亮橄榄绿、黑袜是中深灰，
  约 0.5 的归一化阴影太深（实测暗部像素 90% 低于目标 60 阈值）→ 阴影抬到 ~0.73、明暗比 0.73 对齐目标 ~0.74。

用法：python bake_curve_ramp.py [输出路径]
"""
import os
import struct
import sys
import zlib

W, H = 256, 80          # 宽 256（x 0..1），高 80 = 5 slot * 16 行
ROWS_PER_SLOT = H // 5

# 原版 Mermaid_Day_Slot1..5 曲线关键帧：[ [ [t, v], ... ] * 3 (R,G,B) ] * 5 slot
DAY_CURVES = [
    # slot 0 = Mermaid_Day_Slot1_Curve_01
    [[[0.8, 0.41297114], [0.945, 0.49747825], [0.95, 0.814]],
     [[0.8, 0.49564847], [0.945, 0.656], [0.95, 1.0]],
     [[0.8, 0.5], [0.945, 0.5450348], [0.95, 0.8543]]],
    # slot 1 = Mermaid_Day_Slot2_Curve_02
    [[[0.8, 0.8879231], [0.925, 0.92158186], [0.95, 1.0]],
     [[0.8, 0.6984022], [0.925, 0.6791771], [0.95, 0.88792306]],
     [[0.8, 0.6529041], [0.925, 0.60179293], [0.95, 0.7758222]]],
    # slot 2 = Mermaid_Day_Slot3_Curve_03
    [[[0.8, 0.67124397], [0.9, 0.69387174], [0.95, 1.0]],
     [[0.8, 0.70949596], [0.9, 0.7444711], [0.95, 0.98001665]],
     [[0.8, 0.786], [0.9, 0.8962693], [0.95, 0.891]]],
    # slot 3 = Mermaid_Day_Slot4_Curve_04
    [[[0.85, 0.66010904], [0.945, 0.7379104], [0.95, 1.0]],
     [[0.85, 0.59910345], [0.945, 0.4466251], [0.95, 0.80695224]],
     [[0.85, 0.7], [0.945, 0.33132178], [0.95, 0.462077]]],
    # slot 4 = Mermaid_Day_Slot5_Curve_05
    [[[0.85, 0.7011019], [0.9, 0.7912979], [0.925, 0.8796224]],
     [[0.85, 0.58407843], [0.9, 0.61049557], [0.925, 0.7758222]],
     [[0.85, 0.6239603], [0.9, 0.6866853], [0.925, 0.69387174]]],
]


def eval_curve(keys, x):
    """原版 CurveLinearColor：关键帧间线性插值，<= 首帧 / >= 尾帧取端点值（Constant 外推）。"""
    if x <= keys[0][0]:
        return keys[0][1]
    if x >= keys[-1][0]:
        return keys[-1][1]
    for i in range(len(keys) - 1):
        t0, v0 = keys[i]
        t1, v1 = keys[i + 1]
        if t0 <= x <= t1:
            if t1 - t0 <= 1e-9:
                return v1
            k = (x - t0) / (t1 - t0)
            return v0 + (v1 - v0) * k
    return keys[-1][1]


NORMALIZE = True
SHADOW_DESAT = 0.40   # 归一化后朝亮度去饱和比例（0=保留原色偏，1=全灰）
SHADOW_GAMMA = 1.0    # 归一化+去饱和后的提亮伽马（1.0=不提亮；试过 0.45 会把阴影抬到 0.73，明暗对比过平，改由阈值控制亮面范围）


def curve_ref(slot):
    """该槽位光照端（x=1，常数外推即尾帧值）RGB，用作归一化基准。"""
    chans = DAY_CURVES[slot]
    return [eval_curve(chans[c], 1.0) for c in range(3)]


REFS = [curve_ref(s) for s in range(5)]


def rgb_at(slot, x):
    chans = DAY_CURVES[slot]
    v = [eval_curve(chans[c], x) for c in range(3)]
    if NORMALIZE:
        ref = REFS[slot]
        v = [min(max(v[c] / max(ref[c], 1e-4), 0.0), 1.0) for c in range(3)]
        if SHADOW_DESAT > 0.0:
            lum = v[0] * 0.299 + v[1] * 0.587 + v[2] * 0.114
            v = [v[c] * (1.0 - SHADOW_DESAT) + lum * SHADOW_DESAT for c in range(3)]
        if SHADOW_GAMMA != 1.0:
            v = [pow(max(min(max(v[c], 0.0), 1.0), 1e-6), SHADOW_GAMMA) for c in range(3)]
    return v


def build_pixels():
    """返回按行组织的 RGB 字节串（每行 W*3 字节，不含 filter byte）。"""
    rows = []
    for y in range(H):
        slot = min(y // ROWS_PER_SLOT, 4)
        row = bytearray()
        for px in range(W):
            x = (px + 0.5) / W                     # 采样点取像素中心，与 u=x 的线性采样一致
            r, g, b = rgb_at(slot, x)
            row += bytes((
                max(0, min(255, int(round(r * 255.0)))),
                max(0, min(255, int(round(g * 255.0)))),
                max(0, min(255, int(round(b * 255.0)))),
            ))
        rows.append(bytes(row))
    return rows


def _chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def write_png(path, rows, width, height):
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)   # 8bit RGB
    raw = b"".join(b"\x00" + r for r in rows)
    data = (b"\x89PNG\r\n\x1a\n"
            + _chunk(b"IHDR", ihdr)
            + _chunk(b"IDAT", zlib.compress(raw, 9))
            + _chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(data)


def main():
    script_dir = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.normpath(os.path.join(script_dir, "..", "Resources", "T_CelCurveRamp.png"))
    rows = build_pixels()
    write_png(out, rows, W, H)
    print("wrote %s  (%dx%d)" % (out, W, H))


if __name__ == "__main__":
    main()
