# ZenlessCombat · 角色卡通材质重建交付包

> 目标工程：`C:\Users\33547\Documents\Unreal Projects\ZenlessCombat`（UE 5.8，C++ 多模块）
> 生成日期：2026-12-31　生成方：D:\FModel（对目标工程仅做只读核对，**未修改/新增任何文件**）
> 本包可整体拷进新项目使用，也可留在任意位置由编辑器脚本加载。

---

## 0. 目标工程现状（只读核对结论，决定了本包的设计）

| 项 | 现状 |
|---|---|
| 引擎 | UE **5.8**（`ZenlessCombat.uproject` `EngineAssociation: 5.8`），DX12 SM6、Lumen、`r.Substrate=True`、RayTracing 开启 |
| 工程形态 | C++ 多模块：`ZC_Core / ZC_Combat / ZC_Characters / ZC_Animation / ZC_AI / ZC_Presentation / ZC_UI / ZC_Tests / ZenlessCombat` |
| 已导入角色资源 | `Content/zzz/Character/Ellen/Model/SK_Ellen/`：`SkeletalMeshes/SK_Ellen`（4 个材质槽 `MI_Ellen_Body/Hair/Face/Weapon`）、`Textures/` 7 张（Body_Map1_D、Body_Map2_D、Body_Map2_N、Face_D、Face_D1、Weapon_D、Weapon_N） |
| 现有材质 | `Materials/MI_Ellen_*.uasset` 是 **Interchange 从 glb 自动生成的材质实例**，父材质 `/InterchangeAssets/gltf/Substrate/M_GLTF`（普通 glTF PBR），**不是**卡通材质 |
| 缺失资源 | 工程里**没有** `T_Hair_01_M`、`T_Mermaid_FaceShadow_M`、`circle_dot_noise`、`HDRI_WhiteCubemap`，也没有任何 CartoonCel/MPC 资产 → 本包 `Resources/` 已补齐（PNG 取自解包转换产物；HDR 为程序化生成的近白摄影棚等距柱状图） |
| 与路线 B 旧文档的冲突 | 旧文档要求建 14 个 MaterialFunction 资产 + MPC 资产；本工程用**编辑器 Python 脚本**落地，改为：**19 个 Custom 节点内联进单个主材质 + 每角色 MID 驱动光照**（原因见 `docs/CelShader_设计规格.md` §1） |

---

## 1. 交付包目录

```
CelShader_ZenlessCombat_Delivery/
├─ README_交付说明.md              ← 本文件（先读这个）
├─ AI_TASK.md                      ← 交给新项目 AI 执行的提示词 + 验收表
├─ manifest.json                   ← 唯一数据源：参数/19 个节点代码/贴图/4 个 MI 数值/路径映射
├─ docs/
│   └─ CelShader_设计规格.md        ← 适配后的技术规格书（参数表、节点代码、MI 值、差异与近似说明）
├─ legacy/                         ← 路线 B 旧版三份 md（仅理论参考；与新规格冲突时以新规格为准）
├─ Scripts/
│   └─ build_cel_shader.py         ← UE 编辑器 Python：导入共享贴图→建主材质→建 4 个 MI（可选赋槽）
├─ Resources/
│   ├─ T_Hair_01_M.png             ← 头发高光扰动（Linear/Masks）
│   ├─ T_Mermaid_FaceShadow_M.png  ← 脸部 SDF 阴影（Linear/Clamp）
│   ├─ circle_dot_noise.png        ← 溶解噪声（Linear）
│   └─ HDRI_WhiteCubemap.hdr       ← 环境反射（导入为 TextureCube）
└─ Source/ZC_Presentation/
    ├─ Public/ZCCelLightDriver.h   ← 光照驱动器（Actor，放关卡里）
    ├─ Private/ZCCelLightDriver.cpp
    └─ INTEGRATION.md              ← 拷贝路径、编译、放置、日志、回滚
```

---

## 2. 产物清单（跑完脚本 + 编译后你会得到）

| 资产/类 | 路径 | 说明 |
|---|---|---|
| 主材质 | `/Game/zzz/Rendering/CelShader/M_CelShader_Character` | Unlit+Masked+TwoSided；19 个 Custom 节点内联全部卡通逻辑；50 标量、14 向量、6 贴图采样参数 |
| MI ×4 | `/Game/zzz/Rendering/CelShader/MI/MI_Ellen_Body_Cel`、`MI_Ellen_Face_Cel`、`MI_Ellen_Hair_Cel`、`MI_Ellen_Weapon_Cel` | 参数照抄原包 `MI_Ellen_*.json`（见设计规格 §6） |
| 共享贴图 ×4 | `/Game/zzz/Rendering/CelShader/Textures/T_Hair_01_M`、`T_Mermaid_FaceShadow_M`、`T_CircleDotNoise`、`T_HDRI_WhiteCubemap` | 脚本自动导入并设置 sRGB/压缩/Cube |
| 已有贴图校正 | 工程内 `Ellen_*` | 脚本把 `*_N` 设为 Normalmap+关 sRGB，把 `*_D` 确保 sRGB（幂等） |
| C++ 类 | `AZCCelLightDriver`（`ZC_Presentation` 模块） | 每帧把太阳/月亮方向颜色强度 + 每角色 Forward/Right 写到卡通材质的 MID |

**明确不做 / 不改：**
- 不覆盖、不删除 `/Game/zzz/Character/Ellen/.../Materials/MI_Ellen_*`（glTF 原 MI 原样保留，可随时回退）；
- 不改 `SK_Ellen` 资产除非你显式设置 `ZC_CEL_ASSIGN_MESH=1` 或手动换槽位材质；
- 不改任何 C++ 源码、Build.cs、Config、关卡、角色蓝图 —— `Source/` 里的两个文件需要你**手动拷贝并自行编译**。

---

## 3. 使用步骤（人工操作 约 15 分钟）

### Step 1 · 把包放进工程（建议位置）
```
<工程>/Tools/CelShader/            ← 整个包拷到这里（保留 Scripts/Resources/manifest.json 的相对位置）
<工程>/Source/ZC_Presentation/Public/ZCCelLightDriver.h
<工程>/Source/ZC_Presentation/Private/ZCCelLightDriver.cpp
```
> 注意：`build_cel_shader.py` 通过 `../manifest.json` 和 `../Resources/` 找数据，**不要把脚本单独挪走**。
> `Source/ZC_Presentation/ZC_Presentation.Build.cs` 无需修改（`Engine`、`ZC_Core` 已在依赖里）。

### Step 2 · 编译 C++ 驱动器
- 重新 Build `ZenlessCombatEditor`（或 Live Coding）。详见 `Source/ZC_Presentation/INTEGRATION.md`。

### Step 3 · 启用 Python 编辑器插件（一次性）
- 编辑器 → Edit → Plugins → 搜 `Python Editor Script Plugin` → 勾选启用 → 按提示重启编辑器。

### Step 4 · 运行生成脚本
- 编辑器菜单 **Tools → Execute Python Script...** → 选 `<工程>/Tools/CelShader/Scripts/build_cel_shader.py`；
- 或命令行（编辑器关闭时）：
  ```
  "<UE5.8安装目录>/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "C:/Users/33547/Documents/Unreal Projects/ZenlessCombat/ZenlessCombat.uproject" -run=pythonscript -script="C:/Users/33547/Documents/Unreal Projects/ZenlessCombat/Tools/CelShader/Scripts/build_cel_shader.py"
  ```
- 看 Output Log 里 `[CelShader]` 开头的日志；全部成功会打印 `全部阶段完成`。
- 可选环境变量：`ZC_CEL_ASSIGN_MESH=1` 尝试自动把新 MI 指派给 `SK_Ellen`（失败会提示手动）。
- 产物位置不会与现有 `Content/zzz/Character/...` 冲突，全部落在 `/Game/zzz/Rendering/CelShader/` 下。

### Step 5 · 把新 MI 换到 SK_Ellen 上（推荐手动，30 秒）
1. 双击打开 `Content/zzz/Character/Ellen/Model/SK_Ellen/SkeletalMeshes/SK_Ellen`；
2. Material Slots 里 4 个槽按 `manifest.json → meshAssignment.slots` 换成：
   `MI_Ellen_Body → MI_Ellen_Body_Cel`、`MI_Ellen_Face → MI_Ellen_Face_Cel`、`MI_Ellen_Hair → MI_Ellen_Hair_Cel`、`MI_Ellen_Weapon → MI_Ellen_Weapon_Cel`；
3. 保存。想回退就把 4 个槽换回原 `MI_Ellen_*`。

### Step 6 · 关卡放置驱动器
1. 打开测试地图（`/Game/Map/ZZZTest`）；
2. 放一个 `ZCCelLightDriver`（Place Actors 搜 `CelLightDriver`）；
3. `SunLight` 选关卡里的 DirectionalLight；`MoonLight` 可空；
4. `Auto Collect Characters` 保持 true；
5. 选驱动器 → Details 点 **Apply Lighting Once** 可直接看效果（不用 PIE）；PIE 后每帧自动更新。

### Step 7 · 验收
按下面清单 + `AI_TASK.md` 验收表逐项确认。

---

## 4. 验收清单

- [ ] Output Log 无 `[CelShader][ERROR]`；主材质打开能编译（Material Editor 左下无红色报错）；`Sky`、`Substrate` 相关警告可忽略。
- [ ] `SK_Ellen` 4 个槽已换成 `MI_Ellen_*_Cel`（或 `ZC_CEL_ASSIGN_MESH=1` 成功）。
- [ ] PIE 后角色有 2~4 段卡通明暗带，而不是 glTF PBR 的黑/亮塑料感；身上无明显透洞（Masked 裁剪正常）。
- [ ] 旋转 DirectionalLight：亮面位置跟着动；把 `MoonLight` 放一盏并调高其 Intensity（超过太阳）后角色平滑切到冷色月光。
- [ ] 旋转/移动角色转圈：脸部阴影方向随之变化（`Cel_FaceForward/Cel_FaceRight` 生效）；如果脸全亮/全暗 → 调 `MI_Ellen_Face_Cel` 的 `Face Invert` 0/1 或见排查表。
- [ ] 头发转向时出现环带高光并有发丝断续感；无高光 → 检查 `Use Hair Specular=1`、日志是否 `创建 4 个卡通材质 MID`。
- [ ] 头发/武器有法线起伏细节（若完全平：看日志是否出现"Transform(Tangent->World) 失败"）。
- [ ] 受击可测性：把 `HitFlashAlpha` 在 MI 里临时调到 1 应整体变白（测完改回 0）。

---

## 5. 参数调校速查（对着原包 JSON 值）

| 部位 | 关键参数（已在 MI 里填好） | 调哪里 |
|---|---|---|
| Body | `Band Number=4, Band Contrast=1.2, Emissive Intensity=-0.1084, Shadow Color=黑, Light Color=白` | `MI_Ellen_Body_Cel` |
| Face | `Band Number=4.616, Band Contrast=2.295, Emissive=1.132, Rim 0.05, Cube 0.098, Light #FFF0EE, Shadow #FFEEEE` | `MI_Ellen_Face_Cel` |
| Hair | `Band 12.576 / Softness 0.2 / Spec 3.0 / Hair(1.554,0.0552,0.152,2.611,1.0) / Rim 0.2156 / Inline 0.4 / Cube 1.0 / Emissive 1.249` | `MI_Ellen_Hair_Cel` |
| Weapon | `Normal Map on, Band 4, Emissive 0` | `MI_Ellen_Weapon_Cel` |

通用调法：
- 明暗带太少/太硬：降 `Band Number`、加 `Band Softness`、降 `Band Contrast`；
- 脸阴影方向反了/全黑：`Face Invert` 0↔1；仍不对见排查表；
- 高光太宽/太窄：`Hair Specular Width`（×0.015 系数）、`Hair Offset`；
- 整体偏暗/偏亮：改方向灯 `Intensity` 或 MI 的 `Light Global Intensity`。

---

## 6. 排查表

| 现象 | 原因/处理 |
|---|---|
| 日志 `此脚本必须在 UE 编辑器 Python 环境里运行` | 没在编辑器里跑；或用编辑器 Tools→Execute Python Script |
| 日志 `找不到主材质` | 跑 MI 阶段前没跑材质阶段；重新完整跑一遍（默认强制重建） |
| 日志 `无法加载导入后的贴图` / 立方体贴图失败 | 资源文件缺失或 HDR 导入被拦截：手动导入 `Resources/HDRI_WhiteCubemap.hdr` 后把 Texture Shape 改 Cube（Compression 选 HDR），再把 `MI_Ellen_Face_Cel/Hair_Cel` 的 `T_Cubemap` 指过去 |
| 材质编译报错找不到 `Cel_xxx` | manifest 被改坏或上次版本残留：删掉 `/Game/zzz/Rendering/CelShader/M_CelShader_Character` 再重跑脚本 |
| 角色全黑或纯色块 | 驱动器未放/`SunLight` 没选（默认参数仍是有效光，除非被外部改成 0）；Or 材质路径里参数名被改 |
| 角色仍是 PBR 效果 | SK_Ellen 的材质槽还没换成 `MI_Ellen_*_Cel` |
| 旋转灯角色不变 | 驱动器没 Tick（Actor 未放/Disabled）；或角色材质槽不是 `_Cel`（驱动器只接管 `_Cel`/CelShader 路径的材质） |
| 脸阴影方向随角色旋转不跟 | 驱动器没写 `Cel_FaceForward/Right`（看日志是否建了 MID） |
| 法线贴图无效果 | 日志若提示 Transform 失败：手动在主材质里给 `Cel_NMApply.Delta` 接 Transform(Tangent→World) 节点（输入 `Cel_NMDecode`）再保存 |
| 角色突然透明/穿洞 | `MaskAlpha=1`、`DestroyAlpha=0`、`Enable Camera Fade=0`；或检查 `Cel_Opacity` 连接 |
| 移动端/低配编译慢 | 主材质很重（19 个 Custom 节点交错）；原型期可接受，量产可按开关拆变体 |

---

## 7. 风险与回退

1. **脚本 API 风险**：`build_cel_shader.py` 基于 UE 5.8 编辑器 Python（`MaterialEditingLibrary`、`AssetImportTask`、`SkeletalMeshEditorSubsystem`）。若个别属性名在 5.8 有改动，脚本会打印 `[WARN]/[ERROR]` 并尽量降级；按日志提示改 manifest/手动补即可，资产已生成部分不受影响。
2. **观感并非原包 byte 级**：头发高光/立方体/脸影三处是等效实现（见设计规格 §7），需按截图微调系数；Body 的 5 段 ID 色带未复刻（简化成程序化带）。
3. **完全回退**：删 `/Game/zzz/Rendering/CelShader/` 整个文件夹、把 `SK_Ellen` 的 4 个槽换回原 `MI_Ellen_*`、删除 `ZCCelLightDriver.h/.cpp` 与关卡中的驱动器实例即可，工程其余部分零改动。
4. **版权提醒**：卡通材质参数、贴图（含 `T_Hair_01_M`、`T_Mermaid_FaceShadow_M`）与模型均来自游戏解包/第三方资产包，仅限本地学习研究，不要商用或再分发。
