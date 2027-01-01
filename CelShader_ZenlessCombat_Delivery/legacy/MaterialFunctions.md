> [legacy] 以下为路线 B 旧版文档（通用工程版），仅作理论/公式参考。
> 本交付包已改为：单主材质内联 19 个 Custom 节点 + 每角色 MID 驱动（不建 MaterialFunction / MPC / StaticSwitch）。
> 与 docs/CelShader_设计规格.md 冲突处，以新规格与 manifest.json 为准。

# 路线 B · 角色卡通材质函数清单（可运行版）

> 对应原包：`/Game/Asset/CartoonCelShader/Materials/CelShader/M_CelShader_v2_Opaque`
> 目标：在**任意 UE 5.x 新工程**（或按公式移植到 Unity / Godot / three.js）里从零复刻角色渲染，不依赖原 uasset。
>
> 使用方式：每个函数在 Content Browser 新建 **Material Function**，按下面给的 Inputs 建输入脚、按 Output Type 建输出脚，函数体内放一个 `Custom` 节点把代码整段粘进去（Custom 节点的输入名必须与这里的 Inputs 完全一致）。
> 所有 Custom 节点都只用 HLSL 内建数学函数，**不在 Custom 里采样贴图**——贴图采样一律用外部的 `TextureSample` 节点，避免 UE 自定义节点里纹理采样器写法差异导致编译失败。

---

## 0. 函数总索引

| # | 函数名 | 作用 | 对应原包 | 必需 |
|---|---|---|---|---|
| 1 | `MF_Cel_LightVector` | 从 MPC 选主光，输出世界空间光方向 L 与光色 | `MF_LightVector` | ✅ |
| 2 | `MF_Cel_Band` | N·L 卡通分级（程序化 / 色带图集两种模式） | `MF_CelBand_Procedural`、`Mermaid_ColorCurves_Atlas` | ✅ |
| 3 | `MF_Cel_FaceShadow` | 脸部 SDF 阴影（用光方位角查阴影图，不用 N·L） | `MF_FaceShadow` | 脸必需 |
| 4 | `MF_Cel_HairSpecular` | 头发各向异性高光（噪声扰动 + 环带） | `MF_HairSpecular` | 头发必需 |
| 5 | `MF_Cel_Specular` | 通用卡通高光 | `MF_Specular_Composition` | 可选 |
| 6 | `MF_Cel_RimLight` | 菲涅尔轮廓光 | `MF_RimLight` | 可选 |
| 7 | `MF_Cel_Inline` | 内缘高光（轮廓内侧细亮边） | `MF_Inline` | 头发用 |
| 8 | `MF_Cel_CubeMap` | 环境反射（HDRI 立方体） | `MF_CubeMap` | 可选 |
| 9 | `MF_Cel_VirtualShadow` | 正交虚拟阴影图 UV / 深度比较 | `MF_CustomShadow` + `RT_Shadow_*` | 可选 |
| 10 | `MF_Cel_Compose` | 主合成（光照 + 各叠加项 + 闪白） | 母材质主体 | ✅ |
| 11 | `MF_Cel_HitFlash` | 受击闪白（独立版） | `HitFlashColor/Alpha` | 可选 |
| 12 | `MF_Cel_Dissolve` | 切换/死亡溶解 | `MF_Appearance_9` | 可选 |
| 13 | `MF_Cel_CameraFade` | 相机贴脸淡出 | `MF_Fade_Camera` | 可选 |
| 14 | `MF_Cel_Metallic` | Matcap 金属 | `MF_Metallic_Composition` | 可选 |

---

## 1. MF_Cel_LightVector

**用途**：从 MPC 的太阳/月亮参数中取强度更高的一路作为主光。约定 MPC 里 `* Vector` 存的是**光的传播方向**（= DirectionalLight 的 ForwardVector），所以 L = -Vector。

**Inputs**：`SunVec`(V3) `MoonVec`(V3) `SunInt`(S) `MoonInt`(S) `SunColor`(V3) `MoonColor`(V3) `SkyColor`(V3) `SkyInt`(S)

**Outputs**：
- `LightDir`(V3) ← Custom `CEL_LightDir`
- `LightTint`(V3) ← Custom `CEL_LightTint`
- `SkyTint`(V3) ← Custom `CEL_SkyTint`

```hlsl
// CEL_LightDir  (Output Type: Float3)
float3 Ls = normalize(-SunVec + float3(1e-5, 1e-5, 1e-5));
float3 Lm = normalize(-MoonVec + float3(1e-5, 1e-5, 1e-5));
return (SunInt >= MoonInt) ? Ls : Lm;
```

```hlsl
// CEL_LightTint  (Output Type: Float3)
float3 cs = max(SunColor, 0.0) * max(SunInt, 0.0);
float3 cm = max(MoonColor, 0.0) * max(MoonInt, 0.0);
return (SunInt >= MoonInt) ? cs : cm;
```

```hlsl
// CEL_SkyTint  (Output Type: Float3)
return max(SkyColor, 0.0) * max(SkyInt, 0.0);
```

---

## 2. MF_Cel_Band

**用途**：把 `N·L` 量化成 N 级色带（Banding），带边缘可羽化、可调对比。

**Inputs**：`N`(V3) `L`(V3) `BandNumber`(S) `BandPosition`(S) `BandSoftness`(S) `BandFalloff`(S) `BandContrast`(S) `LightGlobal`(S)

**Outputs**：
- `T`(S) ← Custom `CEL_BandProcedural`（程序化模式）
- `CurveUV`(V2) ← Custom `CEL_CurveUV`（色带图集模式，接到 `TextureSample(CurveAtlas)` 的 UV，输出 R 即 T）

```hlsl
// CEL_BandProcedural  (Output Type: Float1)
float ndl = saturate(dot(normalize(N), normalize(L)) * LightGlobal);
float nb  = max(BandNumber, 1.0);
float x   = ndl * nb + BandPosition;
float q   = floor(x);
float f   = frac(x);
float soft = max(saturate(BandSoftness + BandFalloff * 0.5), 0.001);
float aa  = smoothstep(0.5 - soft, 0.5 + soft, f);
float t   = (q + aa) / nb;
t = saturate((t - 0.5) * BandContrast + 0.5);
return saturate(t);
```

```hlsl
// CEL_CurveUV  (Output Type: Float2)
// 色带图集约定：U=光照系数 0..1，V=5 条曲线等分（slot 0..4）
float ndl = saturate(dot(normalize(N), normalize(L)) * LightGlobal);
return float2(ndl, (CurveSlot + 0.5) / 5.0);
```
> 程序化参数语义：`BandNumber`=段数；`BandPosition`=色带整体平移；`BandSoftness`(0~0.5)=带边缘羽化；`BandFalloff`=第二羽化系数（0.5 时等价于只用 Softness）；`BandContrast`=围绕 0.5 的对比（1=不变）。色带模式额外需要 `CurveSlot`(S) 输入。

---

## 3. MF_Cel_FaceShadow

**用途**：脸部阴影不用 N·L，而是把光方向投到角色脸部平面得到方位角，去采 `T_Mermaid_FaceShadow_M` 这类 SDF 阴影图，再用 Smoothness 做阈值化，得到干净无鼻影的脸。

**Inputs**：`L`(V3) `FaceForward`(V3 角色面朝方向 WS) `FaceRight`(V3 角色右方向 WS) `FaceSample`(S 来自 `TextureSample(FaceShadow).R`) `FaceSmoothness`(S) `Invert`(S 0/1) `BandContrast`(S)

**Outputs**：
- `FaceU`(S) ← Custom `CEL_FaceAngle`（接到 `AppendVector(FaceU, 0.5)` 作为 FaceShadow 贴图的 UV）
- `T`(S) ← Custom `CEL_FaceThreshold`

```hlsl
// CEL_FaceAngle  (Output Type: Float1)
// 光在脸部平面内的方位角：0=正面来光，±pi=背面来光，映射到 0..1
float3 ln = normalize(L);
float  x  = dot(ln, normalize(FaceRight));
float  y  = dot(ln, normalize(FaceForward));
float  ang = atan2(x, y);
return saturate(ang / 3.14159265 + 0.5);
```

```hlsl
// CEL_FaceThreshold  (Output Type: Float1)
float s = FaceSample;
if (Invert > 0.5) s = 1.0 - s;
float e = 0.02 / max(FaceSmoothness, 0.001);      // 1.0 -> 硬边阈值，越小越软
float t = smoothstep(0.5 - e, 0.5 + e, s);
t = saturate((t - 0.5) * BandContrast + 0.5);
return saturate(t);
```
> 采样坐标：**U=FaceU，V=0.5**（方位角 LUT）。若导入的 `T_Mermaid_FaceShadow_M` 是竖向摆放，把 AppendVector 改成 `(0.5, FaceU)` 或用 `Invert` 修正；`FaceForward/FaceRight` 用 Transform 节点从 Actor 朝向取世界向量（或蓝图每帧写进 MPC 的 Vector 参数）。

---

## 4. MF_Cel_HairSpecular

**用途**：头发各向异性/天使环高光。用 `T_Hair_01_M` 噪声沿发丝切线扰动半程向量，再用 `Position` 处开一个带 + `Width` 宽度 + `Falloff` 软边的环带。

**Inputs**：`N`(V3) `L`(V3) `V`(V3) `Tangent`(V3 发丝切线，VertexTangentWS) `Noise`(S 来自 `TextureSample(T_Hair_01_M, UV*HairTile).R`) `Position`(S) `Falloff`(S) `Contrast`(S) `Intensity`(S) `HairFalloff`(S) `HairDistortion`(S) `HairOffset`(S) `HairWidth`(S) `HairIntensity`(S)

**Outputs**：`HairMask`(S) ← Custom `CEL_HairSpec`（最终颜色 = `HairMask * HairSpecularColor * BaseColor`）

```hlsl
// CEL_HairSpec  (Output Type: Float1)
float3 n = normalize(N);
float3 l = normalize(L);
float3 v = normalize(V);
float3 h = normalize(l + v);
float3 t = normalize(Tangent);
float nz = (Noise - 0.5) * 2.0;
float3 np = normalize(n + t * nz * (HairDistortion * 4.0));   // 噪声扰动的法线
float nh = saturate(dot(np, h));
float c  = saturate((nh - 0.5) * (1.0 + max(Contrast, 0.0)) + 0.5);
float pos  = saturate(Position - HairOffset * 0.25);
float fall = max(Falloff * HairFalloff * 6.0, 0.001);
float w    = max(HairWidth * 0.015, 0.005);
float rise = smoothstep(pos - fall, pos, c);                       // 上升到 pos
float edge = 1.0 - smoothstep(pos + w, pos + w + fall, c);         // pos+w 之后落下
return saturate(rise * edge) * Intensity * HairIntensity;
```
> `HairTile`(S，默认 1)、`HairTileY`(S，默认 1) 用于采样噪声：`TexCoord * float2(HairTile, HairTileY)`。

---

## 5. MF_Cel_Specular

**Inputs**：`N`(V3) `L`(V3) `V`(V3) `Position`(S) `Falloff`(S) `Contrast`(S) `Intensity`(S)

**Outputs**：`SpecMask`(S) ← Custom `CEL_Spec`

```hlsl
// CEL_Spec  (Output Type: Float1)
float3 h = normalize(normalize(L) + normalize(V));
float nh = saturate(dot(normalize(N), h));
float edge = max(Falloff, 0.001);
float s = smoothstep(Position - edge, Position + edge * 0.5, nh);
s = pow(s, 1.0 + max(Contrast, 0.0));
return s * Intensity;
```

---

## 6. MF_Cel_RimLight

**Inputs**：`N`(V3) `V`(V3) `Position`(S) `Falloff`(S) `Contrast`(S) `Intensity`(S)

**Outputs**：`RimMask`(S) ← Custom `CEL_Rim`

```hlsl
// CEL_Rim  (Output Type: Float1)
float f = 1.0 - saturate(dot(normalize(N), normalize(V)));
float rim = smoothstep(Position - Falloff, Position + Falloff, f);
rim = pow(saturate(rim), max(Contrast, 0.001));
return rim * Intensity;
```

---

## 7. MF_Cel_Inline

**用途**：轮廓内侧的一圈细亮边（内缘光），不是外描边。

**Inputs**：`N`(V3) `V`(V3) `Position`(S) `Falloff`(S) `Intensity`(S)

**Outputs**：`InlineMask`(S) ← Custom `CEL_Inline`

```hlsl
// CEL_Inline  (Output Type: Float1)
float f = 1.0 - saturate(dot(normalize(N), normalize(V)));
float up = smoothstep(Position - Falloff, Position, f);
float dn = 1.0 - smoothstep(Position, Position + max(Falloff * 0.5, 0.001), f);
return saturate(up * dn) * Intensity;
```

---

## 8. MF_Cel_CubeMap

**Inputs**：`CubeRGB`(V3 来自 `TextureSample(HDRI_WhiteCubemap, ReflectionVectorWS).RGB`) `N`(V3) `V`(V3) `Position`(S) `Falloff`(S) `Contrast`(S) `Intensity`(S)

**Outputs**：`CubeCol`(V3) ← Custom `CEL_Cube`

```hlsl
// CEL_Cube  (Output Type: Float3)
float f = 1.0 - saturate(dot(normalize(N), normalize(V)));
float pos = min(Position, 1.0);
float k = saturate((f - pos) / max(Falloff, 0.001) + 0.5);
k = smoothstep(0.0, 1.0, k);
k = pow(k, 1.0 + max(Contrast, 0.0));
return CubeRGB * k * Intensity;
```

---

## 9. MF_Cel_VirtualShadow（可选，做完整阴影时启用）

**用途**：复刻原包的“太阳正交相机阴影图”方案。原包把 4 级 LOD 深度渲染进 `RT_Shadow_StaticMesh_LOD0..3`，材质按太阳正交坐标采样比较。

**Inputs**：`WorldPos`(V3) `SunCamPos`(V3 来自 MPC) `SunVec`(V3 MPC) `SunRightVec`(V3 MPC) `OrthoWidth`(S MPC) `SceneDepth`(S 来自 `TextureSample(RT_Shadow).R`) `ShadowBias`(S)

**Outputs**：
- `ShadowUV`(V2) ← Custom `CEL_ShadowUV`（接到 RT 的 TextureSample UV）
- `ShadowMask`(S) ← Custom `CEL_ShadowCompare`（0=全在影里，1=受光）

```hlsl
// CEL_ShadowUV  (Output Type: Float2)
float3 F = normalize(SunVec + float3(1e-5, 1e-5, 1e-5));
float3 R = normalize(SunRightVec + float3(1e-5, 1e-5, 1e-5));
float3 U = normalize(cross(F, R));
float3 d = WorldPos - SunCamPos;
return float2(dot(d, R), dot(d, U)) / max(OrthoWidth, 1.0) + 0.5;
```

```hlsl
// CEL_ShadowCompare  (Output Type: Float1)
float3 F = normalize(SunVec + float3(1e-5, 1e-5, 1e-5));
float dist = dot(WorldPos - SunCamPos, F);
float lit = step(dist - ShadowBias, SceneDepth);
return saturate(lit);
```
> 约定：`RGB` 贴图里 R 存相机正视深度（线性 0..1），距离 = `dist`，小于等于 RT 深度即受光。若你的 SceneCapture 轴向相反（右/上方向不同），把 `SunRightVec` 取反或对 UV 做 `1-uv` 即可。**未接 RT 时直接用 `Simple Shadow=1`，把 ShadowMask 设 1、只靠 Band 得到明暗。**

---

## 10. MF_Cel_Compose

**Inputs**：`BaseCol`(V3) `T`(S) `LightTint`(V3) `ShadowColor`(V3) `ShadowInt`(S) `LightGlobal`(S) `RimMask`(S) `RimColor`(V3) `InlineMask`(S) `InlineColor`(V3) `SpecMask`(S) `SpecColor`(V3) `HairMask`(S) `HairColor`(V3) `CubeCol`(V3) `EmissiveMask`(S) `EmissiveColor`(V3) `EmissiveInt`(S) `HitFlashColor`(V3) `HitFlashAlpha`(S)

**Outputs**：`FinalColor`(V3) ← Custom `CEL_Compose`（直接接母材质 Emissive Color）

```hlsl
// CEL_Compose  (Output Type: Float3)
float3 shadow = max(ShadowColor, 0.0) * ShadowInt;
float3 lightc = max(LightTint, 0.0) * LightGlobal;
float3 col = BaseCol * lerp(shadow, lightc, saturate(T));
col += max(RimColor, 0.0)    * RimMask;
col += max(InlineColor, 0.0) * InlineMask;
col += max(SpecColor, 0.0)   * SpecMask;
col += max(HairColor, 0.0)   * HairMask;
col += max(CubeCol, 0.0);
col += max(EmissiveColor, 0.0) * EmissiveMask * EmissiveInt;
col = lerp(col, HitFlashColor, saturate(HitFlashAlpha));
return max(col, 0.0);
```
> 未启用的叠加项把对应 Mask/Col 输入设为 0 即可；想省指令就把母材质里没用到的分支用 `StaticSwitchParameter` 包起来。

---

## 11. MF_Cel_HitFlash

**Inputs**：`Base`(V3) `HitColor`(V3) `HitAlpha`(S)　**Outputs**：`OutColor`(V3)

```hlsl
// CEL_HitFlash  (Output Type: Float3)
return lerp(Base, HitColor, saturate(HitAlpha));
```

---

## 12. MF_Cel_Dissolve

**Inputs**：`Noise`(S 噪声贴图采样，如 `T_sci-fi_04` / `circle_dot_noise`) `DestroyAlpha`(S 0=完好，1=完全溶解) `EdgeWidth`(S 默认 0.05)

**Outputs**：
- `OpacityMask`(S) ← Custom `CEL_DissolveMask`（乘进母材质 Opacity Mask）
- `EdgeGlow`(S) ← Custom `CEL_DissolveEdge`（乘边缘颜色加到 FinalColor）

```hlsl
// CEL_DissolveMask  (Output Type: Float1)
float m = Noise - DestroyAlpha;
return saturate(m * 1000.0);
```

```hlsl
// CEL_DissolveEdge  (Output Type: Float1)
float m = Noise - DestroyAlpha;
return saturate(1.0 - m / max(EdgeWidth, 0.001)) * step(0.0, m);
```

---

## 13. MF_Cel_CameraFade

**Inputs**：`CamPos`(V3 CameraPositionWS) `PivotPos`(V3 角色枢轴，可用 ObjectPivotLocation 经 Transform 到 WS) `NearDist`(S) `FarDist`(S) `FadeEnable`(S 0/1)

**Outputs**：`Fade`(S) ← Custom `CEL_CameraFade`（0=完全透明，1=完全显示；乘进 Opacity Mask）

```hlsl
// CEL_CameraFade  (Output Type: Float1)
float d = distance(CamPos, PivotPos);
float a = saturate((d - NearDist) / max(FarDist - NearDist, 0.001));
return lerp(1.0, a, saturate(FadeEnable));
```

---

## 14. MF_Cel_Metallic（可选）

**Inputs**：`MatcapRGB`(V3) `Mask`(S) `Strength`(S)　**Outputs**：`Out`(V3)

```hlsl
// CEL_Matcap  (Output Type: Float3)
return MatcapRGB * saturate(Mask) * Strength;
```

---

## 附：Custom 节点建法提醒

1. Material Function 里放 `Custom` 节点，**Output Type** 按下表选：`CEL_LightDir/LightTint/SkyTint/Hair…` → Float3，`Band/Threshold/Rim/Spec/Inline/Mask` → Float1，`CurveUV/ShadowUV` → Float2。
2. 把上面代码里的变量名逐一添成 Custom 节点输入脚（**区分大小写**），并连到函数同名输入。
3. 每个 Material Function 勾选 **Expose to Library**，母材质里才能搜到。
4. 代码不依赖任何贴图采样器，贴图采样全部放在函数外部/材质里用 `TextureSample` 节点完成；函数只做纯数学。
5. 参数（`BandNumber`、`Rimlight Position` 等）在函数里是普通 Input，母材质调用函数时接 ScalarParameter，命名照抄 MI JSON 里的原名即可直接复用 Ellen 的参数值。
