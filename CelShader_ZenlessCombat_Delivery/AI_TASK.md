# AI_TASK · 交给新项目 AI 的任务书（直接复制使用）

> 使用方式：把本包放进 `ZenlessCombat/Tools/CelShader/` 后，把下面「提示词」整段粘给新项目的 AI。
> 约定：AI 的权限＝可读写 `ZenlessCombat` 工程（看你的授权），但**必须按下面的门禁推进**，不要一口气全跑完不汇报。

---

## 提示词（复制以下全部内容）

你是 ZenlessCombat（UE 5.8，C++ 多模块）项目的开发助手。任务：按交付包在本工程内重建 Ellen 的角色卡通渲染（Unlit Cel Shader），并验证通过。

### 必读（按顺序）
1. `Tools/CelShader/README_交付说明.md`（当前工程现状、步骤、验收清单、排查表）
2. `Tools/CelShader/docs/CelShader_设计规格.md`（参数/19 个 Custom 节点代码/4 个 MI 数值）
3. `Tools/CelShader/Scripts/build_cel_shader.py`（编辑器 Python 自动构建脚本）
4. `Tools/CelShader/Source/ZC_Presentation/INTEGRATION.md`（C++ 驱动器接入）
`Tools/CelShader/legacy/` 是旧版路线 B 文档，仅理论参考；与 `docs/CelShader_设计规格.md` 冲突时以新规格为准。

### 已确认的工程事实（不必重新调研，除非与现状矛盾）
- 引擎 5.8；`Config/DefaultEngine.ini`：DX12 SM6、Lumen、`r.Substrate=True`、RayTracing 开。
- `Content/zzz/Character/Ellen/Model/SK_Ellen/` 已有 `SK_Ellen`（4 槽：`MI_Ellen_Body/Hair/Face/Weapon`）和 7 张纹理；现有 `MI_Ellen_*` 是 Interchange/glTF 生成的 PBR 材质（父 `/InterchangeAssets/gltf/Substrate/M_GLTF`），**不是卡通材质**，**不要修改/删除它们**。
- 工程没有 `T_Hair_01_M`、`T_Mermaid_FaceShadow_M`、`circle_dot_noise`、`HDRI_WhiteCubemap`，交付包 `Resources/` 已附带。
- 主材质新建在 `/Game/zzz/Rendering/CelShader/`，新 MI 为 `/Game/zzz/Rendering/CelShader/MI/MI_Ellen_*_Cel`。
- C++ 驱动器 `AZCCelLightDriver` 属于 `ZC_Presentation` 模块，只依赖 `Engine` + `ZC_Core`（`LogZCPresentation`），不用改 Build.cs。
- 光源约定：材质 `Cel_SunVector` = 光传播方向（= DirectionalLight.ForwardVector），着色器内 `L = -Vector`。

### 硬约束
- 不要修改 `Tools/CelShader/README_交付说明.md`、`manifest.json`、`docs/` 原文（需要调参就改 MI 资产或把发现写进 `Tools/CelShader/REPORT.md`）。
- 不要动 `Content/zzz/Character/` 下的现有资产（除：给 `SK_Ellen` 的 4 个槽换成 `MI_Ellen_*_Cel`；以及脚本会按 `manifest.json` 的 `existingTextureFixes` 调整 Ellen 贴图的 sRGB/压缩设置——这是预期行为）。
- 不要改 `Config/`、`Source/` 里 `ZC_Presentation` 以外的模块；`ZCCelLightDriver.h/.cpp` 从交付包拷进 `Source/ZC_Presentation/Public|Private/` 即可，代码内逻辑不要重写（有 bug 先报我）。
- 不要创建 MaterialFunction 资产、不要建 MPC 资产（方案已改为单主材质内联 + 每角色 MID）。
- 不确定的事（如 `T_Mermaid_FaceShadow_M` 的实际采样方向、面部朝向轴）不要凭猜改算法：先按脚本默认跑，用截图或日志确认后再调 MI 参数（如 `Face Invert`）。

### 执行顺序与门禁（每阶段完成必须停下汇报）

**M0 部署**
1. 确认包已位于 `Tools/CelShader/`（若不在，提示我放好；不要自己移动）。
2. 拷 `Source/ZC_Presentation/{Public,Private}/ZCCelLightDriver.*` 到工程对应目录。
3. 检查 Python 插件是否启用（`DefaultEditor.ini` 或提示我在 Plugins 里启用 `Python Editor Script Plugin`）；如未启用，把这一步列为"需我手动完成"，**不要改 uproject**。
→ 汇报：文件就位情况、插件状态、是否准备好编译。

**M1 编译驱动器**
- 构建 `ZenlessCombatEditor`（或指导我在编辑器 Live Coding）。
- 若编译失败：贴出完整错误行，只修 `ZCCelLightDriver.*` 的编译问题（保持行为不变），不要顺手改别的模块。
→ 汇报：编译结果 + 新增类是否出现在 Place Actors（`CelLightDriver`）。

**M2 生成材质资产**
- 运行 `build_cel_shader.py`（编辑器 Tools→Execute Python Script，或 `UnrealEditor-Cmd ... -run=pythonscript -script=...`）。
- 只允许使用交付包自带的脚本与 manifest；如报错按日志定位：优先判断是引擎 API 版本差异还是 manifest/资源问题，把日志关键行贴给我，不要擅自重写整个脚本（小修复可以提案）。
→ 汇报：`[CelShader]` 全部日志摘要；是否生成 `M_CelShader_Character` + 4 个 MI + 4 张贴图；若有 `[WARN]/[ERROR]` 原样贴出。

**M3 换材质 + 放驱动器**
1. 打开 `SK_Ellen`，把 4 个材质槽换成 `MI_Ellen_Body_Cel / MI_Ellen_Face_Cel / MI_Ellen_Hair_Cel / MI_Ellen_Weapon_Cel`（或 `ZC_CEL_ASSIGN_MESH=1` 跑一次脚本再检查资产）；保存 `SK_Ellen`。
2. 在测试地图（`/Game/Map/ZZZTest`）放置 `ZCCelLightDriver`：`SunLight` 指向场景里的 DirectionalLight（没有就放一盏）；`bAutoCollectCharacters=true`。
3. 保存地图。
→ 汇报：修改了哪些资产 + 截图路径（高分辨率截图或 PIE 截图）。

**M4 验收与调参（需我提供截图反馈；你也可用自动化截图脚本/HighResShot）**
逐条给出通过/不通过 + 证据（截图/日志）：
1. 日志出现 `[CelLight] ... 创建 4 个卡通材质 MID`；
2. 角色有 2~4 段卡通明暗带（不是 PBR 塑料高光）；
3. 旋转 DirectionalLight → 明暗带随灯变化；旋转角色 → 脸影方位变化；
4. 脸无鼻影块、阴影为暖色 `#FFEEEE`；若脸全黑/全亮 → 先调 `MI_Ellen_Face_Cel` 的 `Face Invert`（0/1），再考虑采样轴问题并汇报；
5. 头发有环状高光 + 内缘亮线；武器有法线细节；
6. 无穿洞/异常透明；
7. 把 `HitFlashAlpha` 临时设 1 变白、改回 0（测完恢复）。
调参只改 MI 参数；若必须改节点代码/系数，先写进 `Tools/CelShader/REPORT.md` 提案给我确认。

**M5 收尾**
- 写 `Tools/CelShader/REPORT.md`：完成度、所有改动文件清单、调过的参数与原因、未解决的问题、如何回退（删 `/Game/zzz/Rendering/CelShader/`、槽位换回原 `MI_Ellen_*`、删驱动器文件与关卡实例）。
→ 汇报总结。

### 明确禁止的"假完成"
- 不允许在没实际生成/打开资产时声称已完成；每个阶段用"资产是否存在 + 日志/截图"佐证。
- 不允许为了通过验收去删改原 `MI_Ellen_*`、改 `SK_Ellen` 贴图以外的角色资产、或改 `manifest.json` 数值来掩盖问题。
- 遇到阻塞：给出错误原文、已尝试步骤、你判断的 2~3 个可选方案，然后停。

---

## 验收对照表（人工/ AI 共用）

| # | 检查项 | 判定方式 | 通过标准 |
|---|---|---|---|
| 1 | 驱动器编译 | 编辑器构建日志 | 无错误；Place Actors 能搜到 `ZCCelLightDriver` |
| 2 | 脚本资产 | Content 或 `ls Content/zzz/Rendering/CelShader` | 存在 `M_CelShader_Character`、4 个 `MI_Ellen_*_Cel`、4 张共享贴图 |
| 3 | 材质编译 | 打开主材质 | 无红色编译错误（Custom 节点无缺 pin/未知变量） |
| 4 | 槽位切换 | `SK_Ellen` 材质槽 | 4 槽均为 `*_Cel` |
| 5 | 驱动器命中 | PIE 日志 | `[CelLight]` 出现且 MID 数为 4 |
| 6 | 卡通明暗 | 截图 | 存在可辨识的 2~4 段色带；非 PBR 高光 |
| 7 | 光源响应 | 旋转 DirectionalLight | 亮面/暗面跟着移动 |
| 8 | 脸影响应 | 旋转角色 / 灯 | 脸阴影方向变化；暖色硬边，无鼻影 |
| 9 | 头发 | 截图 | 环状高光 + 内缘线，有法线细节 |
| 10 | 透明/闪白 | 改 `HitFlashAlpha`/`DestroyAlpha` | 无明显穿洞；闪白有效 |
| 11 | 回退可行 | 对照原 `MI_Ellen_*` 未改动 | 原资产 git 无 diff |

---

## 备注（给派任务的你）

- 如果新项目 AI 不能执行编辑器命令，也可以只让它做 M0 文件拷贝 + 读日志排错，M2/M3 由你在编辑器里照 README 点两下（脚本本就可以手动 Execute Python Script 运行）。
- 触发语音提示：若想省事，可以先把 `Resources/` 与 `Scripts/` 一并拷好再让 AI 开始，M0 更短。
- 物料版权：`Resources/*.png` 来自游戏解包；仅供本地研究。
