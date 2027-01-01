> [legacy] 以下为路线 B 旧版文档（通用工程版），仅作理论/公式参考。
> 本交付包已改为：单主材质内联 19 个 Custom 节点 + 每角色 MID 驱动（不建 MaterialFunction / MPC / StaticSwitch）。
> 与 docs/CelShader_设计规格.md 冲突处，以新规格与 manifest.json 为准。

# 路线 B · 角色卡通渲染复刻指南（配套 MaterialFunctions.md）

> 逐步操作顺序见 `BuildSteps.md`（Step 0→9）。本文件是参数/接线总表。
适用：UE 5.x 新建空白工程（任意引擎管线）。不拷贝原包 uasset，只按规范重建；14 个材质函数代码见 `MaterialFunctions.md`。
数据来源（本机解包结果）：Ellen 的 `MI_Ellen_{Body,Face,Hair,Weapon}` 父链为 `MI_CelShader_Parent → M_CelShader_v2_Opaque`，参数取自 `ZZZ_CharacterMonster_Converted/.../Ellen/Model/Texture/MI_Ellen_*.json`。

---

## 一、先建参数集合 MPC（光照的唯一来源）

新建 MaterialParameterCollection：`MPC_DirectionalAndSkyLight`，参数名与类型如下（名字与原包同名，便于以后直接兼容原资产）。

### 向量参数（Vector，4 个 float，只用 RGB 或 XYZ）

| 名称 | 含义 |
|---|---|
| `Directional Light Sun Vector` | 太阳光**传播方向** = SunLight 的 ForwardVector |
| `Directional Light Sun Right Vector` | 太阳光 RightVector（虚拟阴影用） |
| `Directional Light Sun Color` | 太阳光色（线性） |
| `Directional Light Moon Vector` | 月亮光传播方向 |
| `Directional Light Moon Right Vector` | 月亮光 RightVector |
| `Directional Light Moon Color` | 月亮光色 |
| `Skylight Color` | 天空光颜色 |
| `Sun Camera Position LOD0` ~ `LOD3` | 太阳正交阴影相机位置（不做虚拟阴影可不填） |

### 标量参数（Scalar）

| 名称 | 默认值 | 含义 |
|---|---|---|
| `Directional Light Sun Intensity` | 1.0 | 太阳强度（太阳与月亮谁大用谁） |
| `Directional Light Moon Intensity` | 0.0 | 月亮强度 |
| `Skylight Intensity` | 1.0 | 天空光强度 |
| `Dir Light Global Intensity` | 1.0 | 光全局倍率（对应 `Light Global Intensity`） |
| `Shadow Bias` | 0.05 | 虚拟阴影深度偏移 |
| `Simple Shadow` | 1.0 | 1=不做 RT 阴影，只用 Band；0=采样 `MF_Cel_VirtualShadow` |
| `Ortho Width LOD0` ~ `LOD3` | 2048 | 正交阴影相机宽度 |

> 点光/聚光数组（原包 `MPC_Point_and_SpotLight`）不是角色基础观感必需，可后补。
> **驱动方式**：关卡蓝图 / 世界子系统 `BeginPlay` 后每帧（或光照变化时）`Set Vector Parameter Value` / `Set Scalar Parameter Value` 写入上表。例：`SunVec = SunLight.GetForwardVector()`，`SunColor = SunLight.LightColor * Intensity`（或颜色与强度分开写入，材质里 `LightTint = Color * Intensity`）。

---

## 二、材质函数（14 个）

在 Content Browser 新建文件夹 `CelShader/Functions`，逐个创建 **Material Function**，代码与输入输出见 `MaterialFunctions.md`：

`MF_Cel_LightVector`、`MF_Cel_Band`、`MF_Cel_FaceShadow`、`MF_Cel_HairSpecular`、`MF_Cel_Specular`、`MF_Cel_RimLight`、`MF_Cel_Inline`、`MF_Cel_CubeMap`、`MF_Cel_VirtualShadow`、`MF_Cel_Compose`、`MF_Cel_HitFlash`、`MF_Cel_Dissolve`、`MF_Cel_CameraFade`、`MF_Cel_Metallic`。

每个函数创建后勾选 **Expose to Library**。

---

## 三、主材质 `M_CelShader_Character`

### 材质属性
| 项 | 值 |
|---|---|
| Material Domain | Surface |
| Blend Mode | **Masked** |
| Shading Model | **Unlit** |
| Two Sided | ✅ |
| Opacity Mask Clip Value | 0.333 |
| Tangent Space Normal | 关（建议） |
| Usage | 勾 Skeletal Mesh（+ Static Mesh） |

### 参数（类型 / 默认 / Ellen 实际值参考）

**贴图**
| 参数名 | 默认 | Ellen 用法 |
|---|---|---|
| `Base Color Texture` | 白 | `Ellen_Body_Map1_D` / `Ellen_Face_D` / `Ellen_Body_Map2_D` / `Ellen_Weapon_D`（RGB 底色，A 自发光遮罩） |
| `Normal Map` | 平面法线 | 头发 `Ellen_Body_Map2_N`、武器 `Ellen_Weapon_N` |
| `Face Shadow Texture` | 黑 | `T_Mermaid_FaceShadow_M` |
| `Hair Specular Texture` | 灰 | `T_Hair_01_M` |
| `Cubemap` | `HDRI_WhiteCubemap` | 同 |
| `Curve Atlas` | `Mermaid_ColorCurves_Atlas` | 色带模式才用 |
| `RT Shadow LOD0..3` | 白 | 虚拟阴影才用 |
| `Dissolve Noise` | `circle_dot_noise` | 溶解用 |

**标量（命名照抄 MI JSON，方便直接抄数值）**
`Band Number`、`Band Position`、`Band Softness`、`Band Falloff`、`Band Contrast`、`Band Offset`、`Shadow Global Intensity`、`Shadow Map Intensity`、`Light Global Intensity`、`Emissive Intensity`、`MaskAlpha`、`Rimlight Position`、`Rimlight Falloff`、`Rimlight Contrast`、`Rimlight Intensity`、`Specular Position`、`Specular Falloff`、`Specular Contrast`、`Specular Intensity`、`Inline Position`、`Inline Falloff`、`Inline Contrast`、`Inline Intensity`、`Cubemap Position`、`Cubemap Falloff`、`Cubemap Contrast`、`Cubemap Intensity`、`Face Shadow Smoothness`、`Hair X Tile`、`Hair Y Tile`、`Hair Distortion`、`Hair Offset`、`Hair Specular Width`、`Hair Specular Falloff`、`Hair Specular Intensity`、`Normal Map Intensity`、`HitFlashAlpha`、`DestroyAlpha`、`EnableCameraFade`（再加内部用 `HairTile` 等派生值即可）。

**颜色**：`Light Color`（原 `Light Color Day`）、`Shadow Color`、`Emissive Color`、`Rimlight Color`、`Inline Color`、`Specular Color`、`Hair Specular Color`、`HitFlashColor`。

**开关（StaticSwitchParameter，命名照抄）**
`Use Face Shadow?`、`Use Base Color Texture?`、`Use Normal Map?`、`Use Rimlight?`、`Use Inline?`、`Use Specular?`、`Use Hair Specular?`、`Use Cubemap`、`Use Emissive?`、`Use Dissolve?`、`Use Camera Fade?`、`Use Virtual Shadow?`。

### 主材质节点接线（自上而下）

1. `TexCoord0` →（`* float2(Hair X Tile, Hair Y Tile)`）→ `TextureSample(Hair Specular Texture).R` = **HairNoise**（头发用）。
2. `TexCoord0` → `TextureSample(Base Color Texture)` → RGB=**BaseCol**，A=**EmissiveMask**。
3. `VertexNormalWS` → Normalize = **N**；`CameraVectorWS` 取反 → Normalize = **V**（指向相机）；`VertexTangentWS` → Normalize = **Tangent**。
   - 若某 MI 勾了 `Use Normal Map?`：`TextureSample(Normal Map)` 输出切线空间法线，经 `TransformVector(Tangent→World)` 后加到 N，`lerp(1, mapped, Normal Map Intensity)` 权重混合（头发/武器）。
4. `CollectionParameter(MPC_DirectionalAndSkyLight)` 取 8 个量 → `MF_Cel_LightVector` → **L**、**LightTint**。
5. 把上一步的 L 与 N 进 `MF_Cel_Band` → **T_band**；`MF_Cel_FaceShadow` 的 `FaceU` 经 `AppendVector(FaceU, 0.5)` 采 `Face Shadow Texture` → `FaceSample` → `MF_Cel_FaceShadow.T` = **T_face**。`StaticSwitch(Use Face Shadow?)` 在 T_band / T_face 间选 **T**。
6. 叠加项（全部并联，不启用的接 0）：
   - `MF_Cel_RimLight(N, V, Rimlight Position, Falloff, Contrast, Intensity)` → RimMask → × `Rimlight Color`；
   - `MF_Cel_Inline(N, V, Inline Position, Inline Falloff, Inline Intensity)` → InlineMask → × `Inline Color`；
   - `MF_Cel_Specular(N, L, V, …)` → SpecMask → × `Specular Color`；
   - `MF_Cel_HairSpecular(N, L, V, Tangent, HairNoise, Specular Position/Falloff/Contrast/Intensity, Hair Specular Falloff, Hair Distortion, Hair Offset, Hair Specular Width, Hair Specular Intensity)` → HairMask → × `Hair Specular Color` × BaseCol；
   - `ReflectionVectorWS` 采样 `Cubemap` → CubeRGB → `MF_Cel_CubeMap(..., Cubemap Position/Falloff/Contrast/Intensity)` → CubeCol；
   - 虚拟阴影：`MF_Cel_VirtualShadow` → ShadowUV 采样 `RT Shadow LODx` → SceneDepth → ShadowMask；`T = T * lerp(1, ShadowMask, 1-Simple Shadow)`（`LOD` 选择可按相机距离简化成 LOD0）。
7. `MF_Cel_Compose`：BaseCol, T, LightTint, ShadowColor, `Shadow Global Intensity`, `Light Global Intensity`, 各 Mask/Col, EmissiveMask, `Emissive Color`, `Emissive Intensity`, `HitFlashColor`, `HitFlashAlpha` → **FinalColor**。
8. 可选后处理：
   - 溶解：`MF_Cel_Dissolve(Noise, DestroyAlpha, 0.05)` → OpacityMask 与 EdgeGlow×边缘色加到 FinalColor；
   - 相机淡出：`MF_Cel_CameraFade(CameraPositionWS, PivotPos, Near, Far, EnableCameraFade)` → 乘进 OpacityMask；
   - OpacityMask 最终值 = `MaskAlpha * CameraFade * DissolveMask`（若不需要 Mask 贴图，`MaskAlpha=1` 即不裁剪；原包 Body/Face/Hair/Weapon 的 `MaskAlpha` 均为 1）。
9. 输出：**Emissive Color = FinalColor**（Unlit 下就是最终颜色）；**Opacity Mask = 上述 Mask**。

---

## 四、Ellen 四个 MI 的复刻参数（直接填）

| 参数 | Body | Face | Hair | Weapon |
|---|---|---|---|---|
| Base Color Texture | Ellen_Body_Map1_D | Ellen_Face_D | Ellen_Body_Map2_D | Ellen_Weapon_D |
| Normal Map | – | – | Ellen_Body_Map2_N | Ellen_Weapon_N |
| Face Shadow | ❌ | ✅ T_Mermaid_FaceShadow_M | ❌ | ❌ |
| Hair Specular | ❌ | ❌ | ✅ T_Hair_01_M | ❌ |
| Cubemap | ❌ | ✅ HDRI_WhiteCubemap | ✅ | ❌ |
| Band Number | 4（建议） | **4.616** | **12.576** | 4（建议） |
| Band Softness | 0 | 0 | 0.2 | 0 |
| Band Contrast | 1.2（建议） | **2.295** | 1.0 | 1.2（建议） |
| Emissive Intensity | **-0.1084** | **1.132** | **1.249** | 0 |
| Rimlight (P/F/C/I) | – | 0.6 / 0.05 / 1 / **0.05** | 0.6 / 0.05 / 1 / **0.216** | – |
| Inline (P/F/I) | – | – | 0.8 / 0.1 / 0.4 | – |
| Specular (P/F/C/I) | – | – | 0.8 / 0.05 / 0 / 3.0 | – |
| Hair Spec（F/Dis/Off/W/I） | – | – | 1.554 / 0.0552 / 0.152 / 2.611 / 1.0 | – |
| Cubemap (P/F/C/I) | – | 1.373 / 0.565 / 0 / 0.098 | 0 / 1.0 / 0 / 1.0 | – |
| Face Smoothness | – | 1.0 | – | – |
| Light Color | #FFFFFF | #FFF0EE | #FFFFFF | #FFFFFF |
| Shadow Color | #000000 | #FFEEEE | #000000 | #000000 |
| Shadow/Light Global Int | 1.0 | 1.0 | 1.0 | 1.0 |
| TwoSided / Mask | ✅ / MaskAlpha 1 | ✅ | ✅ | ✅ |

> Body/Weapon 原版还启用了“ID 色带（5 段 ColorRamp Day ID1~5）+ 2nd UV”模式，依赖一张未在 Ellen 贴图目录里出现的 ID/lightmap 图；在路线 B 里先用程序化 Band + 深灰阴影色即可得到 95% 接近的观感，后续拿到 ID 图再切 `MF_Cel_Band` 的曲线模式（`Curve Atlas` + `CurveSlot`）。

---

## 五、验证清单

- [ ] 关掉场景所有后期（只留 Tonemapper）时，角色颜色与 `MI_Ellen_*.json` 的平光值一致。
- [ ] 转动主光方向：明暗带随 `Sun Vector` 变化（不是引擎光在动）；脸没有鼻影块。
- [ ] 脸/Body 阴影色用暖色 `#FFEEEE`，硬边无脏边。
- [ ] 头发转向时高光环带成形且有发丝断断续续的扰动（调 `Hair Distortion`）。
- [ ] 边缘有 Rim；头发内侧有细亮边。
- [ ] 贴图色彩空间：D 为 sRGB；N 为 Normalmap；`T_Hair_01_M`、`T_Mermaid_FaceShadow_M` 为 Linear（BC7 或 BC1 均可，别设 sRGB）。
- [ ] 角色在光照全关的场景里仍受光（Unlit），且改变 `Sun Intensity`/昼夜切换时观感变化。

## 六、已知近似（与原始 pack 不完全 byte 级一致）

1. `MF_Cel_HairSpecular`、`MF_Cel_CubeMap` 中 Position/Falloff/Distortion 的系数是按参数语义反推的等效公式（`*4`、`*6`、`*0.015` 等），Ellen 数值可直接当起点，微调到和截图一致即可。
2. `MF_Cel_FaceShadow` 假设阴影图是方位角 LUT（U=角度，V=0.5 一行）；若 `T_Mermaid_FaceShadow_M` 是别的摆放方向，用 `Invert` / 交换 UV 两行解决。
3. 原包 `MF_CelBand` 的色带曲线图集布局未解析，曲线模式按“U=光线系数、V=5 等分曲线行”实现。
4. 未包含点光/聚光数组（`MPC_Point_and_SpotLight`）与金属 matcap 的完整合成，按需用 `MF_Cel_Metallic` 自行串联。
