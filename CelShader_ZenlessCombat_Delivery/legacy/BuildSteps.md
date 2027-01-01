> [legacy] 以下为路线 B 旧版文档（通用工程版），仅作理论/公式参考。
> 本交付包已改为：单主材质内联 19 个 Custom 节点 + 每角色 MID 驱动（不建 MaterialFunction / MPC / StaticSwitch）。
> 与 docs/CelShader_设计规格.md 冲突处，以新规格与 manifest.json 为准。

# 路线 B · 新工程重建步骤（UE 5.x 操作手册）

> 配合 `README.md`（参数/接线总表）与 `MaterialFunctions.md`（14 个函数代码）使用。
> 建议按 **Step 0 → 9** 顺序做，每个里程碑都先跑通再往下，避免一次接完 100 个节点难排错。
> 总耗时参考：熟手 2~3 小时。

---

## Step 0 · 建工程与目录（5 min）

1. Epic Launcher 新建 **Blank** 工程，Template 选 **Games → Blank**，Blueprint，桌面平台，**不带 Starter Content**，引擎任选 5.3+（推荐 5.5 与原包一致）。
2. 在 Content Browser 建目录：
   ```
   Content/CelShader/Functions       ← 14 个 Material Function
   Content/CelShader/Materials       ← 母材质与参数集合
   Content/Ellen/Mesh                ← SK_Ellen
   Content/Ellen/Texture             ← 贴图
   Content/Maps                      ← 测试关卡
   ```
3. 验收点：目录建好，工程能 Play。

---

## Step 1 · 导入角色网格（10 min）

1. 导入 `D:\FModel\ZZZ_CharacterMonster_Converted\ZZZActionGame\Content\Art\Character\Ellen\Model\SK_Ellen.glb`
   （此文件是**纯网格**：0 动画、1 个 mesh、4 个材质槽 `MI_Ellen_Body / MI_Ellen_Hair / MI_Ellen_Face / MI_Ellen_Weapon`，自带 7 张内嵌贴图）。
2. 导入选项（Interchange Skeletal Mesh）：
   - Import Animations / Physics 全部不勾（流程上先只要网格）；
   - 材质不勾 "Import Materials"，贴图用我们自己的 PNG；
   - 单位：导入后拖进场景看身高，正常应为 **约 170–175 cm（170~175 uu）**；若只有 1.7，把导入缩放设 100 重导。
3. 验收点：`SK_Ellen` 出现在 Content/Ellen/Mesh，打开 Skeletal Mesh 编辑器能看到 4 个 Material Slot；放进场景高度正确、朝向使角色面朝 +X（若面朝别的方向记下，后面 `FaceForward` 要跟着改）。
4. （后续要动画时再导）`ZZZ_CharacterMonster_AnimatedGLB\...\Ellen\Model\SK_Ellen.glb` 或 `Converted\...\Animation\*.fbx`。

---

## Step 2 · 导入贴图（10 min）

源目录：`ZZZ_CharacterMonster_Converted\ZZZActionGame\Content\Art\Character\Ellen\Model\Texture\` 与 `...\CommonTexture\`。

| 贴图 | 来源 PNG | sRGB | Compression Settings | 备注 |
|---|---|---|---|---|
| Ellen_Body_Map1_D | 同目录 | ✅ | Default (BC1/3) | Body 底色+自发光遮罩(A) |
| Ellen_Body_Map2_D | 同目录 | ✅ | Default | 头发/副 UV 底色 |
| Ellen_Body_Map2_N | 同目录 | ❌ | **Normalmap** | 头发法线，DirectX 绿通道不翻转 |
| Ellen_Face_D | 同目录 | ✅ | Default | 脸 |
| Ellen_Weapon_D / _N | 同目录 | ✅ / ❌ | Default / Normalmap | 武器 |
| T_Hair_01_M | 同目录 | ❌ | Masks (sRGB off) | 头发高光扰动，可平铺 |
| T_Mermaid_FaceShadow_M | 同目录 | ❌ | Masks，Address **Clamp** | 脸影 SDF |
| circle_dot_noise | CommonTexture | ❌ | Masks | 溶解噪声（可选） |
| HDRI 立方体 | 见右 | – | – | 路线 B 未走 uasset：新建一个 Cube Texture（或导入一张等距柱状 HDR 勾 "Texture Cube"），内容用纯白/浅灰即可；**不导入也不影响主体明暗** |

验收点：`Ellen_Face_D` 在预览里颜色正常不发白；`Ellen_Body_Map2_N` 预览是紫蓝色法线图。

---

## Step 3 · 建 MPC `MPC_DirectionalAndSkyLight`（5 min）

Content Browser 右键 → **Materials & Textures → Material Parameter Collection**，命名 `MPC_DirectionalAndSkyLight`。双击打开，按下面加参数：

- **Vector Parameters（4 个 float，只用 RGB/XYZ）**：
  `Directional Light Sun Vector`、`Directional Light Sun Right Vector`、`Directional Light Sun Color`、
  `Directional Light Moon Vector`、`Directional Light Moon Right Vector`、`Directional Light Moon Color`、
  `Skylight Color`、`Sun Camera Position LOD0`（LOD1~3 用不到可先省）
- **Scalar Parameters**：
  `Directional Light Sun Intensity` = 1.0、`Directional Light Moon Intensity` = 0.0、`Skylight Intensity` = 1.0、
  `Dir Light Global Intensity` = 1.0、`Shadow Bias` = 0.05、`Simple Shadow` = 1.0、`Ortho Width LOD0` = 2048

> 参数名必须与 `MaterialFunctions.md` / README 完全一致（大小写、空格）。

验收点：资产保存，参数列表无拼写错误。

---

## Step 4 · 创建 14 个材质函数（40~60 min）

按**依赖从简到繁**的顺序建，每建一个就保存：

| 顺序 | 函数 | 依赖 |
|---|---|---|
| 1 | `MF_Cel_LightVector` | 无 |
| 2 | `MF_Cel_Band` | 无 |
| 3 | `MF_Cel_Compose` | 无（最后才接） |
| 4 | `MF_Cel_RimLight` | 无 |
| 5 | `MF_Cel_Inline` | 无 |
| 6 | `MF_Cel_Specular` | 无 |
| 7 | `MF_Cel_CubeMap` | 无 |
| 8 | `MF_Cel_FaceShadow` | 无 |
| 9 | `MF_Cel_HairSpecular` | 无 |
| 10 | `MF_Cel_VirtualShadow` | 无（可跳过） |
| 11~14 | `MF_Cel_HitFlash` / `Dissolve` / `CameraFade` / `Metallic` | 无（可跳过） |

**通用建法（每个函数 3 分钟）**：
1. 右键 → Materials → **Material Function**，命名 `MF_Cel_xxx`；
2. 按 `MaterialFunctions.md` 该节的 **Inputs** 拖出同名的 `Function Input` 节点（注意类型 S=Float1 / V3=Float3 / V2=Float2）；
3. 拖 `Custom` 节点，在 Details 里：
   - **Output Type** 设为文档注明类型（Float1/Float2/Float3）；
   - **Inputs 数组**里逐行添加与 Inputs 完全一致的英文名（这是最容易错的一步，名字大小写错了编译直接报错找不到成员）；
   - **Code** 整段粘贴文档代码块；
4. 把每个 Function Input 连到 Custom 的对应脚；Custom 输出连 `Function Output` 并填同名输出名；
5. 右上角勾 **Expose to Library**；保存。
6. 复合输出（如 `MF_Cel_LightVector` 有 3 个输出）就放 3 个 Custom 节点、各自引同一个输入。

验收点：14 个函数全部绿色无编译错误（函数编辑器里右键 Function → Preview 用默认 Preview Material 时，无输出的函数可暂时忽略）。

---

## Step 5 · 主材质 `M_CelShader_Character`（40 min，分 4 个里程碑）

新建 Material，命名 `M_CelShader_Character`，先设属性：

| 属性 | 值 |
|---|---|
| Material Domain | Surface |
| Blend Mode | **Masked** |
| Shading Model | **Unlit** |
| Two Sided | ✅ |
| Opacity Mask Clip Value | 0.333 |
| Tangent Space Normal | ❌（关闭） |
| Usage → Used with Skeletal Mesh | ✅ |

先建参数（建议右键参数节点后改名，统一加前缀方便查找）：
- **TextureSampleParameter2D**：`T_BaseColor`、`T_NormalMap`、`T_FaceShadow`、`T_HairSpec`、`T_DissolveNoise`
- **TextureSampleParameterCube**：`T_Cubemap`
- **ScalarParameter**：`Band Number`(4.0)、`Band Position`(0)、`Band Softness`(0)、`Band Falloff`(0.5)、`Band Contrast`(1.0)、`Light Global Intensity`(1.0)、`Shadow Global Intensity`(1.0)、`Emissive Intensity`(0.0)、`MaskAlpha`(1.0)、`Rimlight Position`(0.6)、`Rimlight Falloff`(0.05)、`Rimlight Contrast`(1.0)、`Rimlight Intensity`(0.05)、`Inline Position`(0.8)、`Inline Falloff`(0.1)、`Inline Intensity`(0.0)、`Specular Position`(0.8)、`Specular Falloff`(0.05)、`Specular Contrast`(0.0)、`Specular Intensity`(0.0)、`Cubemap Position`(0.0)、`Cubemap Falloff`(1.0)、`Cubemap Contrast`(0.0)、`Cubemap Intensity`(0.0)、`Face Shadow Smoothness`(1.0)、`Face Invert`(0.0)、`Hair X Tile`(1.0)、`Hair Y Tile`(1.0)、`Hair Distortion`(0.0552)、`Hair Offset`(0.152)、`Hair Specular Width`(2.611)、`Hair Specular Falloff`(1.554)、`Hair Specular Intensity`(1.0)、`Normal Map Intensity`(1.0)、`HitFlashAlpha`(0.0)、`DestroyAlpha`(0.0)、`EnableCameraFade`(0.0)
- **VectorParameter**：`Light Color`(1,1,1)、`Shadow Color`(0,0,0)、`Emissive Color`(1,1,1)、`Rimlight Color`(1,1,1)、`Inline Color`(1,1,1)、`Specular Color`(1,1,1)、`Hair Specular Color`(1,1,1)、`HitFlashColor`(1,1,1)
- **StaticSwitchParameter**：`Use Face Shadow?`、`Use Hair Specular?`、`Use Normal Map?`、`Use Rimlight?`、`Use Inline?`、`Use Specular?`、`Use Cubemap?`、`Use Emissive?`、`Use Dissolve?`、`Use Camera Fade?`

### 里程碑 M1：先跑通"平光"（最小闭环）
```
TexCoord0 → T_BaseColor → RGB ───────────────┐
             T_BaseColor → A × EmissiveIntensity × EmissiveColor ─┤→ Add → Emissive Color
MaskAlpha ───────────────────────────────────────────────────────→ Opacity Mask
```
- 赋给 SK_Ellen 的某个槽，场景里预览：应看到和 glTF 预览一致的贴图颜色。
- ❌ 不对就查贴图 sRGB、法线通道、导入贴图是否对。

### 里程碑 M2：接入 MPC 光照 → Band → Compose
1. 拖 1 个 `CollectionParameter`（MPC_DirectionalAndSkyLight），Duplicate 出需要的量（Sun Vec、Moon Vec、Sun/Moon Int、Sun/Moon Color、SkyColor、SkyInt、Dir Light Global）。
2. 接 `MF_Cel_LightVector` 得 `L`、`LightTint`。
3. `VertexNormalWS` → Normalize → `N`；`CameraVectorWS` 取反 → Normalize → `V`。
4. `MF_Cel_Band(N, L, BandNumber, BandPosition, BandSoftness, BandFalloff, BandContrast, DirLightGlobal)` → `T_band`。
5. 把 M1 的 Add 换成 `MF_Cel_Compose`：
   - BaseCol = `T_BaseColor.RGB`；T = `T_band`；LightTint = LightVector 的 LightTint；ShadowColor/ShadowInt/LightGlobal；
   - 其余 Mask/Col 输入先接 0（RimMask/InlineMask/SpecMask/HairMask/EmissiveMask... EmissiveMask 接 A，EmissiveIntensity、EmissiveColor 接现有参数）；
   - 输出 → **Emissive Color**。
6. 验收点：角色出现 2~4 段明暗带；在下一步的驱动器里改 `Sun Vector` 或直接改 MPC 默认值，明暗跟着动；没有全黑/全白。

### 里程碑 M3：Face / Hair / Weapon 分支
- **脸（自定义 SDF 阴影）**：
  - `MF_Cel_FaceShadow` 的 `FaceU` → `AppendVector(FaceU, 0.5)` → `T_FaceShadow(UV)` 采样 .R → `FaceSample` → 函数 `T` = `T_face`；
  - `FaceForward / FaceRight` 用 `Transform`（Source: Local，Dest: World）分别变换 `(1,0,0)` 和 `(0,1,0)`；若角色本地轴向不同，换成对应轴；
  - 用 `StaticSwitch(Use Face Shadow?)` 在 `T_band` / `T_face` 间选择后进 Compose.T。
- **头发**：
  - `TexCoord0 × (HairX, HairY)` → 采样 `T_HairSpec` → .R = `HairNoise`；`VertexTangentWS` → Normalize = `Tangent`；
  - 接 `MF_Cel_HairSpecular`（参数按表）→ `HairMask`；`HairColor = HairSpecularColor × T_BaseColor.RGB` 送 Compose；
  - 用 StaticSwitch(Use Hair Specular?) 屏蔽为 0。
- **法线**（Hair/Weapon）：`T_NormalMap.RGB×2-1` → `Transform(Tangent→World)` → `N = normalize(VertexNormalWS + 结果 × NMIntensity)`，用 StaticSwitch(Use Normal Map?) 选原始 N。
- **其余叠加项**（按 MI 需要接，不需要留 0）：
  - Rim：`MF_Cel_RimLight(N, V, …)` → RimMask，RimColor = `Rimlight Color`；
  - Inline：`MF_Cel_Inline(N, V, …)` × `Inline Color`；
  - Spec：`MF_Cel_Specular(N, L, V, …)` × `Specular Color`；
  - Cube：`ReflectionVectorWS` 采样 `T_Cubemap` → `MF_Cel_CubeMap(…)` → Compose.CubeCol，StaticSwitch(Use Cubemap?)。

### 里程碑 M4：可选附加项
- 溶解：`circle_dot_noise` 采样 × Grain 噪声 → `MF_Cel_Dissolve(..., DestroyAlpha)` → OpacityMask × 其 OpacityMask（StaticSwitch(Use Dissolve?)）；EdgeGlow × 边缘色加到 FinalColor（可先省）。
- 相机淡出：`MF_Cel_CameraFade(CameraPositionWS, 角色枢轴, 40, 80, EnableCameraFade)` → 乘进 OpacityMask。
- 闪白已内建在 Compose（`HitFlashColor / HitFlashAlpha`）。

验收点：主材质编译通过，4 个开关切换无报错。

---

## Step 6 · 建 4 个 MI 并赋给骨骼网格（15 min）

1. 右键 `M_CelShader_Character` → Create Material Instance，命名并放 `Content/Ellen/Materials`：`MI_Ellen_Body`、`MI_Ellen_Face`、`MI_Ellen_Hair`、`MI_Ellen_Weapon`。
2. 打开 `SK_Ellen` → Material Slots 依次指向：Body→`MI_Ellen_Body`、Face→`MI_Ellen_Face`、Hair→`MI_Ellen_Hair`、Weapon→`MI_Ellen_Weapon`。
3. 各 MI 参数（照 README 第四节表填；开关对照）：

| 开关 | Body | Face | Hair | Weapon |
|---|---|---|---|---|
| Use Face Shadow? | ❌ | ✅ | ❌ | ❌ |
| Use Hair Specular? | ❌ | ❌ | ✅ | ❌ |
| Use Normal Map? | ❌ | ❌ | ✅ | ✅ |
| Use Rimlight? | ❌ | ✅ | ✅ | ❌ |
| Use Inline? | ❌ | ❌ | ✅ | ❌ |
| Use Specular? | ❌ | ❌ | ✅ | ❌ |
| Use Cubemap? | ❌ | ✅ | ✅ | ❌ |
| Use Emissive? | ✅ | ✅ | ✅ | ✅（值为 0 可关） |
| Use 物理 Masked 透明 | – | – | – | – |

关键数值再列一遍（其余看 README）：Body `Band Number 4 / Band Contrast 1.2 / Emissive Intensity -0.108 / Shadow #000000 / Light #FFFFFF`；Face `4.616 / 2.295 / Emissive 1.132 / Rim(0.6,0.05,1,0.05) / Cube(1.373,0.565,0,0.098) / Light #FFF0EE / Shadow #FFEEEE / Emissive 1.132`；Hair `Band 12.576 / Softness 0.2 / Spec(0.8,0.05,0,3.0) / HairSpec(1.554,0.0552,0.152,2.611,1.0) / Rim 0.2156 / Inline(0.8,0.1,0.4) / Cube(0,1,0,1) / Emissive 1.249`；Weapon `Emissive 0 / NormalMap on / Band 4`。

验收点：场景中角色 4 个部位观感各不相同（脸最平干净、头发有环状高光、武器带法线细节）。缺哪个就单独把对应 MI 的开关/数值和节点核对一遍。

---

## Step 7 · 场景与光照驱动器（20 min）

1. 关卡放一个 DirectionalLight（「太阳」）、可选 SkyLight、放 `SK_Ellen`。
2. 新建 Blueprint Class → Actor，命名 `BP_CelLightDriver`，放进关卡；在它的 Event Graph 里：
   - 变量 `Sun`（Directional Light 类型）、`Moon`（可选）、`Sky`（可选）、`MPC`（Material Parameter Collection Object 引用，选中资产 `MPC_DirectionalAndSkyLight`）。
   - **BeginPlay**：初始化常量（Moon Intensity=0、Skylight Intensity=1、Shadow Bias=0.05、Simple Shadow=1、OrthoWidth=2048）。
   - **Event Tick**（或挂到光照变化事件）：
     ```
     Sun → GetActorForwardVector ───→ Set Vector Parameter Value(MPC, "Directional Light Sun Vector")
     Sun → GetActorRightVector ─────→ Set Vector Parameter Value(MPC, "Directional Light Sun Right Vector")
     Sun → LightComponent → GetLightColor() → To RGB?(LinearColor 直接连) → Set Vector(MPC,"Directional Light Sun Color")
     Sun → LightComponent → Intensity → Set Scalar(MPC, "Directional Light Sun Intensity")
     Sky → LightComponent → GetLightColor() → Set Vector(MPC,"Skylight Color")
     Sky → LightComponent → Intensity → Set Scalar(MPC,"Skylight Intensity")
     ```
     （蓝图节点：把 MPC 资产拖进图 → 右键搜 `Set Vector Parameter Value` / `Set Scalar Parameter Value`，Target 选 Collection，Parameter Name 填上面字符串；Vector 要连 RGB 的 LinearColor。）
3. 场景设置：测试关卡里不要有依赖引擎光照的物体，角色本身 Unlit，不受 DirectionalLight 直接照亮，只吃 MPC。
4. 验收点：
   - 拖动/旋转 DirectionalLight，角色明暗带实时变化；
   - 旋转角色 Actor，脸影（FaceShadow 方位角 LUT）跟着切换方向；
   - 停掉 BP，角色保持最后一帧的光照（MPC 保持最后写入值）。

---

## Step 8 · 调色与验证（20 min）

- 新建一个只含角色的对照：分别在 4 个 MI 上切到"平光"（Use FaceShadow=false / Band Number=1 / Shadow Color=Light Color）与原始 glb 预览对比，颜色应一致。
- 逐步打开各开关，与上一轮 `README.md` 的验证清单核对：
  - 脸无鼻影块、阴影色为暖色；
  - 头发高光环带移动自然、有发丝断续扰动（微调 distortion/offset）；
  - 轮廓 Rim、头发内缘亮线；
  - 把 `Sun Intensity` 设 0、`Moon Intensity` 设 1 应能平滑切到月光；
- 调参记录写回 MI 描述或本文件，便于复现。

---

## Step 9 · 常见问题排查

| 现象 | 首要排查 |
|---|---|
| 材质编译报 `无法找到成员 'xxx'` | Custom 节点 Inputs 列表拼写/大小写与代码变量不一致 |
| 全黑或全白 | MPC 没写入（SunInt=0 或 Vector=0）；`Sun Vector` 约定是**光传播方向**（L=-Vector），若方向反了明暗会反 |
| 整屏发灰/发白 | 底色贴图被重复乘了 sRGB 或多乘了 LightGlobal；`Shadow Color` 用了默认白 |
| 法线贴图显平/发紫 | Normalmap 压缩没设或法线没走 `Transform(Tangent→World)`；glTF 导入若没切线需在 Mesh Build Settings 开 Compute MikkTSpace Tangents |
| 头发没有高光 | `Use Hair Specular?` 没开；HairNoise 为 0；Tangent 未归一；Check `Position - HairOffset*0.25` 是否 >1 |
| 脸阴影全黑/反了 | 交换 `AppendVector` 两个分量、或开 `Face Invert`；核对 `FaceForward` 取的本地轴是不是角色正脸方向 |
| 角色身上有洞/透明 | Masked 模式下 OpacityMask 被错连成 `BaseColor.A`；应连 `MaskAlpha`（BaseColor.A 是自发光遮罩） |
| 角色像塑料反光 | Unlit 材质不该有引擎高光；检查 Blend/Shading Model 是否被改回 Default Lit |
| 角色太大/太小/朝向不对 | glb 单位（米→厘米×100）；FBX 动画坐标见 `README.txt` 的坐标约定 |

---

## 里程碑总览

| 里程碑 | 接到哪 | 验收 |
|---|---|---|
| M0 资源就位 | 网格+贴图+MPC+14 函数 | 无编译错误 |
| M1 平光 | Texture→Emissive | 颜色与 glTF 一致 |
| M2 卡通明暗 | MPC→LightVector→Band→Compose | 转动光源有分级明暗变化 |
| M3 角色差异 | Face/Hair/Normal/叠加项 | 4 个部位观感正确 |
| M4 附加 | Dissolve/CameraFade/闪白 | 开关完好 |
| M5 场景驱动 | BP 写 MPC | 光源/角色旋转实时生效 |
| M6 校准 | 调参对照 | 通过 Step 8 全部检查项 |
