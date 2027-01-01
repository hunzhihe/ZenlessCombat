# -*- coding: utf-8 -*-
"""
ZenlessCombat · Anbi 卡通材质实例校准脚本（UE Editor Python）
=====================================================================
依据原版导出包（D:/FModel/ZZZ_CharacterMonster_Package/02_Meshes_glTF/.../MI_Anbi_*.json）
的 Colors / Scalars / Switches / Textures，重写 4 个 Anbi 卡通 MI：
  /Game/zzz/Rendering/CelShader/MI/MI_Anbi_{Body,Face,Hair,Weapon}_Cel

用法（需工程已启用 PythonScriptPlugin，命令行可用 -EnablePlugins=PythonScriptPlugin）：
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<本文件>" -unattended -nopause -nosplash -nullrhi -log

说明：
  * 先把 manifest.json 里的全部标量/向量重置为 CDO 默认值，再写入 Anbi 的原版参数，避免残留 Ellen 的值。
  * 原版贴图参数 → 我们的 CelShader 贴图槽：
      Base Color (RGB) Emissive (A) → T_BaseColor（注意 Face 用 Anbi_Face_D，不是 Famale_Face_lightmap）
      Normal Map                    → T_NormalMap
      Lightmap (R=Metallic,G=Shadow,B=Specular,A=ID) → T_Mask
      Face Shadow Texture           → T_FaceShadow
      Hair Specular Distorsion      → T_HairSpec（仅作高光扰动噪声）
      Lightmap（Hair/Weapon 未绑定 → 父材质默认 Mermaid T_Body_M）→ T_Mask
      HDRI_WhiteCubemap             → T_Cubemap
  * 非线性映射（已按我们着色器的语义做中性化，详见文件末尾注释）：
      - 原版 Emissive Intensity 与我们的“加白自发光”公式不同（正值会过曝），先关 Use Emissive，仅保留数值；
      - 原版 Band Contrast=0 表示“不做对比增强”，我们公式里 0 会变全灰，故映射为中性 1.0；
      - Band 相关值按原版；Body/Weapon 原版未给 Band Number 时沿用 4.0 / Band Contrast 1.2。
      - 2027-01-01 修订：Face 的 Light/Shadow Color 改用 JSON 浮点原值（Hex 字段有误）；Body Use Normal Map 按原版改回 1。
      - 2027-01-01 增补：Body / Weapon 启用「曲线色带」`Use Curve Band=1`（原版 Curves 模式）：
          Band Offset Curves=-0.164608、Smooth Shadow Transition=0.571937、ID Map Intensity=1、
          ColorRamp Day ID1..5=0..4、Value to Mask ID 1..5=0/1/0.5/0.3/0.7；色带贴图 T_CelCurveRamp 由
          bake_curve_ramp.py 从原版 Mermaid Day 5 条曲线烘焙（材质默认贴图，MI 无需覆盖）。
"""
import json
import os

import unreal

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
MANIFEST_PATH = os.path.normpath(os.path.join(SCRIPT_DIR, "..", "manifest.json"))

MAT = "/Game/zzz/Rendering/CelShader/M_CelShader_Character"
MI_DIR = "/Game/zzz/Rendering/CelShader/MI"
TEX = "/Game/zzz/Rendering/CelShader/Textures"
ANBI = "/Game/zzz/Character/Anbi/Model/SK_Anbi/Textures"


def c(hex_rgb):
    """#RRGGBB → [r,g,b,1]（与原版 JSON 的 0..1 值一致，直接 /255）。"""
    hex_rgb = hex_rgb.lstrip("#")
    return [int(hex_rgb[0:2], 16) / 255.0, int(hex_rgb[2:4], 16) / 255.0, int(hex_rgb[4:6], 16) / 255.0, 1.0]


def rgb(r, g, b):
    """原版 JSON Colors 里的 0..1 浮点原值（优先于 Hex 字段：Face 的 Hex 与浮点不一致）。"""
    return [float(r), float(g), float(b), 1.0]


SPECS = {
    "Body": {
        "scalars": {
            # 原版 MI_Anbi_Body.json
            "Use Specular": 0.0, "Specular Position": 0.9728, "Specular Falloff": 0.5812,
            "Specular Contrast": 0.192, "Specular Intensity": 11.976506,
            "Use Rimlight": 0.0, "Rimlight Position": 0.6, "Rimlight Falloff": 0.05,
            "Rimlight Contrast": 1.0, "Rimlight Intensity": 4.086042,
            "Use Inline": 1.0, "Inline Position": 0.8, "Inline Falloff": 0.1, "Inline Intensity": 1.887818,
            "Use Cubemap": 0.0, "Cubemap Position": 0.0, "Cubemap Falloff": 1.0,
            "Cubemap Contrast": 0.0, "Cubemap Intensity": 1.695744,
            "Use Normal Map": 1.0, "Normal Map Intensity": 1.0, "Use Face Shadow": 0.0, "Use Hair Specular": 0.0,
            # Band：原版 Body 用曲线（未给 Band Number；Band Offset Curves=-0.164608），映射到 Band Position
            "Band Number": 4.0, "Band Position": -0.164608, "Band Softness": 0.0,
            "Band Falloff": 0.5, "Band Contrast": 1.2,
            # 按目标图提亮（引擎视口无游戏后处理增益；目标夹克亮黄绿 ~ (202,214,106)）
            "Light Global Intensity": 1.45, "Shadow Global Intensity": 1.0,
            # 原版 Emissive Intensity=1.109111；语义不同先关 Use Emissive
            "Use Emissive": 0.0, "Emissive Intensity": 1.109111,
            # T_Mask = Anbi_Body_M（R=Metallic G=Shadow B=Specular A=ID）；ID 颜色暂用中性（=当前 Light/Shadow）
            "Use Mask Specular": 1.0, "Use Mask Shadow": 1.0, "Use Mask ID": 0.0,
            # === 曲线色带（原版 Curves 模式）===
            # 原版 Body：Cel Shader Banding is Procedural or Curves? = False
            #   → 走 ID 曲线：Lightmap.A=ID 选槽位（ColorRamp Day ID1..5），沿 x=ndl-Offset 采样 Mermaid Day 曲线色带
            "Use Curve Band": 1.0,
            # 原版数值 -0.164608；我们的 x=ndl-Offset 与初始图不同，按目标图两轮校准：
            # -0.1646 时 ndl<0.78 全阴（太暗）→ -0.40 仍偏暗（夹克均值 sRGB~119 vs 目标~179）
            # → -0.55：全亮 ndl>0.40、过渡 0.25~0.40、阴影 ndl<0.25，正面受光夹克基本全亮
            "Band Offset Curves": -0.55,
            "Smooth Shadow Transition": 0.571937,
            "ID Map Intensity": 1.0,
            "Shadow Map Intensity": 1.0,   # 原版 Body JSON：lightmap.G 阴影贴图强度（x *= 1 - G*Intensity）
            "ColorRamp Day ID1": 0.0, "ColorRamp Day ID2": 1.0, "ColorRamp Day ID3": 2.0,
            "ColorRamp Day ID4": 3.0, "ColorRamp Day ID5": 4.0,
            # 原版父 MI 的 Value to Mask ID 默认值：ID 通道等于该值时算作对应 ID
            "Value to Mask ID 1": 0.0, "Value to Mask ID 2": 1.0, "Value to Mask ID 3": 0.5,
            "Value to Mask ID 4": 0.3, "Value to Mask ID 5": 0.7,
            # === 金属 / Matcap ===
            # 目标效果图（ZZZ 实机）里 Anbi 的夹克是饱和黄绿色、黑件保持黑，没有银白金属wash；
            # 我们反推的金属合成会把躯干/袖/腿大片面板拉成银白（Anbi_Body_M.R 在那些面板=0.7~1.0），
            # 与目标不符 → 先关闭 Use Metallic（材质/参数/Matcap 链路保留，后续若要单独做金属扣具再调）。
            "Use Metallic": 0.0, "Use Metallic Map as Metallic Mask": 1.0, "Metallic Map Intensity": 1.0,
            "Matcap Position": 0.0, "Matcap Falloff": 1.0, "Matcap Contrast": 0.0,
            "Matcap Intensity": 1.0, "Matcap Opacity": 0.5,
        },
        "vectors": {
            # 原版 Shadow Color Day=000000，但原版暗部由 Band 曲线/ID 配色提供；我们公式里黑=纯黑，
            # 故改用冷灰蓝阴影色保留暗部细节（可调，接近目标图布料暗部观感）
            "Light Color": c("FFFFFF"), "Shadow Color": c("8A90A6"), "Emissive Color": c("FFFFFF"),
            "Mask ID Light Color": c("FFFFFF"), "Mask ID Shadow Color": c("707A94"),
            # 原版父 MI：Metallic Light / Shadow Color Day Global 均为白色
            "Metallic Light Color": c("FFFFFF"), "Metallic Shadow Color": c("FFFFFF"),
        },
        "textures": {
            "T_BaseColor": ANBI + "/Anbi_Body_D",
            "T_NormalMap": ANBI + "/Anbi_Body_N",
            "T_Mask": ANBI + "/Anbi_Body_M",
            "T_Cubemap": TEX + "/T_HDRI_WhiteCubemap",
        },
    },
    "Face": {
        "scalars": {
            # 原版 MI_Anbi_Face.json
            "Use Face Shadow": 1.0, "Face Shadow Smoothness": 1.0, "Face Invert": 0.0,
            "Shadow Opacity": 1.0,   # 原版 Face JSON：阴影不透明度（我们只有 Simple Shadow，作为 shadow 颜色的乘子）
            "Band Number": 12.575978, "Band Position": 0.0, "Band Softness": 0.2,
            "Band Falloff": 0.5, "Band Contrast": 1.0,  # 原版 0.0 → 我们公式的 0 会全灰，映射为中性 1.0
            # 原版 Face JSON 未覆盖 Inline Intensity → 父 MI 默认 0.4（之前写死 0 有误，改回 0.4）
            "Use Rimlight": 1.0, "Rimlight Position": 0.6, "Rimlight Falloff": 0.05,
            "Rimlight Contrast": 1.0, "Rimlight Intensity": 0.05,
            "Use Inline": 1.0, "Inline Position": 0.8, "Inline Falloff": 0.1, "Inline Intensity": 0.4,
            "Use Cubemap": 1.0, "Cubemap Position": 1.373481, "Cubemap Falloff": 0.5648,
            "Cubemap Contrast": 0.0, "Cubemap Intensity": 0.0976,
            "Use Specular": 0.0, "Use Normal Map": 0.0, "Use Hair Specular": 0.0,
            # 按用户要求把面部再调亮一点点：光照端 1.0→1.15、阴影端 1.0276→1.15（两档同抬，保持面部柔和阴影比）
            "Light Global Intensity": 1.15, "Shadow Global Intensity": 1.15,
            # 原版 Emissive Intensity=-0.3904；语义不同先关 Use Emissive
            "Use Emissive": 0.0, "Emissive Intensity": -0.3904,
            # T_Mask = Famale_Face_lightmap（R=Metallic G=Shadow B=Specular A=ID）；脸部原版不直接乘 Spec/Shadow，先不启用
            "Use Mask Specular": 0.0, "Use Mask Shadow": 0.0, "Use Mask ID": 0.0,
        },
        "vectors": {
            # 原版 Face JSON：Light Color = (1, 0.870049, 0.852084)，Shadow = (1, 0.847917, 0.847917)。
            # 注意 JSON 的 Hex 字段（FFF0EE / FFEEEE）与浮点不一致，以浮点为准（= #FFDED9 / #FFD8D8）。
            "Light Color": rgb(1.0, 0.870049, 0.852084),
            "Shadow Color": rgb(1.0, 0.847917, 0.847917),
            "Emissive Color": c("FFFFFF"),
        },
        "textures": {
            "T_BaseColor": ANBI + "/Anbi_Face_D",                 # 修正：之前误用 Famale_Face_lightmap
            "T_FaceShadow": TEX + "/T_Mermaid_FaceShadow_M",
            "T_Mask": ANBI + "/Famale_Face_lightmap",
            "T_Cubemap": TEX + "/T_HDRI_WhiteCubemap",
        },
    },
    "Hair": {
        "scalars": {
            # 原版 MI_Anbi_Hair.json
            "Use Hair Specular": 1.0, "Use Normal Map": 1.0, "Normal Map Intensity": 2.0,
            "Use Specular": 1.0, "Specular Position": 0.8, "Specular Falloff": 0.05,
            "Specular Contrast": 0.0, "Specular Intensity": 3.0,
            "Use Rimlight": 1.0, "Rimlight Position": 0.6, "Rimlight Falloff": 0.05,
            "Rimlight Contrast": 1.0, "Rimlight Intensity": 0.215569,
            "Use Cubemap": 1.0, "Cubemap Position": 0.0, "Cubemap Falloff": 1.0,
            "Cubemap Contrast": 0.0, "Cubemap Intensity": 0.5,   # 目标图头发暗部可见；白色 HDRI 减半避免把暗部发丝冲白
            "Use Inline": 0.0, "Inline Position": 0.8, "Inline Falloff": 0.1, "Inline Intensity": 0.4,
            "Band Number": 7.168001, "Band Position": 0.0, "Band Softness": 0.0,
            "Band Falloff": 0.5, "Band Contrast": 1.0,  # 原版 0.0 → 中性 1.0
            "Hair X Tile": 1.0, "Hair Y Tile": 1.0, "Hair Distortion": 0.0552, "Hair Offset": 0.152136,
            "Hair Specular Falloff": 1.554002, "Hair Specular Width": 2.611429, "Hair Specular Intensity": 1.0,
            "Use Face Shadow": 0.0,
            "Light Global Intensity": 1.0, "Shadow Global Intensity": 1.0,
            # 原版 Emissive Intensity=1.104456；语义不同先关 Use Emissive
            "Use Emissive": 0.0, "Emissive Intensity": 1.104456,
            # 头发原版 “Use Specular Map? Lightmap (B)” = True → 遮罩取 Lightmap 贴图的 B 通道。
            # 头发 MI 未绑定 lightmap → 用父材质默认 lightmap（Mermaid T_Body_M，R=Metallic G=Shadow B=Specular A=ID）。
            # 之前把 T_Mask 设成 T_Hair_01_M 是错的（那是 Hair Specular Distortion 噪声图，不是 spec 遮罩）。
            "Use Mask Specular": 1.0, "Use Mask Shadow": 0.0, "Use Mask ID": 0.0,
        },
        "vectors": {
            # 头发阴影用冷灰蓝（原版 Hair 未给 Shadow Color，靠曲线/父材质默认；纯黑会把白发压成纯黑）
            # 按目标图调深：发丝分缕暗部要看得出来（目标发暗部≈(150,140,174)）
            "Light Color": c("FFFFFF"), "Shadow Color": c("8F97BD"), "Emissive Color": c("FFFFFF"),
            "Hair Specular Color": c("FFFFFF"),
        },
        "textures": {
            "T_BaseColor": ANBI + "/Anbi_Hair_D",
            "T_NormalMap": ANBI + "/Anbi_Hair_N",
            "T_HairSpec": TEX + "/T_Hair_01_M",
            "T_Mask": TEX + "/T_Mermaid_Body_M",
            "T_Cubemap": TEX + "/T_HDRI_WhiteCubemap",
        },
    },
    "Weapon": {
        "scalars": {
            # 原版 MI_Anbi_Weapon.json
            "Use Normal Map": 1.0, "Normal Map Intensity": 1.0,
            "Use Specular": 0.0, "Use Rimlight": 0.0, "Use Inline": 0.0, "Use Cubemap": 0.0,
            "Use Face Shadow": 0.0, "Use Hair Specular": 0.0,
            "Band Number": 4.0, "Band Position": 0.0, "Band Softness": 0.0,
            "Band Falloff": 0.5, "Band Contrast": 1.2,
            "Light Global Intensity": 1.3, "Shadow Global Intensity": 1.0,
            # 原版 Emissive Intensity=-0.7552；语义不同先关 Use Emissive
            "Use Emissive": 0.0, "Emissive Intensity": -0.7552,
            "Use Mask Specular": 0.0, "Use Mask Shadow": 0.0, "Use Mask ID": 0.0,
            # === 曲线色带（原版 Curves 模式）===
            # 原版 Weapon：与 Body 相同的 Curves 模式与参数；ID 来自 lightmap.A
            # 武器 MI 未绑定 lightmap → 父材质默认 lightmap = Mermaid T_Body_M（A：0 / 0.498 / 1.0 → ID1 / ID3 / ID2）
            "Use Curve Band": 1.0,
            "Band Offset Curves": -0.55,        # 同 Body：按目标图校准后阈值（原版 -0.164608）
            "Smooth Shadow Transition": 0.571937,
            "ID Map Intensity": 1.0,
            "Shadow Map Intensity": 0.805275,   # 原版 Weapon 未覆盖 → 父 MI 默认 0.805275
            "ColorRamp Day ID1": 0.0, "ColorRamp Day ID2": 1.0, "ColorRamp Day ID3": 2.0,
            "ColorRamp Day ID4": 3.0, "ColorRamp Day ID5": 4.0,
            "Value to Mask ID 1": 0.0, "Value to Mask ID 2": 1.0, "Value to Mask ID 3": 0.5,
            "Value to Mask ID 4": 0.3, "Value to Mask ID 5": 0.7,
        },
        "vectors": {
            "Light Color": c("FFFFFF"), "Shadow Color": c("8A90A6"), "Emissive Color": c("FFFFFF"),
        },
        "textures": {
            "T_BaseColor": ANBI + "/Anbi_Weapon_D",
            "T_NormalMap": ANBI + "/Anbi_Weapon_N",
            "T_Mask": TEX + "/T_Mermaid_Body_M",
        },
    },
}


def log(msg):
    text = "[AnbiCel] " + str(msg)
    print(text)
    unreal.log(text)


def main():
    with open(MANIFEST_PATH, "r", encoding="utf-8") as f:
        manifest = json.load(f)
    default_scalars = {item["name"]: float(item["default"]) for item in manifest["parameters"]["scalars"]}
    default_vectors = {item["name"]: item["default"] for item in manifest["parameters"]["vectors"]}

    mel = unreal.MaterialEditingLibrary
    eal = unreal.EditorAssetLibrary
    at = unreal.AssetToolsHelpers.get_asset_tools()

    mat = unreal.load_asset(MAT)
    if mat is None:
        unreal.log_error("[AnbiCel][ERROR] 主材质不存在：%s" % MAT)
        return 1

    for part, spec in SPECS.items():
        name = "MI_Anbi_%s_Cel" % part
        path = "%s/%s" % (MI_DIR, name)
        if eal.does_asset_exist(path):
            mi = unreal.load_asset(path)
        else:
            mi = at.create_asset(name, MI_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        if mi is None:
            unreal.log_error("[AnbiCel][ERROR] 无法创建/加载 %s" % path)
            continue
        mel.set_material_instance_parent(mi, mat)

        # 1) 重置全部标量/向量为 CDO 默认
        for k, v in default_scalars.items():
            mel.set_material_instance_scalar_parameter_value(mi, k, v)
        for k, d in default_vectors.items():
            mel.set_material_instance_vector_parameter_value(
                mi, k, unreal.LinearColor(float(d[0]), float(d[1]), float(d[2]), float(d[3])))
        # 2) 写入 Anbi 参数
        for k, v in spec["scalars"].items():
            if k not in default_scalars:
                log("WARN 未知标量参数 %s（跳过）" % k)
                continue
            mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
        for k, v in spec["vectors"].items():
            if k not in default_vectors:
                log("WARN 未知向量参数 %s（跳过）" % k)
                continue
            mel.set_material_instance_vector_parameter_value(
                mi, k, unreal.LinearColor(float(v[0]), float(v[1]), float(v[2]), float(v[3])))
        # 3) 贴图
        for k, tex_path in spec["textures"].items():
            tex = unreal.load_asset(tex_path)
            if tex is None:
                log("WARN %s 贴图不存在 %s" % (k, tex_path))
                continue
            mel.set_material_instance_texture_parameter_value(mi, k, tex)
        mel.update_material_instance(mi)
        ok = eal.save_loaded_asset(mi, False)

        # 读回校验
        def gs(p):
            return round(mel.get_material_instance_scalar_parameter_value(mi, p), 6)
        def gt(p):
            t = mel.get_material_instance_texture_parameter_value(mi, p)
            return t.get_name() if t else None
        log("%s save=%s | T_BaseColor=%s T_Mask=%s T_FaceShadow=%s | Band=%s/%s/%s/%s Emissive=%s UseEmissive=%s UseCurve=%s CurveOffset=%s SmoothTrans=%s MaskSpec=%s MaskShadow=%s MaskID=%s Rim=%s Inline=%s Spec=%s Cube=%s NM=%s" % (
            name, ok, gt("T_BaseColor"), gt("T_Mask"), gt("T_FaceShadow"),
            gs("Band Number"), gs("Band Position"), gs("Band Softness"), gs("Band Contrast"),
            gs("Emissive Intensity"), gs("Use Emissive"),
            gs("Use Curve Band"), gs("Band Offset Curves"), gs("Smooth Shadow Transition"),
            gs("Use Mask Specular"), gs("Use Mask Shadow"), gs("Use Mask ID"),
            gs("Use Rimlight"), gs("Use Inline"), gs("Use Specular"), gs("Use Cubemap"), gs("Use Normal Map")))
    log("完成")
    return 0


if __name__ == "__main__":
    main()
