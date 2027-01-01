# 角色卡通材质 · 设计规格（适配 ZenlessCombat / UE 5.8）

> 本文件是交付包的**技术规格书**，与 `../manifest.json` 一一对应（manifest 是脚本消费的唯一数据源）。
> 本工程现状（只读核对结果，2026-12-31）：
> - 引擎 UE 5.8（`ZenlessCombat.uproject` EngineAssociation=5.8），C++ 多模块工程，已有模块：`ZC_Core / ZC_Combat / ZC_Characters / ZC_Animation / ZC_AI / ZC_Presentation / ZC_UI / ZC_Tests / ZenlessCombat`；
> - `Config/DefaultEngine.ini` 已开启 Lumen、Nanite/VDM 无关项、`r.Substrate=True`、RayTracing、DX12 SM6；
> - 角色资源已由 glTF 导入到 `Content/zzz/Character/<角色>/Model/SK_*/`：Ellen 有 `SK_Ellen` 骨骼网格（4 个材质槽：`MI_Ellen_Body / Hair / Face / Weapon`）、7 张贴图（`Ellen_Body_Map1_D、Body_Map2_D、Body_Map2_N、Face_D、Face_D1、Weapon_D、Weapon_N`）；
> - 现有 `MI_Ellen_*` 是 **Interchange 从 glb 自动生成的材质实例**，父链是 `/InterchangeAssets/gltf/Substrate/M_GLTF`（普通 glTF PBR），**不是卡通材质**；
> - 资源目录中**缺少**共享贴图：`T_Hair_01_M`、`T_Mermaid_FaceShadow_M`、`circle_dot_noise`、`HDRI_WhiteCubemap`（已在交付包 `Resources/` 补齐）。

## 1. 与路线 B 旧文档（legacy/）的差异（重要）

| 项目 | 旧路线 B 文档 | 本工程适配方案 | 原因 |
|---|---|---|---|
| 14 个 MaterialFunction | 建 14 个 `MF_*` 资产 | **19 个 Custom 节点内联在主材质 `M_CelShader_Character` 中** | `MaterialEditingLibrary` 不支持编辑 MaterialFunction 图，脚本无法稳定生成 |
| 光照输入 | 旧包用 `MPC_DirectionalAndSkyLight` | **普通材质参数 + 每角色 MID**，由 `AZCCelLightDriver` 每帧写入 | Python 无法创建 MPC 参数；且脸部朝向是每角色不同，MID 更直接 |
| 开关 | `StaticSwitchParameter`（Use xxx?） | **数值标量开关**（`Use Face Shadow` 等，0/1，材质里 lerp/saturate） | 静态开关无法用 `set_material_instance_*_parameter_value` 稳定设置；数值开关可被 MI/MID 任意改 |
| 新 MI 命名 | `MI_Ellen_Body` 等（直接复用原名） | **`MI_Ellen_Body_Cel` 等**，放 `/Game/zzz/Rendering/CelShader/MI/` | 不覆盖工程里 Interchange 生成的原 `MI_Ellen_*`（保留可回退） |
| 脸部朝向 | 材质内 `Transform(Local→World)` | 矢量参数 `Cel_FaceForward` / `Cel_FaceRight`，驱动器写每角色 Actor 的 Forward/Right | 避免依赖 Transform 节点 Python 属性名差异，且与驱动器天然一致 |
| 渲染状态 | Unlit + Masked + TwoSided | 相同 | 与原包 MI JSON 的 `MSM_Unlit / BLEND_MASKED / TwoSided=True` 一致 |
| UV/时间参数 | 同 | 同 | – |

## 2. 资产路径约定

| 资产 | 路径 |
|---|---|
| 主材质 | `/Game/zzz/Rendering/CelShader/M_CelShader_Character` |
| 材质实例目录 | `/Game/zzz/Rendering/CelShader/MI` |
| 共享贴图导入目录 | `/Game/zzz/Rendering/CelShader/Textures` |
| 目标骨骼网格 | `/Game/zzz/Character/Ellen/Model/SK_Ellen/SkeletalMeshes/SK_Ellen`（槽位仍保持原 MI 名，手动换材质时按 `meshAssignment.slots` 对应） |

## 3. 参数清单（主材质参数名 / 默认值）

### 3.1 向量参数（VectorParameter，默认值 RGBA）

| 参数名 | 默认值 | 说明 |
|---|---|---|
| `Light Color` | `[1, 1, 1, 1]` | MI 级光染色（脸部 #FFF0EE） |
| `Shadow Color` | `[0, 0, 0, 1]` | MI 级阴影色（脸部 #FFEEEE） |
| `Emissive Color` | `[1, 1, 1, 1]` | 自发光颜色 |
| `Rimlight Color` | `[1, 1, 1, 1]` | 轮廓光颜色 |
| `Inline Color` | `[1, 1, 1, 1]` | 内缘光颜色 |
| `Specular Color` | `[1, 1, 1, 1]` | 常规高光颜色 |
| `Hair Specular Color` | `[1, 1, 1, 1]` | 头发高光颜色（材质内会再乘 BaseRGB） |
| `HitFlashColor` | `[1, 1, 1, 1]` | 受击闪白颜色 |
| `Cel_SunVector` | `[0.4, 0.2, -1.0, 0]` | 太阳光传播方向（= SunLight.ForwardVector），着色器取 L = -Vector |
| `Cel_MoonVector` | `[0, 0, -1, 0]` | 月亮光传播方向 |
| `Cel_SunColor` | `[1, 1, 1, 1]` | 太阳颜色（驱动器写） |
| `Cel_MoonColor` | `[0.6, 0.7, 1, 1]` | 月亮颜色（驱动器写） |
| `Cel_FaceForward` | `[1, 0, 0, 0]` | 角色面朝方向（驱动器按 Actor Forward 写） |
| `Cel_FaceRight` | `[0, 1, 0, 0]` | 角色右方向（驱动器按 Actor Right 写） |

### 3.2 标量参数（ScalarParameter，默认值）

| 参数名 | 默认值 | 说明 |
|---|---|---|
| `Use Face Shadow` | `0.0` | 0/1 开关：脸部 SDF 阴影（开则用 Cel_FaceT 替换 Cel_Band） |
| `Use Hair Specular` | `0.0` | 0/1 开关：头发各向异性高光 |
| `Use Normal Map` | `0.0` | 0/1 开关：法线贴图扰动 |
| `Use Rimlight` | `0.0` | 0/1 开关：轮廓光 |
| `Use Inline` | `0.0` | 0/1 开关：内缘光 |
| `Use Specular` | `0.0` | 0/1 开关：常规高光 |
| `Use Cubemap` | `0.0` | 0/1 开关：HDRI 环境反射 |
| `Use Emissive` | `0.0` | 0/1 开关：自发光（D 通道 A 做遮罩） |
| `Band Number` | `4.0` | 卡通色带段数 |
| `Band Position` | `0.0` | 色带平移 |
| `Band Softness` | `0.0` | 带边缘羽化宽度（0~0.5） |
| `Band Falloff` | `0.5` | 二级羽化系数（0.5 时等价于仅 Softness） |
| `Band Contrast` | `1.0` | 围绕 0.5 的对比（1=不变）；脸部 2.295 |
| `Light Global Intensity` | `1.0` | 光照总倍率 |
| `Shadow Global Intensity` | `1.0` | 阴影区倍率 |
| `Emissive Intensity` | `0.0` | 自发光强度（可为负：Body 的 -0.108） |
| `MaskAlpha` | `1.0` | 基础不透明度（Unlit+Masked 下默认 1） |
| `Rimlight Position` | `0.6` | 轮廓光起始 N·V 阈值 |
| `Rimlight Falloff` | `0.05` | 轮廓光过渡宽度 |
| `Rimlight Contrast` | `1.0` | 轮廓光对比指数 |
| `Rimlight Intensity` | `0.0` | 轮廓光强度 |
| `Inline Position` | `0.8` | 内缘光位置 |
| `Inline Falloff` | `0.1` | 内缘光宽度 |
| `Inline Intensity` | `0.0` | 内缘光强度 |
| `Specular Position` | `0.8` | 高光位置 |
| `Specular Falloff` | `0.05` | 高光衰减 |
| `Specular Contrast` | `0.0` | 高光对比 |
| `Specular Intensity` | `0.0` | 高光强度 |
| `Hair X Tile` | `1.0` | 头发高光噪声 U 平铺 |
| `Hair Y Tile` | `1.0` | 头发高光噪声 V 平铺 |
| `Hair Distortion` | `0.0552` | 噪声对法线的扰动量 |
| `Hair Offset` | `0.152` | 高光环带位置偏移 |
| `Hair Specular Falloff` | `1.554` | 头发高光环带衰减 |
| `Hair Specular Width` | `2.611` | 头发高光环带宽度 |
| `Hair Specular Intensity` | `1.0` | 头发高光强度倍率 |
| `Cubemap Position` | `0.0` | 环境反射起始阈值 |
| `Cubemap Falloff` | `1.0` | 环境反射过渡 |
| `Cubemap Contrast` | `0.0` | 环境反射对比 |
| `Cubemap Intensity` | `0.0` | 环境反射强度 |
| `Face Shadow Smoothness` | `1.0` | 脸部 SDF 阈值柔化（越大越硬） |
| `Face Invert` | `0.0` | 脸部 SDF 反相（结果不对时置 1） |
| `Normal Map Intensity` | `1.0` | 法线贴图强度 |
| `HitFlashAlpha` | `0.0` | 受击闪白 0~1 |
| `DestroyAlpha` | `0.0` | 溶解进度 0~1（0=完好） |
| `Dissolve Edge Width` | `0.05` | 溶解边宽度 |
| `Enable Camera Fade` | `0.0` | 0/1 开关：相机贴身淡出 |
| `Camera Fade Near` | `40.0` | 淡出起始距离（cm） |
| `Camera Fade Far` | `80.0` | 完全透明距离（cm） |
| `Cel_SunIntensity` | `1.0` | 太阳强度（驱动器写，0 则自动切月亮） |
| `Cel_MoonIntensity` | `0.0` | 月亮强度（驱动器写） |

## 4. 贴图采样节点（TextureSampleParameter）

| key | 参数名 | 类型 | UV 来源 | 使用方 |
|---|---|---|---|---|
| BaseColor | `T_BaseColor` | 2d | TexCoord0 | – |
| NormalMap | `T_NormalMap` | 2d | TexCoord0 | – |
| FaceShadow | `T_FaceShadow` | 2d | AppendVector(`Cel_FaceAngle` 输出, 0.5) → 方位角 LUT：U=角度，V=0.5 | – |
| HairSpec | `T_HairSpec` | 2d | `Cel_ScaledUV` 输出（TexCoord × (Hair X Tile, Hair Y Tile)） | – |
| Cubemap | `T_Cubemap` | cube | ReflectionVectorWS | – |
| DissolveNoise | `T_DissolveNoise` | 2d | TexCoord0 | – |

特殊节点：`BaseColor` 的 A 通道通过 `ComponentMask(R=G=B=False, A=True)` 取出，喂给 `Cel_Compose.EmissiveMask`。

## 5. Custom 节点清单与代码（共 19 个，按创建顺序）

> 约定：Custom 节点 `Inputs` 的 `input_name` = 下表 pin；每条 `from` 说明来源：`scalar/vector`=同名材质参数，`geom`=几何节点（N_GEOM=VertexNormalWS、TANGENT_WS=VertexTangentWS、VIEW_WS=CameraVectorWS、TEXCOORD0=TexCoord、REFLECTION_WS=ReflectionVectorWS、WORLDPOS=WorldPosition、CAMPOS=CameraPositionWS），`tex`=贴图采样节点，`node`=前置 Custom 节点，`transform_t2w`=Transform(Tangent→World)。

### 1. `Cel_ScaledUV` → 输出 `float2`

输入：UV ← geom `TEXCOORD0`；TileX ← scalar `Hair X Tile`；TileY ← scalar `Hair Y Tile`

```hlsl
return UV * float2(TileX, TileY);
```

### 2. `Cel_LightDir` → 输出 `float3`

输入：SunVec ← vector `Cel_SunVector`；MoonVec ← vector `Cel_MoonVector`；SunInt ← scalar `Cel_SunIntensity`；MoonInt ← scalar `Cel_MoonIntensity`

```hlsl
float3 Ls = normalize(-SunVec + float3(1e-5, 1e-5, 1e-5));
float3 Lm = normalize(-MoonVec + float3(1e-5, 1e-5, 1e-5));
return (SunInt >= MoonInt) ? Ls : Lm;
```

### 3. `Cel_LightTint` → 输出 `float3`

输入：SunColor ← vector `Cel_SunColor`；SunInt ← scalar `Cel_SunIntensity`；MoonColor ← vector `Cel_MoonColor`；MoonInt ← scalar `Cel_MoonIntensity`

```hlsl
float3 cs = max(SunColor, 0.0) * max(SunInt, 0.0);
float3 cm = max(MoonColor, 0.0) * max(MoonInt, 0.0);
return (SunInt >= MoonInt) ? cs : cm;
```

### 4. `Cel_Band` → 输出 `float1`

输入：N ← geom `N_GEOM`；L ← node `Cel_LightDir`；BandNumber ← scalar `Band Number`；BandPosition ← scalar `Band Position`；BandSoftness ← scalar `Band Softness`；BandFalloff ← scalar `Band Falloff`；BandContrast ← scalar `Band Contrast`；LightGlobal ← scalar `Light Global Intensity`

```hlsl
float ndl = saturate(dot(normalize(N), normalize(L)) * LightGlobal);
float nb = max(BandNumber, 1.0);
float x = ndl * nb + BandPosition;
float q = floor(x);
float f = frac(x);
float soft = max(saturate(BandSoftness + BandFalloff * 0.5), 0.001);
float aa = smoothstep(0.5 - soft, 0.5 + soft, f);
float t = (q + aa) / nb;
t = saturate((t - 0.5) * BandContrast + 0.5);
return saturate(t);
```

### 5. `Cel_FaceAngle` → 输出 `float1`

输入：L ← node `Cel_LightDir`；FaceForward ← vector `Cel_FaceForward`；FaceRight ← vector `Cel_FaceRight`

```hlsl
float3 ln = normalize(L);
float x = dot(ln, normalize(FaceRight));
float y = dot(ln, normalize(FaceForward));
float ang = atan2(x, y);
return saturate(ang / 3.14159265 + 0.5);
```

### 6. `Cel_FaceT` → 输出 `float1`

输入：FaceSample ← tex `FaceShadow`.RGB；FaceSmoothness ← scalar `Face Shadow Smoothness`；Invert ← scalar `Face Invert`；BandContrast ← scalar `Band Contrast`

```hlsl
float s = FaceSample.r;
if (Invert > 0.5) s = 1.0 - s;
float e = 0.02 / max(FaceSmoothness, 0.001);
float t = smoothstep(0.5 - e, 0.5 + e, s);
t = saturate((t - 0.5) * BandContrast + 0.5);
return saturate(t);
```

### 7. `Cel_SelectT` → 输出 `float1`

输入：TBand ← node `Cel_Band`；TFace ← node `Cel_FaceT`；UseFace ← scalar `Use Face Shadow`

```hlsl
return saturate(lerp(TBand, TFace, saturate(UseFace)));
```

### 8. `Cel_NMDecode` → 输出 `float3`

输入：NMRGB ← tex `NormalMap`.RGB；Intensity ← scalar `Normal Map Intensity`

```hlsl
return (NMRGB * 2.0 - 1.0) * max(Intensity, 0.0);
```

### 9. `Cel_NMApply` → 输出 `float3`

输入：N ← geom `N_GEOM`；Delta ← Transform(Tangent→World)(`Cel_NMDecode`)；UseNM ← scalar `Use Normal Map`

```hlsl
float3 n = normalize(N);
float3 nn = normalize(n + Delta);
return normalize(lerp(n, nn, saturate(UseNM)));
```

### 10. `Cel_Rim` → 输出 `float1`

输入：N ← node `Cel_NMApply`；V ← geom `VIEW_WS`；Position ← scalar `Rimlight Position`；Falloff ← scalar `Rimlight Falloff`；Contrast ← scalar `Rimlight Contrast`；Intensity ← scalar `Rimlight Intensity`

```hlsl
float f = 1.0 - saturate(dot(normalize(N), normalize(V)));
float rim = smoothstep(Position - Falloff, Position + Falloff, f);
rim = pow(saturate(rim), max(Contrast, 0.001));
return rim * Intensity;
```

### 11. `Cel_Inline` → 输出 `float1`

输入：N ← node `Cel_NMApply`；V ← geom `VIEW_WS`；Position ← scalar `Inline Position`；Falloff ← scalar `Inline Falloff`；Intensity ← scalar `Inline Intensity`

```hlsl
float f = 1.0 - saturate(dot(normalize(N), normalize(V)));
float up = smoothstep(Position - Falloff, Position, f);
float dn = 1.0 - smoothstep(Position, Position + max(Falloff * 0.5, 0.001), f);
return saturate(up * dn) * Intensity;
```

### 12. `Cel_Spec` → 输出 `float1`

输入：N ← node `Cel_NMApply`；L ← node `Cel_LightDir`；V ← geom `VIEW_WS`；Position ← scalar `Specular Position`；Falloff ← scalar `Specular Falloff`；Contrast ← scalar `Specular Contrast`；Intensity ← scalar `Specular Intensity`

```hlsl
float3 h = normalize(normalize(L) + normalize(V));
float nh = saturate(dot(normalize(N), h));
float edge = max(Falloff, 0.001);
float s = smoothstep(Position - edge, Position + edge * 0.5, nh);
s = pow(s, 1.0 + max(Contrast, 0.0));
return s * Intensity;
```

### 13. `Cel_HairSpec` → 输出 `float1`

输入：N ← node `Cel_NMApply`；L ← node `Cel_LightDir`；V ← geom `VIEW_WS`；Tangent ← geom `TANGENT_WS`；Noise ← tex `HairSpec`.RGB；Position ← scalar `Specular Position`；Falloff ← scalar `Specular Falloff`；Contrast ← scalar `Specular Contrast`；Intensity ← scalar `Specular Intensity`；HairFalloff ← scalar `Hair Specular Falloff`；HairDistortion ← scalar `Hair Distortion`；HairOffset ← scalar `Hair Offset`；HairWidth ← scalar `Hair Specular Width`；HairIntensity ← scalar `Hair Specular Intensity`

```hlsl
float3 n = normalize(N);
float3 l = normalize(L);
float3 v = normalize(V);
float3 h = normalize(l + v);
float3 t = normalize(Tangent);
float nz = (Noise.r - 0.5) * 2.0;
float3 np = normalize(n + t * nz * (HairDistortion * 4.0));
float nh = saturate(dot(np, h));
float c = saturate((nh - 0.5) * (1.0 + max(Contrast, 0.0)) + 0.5);
float pos = saturate(Position - HairOffset * 0.25);
float fall = max(Falloff * HairFalloff * 6.0, 0.001);
float w = max(HairWidth * 0.015, 0.005);
float rise = smoothstep(pos - fall, pos, c);
float edge = 1.0 - smoothstep(pos + w, pos + w + fall, c);
return saturate(rise * edge) * Intensity * HairIntensity;
```

### 14. `Cel_Cube` → 输出 `float3`

输入：CubeRGB ← tex `Cubemap`.RGB；N ← node `Cel_NMApply`；V ← geom `VIEW_WS`；Position ← scalar `Cubemap Position`；Falloff ← scalar `Cubemap Falloff`；Contrast ← scalar `Cubemap Contrast`；Intensity ← scalar `Cubemap Intensity`

```hlsl
float f = 1.0 - saturate(dot(normalize(N), normalize(V)));
float pos = min(Position, 1.0);
float k = saturate((f - pos) / max(Falloff, 0.001) + 0.5);
k = smoothstep(0.0, 1.0, k);
k = pow(k, 1.0 + max(Contrast, 0.0));
return CubeRGB * k * Intensity;
```

### 15. `Cel_CameraFade` → 输出 `float1`

输入：CamPos ← geom `CAMPOS`；WorldPos ← geom `WORLDPOS`；Near ← scalar `Camera Fade Near`；Far ← scalar `Camera Fade Far`；Enable ← scalar `Enable Camera Fade`

```hlsl
float d = distance(CamPos, WorldPos);
float a = saturate((d - Near) / max(Far - Near, 0.001));
return lerp(1.0, a, saturate(Enable));
```

### 16. `Cel_DissolveMask` → 输出 `float1`

输入：Noise ← tex `DissolveNoise`.RGB；DestroyAlpha ← scalar `DestroyAlpha`

```hlsl
float m = Noise.r - DestroyAlpha;
return saturate(m * 1000.0 + 0.0001);
```

### 17. `Cel_DissolveEdge` → 输出 `float1`

输入：Noise ← tex `DissolveNoise`.RGB；DestroyAlpha ← scalar `DestroyAlpha`；EdgeWidth ← scalar `Dissolve Edge Width`

```hlsl
float m = Noise.r - DestroyAlpha;
return saturate(1.0 - m / max(EdgeWidth, 0.001)) * step(0.0, m);
```

### 18. `Cel_Opacity` → 输出 `float1`

输入：MaskAlpha ← scalar `MaskAlpha`；Fade ← node `Cel_CameraFade`；FadeEnable ← scalar `Enable Camera Fade`；DissolveMask ← node `Cel_DissolveMask`

```hlsl
float a = MaskAlpha * lerp(1.0, Fade, saturate(FadeEnable));
return saturate(a * DissolveMask);
```

### 19. `Cel_Compose` → 输出 `float3`

输入：BaseRGB ← tex `BaseColor`.RGB；EmissiveMask ← tex `BaseColor`.A；T ← node `Cel_SelectT`；LightTint ← node `Cel_LightTint`；LightColor ← vector `Light Color`；ShadowColor ← vector `Shadow Color`；ShadowInt ← scalar `Shadow Global Intensity`；LightGlobal ← scalar `Light Global Intensity`；RimMask ← node `Cel_Rim`；RimColor ← vector `Rimlight Color`；UseRim ← scalar `Use Rimlight`；InlineMask ← node `Cel_Inline`；InlineColor ← vector `Inline Color`；UseInline ← scalar `Use Inline`；SpecMask ← node `Cel_Spec`；SpecColor ← vector `Specular Color`；UseSpec ← scalar `Use Specular`；HairMask ← node `Cel_HairSpec`；HairColor ← vector `Hair Specular Color`；UseHair ← scalar `Use Hair Specular`；CubeCol ← node `Cel_Cube`；UseCube ← scalar `Use Cubemap`；EmissiveColor ← vector `Emissive Color`；EmissiveInt ← scalar `Emissive Intensity`；UseEmissive ← scalar `Use Emissive`；HitFlashColor ← vector `HitFlashColor`；HitFlashAlpha ← scalar `HitFlashAlpha`

```hlsl
float3 shadow = max(ShadowColor, 0.0) * ShadowInt;
float3 lightc = max(LightTint, 0.0) * max(LightColor, 0.0) * LightGlobal;
float3 col = BaseRGB * lerp(shadow, lightc, saturate(T));
col += max(RimColor, 0.0) * RimMask * saturate(UseRim);
col += max(InlineColor, 0.0) * InlineMask * saturate(UseInline);
col += max(SpecColor, 0.0) * SpecMask * saturate(UseSpec);
col += max(HairColor, 0.0) * HairMask * saturate(UseHair) * BaseRGB;
col += max(CubeCol, 0.0) * saturate(UseCube);
col += max(EmissiveColor, 0.0) * EmissiveMask * EmissiveInt * saturate(UseEmissive);
col = lerp(col, HitFlashColor, saturate(HitFlashAlpha));
return max(col, 0.0);
```

主材质输出连接：
- `EmissiveColor` ← `Cel_Compose` 输出
- `OpacityMask` ← `Cel_Opacity` 输出

说明：`Cel_NMApply` 的 `Delta` 由 Transform 节点把 `Cel_NMDecode` 的切线空间增量转到世界空间；若脚本创建该节点失败，会自动退化为零向量（法线分支失效但不影响编译），需按 README 排查清单手工补 Transform 节点。

## 6. 材质实例参数（由 `build_cel_shader.py` 写入）

### MI_Ellen_Body_Cel（对应原槽位 `MI_Ellen_Body`）

- 贴图：`T_BaseColor` → `/Game/zzz/Character/Ellen/Model/SK_Ellen/Textures/Ellen_Body_Map1_D`
- 向量：`Light Color` = [1, 1, 1, 1]；`Shadow Color` = [0, 0, 0, 1]；`Emissive Color` = [1, 1, 1, 1]
- 标量：`Use Emissive` = 1.0；`Band Number` = 4.0；`Band Contrast` = 1.2；`Emissive Intensity` = -0.108401

### MI_Ellen_Face_Cel（对应原槽位 `MI_Ellen_Face`）

- 贴图：`T_BaseColor` → `/Game/zzz/Character/Ellen/Model/SK_Ellen/Textures/Ellen_Face_D`；`T_FaceShadow` → `/Game/zzz/Rendering/CelShader/Textures/T_Mermaid_FaceShadow_M`；`T_Cubemap` → `/Game/zzz/Rendering/CelShader/Textures/T_HDRI_WhiteCubemap`
- 向量：`Light Color` = [1.0, 0.9412, 0.9333, 1]；`Shadow Color` = [1.0, 0.9333, 0.9333, 1]；`Emissive Color` = [1, 1, 1, 1]
- 标量：`Use Face Shadow` = 1.0；`Use Rimlight` = 1.0；`Use Cubemap` = 1.0；`Use Emissive` = 1.0；`Band Number` = 4.616；`Band Contrast` = 2.295；`Face Shadow Smoothness` = 1.0；`Face Invert` = 0.0；`Emissive Intensity` = 1.13208；`Rimlight Position` = 0.6；`Rimlight Falloff` = 0.05；`Rimlight Contrast` = 1.0；`Rimlight Intensity` = 0.05；`Cubemap Position` = 1.373481；`Cubemap Falloff` = 0.5648；`Cubemap Contrast` = 0.0；`Cubemap Intensity` = 0.0976

### MI_Ellen_Hair_Cel（对应原槽位 `MI_Ellen_Hair`）

- 贴图：`T_BaseColor` → `/Game/zzz/Character/Ellen/Model/SK_Ellen/Textures/Ellen_Body_Map2_D`；`T_NormalMap` → `/Game/zzz/Character/Ellen/Model/SK_Ellen/Textures/Ellen_Body_Map2_N`；`T_HairSpec` → `/Game/zzz/Rendering/CelShader/Textures/T_Hair_01_M`；`T_Cubemap` → `/Game/zzz/Rendering/CelShader/Textures/T_HDRI_WhiteCubemap`
- 向量：`Light Color` = [1, 1, 1, 1]；`Shadow Color` = [0, 0, 0, 1]；`Emissive Color` = [1, 1, 1, 1]
- 标量：`Use Hair Specular` = 1.0；`Use Normal Map` = 1.0；`Use Rimlight` = 1.0；`Use Inline` = 1.0；`Use Specular` = 1.0；`Use Cubemap` = 1.0；`Use Emissive` = 1.0；`Band Number` = 12.575978；`Band Softness` = 0.2；`Band Contrast` = 1.0；`Emissive Intensity` = 1.248571；`Rimlight Intensity` = 0.215569；`Inline Position` = 0.8；`Inline Falloff` = 0.1；`Inline Intensity` = 0.4；`Specular Position` = 0.8；`Specular Falloff` = 0.05；`Specular Contrast` = 0.0；`Specular Intensity` = 3.0；`Hair Specular Falloff` = 1.554002；`Hair Distortion` = 0.0552；`Hair Offset` = 0.152136；`Hair Specular Width` = 2.611429；`Hair Specular Intensity` = 1.0；`Cubemap Position` = 0.0；`Cubemap Falloff` = 1.0；`Cubemap Contrast` = 0.0；`Cubemap Intensity` = 1.0；`Normal Map Intensity` = 1.0

### MI_Ellen_Weapon_Cel（对应原槽位 `MI_Ellen_Weapon`）

- 贴图：`T_BaseColor` → `/Game/zzz/Character/Ellen/Model/SK_Ellen/Textures/Ellen_Weapon_D`；`T_NormalMap` → `/Game/zzz/Character/Ellen/Model/SK_Ellen/Textures/Ellen_Weapon_N`
- 向量：`Light Color` = [1, 1, 1, 1]；`Shadow Color` = [0, 0, 0, 1]；`Emissive Color` = [1, 1, 1, 1]
- 标量：`Use Normal Map` = 1.0；`Band Number` = 4.0；`Band Contrast` = 1.2；`Emissive Intensity` = 0.0

> 数值来自解包后的原 `MI_Ellen_*.json`（`ZZZ_CharacterMonster_Converted/.../Ellen/Model/Texture/`）。未列出的参数保持主材质默认值；未列出的启用开关即为 0（关）。

## 7. 已知近似（与原包不是 byte 级一致，属等效实现）

1. `Cel_HairSpec` 的系数（`*4.0`、`*6.0`、`*0.015`、`*0.25`）与 `Cel_Cube` 的 `k` 曲线是按原参数语义反推的等效式，Ellen 数值可直接用，按截图微调；
2. `Cel_FaceT` 假设 `T_Mermaid_FaceShadow_M` 是方位角 LUT（U=角度，V=0.5 一行）；若原图不是这种布局，用 `Face Invert`、或需要在规格里把 V 固定为 0.5 改为其它值；
3. Body 原版使用 5 段 ID 色带（依赖一张未导出的 ID/lightmap 图），本方案先用程序化色带（`Band Number=4, Contrast=1.2`）近似；
4. 未实现原包的虚拟正交阴影（RT_Shadow_LOD0~3）与点光/聚光 MPC；当前明暗 = N·L 色带 + 脸 SDF；
5. `Cel_Compose` 里头发颜色已在节点内乘 `BaseRGB`（旧文档是调用方预乘），MI 值不需要额外处理。

---

## 2027-01-01 增补：`T_Mask` 遮罩通道 / 原版 `_M` 贴图 / Anbi MI 校准

- **主材质新增第 7 个贴图采样参数 `T_Mask`**（默认 `T_CelMaskWhite`，UV0，线性 Masks）。通道语义沿用原版 Lightmap：**R=Metallic、G=Shadow、B=Specular、A=ID**。
- 新参数：标量 `Use Mask Specular`（默认 1，配白色默认遮罩时中性）、`Use Mask Shadow`（默认 0）、`Use Mask ID`（默认 0）；向量 `Mask ID Light Color`（默认白）、`Mask ID Shadow Color`（默认黑）。
- 节点变化：`Cel_Spec` / `Cel_HairSpec` 结果乘 `lerp(1, Mask.b, Use Mask Specular)`；`Cel_Compose` 影子乘 `lerp(1, Mask.g, Use Mask Shadow)`；`Mask.a (ID)` 可把 Light/Shadow 颜色切到 ID 颜色。
- **导入原版 `_M` 贴图**（来自 `D:/FModel/ZZZ_CharacterMonster_Package/04_Textures_PNG`，线性 + TC_Masks）：
  - `Anbi_Body_M` → `/Game/zzz/Character/Anbi/Model/SK_Anbi/Textures/Anbi_Body_M`
  - `Monster_Claymored_M` → `/Game/zzz/Monster/Claymore/mesh/SK_Claymore/Textures/`
  - `Ogre_DeadEndButcher_{Body_Map1,Body_Map2,Weapon,Wing}_M` → `/Game/zzz/Monster/Cottus/Model/SK_Monster_Cottus/Textures/`
- **新增 `Scripts/build_anbi_mis.py`**：按原版 `MI_Anbi_*.json` 重写 4 个 `MI_Anbi_*_Cel`（先重置 CDO 默认再写值）：
  - **Face**：`T_BaseColor` 修正为 `Anbi_Face_D`（之前误用 `Famale_Face_lightmap`）；`T_FaceShadow=T_Mermaid_FaceShadow_M`；`T_Mask=Famale_Face_lightmap`；Band Number 12.575978 / Band Softness 0.2 / Band Contrast 1.0；Emissive -0.3904（关 Use Emissive）；Light `FFF0EE` / Shadow `FFEEEE`；Rimlight·Cubemap·Inline 参数按原版；Shadow Global 1.027633。
  - **Body**：`T_Mask=Anbi_Body_M`，`Use Inline=1`（Intensity 1.887818），Band Position -0.164608（原版 Band Offset Curves），Emissive 1.109111（关 Use Emissive），Specular/Rimlight/Cubemap 参数按原版（开关按原版关闭）；Use Mask Specular/Shadow/ID 均 1（ID 颜色默认中性）。
  - **Hair**：Band Number 7.168001 / Softness 0 / Contrast 1.0；Normal Map Intensity **2.0**；Hair X/Y Tile、Distortion、Offset、Specular Falloff/Width 按原版；`T_Mask=T_Hair_01_M`（Use Mask Specular=1）；Use Inline=0；Rimlight/Cubemap/Specular 按原版。
  - **Weapon**：Normal Map（强度 1.0）；Band 4.0 / Contrast 1.2；Emissive -0.7552（关 Use Emissive）；`T_Mask=T_CelMaskWhite`。
  - **非线性映射说明**：原版 `Emissive Intensity`（正值为自发光量）与我们的“加白”公式不一致（正值会过曝）→ 先保留数值并关闭 `Use Emissive`；原版 `Band Contrast=0` 在我们公式里结果为全灰 → 映射为中性 1.0。

## 2027-01-01 修复：编辑器中角色白/黑过曝问题

1. **`AZCCelLightDriver` 编辑器视口不 Tick**（编辑器中看到的白顶/黑腿根因）：
   - 未进 PIE 时驱动器的 Tick 不会被调用，材质一直用默认光向 `(0.4,0.2,-1)` 与默认脸部朝向 `(1,0,0)/(0,1,0)`，与 `Cel_SunLight`、角色实际朝向无关 → 朝向光的顶部纯白，其余纯黑；脸部 SDF 也按错误方位角采样。
   - 修复：`ZCCelLightDriver.h` 重写 `ShouldTickIfViewportsOnly() { return true; }`（UE5.8 的 `FActorTickFunction` 没有 `bTickInEditor`，不要设那个）。现在编辑器视口实时跟随 `Cel_SunLight` 方向/强度与角色朝向。**改了 C++，需重启编辑器生效**。
2. **光照强度量纲错配（PIE 下 10 倍过曝）**：
   - 原实现把 DirectionalLight `Intensity`（默认 10 lux）原样写入 `Cel_SunIntensity`，材质直接拿它乘颜色 → 10× 过曝。
   - 修复：新增 `LightIntensityNormalization=10`，写入 `Clamp(Intensity / Normalization, 0, 4)`；默认 10 lux 即 1.0 倍（与材质的 ΔColor 期望一致）。
3. **阴影被压成纯黑**：原版 `Shadow Color Day` 为 000000 是因为原版暗部由 Band 曲线/ID 配色给出；我们简化公式 `BaseRGB * lerp(shadow, light, T)` 里黑就是纯黑。`build_anbi_mis.py` 改为冷灰蓝阴影色（可调）：
   - Body / Weapon Shadow Color `8A90A6`（Body Mask ID Shadow `707A94`），Hair `AAB2CC`，Face 保持原版 `FFEEEE`。
   - 重跑 `build_anbi_mis.py` 写入 4 个 Anbi MI。
4. 测试地图 `ZZZTest` 的 `CelLightDriver.ExtraTargets` 清掉了已删除 Ellen 预览留下的空引用。

> 后续若仍偏平：优先调 Hair 的 `Band Number/Band Position/Shadow Color` 与 `Cel_SunLight` 方向；脸部若明暗反了把 `MI_Anbi_Face_Cel.Face Invert` 置 1。

## 2027-01-01 增补：ID 曲线色带（Curves 模式，Body/Weapon）

> 对应原版 `M_CelShader_v2_Opaque` 的 `Cel Shader Banding is Procedural or Curves? = False` 分支。
> 原版 Body / Weapon 的明暗不是程序化 N 级 band，而是「Lightmap.A(ID) 选槽位 + 每条曲线给出 RGB 光照色」。
> 主材质节点 19 → 32，标量 53 → 67，贴图采样 7 → 17；Ellen 等旧 MI 不受影响（`Use Curve Band=0` 默认关）。

### 新参数（标量）

| 参数 | 默认 | 说明 |
|---|---|---|
| `Use Curve Band` | 0 | 0=程序化 band（旧行为）；1=启用 ID 曲线色带（Body/Weapon 置 1） |
| `Band Offset Curves` | 0 | 曲线模式专用偏移；x = saturate(ndl − Offset)。Anbi = **-0.164608**（等价阈值前移到 ndl≈0.64~0.79） |
| `Smooth Shadow Transition` | 0 | 软化曲线里 0.945→0.95 的硬阶跃：左右各偏移 d = 0.09×Smooth 采样取平均（Anbi = **0.571937** → 过渡带≈0.10） |
| `ID Map Intensity` | 1 | 乘到 Lightmap.A(ID) 上 |
| `ColorRamp Day ID1..5` | 0/1/2/3/4 | 第 n 个 ID 使用第几条曲线槽（0..4） |
| `Value to Mask ID 1..5` | 0/1/0.5/0.3/0.7 | ID 通道等于该值时算作第 n 个 ID（原版父 MI `MI_CelShader_Parent` 默认值） |

### 新贴图采样

| key | 参数名 | UV | 说明 |
|---|---|---|---|
| `Curve1L..Curve5R`（10 个） | `T_CurveRamp`（默认 `T_CelCurveRamp`） | `Cel_CurveUV{n}{L/R}` | 同一张 256×80 线性 RGB 图集：U=x(0..1)，V=(slot+0.5)/5；O(5×16 行) 防槽位串行；MI 无需覆盖 |

`T_CelCurveRamp.png` 由 `Scripts/bake_curve_ramp.py` 生成：数据来自原版
`/Game/Asset/CartoonCelShader/Textures/ColorCurves/Mermaid/Mermaid_Day_Slot{1..5}_Curve_0{1..5}`
（CurveLinearColor 的 RGB 关键帧，Linear 插值、Constant 外推），是「重烘焙数据」而非拷贝原版资产。

### 新 Custom 节点

| 节点 | 输出 | 说明 |
|---|---|---|
| `Cel_CurveX_L` / `Cel_CurveX_R` | float1 | `ndl = saturate(dot(N_GEOM, L) * LightGlobal)`；`x = saturate(ndl - BandOffsetCurves)`；`d = 0.09*Smooth`；分别返回 `saturate(x ± d)`。**用几何法线**（法线贴图会让阶跃处出噪点） |
| `Cel_CurveUV1L..Cel_CurveUV5R`（10 个） | float2 | `float2(X, (ColorRampDayIDn + 0.5) * 0.2)` |
| `Cel_CurveTint` | float3 | 按 `id = saturate(Mask.A * IDMapIntensity)` 对 5 个 `Value to Mask ID` 求权重 `w_i = max(0, 1-|id-V_i|*24)`；`tint = Σ w_i*(L_i+R_i) / (2Σw_i)`；权重全 0 时回退 ID1 |

`Cel_Compose` 增加 `CurveTint` / `UseCurve` 两个输入：
`curveShaded = BaseRGB * CurveTint * LightTint * LightColor * LightGlobal`，最终 `col = lerp(baseShaded, curveShaded, UseCurve)`，其后的 Rim/Inline/Spec/Hair/Cube/Emissive/HitFlash 叠加不变。

另：`Cel_Inline` 的 `N` 改为几何法线（原为 `Cel_NMApply`）——Body 开了法线贴图后 Inline 的 `f∈[0.7,0.85]` 窄带会被法线扰动打成白噪点；原版 Body `Use Inline?=True` 保留，但用几何法线取轮廓带。

### Anbi MI（`Scripts/build_anbi_mis.py`）

- Body：`Use Curve Band=1`、`Use Normal Map=1`、`Band Offset Curves=-0.164608`、`Smooth Shadow Transition=0.571937`、`ID Map Intensity=1`、`ColorRamp Day ID1..5=0..4`、`Value to Mask ID 1..5=0/1/0.5/0.3/0.7`；`T_Mask=Anbi_Body_M`（A=ID：0→ID1、1→ID2，对应槽位 0/1）。
- Weapon：同上曲线参数；无独立 lightmap，`T_Mask=T_CelMaskWhite`（A=1→ID2→槽位 1）。
- Face / Hair 仍走程序化 band（`Use Curve Band=0`）。
- 验证截图（`-game` 960×540 ZZZTest，PrintWindow）：`D:/Refs/zc_win_curve4_char.png`（默认光，背光面）与 `D:/Refs/zc_win_curve5_char.png`（临时把太阳转到 pitch-40/yaw200 看受光面，已恢复 -45/30）。

## 2027-01-01 增补（二）：Hair / Weapon 的 lightmap 与 Face Inline 默认值

- **原版默认 lightmap = Mermaid `T_Body_M`**：`M_CelShader_v2_Opaque` 引用了 `/Game/Asset/CartoonCelShader/Textures/Mermaid/T_Body_M`（2048²，R=Metallic / G=Shadow / B=Specular / A=ID）。通道统计：A = 0（46.8%）/ 0.498（29.9%）/ 1.0（22.0%）；G = 0（61.8%）/ 1.0（34.9%）；B 98.9% 为 0。Anbi 的 Hair / Weapon MI 都没有绑定 lightmap 参数 → 走父材质默认，即 `T_Body_M`。
- 新增资源 `Resources/T_Mermaid_Body_M.png` → `/Game/zzz/Rendering/CelShader/Textures/T_Mermaid_Body_M`（TC_Masks 线性，manifest resources 已登记）。
- **Anbi Hair**：`T_Mask` 由 `T_Hair_01_M` 改为 `T_Mermaid_Body_M`（`T_Hair_01_M` 只作为 `T_HairSpec` 扰动噪声；之前误把它当 Mask.b 高光遮罩）。`Use Mask Specular=1` 保留（现读 `T_Body_M.B`，原版 `Use Specular Map? Lightmap(B)=True`）。
- **Anbi Weapon**：`T_Mask` 由 `T_CelMaskWhite` 改为 `T_Mermaid_Body_M` → ID 取 `T_Body_M.A`（0 / 0.5 / 1 → ID1 / ID3 / ID2 → 槽 0 / 2 / 1），去掉“白 Mask=ID2”的假定。
- **Anbi Face**：`Inline Intensity` 0.0 → **0.4**（原版 Face JSON 未覆盖该值 → 取父 MI `MI_CelShader_Parent` 默认 0.4）。
- 校验：8 个 MI 父材质链接正常（Ellen 4 个 `Use Curve Band=0` 不受影响）；`-game` 截图 `D:/Refs/zc_win_curve6_char.png` 无噪点、武器/头发遮盖正常；运行日志 0 材质错误；自动化测试 65/65。

## 2027-01-01 增补（三）：Hair 反光、Face Shadow Opacity、Shadow Map Intensity、金属 Matcap

> 本轮后主材质：**77 标量 / 18 向量 / 18 贴图采样 / 33 Custom 节点**。Anbi Body 新增 `Use Metallic` 系列与 `Shadow Map Intensity`。

### 1) Hair 偏白两项修正
- `Cel_Cube`：旧式 `k = saturate((f-pos)/falloff + 0.5); smoothstep` 在 f 很小时就接近 1，白色 HDRI 直加 → 头发/阴影面被冲白。改为纯 Fresnel 斜坡：`k = saturate((f - pos)/max(falloff, 1e-3)); k = smoothstep(k); k = pow(k, 1+Contrast); return CubeRGB*k*Intensity`。
- `Cel_HairSpec`：**去掉 `MaskSpec` 遮罩**（原版 Hair 只有普通 Specular 用 `Use Specular Map? Lightmap(B)`，Hair Specular 无遮罩开关；我们的 `T_Hair_01_M` 是扰动噪声，不是 mask）。
- 头发底色本身很亮（Anbi_Hair_D 大量 0.87~0.93），仍偏白属正常；可调 `MI_Anbi_Hair_Cel` 的 `Shadow Color`（当前 AAB2CC）/ `Band Number` / `Rimlight Intensity` / `Cubemap Intensity`。

### 2) Face `Shadow Opacity`（原版 Face JSON 显式值 1.0）
- 新标量 `Shadow Opacity`（默认 1.0，`Cel_Compose` 中 `shadow = ShadowColor * ShadowInt * saturate(ShadowOpacity)`）。我们只有 Simple Shadow 路径（无 RT 阴影），与 Face 的 `Simple or Advanced Shadow?=True` 一致；Face MI 写 1.0。

### 3) `Shadow Map Intensity`（Lightmap.G 阴影贴图）
- 新标量 `Shadow Map Intensity`（默认 1.0）；`Cel_CurveX_L/R` 增加输入 `MaskShade = T_Mask.G`、`ShadowMapInt`：`sm = saturate(MaskShade * ShadowMapInt); x = x * (1 - sm)`。
- Body MI = 1.0（原版 Body JSON）；Weapon MI = 0.805275（原版未覆盖 → 父 MI 默认）。Anbi_Body_M 的 G 仅少量 0.05~0.18 区域 → Body 变化轻微；Weapon 用 T_Mermaid_Body_M 的 G（35% 为 1）形成大块预烘焙阴影。

### 4) 金属 / Matcap（Body）
- 资源：`Resources/T_MetallicMatcap_M.png`（原版 `T_CelShader_Metallic_Matcap_M`，2048² 灰度 matcap：中心白→灰→黑边）→ `/Game/zzz/Rendering/CelShader/Textures/T_MetallicMatcap_M`（Masks 线性）。
- 几何节点：`build_cel_shader._create_geometry_nodes` 新增 `N_VIEW` = `Transform(World→View, VertexNormalWS)`。
- 新节点 `Cel_MatcapUV`：`return saturate(NView.xy * 0.5 + 0.5);`；贴图采样 `Matcap`（参数 `T_Matcap`）。
- 新参数：标量 `Use Metallic`(0)、`Use Metallic Map as Metallic Mask`(1)、`Metallic Map Intensity`(1)、`Matcap Position`(0)/`Falloff`(1)/`Contrast`(0)/`Intensity`(1)/`Opacity`(0.5)；向量 `Metallic Light Color`、`Metallic Shadow Color`（均白）。
- `Cel_Compose` 金属段（在 HitFlash 之前）：
```
metalMask = saturate(lerp(1, saturate(MaskMetal*MetalMapInt), UseMetalMask) * UseMetallic);   // MaskMetal = T_Mask.R
mc = saturate(MatcapRGB.r); mk = pow(saturate((mc - Pos)/max(Falloff,1e-3)), 1+Contrast);
metalLit = MetalLightColor * LightTint * LightColor * LightGlobal * M_Intensity;
metalShade = MetalShadowColor * ShadowColor * ShadowInt * M_Intensity;
metalTone = lerp(metalShade, metalLit, saturate(T));           // 复用 Cel_Band 的 T 做金属明暗分级
curveMod = lerp(float3(1,1,1), max(CurveTint,0), UseCurve);    // 曲线模式再乘曲线色带
metalCol = metalTone * curveMod * mk;
col = lerp(col, lerp(col, metalCol, M_Opacity), metalMask);
```
- Anbi Body 的 `Anbi_Body_M.R` 在躯干/袖/裙/靴等大片衣物面板上为 0.7~1.0 → 这些区域成为银白金属质感；`Matcap Opacity=0.5` 时与底层 Cel 色各占一半。
- **已知近似**：原版 `MF_Metallic_Composition` 图未获取，Pos/Falloff/mk 与叠加顺序为按参数语义反推；金属明暗用 band `T` 而非原版专用 metallic 光照；观感不对时优先调 `Matcap Opacity / Metallic Light|Shadow Color / Matcap Falloff`，或 `Use Metallic=0` 关闭。

### 校验
- `D:/Refs/zc_win_curve7_char.png`（Hair cube/HairSpec 修正后）、`zc_win_curve8_char.png`（+Shadow 参数）、`zc_win_curve11_char.png`（+金属 Matcap，最终态）；
- 日志 0 材质/着色器错误；自动化测试 **65/65**。

## 2027-01-01 增补（四）：按目标效果图校准曲线色带（归一化 + 阈值）

> 用户给出 ZZZ 实机 4 张目标图 + 引擎视口图对比：目标夹克亮黄绿、皮肤亮桃白、白衣/暗部层次清晰；此前引擎里整体偏暗、夹克橄榄绿、皮肤/白衣发灰绿。

1. **关闭 Body 金属**：`MI_Anbi_Body_Cel.Use Metallic=0`（目标图无银白金属件；Matcap 参数/节点保留备用）。
2. **曲线图集归一化**（`bake_curve_ramp.py`，`NORMALIZE=True`）：每条曲线除以自身 x=1（光照端）RGB，使「全亮 = 白 × 底色」；只保留阴影相对色调：
   - slot0 阴影≈(0.50,0.49,0.58)（冷灰蓝）→ 夹克阴影成橄榄绿、白衣阴影变灰蓝；
   - slot1 阴影≈(0.89,0.79,0.84)（暖粉灰）→ 暖色/皮肤区阴影不脏。
   在此之前直接乘原版绝对值（亮端 0.81~1.0 且偏绿）会把皮肤/白衣拉灰绿、整体压暗。
3. **Band Offset Curves 校准**：Anbi Body / Weapon `-0.164608 → -0.40`。我们的 `x = ndl - Offset` 与原版图不同：-0.1646 时 ndl<0.635 全进阴影（正面 45° 光下大半件都是暗的）；-0.40 后分界≈ndl 0.55，正面受光面全亮、仅侧/背面进阴影。
4. 变更路径：`Resources/T_CelCurveRamp.png` 重烘焙并重导入（材质未重建）；`build_anbi_mis.py` 更新 Body/Weapon 的 Offset；MI 已重写并回读确认（Offset=-0.4、UseMetallic=0、UseCurve=1）。

### 增补（四·续）：第二轮目标校准（去紫调 + 提亮）
- 用户第二轮截图（正面/背面/侧面，正面 45° 光）显示归一化+阈值校准后：夹克回黄绿、皮肤/大腿回亮桃白、背包/武器/鞋接近目标；剩余差距：
  1) 阴影偏紫（`slot0` 归一化阴影 (0.50,0.49,0.58) 蓝偏高，白衣阴影 (180,176,199) 发紫，目标更中性灰）；
  2) 整体仍略暗（夹克亮部 ~(144,152,92)~ (184,185,153)，目标 ~(202,214,106)；黑袜 (28,29,34)，目标 (88,91,96) 区间）。
- 处理：`bake_curve_ramp.py` 归一化后再做 `SHADOW_DESAT=0.40` 朝亮度去饱和（slot0 阴影→(0.50,0.50,0.55)，slot1→(0.84,0.80,0.82)）；`build_anbi_mis.py`：Body `Light Global Intensity` 1.0→**1.35**、Weapon 1.0→**1.2**（曲线支路乘 LightGlobal，整体提亮含阴影）。重烘焙+重导入 T_CelCurveRamp，重写 MI，回读确认。
