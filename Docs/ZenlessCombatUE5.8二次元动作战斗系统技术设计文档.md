# ZenlessCombatUE5.8二次元动作战斗系统技术设计文档



**文档版本：** V1.2  

**项目代号：** ZenlessCombat  

**最近变更：** V1.2 普攻连招定为四段并以纯逻辑状态机实现（2026-12-13）  

**历史变更：** V1.1 确定 UI 采用 CommonUI（2026-12-12）  

**引擎版本：** Unreal Engine 5.8  

**开发语言：** 纯 C++  

**目标平台：** Windows PC  

**开发模式：** 单机，暂不实现联机  

**核心架构：** GAS + 自研 Combat Framework  

**项目定位：** 参考《绝区零》的高速动作战斗体验，开发可扩展的三人小队动作战斗框架。



---



# 1. 项目概述



## 1.1 项目目标



本项目旨在使用 Unreal Engine 5.8 和纯 C++ 开发一套二次元动作游戏战斗系统。



项目以《绝区零》的核心战斗体验为参考，重点实现：



- 高响应性的角色移动与战斗操作。

- 多段普攻和技能连招。

- 闪避、极限闪避和闪避反击。

- 弹刀、招架及攻击打断。

- 敌人失衡和连携攻击。

- 三人小队角色切换。

- 支援攻击和终结技。

- 普通敌人、精英敌人及 Boss 战斗 AI。

- 二次元风格渲染及战斗表现。



第一阶段不开发开放世界、剧情、抽卡、角色养成和完整关卡探索系统。



## 1.2 项目技术原则



1. 所有核心玩法逻辑使用 C++ 实现。

2. 使用 GAS 管理技能生命周期和 Gameplay Effect。

3. 战斗规则与动画表现解耦。

4. 角色、技能、连招和敌人攻击采用数据驱动。

5. 模块之间保持低耦合。

6. 优先使用成熟的 UE5 原生系统。

7. 对第三方开源代码进行许可证审查后再集成。

8. 每个开发阶段必须通过明确的功能和性能验收。



## 1.3 项目范围



| 系统 | 第一阶段 | 后续扩展 |

|---|---|---|

| 玩家移动 | 实现 | 精细化动作 |

| 普攻连招 | 实现 | 多角色招式 |

| 特殊技 | 实现 | 角色专属技能 |

| 闪避系统 | 实现 | 更多闪避分支 |

| 弹刀系统 | 实现 | 不同敌人攻击类型 |

| 失衡系统 | 实现 | 复杂失衡规则 |

| 三人小队 | 实现 | 更多队伍机制 |

| 连携技 | 实现 | 多种连携分支 |

| 敌人 AI | 实现 | 复杂 Boss 行为 |

| 二次元渲染 | 基础实现 | 完整风格化 |

| 开放世界 | 不实现 | 暂不规划 |

| 联机系统 | 不实现 | 暂不规划 |



---



# 2. 总体技术架构



## 2.1 技术选型



| 技术 | 采用方案 | 用途 |

|---|---|---|

| 引擎 | UE5.8 | 游戏基础框架 |

| 语言 | C++ | 核心逻辑 |

| 技能系统 | GAS | 技能、效果、属性 |

| 输入系统 | Enhanced Input | 战斗输入 |

| 动画系统 | Montage / AnimInstance | 动作衔接 |

| 动作辅助 | Motion Warping | 攻击位移 |

| AI | Behavior Tree / C++ AI | 敌人行为 |

| 命中判定 | 自研 Trace Component | 武器检测 |

| 特效 | Niagara | 技能和战斗特效 |

| 镜头 | Gameplay Cameras / Camera System | 战斗镜头 |

| UI | CommonUI（C++ 基类） | 战斗 HUD、通用控件、输入路由 |

| 数据配置 | Data Asset | 角色、技能和招式 |

| 测试 | UE Automation Framework | 自动化验收 |



## 2.2 总体架构



采用主游戏工程 + 多个 Runtime Module + 独立战斗插件的结构。



```text

ZenlessCombat

│

├── Game Module

│   └── ZenlessCombat

│

├── Runtime Modules

│   ├── ZC_Core

│   ├── ZC_Combat

│   ├── ZC_Characters

│   ├── ZC_Animation

│   ├── ZC_AI

│   ├── ZC_Presentation

│   ├── ZC_UI

│   └── ZC_Tests

│

├── Plugins

│   └── ZC_CombatFramework

│

└── Content

    ├── Characters

    ├── Combat

    ├── Animations

    ├── VFX

    ├── Materials

    ├── UI

    ├── Audio

    └── Maps

```



## 2.3 模块依赖原则



```text

ZC_Core

   ↑

   ├── ZC_Combat

   ├── ZC_Characters

   ├── ZC_Animation

   ├── ZC_AI

   ├── ZC_Presentation

   └── ZC_UI



ZC_Combat

   ↑

   ├── ZC_Characters

   ├── ZC_Animation

   └── ZC_AI

```



依赖方向必须保持单向，禁止模块循环依赖。



战斗事件通过接口、Gameplay Event 或统一事件分发机制传递。



---



# 3. 模块设计、开源参考项目与验收标准



## 3.1 ZC_Core：基础框架模块



**模块目标：**



提供全项目通用的基础设施。



主要功能：



- 全局数据类型。

- 日志系统。

- Gameplay Tags 注册。

- 通用事件管理。

- 角色和战斗接口。

- 通用数据结构。

- 项目级调试功能。



核心 C++ 类：



```text

ZC_Core/

├── ZCGameplayTags.h/.cpp

├── ZCLogChannels.h/.cpp

├── ZCCombatTypes.h

├── ZCEventSubsystem.h/.cpp

├── ZCInterfaces.h

└── ZCDataTypes.h

```



**开源参考：**



| 项目 | 参考内容 |

|---|---|

| Epic Lyra | Gameplay Tags、模块化架构、Gameplay Event |

| UE Gameplay Framework | Actor、Component、Subsystem |



参考地址：



- https://dev.epicgames.com/documentation/en-us/unreal-engine/lyra-sample-game-in-unreal-engine



**验收标准：**



1. 所有 Runtime Module 可以正常编译。

2. 全局 Gameplay Tags 能正确注册。

3. 不同模块可以通过接口交换战斗事件。

4. 不存在循环依赖。

5. 日志可以区分 Combat、AI、Animation 等类别。

6. 项目启动时没有缺失模块和注册错误。



---



## 3.2 ZC_Combat：核心战斗模块



**模块目标：**



实现所有战斗规则，是整个项目的核心。



主要子系统：



| 子系统 | 功能 |

|---|---|

| Ability System | 技能生命周期 |

| Combo System | 连招管理 |

| Combat State | 战斗状态 |

| Hit Detection | 命中判定 |

| Damage System | 伤害计算 |

| Dodge System | 闪避与反击 |

| Parry System | 弹刀与招架 |

| Stagger System | 失衡管理 |

| Assist System | 支援和连携 |



核心 C++ 类：



```text

ZC_Combat/

├── AbilitySystem/

│   ├── ZCAbilitySystemComponent

│   ├── ZCGameplayAbility

│   └── ZCAttributeSet

│

├── Combo/

│   ├── ZCComboComponent

│   └── ZCComboDataAsset

│

├── HitDetection/

│   ├── ZCMeleeTraceComponent

│   └── ZCHitboxComponent

│

├── Damage/

│   ├── ZCDamageExecution

│   └── ZCDamageContext

│

├── Dodge/

│   ├── ZCDodgeComponent

│   └── ZCPerfectDodgeComponent

│

├── Stagger/

│   └── ZCStaggerComponent

│

└── Assist/

    ├── ZCAssistComponent

    └── ZCChainAttackComponent

```



**开源参考项目：**



| 项目 | 重点参考 | 复用策略 |

|---|---|---|

| Lyra Starter Game | GAS 架构、Ability、Gameplay Effect | 优先研究 |

| ActionSwordCombat | Combo、Lock-on、武器判定 | MIT 源码可评估移植 |

| UE5_MeleeCombat_System | GAS 近战连招 | MIT 源码可评估移植 |

| MeleeTrace | 连续武器轨迹检测 | MIT 插件可评估集成 |

| GAS_DEMO | 数据驱动连招、双角色切换 | 先作为研究参考，核实授权 |



项目地址：



- https://github.com/AbanAlfaify/ActionSwordCombat

- https://github.com/vishwah13/UE5_MeleeCombat_System

- https://github.com/rlewicki/MeleeTrace

- https://github.com/Aykuz/GAS_DEMO

- https://github.com/EpicGames/Lyra



**验收标准：**



### A. GAS



- 可以正确初始化 ASC。

- 可以授予、激活和取消技能。

- 技能冷却和资源消耗正确。

- Gameplay Effect 可以修改角色属性。

- Gameplay Tags 能正确限制技能激活。

- 技能异常结束不会遗留战斗状态。



### B. Combo



- 支持至少四段普攻。

- 支持连续输入缓存。

- 支持连招窗口。

- 支持特殊技分支。

- 支持闪避或技能取消。

- 攻击被打断后能够正确清理连招状态。

- 输入缓存不会导致重复触发。



### C. Hit Detection



- 支持多个武器 Socket。

- 支持上一帧至当前帧的连续 Sweep。

- 支持多个敌人命中。

- 单次攻击窗口内同一目标不重复结算。

- 攻击窗口结束后立即停止判定。

- 快速挥刀不会出现明显穿透漏判。



### D. Dodge / Parry



- 支持方向闪避。

- 支持无敌帧。

- 支持极限闪避。

- 支持闪避反击。

- 支持招架时间窗口。

- 超出有效窗口时不能触发成功反馈。



### E. Stagger



- 失衡值独立于 HP。

- 攻击可以增加失衡值。

- 达到阈值后进入失衡状态。

- 失衡状态能够触发连携技。

- 失衡结束后正确恢复。

- 失衡倍率正确参与伤害计算。



---



## 3.3 ZC_Characters：角色模块



**模块目标：**



建立统一的角色基类和三人小队管理系统。



主要功能：



- 玩家角色。

- 角色属性。

- 独立 ASC。

- 角色技能配置。

- 角色切换。

- 支援角色。

- 角色状态同步。



核心 C++ 类：



```text

ZC_Characters/

├── ZCBaseCharacter

├── ZCPlayerCharacter

├── ZCTeamSubsystem

├── ZCTeamComponent

├── ZCCharacterDataAsset

├── ZCCharacterSwitchComponent

└── ZCCharacterRoster

```



**开源参考：**



| 项目 | 参考内容 |

|---|---|

| GAS_DEMO | 双角色切换、独立 ASC、Possess |

| Lyra | Pawn 生命周期、角色能力授予 |

| Unreal Gameplay Framework | PlayerController、Pawn、Possess |



参考地址：



- https://github.com/Aykuz/GAS_DEMO

- https://github.com/EpicGames/Lyra



**验收标准：**



1. 可以创建三个独立角色实例。

2. 每个角色拥有独立 ASC。

3. 每个角色拥有独立 HP 和技能状态。

4. 可以在三个角色之间切换。

5. 切换后角色位置和朝向正确。

6. 切换后镜头和输入控制正常。

7. 不会出现两个角色同时接受玩家输入。

8. 角色离场和入场动画能够正常播放。

9. 角色切换不会错误重置 HP 和技能冷却。



---



## 3.4 ZC_Animation：动画模块



**模块目标：**



建立与战斗逻辑解耦的动画控制框架。



主要功能：



- 普攻动画。

- 特殊技动画。

- 闪避动画。

- 受击动画。

- 失衡动画。

- 角色切换动画。

- Root Motion。

- Motion Warping。

- 动画事件通知。



核心 C++ 类：



```text

ZC_Animation/

├── ZCAnimationComponent

├── ZCAnimInstance

├── ZCAnimNotifyState_AttackWindow

├── ZCAnimNotifyState_ComboWindow

├── ZCAnimNotifyState_CancelWindow

├── ZCAnimNotifyState_IFrame

├── ZCAnimNotifyState_ParryWindow

└── ZCAnimNotifyState_WeaponTrace

```



**开源参考：**



| 项目 | 参考内容 |

|---|---|

| Epic Game Animation Sample | Motion Matching、动作融合 |

| Lyra | 动画架构、角色动画状态 |

| GASPALS | Overlay Layering、Linked Anim Graph |



参考地址：



- https://dev.epicgames.com/documentation/en-us/unreal-engine/game-animation-sample-project-in-unreal-engine

- https://github.com/PolygonHive/GASPALS



**验收标准：**



1. 普攻 Montage 可以连续衔接。

2. 连招窗口与动画时间正确同步。

3. 攻击窗口能够准确启停。

4. 闪避无敌窗口与实际动作同步。

5. 受击动画可以正确打断普通攻击。

6. 角色切换动画不会出现明显位置跳变。

7. Root Motion 不会造成角色异常位移。

8. 不同角色可以使用独立的动画配置。

9. 动画通知不直接承担复杂伤害计算。



---



## 3.5 ZC_AI：敌人与 Boss 模块



**模块目标：**



实现可扩展的敌人战斗 AI。



主要功能：



- 普通敌人。

- 精英敌人。

- Boss。

- 目标感知。

- 距离判断。

- 攻击模式。

- 攻击预警。

- 多阶段行为。

- 失衡和受击反应。



核心 C++ 类：



```text

ZC_AI/

├── ZCBaseEnemy

├── ZCEnemyAIController

├── ZCEnemyCombatComponent

├── ZCAttackPatternData

├── ZCAttackTelegraphComponent

├── ZCBossPhaseComponent

└── ZCAITaskBase

```



**开源参考：**



| 项目 | 参考内容 |

|---|---|

| Lyra | AI、Gameplay Ability、模块化系统 |

| StealthDemo | Behavior Tree、AI Perception、C++ BT Task |

| UE5 Action Game | C++ 敌人 AI、攻击任务 |



参考地址：



- https://github.com/CanReader/StealthDemo

- https://github.com/omarswar/ue5-ai-action-game



以上两个社区项目主要用于学习和研究；复用代码前应单独确认授权。



**验收标准：**



1. 敌人可以感知玩家。

2. 敌人可以追踪玩家。

3. 敌人可以根据距离选择攻击。

4. 攻击前能够显示预警。

5. 攻击结束后进入恢复状态。

6. 敌人能够正确受到攻击和硬直。

7. 精英敌人支持霸体。

8. Boss 支持至少两个战斗阶段。

9. Boss 可以正确进入失衡状态。

10. Boss 不会在受击、失衡和死亡状态下错误执行攻击。



---



## 3.6 ZC_Presentation：战斗表现模块



**模块目标：**



负责战斗中的视觉和反馈表现。



主要功能：



- Niagara 特效。

- 命中火花。

- 闪避特效。

- 技能特效。

- 镜头震动。

- Hit Stop。

- Slow Motion。

- 战斗后处理。

- 音效触发。



核心 C++ 类：



```text

ZC_Presentation/

├── ZCCameraManager

├── ZCHitStopSubsystem

├── ZCCameraShakeManager

├── ZCVFXManager

├── ZCAudioManager

└── ZCCombatFeedbackComponent

```



**开源参考：**



| 项目 | 参考内容 |

|---|---|

| Lyra | Niagara、UI、Gameplay Feedback |

| KawaiiToonShading | 二次元渲染 |

| UE5 原生 Niagara | 技能和命中特效 |



参考地址：



- https://github.com/EpicGames/Lyra

- https://github.com/pookiepied/KawaiiToonShading



KawaiiToonShading 使用 MIT License，包含第三方衍生内容，重新分发时必须保留 NOTICE.md。



**验收标准：**



1. 命中时可以正确播放特效。

2. 不同攻击类型具有不同反馈。

3. Hit Stop 不会导致角色永久卡顿。

4. Slow Motion 结束后恢复正常时间。

5. 镜头震动能够根据攻击强度调整。

6. 特效不会在角色死亡后无限残留。

7. 特效管理不会造成明显性能下降。



---



## 3.7 ZC_UI：战斗 UI 模块



**模块目标：**



建立战斗 HUD 和角色状态显示系统。

**UI 技术方案（V1.1 确定）：**

战斗 UI 统一基于 CommonUI 实现，不使用裸 UMG 自建输入切换逻辑。

- 战斗 HUD 控件继承 `UCommonUserWidget`；需要独占输入的面板（暂停菜单、队伍编成等）继承 `UCommonActivatableWidget`。

- 常驻 HUD **不进入可激活控件堆栈**，避免抢占战斗输入。

- 输入模式（Game / UI）由 CommonUI 的 Activatable Widget Stack 统一驱动；战斗模块只订阅输入模式变化，不自行调用 `SetInputMode`。

- 键鼠与手柄两套输入通过 CommonInput 的输入数据配置统一映射，不在业务代码里硬编码按键。

- 工程内已有一套自研的 AdvanceFrontUI（同样基于 CommonUI + CommonInput + EnhancedInput），战斗 HUD 是否复用其控件基类，进入 UI 设计阶段前确认。



主要功能：



- 玩家 HP。

- 角色切换界面。

- 技能冷却。

- 能量显示。

- 敌人 HP。

- 敌人失衡条。

- 连携技提示。

- 终结技提示。



核心 C++ 类：



```text

ZC_UI/

├── ZCCombatHUD

├── ZCPlayerStatusWidget

├── ZCEnemyStatusWidget

├── ZCTeamStatusWidget

├── ZCAbilityStatusWidget

└── ZCChainAttackWidget

```



**敌人失衡条表现（阶段四已落地，2026-12-18）：**

数据契约与表现分离：`ZC_Core/ZCStaggerViewTypes.h` 的 `FZCStaggerBarViewData`（CurrentDaze / MaxDaze / Ratio / bStaggered / StaggerRemainingRatio / bVisible）由 `UZCCombatComponent::GetStaggerBarViewData()` 生成、`OnStaggerBarUpdated` 广播；表现层只读，不反向改战斗数据。

- `UZCStaggerBarSubsystem`（WorldSubsystem，仅 PIE / Game 创建）：启动时扫描并监听后续 Spawn 的 Actor，给可失衡角色（`bCanBeStaggered=true`，当前即敌人）自动挂头顶失衡条。
- `UZCStaggerBarWidgetComponent`（UWidgetComponent，世界空间平面、每帧朝相机，默认 90×9 cm、偏移 Z=140）：每帧把视图数据推给 Widget，按 `bVisible` 开关显示。
- `UZCStaggerBarWidget`（UCommonUserWidget，可蓝图化）：C++ 兜底绘制圆角条（累积琥珀色 → 近满亮金脉动 → 失衡红橙倒计时脉动）；蓝图钩子 `OnStaggerBarViewDataUpdated / OnStaggerStateChanged`。
- 未来 UI 资源接口：`UZCCombatUISettings`（项目设置 → 游戏 → Combat UI）的 `StaggerBarWidgetClass` 指到 WBP 子类即全局替换；不建 WBP 也可在 `UZCStaggerBarWidget` 蓝图子类类默认值里填 `BackgroundTexture / FillTexture / FrameTexture` 三张贴图（`bUseDefaultRender=false` 时完全交给 WBP 自绘）。



**开源参考：**



| 项目 | 参考内容 |

|---|---|

| Lyra | UMG、状态栏、模块化 UI |

| Unreal UMG | Widget、数据绑定 |



参考地址：



- https://github.com/EpicGames/Lyra



**验收标准：**



1. 玩家 HP 实时更新。

2. 敌人 HP 和失衡值实时更新。

3. 角色切换后 HUD 正确更新。

4. 技能冷却显示正确。

5. 连携技触发提示准确。

6. UI 不直接修改战斗核心数据。

7. UI 与战斗逻辑保持解耦。

8. UI 输入与战斗输入的切换由 CommonUI 输入模式统一管理，切换过程中不丢失、不粘连战斗输入。

9. 常驻战斗 HUD 不占据输入焦点，手柄与键鼠都能正常操作角色。



---



## 3.8 ZC_Tests：自动化测试模块



**模块目标：**



提供全项目自动化测试和战斗回归测试。



主要测试：



- 技能激活。

- 连招输入。

- 命中判定。

- 闪避窗口。

- 失衡结算。

- 角色切换。

- AI 行为。

- 性能测试。



**参考：**



UE Automation Framework：



https://dev.epicgames.com/documentation/en-us/unreal-engine/automation-test-framework-in-unreal-engine



**验收标准：**



1. 核心模块至少拥有基础自动化测试。

2. 关键战斗规则有回归测试。

3. 自动化测试可以在 Development Editor 配置下运行。

4. 测试失败能够输出具体错误信息。

5. 每次重大战斗逻辑修改后执行相关回归测试。



---



# 4. 开源项目复用与许可证管理



## 4.1 项目优先级



| 开源项目 | 对应模块 | 推荐程度 |

|---|---|---|

| Lyra | Core、Combat、Characters、UI | 极高 |

| ActionSwordCombat | Combat、Combo | 高 |

| MeleeTrace | Hit Detection | 高 |

| UE5_MeleeCombat_System | GAS、Combo | 中 |

| GAS_DEMO | Combat、Characters | 研究参考 |

| Game Animation Sample | Animation | 极高 |

| GASPALS | Animation | 中 |

| KawaiiToonShading | Presentation | 高 |

| StealthDemo | AI | 中 |

| [ZenlessCombatSystem](https://github.com/Leficious/ZenlessCombatSystem) | Core、Characters、Combat（目标锁定 / 相机 / 输入骨架） | 中 |

| [ZSim](https://github.com/ZSim-Dev/ZSim)（原 ZZZSimulator/ZSim） | Combat（数值规则 / 失衡 / 异常 / 事件驱动模拟） | 研究参考 |
| [《绝区零》战斗系统浅析与拆解](https://zhuanlan.zhihu.com/p/671440178)（知乎文章） | 战斗/系统设计（连携、失衡、换人支援、资源循环、打击感） | 研究参考 |

> 备注（2026-12-17 调研，作者 Leficious，MIT）：单模块 C++ 原型（6 次提交、README 为空、
> 无 Content 动画/资源）。实际实现主要是：第三人称相机与缩放、自动锁定/鼠标甩动切换目标
> （SphereTrace + 距离/夹角评分 + 冷却）、侧移弧形移动、`ECharacterState` 极简角色状态、
> Dash 用 `LaunchCharacter`；LMB/RMB/SwitchParry/Special/Ultimate 输入与蒙太奇字段仅为占位，
> 未实现闪避/弹刀/换人/连击逻辑，也未接 GAS。可借鉴目标锁定与 `SwitchParry` 键位命名，
> 不能作为战斗系统实现参考。

> 备注（2026-12-17 调研，ZSim-Dev/ZSim，Python，GPL-3.0，约 760 star）：绝区零离线战斗/伤害模拟器
> （APL 行动优先级列表自动模拟：事件驱动循环 + Buff/装备/队伍配置 + 异常积蓄/失衡值/伤害统计 + 图表/API）。
> 它是数值与规则模拟，不含实时动作/动画/物理/输入，**没有**弹刀/闪避/换人动作逻辑。
> GPL-3.0 属强著佐权许可：不得把其代码复制进本项目（会传染 GPL），按文档 4.2 归入 **B 类：只做技术研究参考**
> （阅读其失衡/异常/增益触发等 ZZZ 机制公式与事件驱动模拟架构，用于阶段四规则设计与 ZC_Tests 离线验证思路，
> 代码与数据须自行重写）。

> 备注（2026-12-18 调研，《绝区零》战斗系统浅析与拆解，知乎专栏文章，2023-12-17发布，作者未署名）：
> 纯玩法/系统设计拆解（无代码、无许可证），按 4.2 归入 **B 类：只做设计研究参考**。核心结论：
> ①大小循环——基础循环为「普攻及其派生积攒能量 → 强化特殊技」，核心循环为「支援突击/强化特殊技
> 快速积攒失衡值 → 触发连携技（并回复支援点数）→ 大幅积攒喧响值 → 释放终结技（全队共享喧响、清空量表）」；
> 三种战中资源：能量（角色独立，可自动回复）、支援点数（队伍共享、不自动回复，仅连携技回复1点）、喧响值（全队共享）。
> ②失衡：失衡值满进入长时间硬直，失衡期间受伤提高 50%（与我们 StaggeredDamageMultiplier=1.5 一致）；
> 「重击处于失衡状态的敌人」触发 QTE 形式连携技（威力强、失衡效率一般、具重击效果与无敌帧）；
> 满编队伍时重击 普通/精英/首领 敌人分别可释放 1/2/3 次连携技。
> ③闪避/支援：闪避无 CD，短时间连续两次闪避进入 1s 冷却；精准闪避→魔女时间并派生闪避反击（重击+无敌帧）；
> 换人无 CD、可取消后摇；黄光攻击期间换人触发极限支援（招架/回避支援，消耗支援点数，耗尽后变红光攻击），
> 支援后可派生支援突击（高威力、高失衡、重击、较长前后摇且不可闪避/换人取消）；受击击飞时换人键临时变受击支援；
> 角色受致死伤害保留 1 点生命（高奖低惩）。
> ④打击感五维度：动作（快启动慢恢复、受击动画与轨迹匹配）、特效、镜头（连携/招架瞬间拉近聚焦+减速）、音效、顿帧
> （按武器类型与攻击强度区分时长，远程命中也顿帧；连续命中顿帧过密是其批评点）。
> ⑤对系统的批评与优化：极限支援触发反直觉（建议改为"即将命中"或加蜘蛛感应式提示）；支援点数仅靠连携补充
> 导致"能为却不敢为"（建议缓慢自动回复+精准闪避等行为加速，或脱钩）；敌人调度 2+1 模式下屏幕外偷袭、
> 轮盘指示器可读性差（建议"不受屏幕外敌人攻击"原则 + 类似《战神》攻击辅助/连携镜头与敌人方向混合）。
> 对当前工程可用：阶段四连携技规则（重击触发、次数上限、回支援点、喧响值积攒）、阶段五换人/支援/终结技、
> 后续 HUD 提示与镜头/顿帧表现设计依据。



## 4.2 复用原则



将开源项目分为三种使用方式：



**A 类：允许按照许可证复用**



例如 MIT License 项目（如 ZenlessCombatSystem）。



执行要求：



- 保留原始 LICENSE。

- 保留版权声明。

- 保留必要的 NOTICE。

- 记录修改内容。

- 核实第三方资源是否属于许可证范围。



**B 类：只作为技术研究参考**



例如许可证不明确的项目，或强著佐权许可（GPL 系列）项目（如 ZSim，GPL-3.0：只读思路，不复制代码）。



执行要求：



- 可以分析其公开技术思路。

- 不直接复制其代码。

- 不直接打包其资源。

- 需要复用时先取得作者授权。



**C 类：官方示例项目**



例如 Lyra 和 Game Animation Sample。



执行要求：



- 遵循 Epic Games 对示例内容和 Unreal Engine 的授权条款。

- 区分示例源码、引擎代码和第三方资源。

- 不将整个示例工程直接作为本项目架构。

- 只提取符合项目需要的设计和实现。



## 4.3 第三方依赖记录



每个引入的项目必须登记：



```text

ThirdParty/

├── README.md

├── LICENSES/

├── NOTICES/

└── DependencyManifest.md

```



记录内容：



- 项目名称。

- GitHub 地址。

- 作者。

- 使用版本或 Commit。

- 许可证类型。

- 使用的代码文件。

- 修改情况。

- 第三方资源来源。

- 是否允许商业使用。



未经审核，不允许将第三方仓库代码直接合并到主分支。



---



# 5. 项目开发阶段和阶段验收



## 阶段一：工程基础设施



**目标：** 建立能够正常运行的 C++ 工程。



工作内容：



- 创建 UE5.8 工程。

- 建立 Runtime Modules。

- 配置 GAS。

- 配置 Enhanced Input。

- 建立 Gameplay Tags。

- 建立角色基类。

- 建立属性系统。



交付物：



- 可编译工程。

- 模块目录结构。

- 基础角色。

- ASC 初始化代码。

- 测试技能。



验收：



- Development Editor 编译成功。

- 项目能够启动。

- 角色能够移动。

- ASC 能够正常初始化。

- 测试技能能够激活和结束。

- 无严重运行时错误。



## 阶段二：基础战斗



**目标：** 完成普攻和基础伤害循环。



工作内容：



- Combo Component。

- 普攻连段。

- 输入缓存。

- Montage。

- 武器 Trace。

- 伤害计算。

- 受击反馈。



交付物：



- 一套四段普攻。

- 一个可受击敌人。

- 完整的攻击判定流程。



验收：



- 四段连招正常执行。

- 连招可以正确中断。

- 不会出现重复命中。

- 攻击能够正确扣除 HP。

- 高速挥刀不会出现明显漏判。



## 阶段三：闪避和弹刀



**目标：** 建立高速动作游戏的防御反馈。



工作内容：



- Dodge Ability。

- IFrame。

- Perfect Dodge。

- Dodge Counter。

- Parry。

- 敌人攻击预警。



交付物：



- 完整闪避系统。

- 完整弹刀判定。

- 敌人基础攻击模式。



验收：



- 闪避无敌帧准确。

- 极限闪避判定正确。

- 闪避反击能够执行。

- 弹刀成功和失败能够正确区分。

- 不存在无敌状态残留。



## 阶段四：失衡和连携



**目标：** 完成核心战斗循环。



工作内容：



- Stagger Component。

- 失衡值计算。

- 失衡状态。

- 连携技触发。

- 连携动画。

- 伤害倍率。



交付物：



- 一个具有失衡机制的精英敌人。

- 一套连携攻击。

- 失衡 UI。



验收：



- 失衡值累积正确。

- 达到阈值后进入失衡。

- 失衡期间可以触发连携。

- 连携结束后敌人恢复。

- 失衡倍率计算正确。



**阶段四扩展（特殊技 / 强化特殊技 / 终结技，2026-12-18 已落地）：**

按「大小循环」补齐资源消耗与爆发出口：基础循环 = 普攻积攒能量 → 强化特殊技；核心循环 = 失衡重击 → 连携（+喧响+支援点）→ 喧响满值 → 终结技清空量表。

- 输入重排：Q 弹刀、**E 特殊技**、**R 终结技**（原 Q/E 共用弹刀改为 Q 独占）。
- `UZCSpecialAttackAbility`（AssetTags 含 State.Attacking，可被闪避/弹刀/受击取消；OwnedTags 含 State.SpecialAttacking 防重入 + 动作锁）：按当前能量自动判定 —— 能量 ≥ `EnhancedEnergyCost(40)` 为强化特殊技（消耗能量、伤害 ×3.0、失衡 ×2.8、重击、0.8s 无敌帧），否则为普通特殊技（伤害 ×1.6、失衡 ×1.8、不耗能、非重击）；起手 `CancelAttackingAbilities(this)` + 取消弹刀 + `ComboComponent->CancelCombo()` 清收招；动画 `Skill_Normal_00_Attack_Branch_04`（1.70s，强化可单独配 `EnhancedSpecialAnimation`，安比默认共用）。
- `UZCUltimateAbility`（CanActivateAbility 校验 `CombatComponent->IsUltimateReady()`，即喧响值满 3000）：释放即 `ConsumeUltimateCharge()` 清空喧响值；伤害 ×6.0、失衡 ×3.0、重击、整段无敌（State.Invincible 起止成对加删）；动画 `Ultimate_00_SwitchIn_Attack_Ex`（2.90s）；AssetTags 不含 State.Attacking（避免起手取消自己），OwnedTags 含 State.Ultimating，闪避/弹刀/连招/连携/特殊技均被它阻挡，起手主动取消攻击/闪避/招架/连招收招。
- 互斥矩阵：终结技锁定一切；特殊技可被闪避/弹刀/受击取消、阻挡连招重入；`UZCAnimInstance` 的 `bIsActionLocked` 加入 State.SpecialAttacking / State.Ultimating。
- 调试：`ZCDebugFillResources` 控制台命令一键拉满能量/喧响值（仅非 Shipping）。
- 测试：`ZC_Tests/ZCSpecialUltimateAutomationTests.cpp`（ResourceRules / SpecialAttack.Config / Ultimate.Config / TagsAndGrants），全量 38 条通过。



## 阶段五：三人小队



**目标：** 实现三人角色协同战斗。



工作内容：



- Team Subsystem。

- 三个角色实例。

- 独立 ASC。

- Possess 切换。

- 支援攻击。

- 终结技。



交付物：



- 三个可操作角色。

- 角色切换系统。

- 支援技能系统。



验收：



- 三个角色可以切换。

- 角色属性相互独立。

- 技能状态相互独立。

- 切换时没有输入冲突。

- 角色位置和镜头正确。

- 支援技能能够正常触发。



**阶段五实现（三人小队，2026-12-19 已落地）：**

- `UZCTeamSubsystem`（`ZC_Characters`，`UWorldSubsystem`，仅 Game/PIE 世界创建）：以 GameMode 默认 Pawn 为 1 号位，再以 `Leader->GetClass()` 生成 2 名同职业队友（隐藏/关闭碰撞/停用移动休眠），三人各自持有独立 ASC、属性集与技能状态；`InitializeTeam / SwitchTo / SwitchNext / SwitchPrevious / GetActiveMember / IsAssistThreatActive / LogTeamStatus`，`OnTeamSwitched(From, To)` 广播，纯逻辑 `CanSwitchCharacter / CanTriggerAssistParry`。
- 换人（Tab 循环下一名存活队员 / 1·2·3 直接切槽位）：输入回调内延迟一帧执行（避免在输入回调栈内销毁当前 InputComponent）；`PrepareForSwitchOut` 取消下场角色攻击/闪避/招架/连招收招并关闭连携与支援窗口 → 下场角色 `SetTeamDormant(true)` → 上场角色传送到下场角色位置与朝向、`SetTeamDormant(false)` → `PlayerController->Possess` 接管（`UnPossessed` 摘除旧角色 IMC、`PawnClientRestart` 挂载新角色 IMC、镜头随新 Pawn 自动切换）→ 播放入场动画（`SwitchIn_Normal`，1.77s）。
- 共享资源：喧响值（Decibel）与支援点（SupportPoints）全队共享，换人时由 `TransferSharedResources` 从下场角色搬到上场角色并清零下场；HP 与能量各自独立不随换人重置。
- 极限支援（换人弹刀）：`IsAssistThreatActive` 扫描附近（`AssistThreatRange=450cm`）带 `State.EnemyWindup` 的单位且支援点 ≥ 1 → 换人升级为换人弹刀：消耗 1 支援点、播 `Parry_H_00_SwitchIn_Attack_Ex`（2.90s）、挂 loose `State.Parrying + State.AssistParry`（`AssistParryWindow=0.6s`）。敌人前摇中对锁定目标改为跟随当前上场角色（`AZCBaseEnemy::TickAttackStateMachine`）。弹刀成功后 `NotifyAttackParried` 区分 `State.AssistParry`，跳过 `Parry_L` 成功动作并开启支援追击窗口。
- 支援追击 / 支援突击：`UZCCombatComponent` 新增 `AssistFollowUpWindowDuration=1.5s`、`bCanTriggerAssistFollowUp`、`State.AssistFollowUpWindow`、`Open/Close/ConsumeAssistFollowUpWindow`、`OnAssistFollowUpWindowChanged`；左键输入槽位 `AssistFollowUp`（仅次于连携）激活 `UZCAssistAttackAbility`：动画 `SwitchIn_Attack_Ex`（2.90s，有效时长 `ActiveDuration=1.8s`）、伤害 ×2.4、失衡 ×2.8、重击（`HitDelay=0.6s`）、OwnedTag `State.AssistAttacking`（闪避/弹刀/连招/特殊技/连携/换人均被阻挡，不可闪避/换人取消；受击与终结技仍可打断）。
- 调试：`ZCDebugTeam` 打印小队状态；`ZCDebugFillResources` 同时拉满能量/喧响/支援点。测试 `ZC_Tests/ZCTeamAutomationTests.cpp`（SwitchRules / AssistConfig / ActionLocks），全量 41 条通过。



**角色数据资产（统一配置入口，2026-12-19 已落地）：**

- `UZCCharacterDataAsset`（`ZC_Combat`，`UPrimaryDataAsset`；与 `UZCComboDataAsset` 同放在战斗配置模块）：一个资产管完一名可操作角色的全部设置，策划在资产细节面板一处修改即可：
  - `Attributes`：最大生命 / 攻击 / 防御 / 失衡强度（Impact）/ 最大能量 / 最大喧响 / 最大支援点 / 最大失衡值。
  - `Combat`：判定（DefenseFactor / ForwardOffset / AttackRange / AttackRadius / 武器插槽前缀与手动列表 / 轨迹绘制）、失衡（StaggerDuration / 易伤 / bCanBeStaggered）、资源（bGainResourcesOnHit / EnergyGainPerHit / DecibelGainPerHit）、窗口（闪避反击 / 弹刀硬直 / 连携窗口与次数 / 支援追击窗口与开关）。
  - `HitReaction`：四个受击蒙太奇（H/L × Back/Front）/ 倍率 / 混入混出（旧单蒙太奇 / 硬直时长 / 击退强度保留给未授予受击 GA 的兜底与敌人）；`Combo`：ComboData(DA_Combo_Anbi) / ComboMontage(AMT_NormalAttack) / 4 段收招动画与混合 / 衔接方式；`Switch`：入场动画(SwitchIn_Normal) / 换人弹刀动画(Parry_H_00) 与混合。
  - 6 个技能配置段（`ZCAbilityConfigs.h`）：`Dodge` / `Parry` / `ChainAttack` / `SpecialAttack` / `Ultimate` / `AssistAttack`，各含动画软引用、时序、混合、倍率与规则开关；技能构造时用默认配置初始化自身字段（默认值与旧硬编码一致）。
- 下发链路：`AZCPlayerCharacter::CharacterData`（`EditDefaultsOnly`，留空回退 `GetDefault<UZCCharacterDataAsset>()`）→ `PostInitializeComponents`（GAS 授予技能后、BeginPlay 前）调用 `ApplyCharacterData()`：ASC `SetNumericAttributeBase` 写属性 → 写入 CombatComponent / ComboComponent / 受击字段 / 换人动画 → `UZCAbilitySystemComponent::ApplyCharacterDataToAbilities` 遍历已授予技能实例调用 `UZCGameplayAbility::ApplyCharacterData`（各技能重写并读取自己的配置段，只改实例不动 CDO）。
- 蓝图用法：内容浏览器右键 → 杂项 → 数据资产 → `ZCCharacterDataAsset` 新建（如 `DA_Character_Anbi`），在 `BP_ZCPlayerCharacter` 的 `CharacterData` 里指定；未指定时内置默认数据与旧行为完全一致。
- 测试：`ZCCharacterDataAutomationTests.cpp`（Defaults / ApplyToAbilities），全量 43 条通过。



**角色技能重构第一步：Anbi 普攻连段 GA（GA_Anbi_NormalAttack，2026-12-22 已落地）：**

背景：为规范新角色制作，连段普攻从旧 `UZCComboComponent` 状态机改为「整个连段在一个 GA 内完成」。Anbi 新建蒙太奇 `AMT_NormalAttack_End_1~4`，每段内部为 `[攻击序列 | 收招序列]`（如 End_1 = `SK_Anbi04_Anbi_L1_00_Attack_Normal_01` 0.70s + `SK_Anbi04_Anbi_L1_01_Attack_Normal_01_End` 2.27s，总 2.97s）。

- `UGA_Anbi_NormalAttack`（`ZC_Combat`，Blueprintable，单 GA 承载 L1~L4 整段连段）：`Segments[4]`（`FZCNormalAttackSegmentData`：Montage + AttackPhaseStartTime/EndTime + BufferWindowStart/EndRatio + AttackPhasePlayRate）、`ComboTransitionBlendTime=0.10`、`CancelBlendOutTime=0.10`；`CurrentSegmentIndex` 在 GA 内维护。AssetTags 含 `Ability.Combo.Attack` + `State.Attacking`（可被闪避/弹刀/特殊技/终结技/受击的 `CancelAttackingAbilities` 取消），OwnedTags 含 `State.Attacking`，BlockedTags：Dead/ChainAttacking/Ultimating/SpecialAttacking/AssistAttacking/State.Attacking。
- 流程：激活从第 1 段开始 → `BeginSegment(i)` 播放第 i 段蒙太奇（`Montage_PlayWithBlendSettings`，混入 `ComboTransitionBlendTime`，`bStopAllMontages=false` 让上一段淡出形成交叉混合）→ 攻击序列时长 `ComputeAttackPhaseDuration` 取蒙太奇轨道第一段动画结束时间 → 计时器在衔接时刻 `TransitionTime = 攻击序列时长 − 混合时长` 检查缓存输入 → 有缓存则 `AdvanceToNextSegment()`：停当前段蒙太奇（同混合时长混出）并在同一 GA 内 `BeginSegment(NextIndex)`（不播收招序列）；无缓存则播完整个蒙太奇（攻击+收招）后结束。**循环连段**：`GetNextSegmentIndex = (i + 1) % SegmentCount`，末段 L4 缓存输入后衔接回第 1 段 L1，重新开始新一轮普攻循环（L1→L2→L3→L4→L1…）；只有玩家停手不缓存时，才在 L4 播完「攻击+收招」后结束连段。
- 输入缓存：`Segment.BufferWindowStartRatio / BufferWindowEndRatio`（占攻击序列时长比例，默认 0~1，可在编辑器 GA 默认值或 `UZCCharacterDataAsset::NormalAttack.Segments[i]` 调整）；`NotifyAttackInput()` 在窗口内缓存输入（含末段 L4），过早/过晚（已进入收招）忽略并打日志，输入到达时已过衔接点则立即切段。
- 攻击片段起止时间点：每段 `AttackPhaseStartTime`（默认 0，蒙太奇播放起点）与 `AttackPhaseEndTime`（默认 0 = 自动取第一段动画结束；> 0 用配置值）：`ResolveAttackPhaseRange(蒙太奇总长, 自动结束时间, 配置起始, 配置终止)` 解析出有效区间 `[Start, End]`（夹到 [0, 总长]，终止 <= 起始时回退播完剩余整段）；`BeginSegment` 用 `InTimeToStartMontageAt = AttackPhaseStartTime` 从起始时间播放蒙太奇，`ActiveAttackPhaseEndTime` 作为攻击片段结束/收招开始；`ComputeBufferTiming(…, AttackPhaseStartTime)` 把缓存窗口与衔接点偏移到 [Start, End] 内，`SchedulePhaseTimers(StartTime)`、播放倍率、移动跳过收招、收招判定全部按 `[Start, End]` 计算（有效时长 = End − Start）。
- 攻击序列播放倍率：`Segment.AttackPhasePlayRate`（默认 1.2，夹到 [0.1, 4.0]）只作用于每段蒙太奇的**第一段动画序列（攻击序列）**；已缓存下一步攻击输入时 `NotifyAttackInput` 调用 `RefreshPlayRate` → `Montage_SetPlayRate` 切到该倍率，并按新倍率重排衔接/整段结束计时器（`ComputeRealTimeRemaining / ComputeRealTimeToMontageEnd` 折算真实时间）；没有缓存输入时按完整比例 1.0 播放；攻击序列结束进入收招序列（`HandleAttackPhaseEnded`）恢复 1.0 倍率播放收招（收招不受该倍率影响）。纯逻辑 `ResolveAttackPlayRate` 可测。
- 纯逻辑 `ComputeBufferTiming / IsPositionInBufferWindow / ComputeAttackPhaseDuration / GetNextSegmentIndex / ResolveAttackPlayRate / ComputeRealTimeRemaining / ComputeRealTimeToMontageEnd` 有自动化测试。
- 移动输入忽略收招：GA 激活期间每 0.02s 轮询移动输入（`GetLastMovementInputVector` 非零）；攻击序列期间检测到移动输入且未缓存下一段攻击 → 攻击序列播完后不进入收招序列，以 `CancelBlendOutTime` 混出结束连段（日志“移动输入忽略收招”）；若已在收招序列中检测到移动输入 → 立即结束连段取消收招。缓存攻击输入优先于移动输入（`ShouldSkipRecoveryByMoveInput` 纯逻辑可测）。
- 非攻击序列按攻击键：收招序列中（`IsInRecoveryPhase(位置, 攻击段时长, bRecoveryPhase)` 为真）调用 `NotifyAttackInput()` 不再忽略，而是 `RestartFromFirstSegment`：停当前段蒙太奇（`ComboTransitionBlendTime` 混出）并在同一 GA 内 `BeginSegment(0)` 混入第 1 段（L1）重新开始新一轮循环（任意段收招都回到 L1）；GA 未激活（待机/移动等）时左键由角色输入层直接激活 GA 从 L1 起手。
- 接入：`UZCCharacterDataAsset` 新增 `NormalAttack`（`FZCNormalAttackComboData`：4 段 `FZCNormalAttackSegmentData`（Montage + 缓存起止比例 + 攻击序列播放倍率）+ `ComboTransitionBlendTime` + `CancelBlendOutTime`，默认指向 `AMT_NormalAttack_End_1~4`），`ApplyCharacterData` 整段覆盖 GA 的 `Segments`/混合时长；玩家 `DefaultAbilities` 移除旧 `UZCComboAttackAbility`，加入 `GA_Anbi_NormalAttack`；`Input_AttackStarted`：有激活中的连段 GA 时把左键交给 `NotifyAttackInput()`，否则激活 `GA_Anbi_NormalAttack`；旧连招组件/技能类保留兼容与既有测试。
- 暂未接入命中判定（攻击伤害/失衡/重击等后续接入）。
- 测试：`ZCAnbiComboAutomationTests.cpp`（`ZC.AnbiCombo.Defaults / BufferRules / DataAssetApply`），全量 46 条通过。
- **完美普攻变招（2026-12-24）**：新增两个继承 `UGA_Anbi_NormalAttack` 的单段 GA：
  - `UGA_Anbi_L3_Perfect`：默认播放 `AMT_NormalAttack_End_3`；`PerfectInputWindow=0.5s`（GA 属性 + `UZCCharacterDataAsset::NormalAttack.PerfectInputWindow` 均可调）。攻击序列最后 `PerfectInputWindow` 秒内（`IsInPerfectInputWindow` 纯逻辑，带浮点容差）按攻击键 → 不触发正常普攻 L4，走 `AdvanceToNextSegment` 覆盖 `HandOffToAbility(GA_Anbi_L4_Perfect, 0)`；未到衔接点先缓存完美输入（`bBufferedPerfectInput`）。非完美窗口内按普通缓存窗口输入 → `HandOffToAbility(GA_Anbi_NormalAttack, 3)` 接正常 L4；收招期按攻击键 → `HandOffToAbility(GA_Anbi_NormalAttack, 0)` 回 L1。
  - `UGA_Anbi_L4_Perfect`：默认播放 `AMT_NormalAttack_End_Perfect_4`；缓存窗口内输入 / 收招输入 → `HandOffToAbility(GA_Anbi_NormalAttack, 0)` 接回普攻 L1；无输入完整播完结束。
  - 数据资产：`FZCNormalAttackComboData` 新增 `TArray<FZCPerfectAttackSegmentData> PerfectSegments`（[0]=L3_Perfect 默认 `AMT_NormalAttack_End_3`，[1]=L4_Perfect 默认 `AMT_NormalAttack_End_Perfect_4`；字段包含蒙太奇/攻击片段起止/缓存窗口比例/攻击倍率，含义同普攻段）与 `PerfectInputWindow=0.5`；用户草稿中重复的 `Segments` 字段、`Prefect` 拼写及缺失的 `GENERATED_BODY()` 已修正。
  - 接入：`UGA_Anbi_NormalAttack` 推进到 L3（下一段索引 2）时若 `L3PerfectAbilityClass`（默认 `GA_Anbi_L3_Perfect`）已授予 → 结束当前 GA 并下一帧在目标实例写入 `PendingStartSegmentIndex` 激活（`HandOffToAbility / RequestActivateAbilityAtSegment`，等 `State.Attacking` 等 OwnedTags 移除后激活；未授予则回退内部 L3 段）。`AZCPlayerCharacter::DefaultAbilities` 新增授予两完美 GA；`FindActiveAttack` 对子类同样生效，输入仍由角色层转发。
  - GA 跨切：`StopActiveMontage(ComboTransitionBlendTime)` 混出 → `EndAbility`（日志“衔接变招切换”）→ 下一帧目标 GA 以同混合时长混入；`BeginSegment` 已虚拟化，`AdvanceToNextSegment / RestartFromFirstSegment` 虚拟供子类覆盖。
  - 测试新增 `ZCAnbiPerfectComboAutomationTests.cpp`（`ZC.AnbiPerfectCombo.Defaults / WindowRules / DataAssetApply`），全量 49 条通过。
- **普攻分支技（2026-12-24）**：右键释放，一个技能两种形态按能量分流：
  - `UGA_Anbi_Branch_Normal`（能量不足；默认蒙太奇 `AMT_Skill_Normal`，合并序列 1.0s 前为攻击片段、之后为收招，`AttackPhaseEndTime=1.0s` 可调）
  - `UGA_Anbi_Skill`（能量足够；默认蒙太奇 `AMT_Skill_Perfect`，含攻击序列+收招序列；`ActivateAbility` 二重校验能量并消耗 `EnergyCost`）
  - 两者继承新增基类 `UGA_Anbi_BranchSkillAbility : UGA_Anbi_NormalAttack`（单段配置复用普攻段全部参数：起止时间/缓存窗口/倍率/混合；OwnedTags 含 `State.Attacking + State.SpecialAttacking`，BlockedTags 增 `State.Hit / State.Dodging`）。无后续输入 → 完整播完蒙太奇；后续普攻输入（攻击片段内缓存 → 衔接点，或收招中按左键）→ 忽略/打断收招并切回 `GA_Anbi_NormalAttack` 第 1 段；移动输入 → 攻击片段末尾或收招中取消收招结束技能，交还移动。
  - 释放时机：`UGA_Anbi_NormalAttack::RequestBranchSkill` 静态入口——右键不进入普攻输入缓存：当前有普攻类 GA 且仍处于攻击序列 → 忽略本次右键（`IsBranchSkillInputTimingValid(true, false)==false`，不排队不缓存，需等攻击序列结束后再按）；处于普攻收招（攻击序列已结束）→ `HandOffToAbility` 立即打断收招切换；未处于普攻类 GA（待机/移动等）→ `TryActivateAbilityByClassSafe` 直接释放；分支技进行中再次右键忽略。
  - 配置：`UZCCharacterDataAsset::BranchSkill`（`FZCSkillBranchData`：`EnergyCost=40`、`BranchNormalSegment`、`PerfectSkillSegment`、`TransitionBlendTime=0.10`、`CancelBlendOutTime=0.10`）；输入新增 `BranchSkillAction` 绑定鼠标右键 `Input_BranchSkillStarted`（按能量选形态调用 `RequestBranchSkill`）；玩家 `DefaultAbilities` 新增授予两分支技 GA。命中判定/伤害暂未接入。
  - 测试新增 `ZCAnbiBranchSkillAutomationTests.cpp`（`ZC.AnbiBranchSkill.Defaults / Rules / DataAssetApply`），全量 52 条通过。
- **L3→L4 变招技能 GA_Anbi_L4_Skill（2026-12-24）**：分支技 GA 的变体（继承 `UGA_Anbi_BranchSkillAbility`，右键触发但只在 L3 阶段生效）：
  - 触发：普攻 L3 阶段（`GA_Anbi_L3_Perfect` 的 `IsL3AttackStage()` 恒 true，或普通 GA 内部索引 2）攻击序列的输入缓存窗口内按右键 → `UGA_Anbi_NormalAttack::RequestL4SkillFromL3()` 记录 `bPendingL4SkillRequest`（不打断 L3 攻击序列；过早/窗口外忽略；`CanRequestL4Skill` 纯逻辑）；到 L3 衔接点（`AdvanceToNextSegment`，含 L3_Perfect 重写；`HandleTransitionTimeReached` 有请求即推进）→ `HandOffToAbility(GA_Anbi_L4_Skill, 0)`；右键优先于已缓存的左键输入（不触发正常 L4 / L4_Perfect）。
  - 形态（`UGA_Anbi_L4_Skill::ActivateAbility` 按激活时能量）：能量不足（< `BranchSkill.EnergyCost=40`）→ `AMT_NormalAttack_3toNormalSkill`（合并序列：0~0.5s 攻击片段、之后收招，`AttackPhaseEndTime=0.5`）；能量足够 → `AMT_NormalAttack_3toPerfectSkill`（独立攻击序列 1.333s + 收招序列，`AttackPhaseEndTime=0` 自动取第一段动画结束）并消耗 `EnergyCost`（激活成功后扣）。
  - 后续输入继承分支技单段规则：攻击片段内按左键缓存 → 攻击序列播完改触发 `GA_Anbi_L4_Perfect`（覆盖 `AdvanceToNextSegment`）；无输入完整播完；移动输入跳过/取消收招；收招中按左键回普通 L1；收招中右键走分支技规则重选形态再次触发技能。
  - 配置：`FZCSkillBranchData` 新增 `L4SkillNormalSegment`、`L4SkillPerfectSegment`（默认对应两蒙太奇）；玩家 `DefaultAbilities` 新增授予 `GA_Anbi_L4_Skill`。
  - 测试新增 `ZCAnbiL4SkillAutomationTests.cpp`（`ZC.AnbiL4Skill.Defaults / Rules / DataAssetApply`），全量 55 条通过。
- **冲刺攻击 / 闪避反击与终结技（2026-12-25）**：
  - 新标签 `State.Running`：`UZCAnimInstance` 在 `bShouldRun` 切换时对 ASC 增删 loose tag，供输入层判定冲刺攻击（不引入 ZC_Characters → ZC_Animation 反向依赖）。
  - `UGA_Anbi_RushAttack : UGA_Anbi_NormalAttack`（单段，默认 `AMT_RushAttack`，`AttackPhaseEndTime=1.0s`——单条动画序列前 1s 为攻击片段、之后为收招）：闪避反击窗口内左键（槽位 DodgeCounter，成功激活后 `ConsumeDodgeCounterWindow`）或 Run 状态（`State.Running`）下非攻击状态第一次左键（槽位 DashAttack）触发；攻击片段内缓存左键 → 攻击片段末尾忽略收招切回 `GA_Anbi_NormalAttack` 第 2 段 L2（索引 1，`AdvanceToNextSegment` 重写）；收招左键同样切回 L2（`RestartFromFirstSegment` 重写；`GetFollowUpStartSegmentIndex()=1`）；攻击期间忽略移动输入：`UGA_Anbi_RushAttack` 起手挂松标签 `State.RushAttacking`（Enter 首个攻击片段），`UZCAnimInstance` 检测到该标签时完全忽略移动输入（强制 bIsMoving/bShouldRun/bIsRunning/bPlayRunEnd/bPlayTurnBack 清零并移除 State.Running、跳过朝向跟随，避免 Run 状态机与根运动冲突），动作/位移交给 AMT_RushAttack 根运动；`HandleAttackPhaseEnded` 移除该标签并统一进入收招（不因移动输入跳过收招）；`HandleMoveInputPoll` 在攻击片段内直接忽略移动输入，仅收招阶段检测到移动输入才立即取消剩余收招并结束技能；EndAbility 记录实际根位移（日志 `实际根位移 = xxx cm`）。移动输入跳过/取消收招、取消链继承基类。配置 `UZCCharacterDataAsset::RushAttack`（`FZCRushAttackData::RushSegment`，混合时长取 `NormalAttack`）。蒙太奇混入时长：`RootMotionFromEverything` 下混入期间根运动按混合权重缩放，而 `AMT_RushAttack` 约 90% 前冲位移集中在前 0.35s（523cm 总位移中 0~0.33s 已 475cm），沿用普攻 0.3s 段间混合会吞掉约 1/3 位移（实测 516→354cm）。因此 `UGA_Anbi_NormalAttack` 新增 `virtual GetMontageBlendInTime()`（默认 `ComboTransitionBlendTime`），`UGA_Anbi_RushAttack` 重写为独立 `RushBlendInTime`（默认 0，取自 `FZCRushAttackData::BlendInTime` 默认 0；调大过渡更柔但会削减前冲距离）。纯逻辑 `IsRushAttackSlot`。闪避反击触发与去叠加：`UZCCombatComponent` 新增 `OpenDodgeCounterWindow(Duration)` / `CloseDodgeCounterWindow()`；`UZCDodgeAbility` 起手无条件开启 `State.DodgeCounterWindow` 输入缓存窗口（`Dodge.DodgeCounterInputWindow` 默认 0.55s，覆盖后闪全程；无论是否挡下攻击/是否完美闪避，按下闪避后窗口内按左键即选 `DodgeCounter` 槽位激活本 GA，成功激活后消耗窗口）；完美闪避命中时 `NotifyAttackDodgedByIFrame` 改按 `Combat.DodgeCounterWindowDuration`（1.2s）重开/延长；受击 `HandleHitReceived` 调 `CloseDodgeCounterWindow`。`UGA_Anbi_RushAttack::ActivateAbility` 成功后 `StopActiveDodgeAbility()`：若闪避技能仍激活（普通闪避输入窗口内/完美闪避后立即反击），调 `UZCDodgeAbility::StopForDodgeCounter()` 以 0 混出立即停闪避蒙太奇并清 `State.Invincible`/`State.PerfectDodgeWindow`/计时器，避免闪避残余根运动叠加并污染 `AMT_RushAttack` 前冲（混入 0 完整提取根位移）。
  - `UGA_Anbi_Ultimate : UZCGameplayAbility`（R 键，`Input_UltimateStarted` 改为激活本类替换旧 `UZCUltimateAbility`）：队伍共享喧嚣值（当前上场角色属性 Decibel，换人由 TeamSubsystem 搬运）满值 `IsUltimateReady` 才可释放，释放即 `ConsumeUltimateCharge` 清空全部；`ActivationBlockedTags` 仅 Dead / Ultimating（可打断受击硬直/闪避/招击/连招/连携/特殊技/分支/变招/支援等一切状态）；起手 `ASC->CancelAllAbilities(this)` + `ComboComponent->CancelCombo()` + 清理 State.Hit/闪避反击/完美闪避/连携/支援窗口 + `CloseChainAttackWindow/CloseAssistFollowUpWindow` + `StopAllMontages`；随后挂 `State.Invincible` 整段无敌（结束清理），OwnedTag `State.Ultimating`；播放蒙太奇 `AMT_UltimateAttack`（`Ultimate_00` 2.9s + `Ultimate_01_End` 2.0s，总 4.9s），`HitDelay=1.4s` 调 `PerformMeleeAttack`（×6.0 / 失衡×3.0 / 重击）。AssetTags 仅 `Ability.Ultimate + Ability.Slot.Ultimate`（不含 State.Attacking）。配置 `FZCUltimateConfig::UltimateMontage` 新增默认 `AMT_UltimateAttack`（旧 `UltimateAnimation` 保留兼容），`UZCCharacterDataAsset::Ultimate` 下发；纯逻辑 `CanTriggerIgnoreOtherStates`。
  - 玩家 `DefaultAbilities` 新增授予 `GA_Anbi_RushAttack`、`GA_Anbi_Ultimate`（移除旧 `UZCUltimateAbility` 授予）；测试更新旧终结技授予断言并新增 `ZCAnbiRushUltimateAutomationTests.cpp`（`ZC.AnbiRushUlt.Defaults / Rules / DataAssetApply`），全量 58 条通过。




- **角色受击 GA 与无敌规则（2026-12-25，测试 61/61）**：
  - 新标签 `Ability.HitReaction`；`UZCHitReactionAbility : UZCGameplayAbility`（Abstract/Blueprintable）：AssetTags `Ability.HitReaction`，OwnedTags `State.Hit`（受击硬直，GA 存续期间持有），BlockedTags `State.Dead` / `State.Invincible`；激活成功先 `CancelAllAbilities(this)` 打断其他技能，再以 `Montage_PlayWithBlendSettings(HitMontage, 混入=0, PlayRate, bStopAllMontages=true)` 独占播放受击蒙太奇，时长（蒙太奇长度 / PlayRate）到点 EndAbility 自动移除 `State.Hit`。混入默认 0 保留受击蒙太奇自带根位移（H_Back +201 / H_Front -203 / L_Back +104 / L_Front -104 cm），受击 GA 接管时不再叠加旧 `LaunchCharacter` 击退。
  - 四个子类：`UGA_Anbi_Hit_H_Back / UGA_Anbi_Hit_H_Front / UGA_Anbi_Hit_L_Back / UGA_Anbi_Hit_L_Front`，默认蒙太奇 `AMT_Hit_H_Back / AMT_Hit_H_Front / AMT_Hit_L_Back / AMT_Hit_L_Front`（H 2.233s，L 1.067s），均加入玩家 `DefaultAbilities`。
  - 选择规则（纯逻辑 `UZCHitReactionAbility::IsHitFromBack / SelectHitReactionAbilityClass`）：重/轻取 `FZCDamageInfo.bHeavyAttack`；背/正取 `HitDirection`（攻击者→受击者）与受击者朝向点积 > 0 → 背后受击 `Hit_*_Back`，否则正面 `Hit_*_Front`（零向量按正面）。
  - 路由：`AZCBaseCharacter::HandleHitReceived` 先检查 Dead/Invincible，再按规则选受击 GA 并 `TryActivateAbilityByClassSafe`；已授予且激活成功 → 受击 GA 接管（不走旧 loose `State.Hit` + `HitReactMontage` + 击退兜底）；敌人未授予受击 GA → 保留旧兜底。`AZCPlayerCharacter::HandleHitReceived` 先无敌兜底 return，再 `ASC->CancelAllAbilities(nullptr)` + `ComboComponent->CancelCombo()` + 关闭连携/支援追击/闪避反击窗口，然后走基类路由 —— **非无敌状态受击可打断一切技能**。
  - 无敌规则（用户确认旧无敌全部保留）：新增强制无敌只给 **完美技能形态** 与 **终结技** —— `UGA_Anbi_BranchSkillAbility` 新增 `bInvincibleDuringPerfectSkill=true`（经 `FZCSkillBranchData::bInvincibleDuringPerfectSkill` 下发），激活成功且 `IsPerfectSkillForm()`（`GA_Anbi_Skill`、`GA_Anbi_L4_Skill` 完美形态）挂 `State.Invincible`、`EndAbility` 清理；`GA_Anbi_Ultimate` 原有整段无敌保留；闪避无敌帧（`Dodge.IFrameDuration`）、旧 E 强化特殊技 0.8s 无敌、连携技整段无敌保持不变。受击 GA BlockedTags 含 `State.Invincible` + 玩家受击回调 `State.Invincible` 兜底 return，保证这些无敌状态不受受击影响。
  - 动作/输入：`UGA_Anbi_NormalAttack`（覆盖所有派生普攻/变招/分支/冲刺 GA）BlockedTags 新增 `State.Hit`；`UZCAnimInstance` 对 `State.Hit` 与 `State.RushAttacking` 一样强制忽略移动输入，并把 `State.Hit` 加入 `bIsActionLocked`；`AZCPlayerCharacter::Input_Move` 在 `State.Hit` 期间忽略移动输入（受击位移只由蒙太奇根运动提供）。
  - 数据资产：`FZCHitReactionData` 新增 4 蒙太奇 + `HitReactionPlayRate=1.0` / `HitReactionBlendInTime=0.0` / `HitReactionBlendOutTime=0.1`；旧 `HitReactMontage / HitStunDuration / KnockbackStrength` 保留给敌人/未授予受击 GA 的兜底。测试新增 `ZCAnbiHitReactionAutomationTests.cpp`（`ZC.AnbiHitReaction.Defaults / Rules / DataAssetApply`），全量 61/61 通过。
- **受击结束误播 Walk_Start 修复（2026-12-25）**：`UZCAnimInstance` 在 `State.Hit`/`State.RushAttacking` 忽略移动输入分支中曾把松手宽限计时 `InputReleaseTimer` 清 0；标签移除后即使无输入，下一帧也会满足 `InputReleaseTimer(0) < InputReleaseGrace(0.12)`，被判为“刚松手仍在宽限”，`bIsMoving` 假真 0.12s 并触发 `Walk_Start` 起步动画（表现为受击播完又弹一小段才回 Idle）。修复：该分支将 `InputReleaseTimer` 直接置为 `InputReleaseGrace`（无输入移除标签后立即 `bIsMoving=false`；有输入则 `bHasInputNow` 会清零并正常起步）。同时修复冲刺攻击结束时同类问题。测试 60/60（此前的 61 为含旧 E 特殊技测试时）。
- **清理旧 E 特殊技（2026-12-25）**：按确认删除旧阶段四的 `UZCSpecialAttackAbility`（`ZCSpecialAttackAbility.h/.cpp`）、`FZCSpecialAttackConfig` 配置段及 `UZCCharacterDataAsset::SpecialAttack`、标签 `Ability.SpecialAttack` 与 `Ability.Slot.Special`、纯逻辑 `ZCCanUseEnhancedSpecial`；玩家 `DefaultAbilities` 不再授予该技能，移除 `SpecialAction`（IA_Special）/ E 键映射 / `Input_SpecialStarted` 绑定，**E 键空出**；同步清理测试引用（删除 `ZC.Combat.SpecialAttack.Config`，现全量 60/60）。特殊技统一由鼠标右键分支技（`GA_Anbi_Branch_Normal` / `GA_Anbi_Skill` / `GA_Anbi_L4_Skill`）承担；`State.SpecialAttacking` 仍被分支技使用保留。


- **换人键改为 Q/E + 换人表现编排 + 前摇闪避规则（2026-12-26，测试 61/61）**：
  - **换人键位**：`Q` = 逆序换人（上一名，`Input_TeamSwitchPrev` → `SwitchPrevious`），`E` = 顺序换人（下一名，`Input_TeamSwitchNext` → `SwitchNext`）；`Tab` 保留为顺切别名，`1/2/3` 直选槽位不变；原 `Q` 单角色弹刀（`ParryAction`）不再绑定按键（输入资产与绑定代码保留，待换人弹刀新 GA 接入）。
  - **普通换人表现**（`UZCTeamSubsystem::SwitchTo(TargetIndex, bReverseOrder)`）：新角色（替换角色）落在被替换角色的后侧 —— `Q`（逆序）左后方、`E`（顺序）右后方（`ComputeSwitchEntryOffset` 局部空间 `(-Back, ∓Side)`，`SwitchInBackOffset=150` / `SwitchInSideOffset=120` 可调），朝向与被替换角色一致，播放**入场蒙太奇** `AMT_SwitchIn_Normal`（1.7667s，`Montage_PlayWithBlendSettings`，`PlaySwitchInAnimation`）；被替换角色不位移，原地播放**退场蒙太奇** `AMT_SwitchOut_Normal`（0.9333s，`Montage_PlayWithBlendSettings`，`AZCPlayerCharacter::BeginSwitchOutExit`）：退场期间保持显示、关闭碰撞、无敌（`State.Invincible`）、停用移动，蒙太奇播完自动隐藏并休眠（`FinishSwitchOutExit → SetTeamDormant(true)`）；因此被替换角色恰好位于新角色的另一侧前方（`Q` 右前方 / `E` 左前方）。若退场动画未播完就被换回场上（快速反复换人），`SetTeamDormant(false)` 先 `CancelSwitchOutExit` 清计时/无敌/退场蒙太奇。
  - **镜头**（已由独立相机系统接管，见下方 2026-12-27 小节）：`UZCTeamSubsystem` 不再直接操作 ViewTarget；`Possess` 前后保存并恢复 `ControlRotation`（Possess 会把俯仰归零），换人广播 `OnTeamSwitched` 后由 `UZCCameraSubsystem` 通知相机导演按时间轴从旧角色缓动到新角色；`UZCCameraSubsystem::bObserveSwitchAnimations=true` 可切回“换人不动相机”的观察模式。
  - **换人动画配置（`FZCCharacterSwitchData`，随 `ApplyCharacterData` 下发）**：`SwitchInNormalMontage`（默认 `AMT_SwitchIn_Normal`）、`SwitchOutNormalMontage`（默认 `AMT_SwitchOut_Normal`）、`AssistParryAnimation`（换人弹刀仍为序列动态蒙太奇）；对应可调参数：`SwitchInPlayRate=1.0`、`SwitchInBlendInTime=0.06`、`SwitchInBlendOutTime=0.2`、`SwitchOutPlayRate=1.0`、`SwitchOutBlendInTime=0.06`、`SwitchOutBlendOutTime=0.2`、`SwitchOutFallbackDuration=0.9333`（退场蒙太奇缺失时兜底时长）。退场时长 = `SwitchOutNormalMontage.GetPlayLength() / SwitchOutPlayRate`。
  - **敌人攻击前摇改 0.4s**：`AZCBaseEnemy::WindupTime` 默认 0.4s（原 0.7s）。
  - **前摇闪避规则**：敌人 0.4s 前摇预警（`State.EnemyWindup`）期间按下闪避键即算闪避成功 —— `UZCDodgeAbility` 起手时扫描所有带 `State.EnemyWindup` 的攻击者并调其 `UZCCombatComponent::RegisterDodgeDuringWindup(Avatar)`；攻击接触点确认 `ResolveDefensedHit` 读取并消费该登记（`ClassifyDefenseOutcome` 新增 `bWindupDodgeSuccess` 参数，优先级保持 死亡 > 招架 > 闪避（无敌帧 / 前摇闪避成功）> 命中），无论此刻无敌帧是否已结束都按闪避成功结算，并以 `bGuaranteedPerfect=true` 调 `NotifyAttackDodgedByIFrame` 走完美闪避（消耗完美窗口、按 `DodgeCounterWindowDuration=1.2s` 开/延长闪避反击窗口、广播 `OnPerfectDodge`）。登记在前摇取消 / 新前摇开始 / 接触确认（含落空）后清理；配置 `FZCDodgeAbilityConfig::bGuaranteeDodgeDuringEnemyWindup=true`。
  - 测试：`ZC.AI.EnemyWindupDefaults`（0.4s）、`ZC.Defense.Classification` / `ZC.Defense.AbilityConfig`（前摇闪避优先级与开关）、`ZC.Team.SwitchChoreography`（Q/E 入场偏移与相对位置）、`ZC.Team.AssistConfig`（入场/退场蒙太奇与播放参数）、`ZC.CharacterData.Defaults`（换人蒙太奇/参数与闪避开关），全量 61/61 通过。

**独立战斗相机系统（ZC_Presentation，2026-12-27，测试 63/63）：**

参考「ZZZ 战斗相机系统」设计：镜头从角色 SpringArm 中拆出，由独立相机导演统一计算 POV，拆分为 7 个子项：跟随目标、观察目标、战斗偏移、旋转、FOV、碰撞遮挡、特殊动作镜头控制。

- **模块与依赖**：`ZC_Presentation` 新增依赖 `ZC_Combat` + `ZC_Characters`（单向 Core ← Combat ← Characters ← Presentation，无循环），日志新增 `LogZCPresentation`。
- **`ZCCombatCameraTypes.h`**：`FZCCameraFollowConfig`（P1 主机位：环绕距离 `OrbitDistance=600cm` / 默认俯仰 `DefaultPitch=-45°`（正后方 45° 俯视）/ 支点高度 `PivotHeightOffset=0` / 跟随速度 `FollowSpeed=10` / 旋转速度 `RotationSpeed=12` / `BaseFOV=75` / `FOVInterpSpeed=6` / 俯仰 `MinPitch=-89`、`MaxPitch=30` / 敌人焦点权重 `EnemyLookBaseWeight=0.25`、最大距离 `EnemyLookMaxDistance=900`、前摇优先级加分 `EnemyWindupPriorityBonus=250` / 碰撞开关与半径 `CameraCollisionRadius=16`）；`FZCCameraSwitchConfig`（`bEnableSwitchTransition=true` / 先保持旧目标 `HoldOldTargetDelay=0s`（按下换人键立即切 B 主机位）/ 总时长 `TransitionDuration=0.45s` / 过渡跟随速度 `SwitchFollowSpeed=6.5` / 过渡旋转速度 `SwitchRotationSpeed=8` / 过渡 FOV `SwitchFOV=75`（与 BaseFOV 相同，P1 普通换人 FOV 不变））；`FZCCameraShakeParams`（位置/旋转振幅、时长、频率）；`EZCCameraSwitchPhase`。纯逻辑 `ZCCameraMath`：指数平滑 `1 - e^(-k·Δt)`、`RInterpTo` 旋转平滑、`ComputeOrbitRotation`（Yaw=控制旋转 Yaw；Pitch=控制旋转 Pitch + DefaultPitch 再夹到 `[MinPitch, MaxPitch]`；Roll=0）、球面环绕位置 `Pivot - OrbitRotation.Vector() * OrbitDistance`、注视旋转、敌人焦点权重（无敌人/超距 0，近高远低，最远保留 50%）、混合注视点、换人阶段与 FOV 分段、多正弦衰减震动偏移。
- **`AZCCombatCameraDirector`**（`AActor`，`UCameraComponent` 为根组件、`bFindCameraComponentWhenViewTarget=true`）：每帧计算——保持/解析跟随目标（`ResolveFollowTarget`：`FollowTarget` → 小队 `GetActiveMember()` → 玩家 Pawn）；鼠标 `ControlRotation` 经 `ComputeOrbitRotation` 得到环绕角（默认正后方 45° 俯视，鼠标俯仰叠加，可拉到正上方俯视）；支点 + 敌人焦点（每 0.12s 扫描非玩家/非小队 `AZCBaseCharacter`，前摇中优先、失衡次之、按距离计分，权重随距离平滑）；期望环绕位置 → 位置指数平滑 → 碰撞球扫掠（`ECC_Camera`，忽略自己/小队/焦点敌人，命中则拉回 `Hit.Location`）→ 注视旋转 `RInterpTo`；`FOV` `FInterpTo`；叠加镜头震动并应用到 `CameraComponent`。`BeginTeamSwitch(From, To)` 驱动换人镜头：`HoldOldTargetDelay=0` 时按下换人键立即把跟随目标换成 B 主机位，位置按 `SwitchFollowSpeed` 平滑到 B 的 600cm 环绕点，环绕角沿用当前 `ControlRotation`（继承 A 时刻的视角，例如正上方俯视换人后仍是正上方俯视）；`InitializeCameraPOV` 从原相机 POV 起步避免首帧跳变；`AddShake` 可叠加（上限 8）。
- **`UZCCameraSubsystem`**（`UWorldSubsystem`，仅 Game/PIE 世界）：`OnWorldBeginPlay` 生成相机导演并从当前 `PlayerCameraManager` POV 初始化，**关闭 `PlayerController->bAutoManageActiveCameraTarget` 并把 ViewTarget 切到相机导演**（换人 `Possess`/`UnPossess` 不再改 ViewTarget，避免之前 `OnUnPossess → SetViewTarget(this)` 导致视角卡在角色身体中间的问题）；监听 `UZCTeamSubsystem::OnTeamSwitched` → `CameraDirector->BeginTeamSwitch`（`bObserveSwitchAnimations=true` 时保持相机不动用于观察动画）；绑定当前上场角色 `UZCCombatComponent` 的 `OnParrySuccess`/`OnPerfectDodge` → `ParryShake(5cm,1°,0.22s,24Hz)` / `PerfectDodgeShake(2cm,0.35°,0.14s,18Hz)`；`PlayCameraShake` 供其他表现调用。
- **接入**：`UZCTeamSubsystem` 移除 `bFollowIncomingWithCamera` / `SwitchCameraBlendTime` 与 ViewTarget 逻辑，仅保留换人前 `ControlRotation` 保存/恢复（Possess 会把俯仰归零）；角色原有的 `CameraBoom/FollowCamera` 旧相机组件已移除（2026-12-29），改为 5 个相机参考组件（见下方）。
- **测试**：`ZCCameraAutomationTests.cpp`（`ZC.Camera.Math`：平滑/环绕/注视/权重/换人阶段与 FOV/震动；`ZC.Camera.Defaults`：导演参数对齐参考区间、子系统默认观察模式 false、弹刀震动强于完美闪避），全量 63/63 通过。

**相机内容补充 · P1 普通换人（2026-12-27）：**

- **主机位（A / B 通用）**：相机位于角色正后方 45° 俯视（`DefaultPitch=-45°`）、距离 600cm（`OrbitDistance=600`）；鼠标移动改变 `ControlRotation`（Yaw + Pitch），相机绕角色做**球面环绕**，相对角色距离恒为 600cm；俯仰下限 `-89°` 允许把视角拉到角色正上方俯视。位置 = `Pivot - OrbitRotation.Vector() * 600`，朝向 = 看向 `Pivot`（与敌人焦点按权重混合）。
- **按下换人键后的相机**：`OnTeamSwitched` 先于动画广播 → `UZCCameraSubsystem::HandleTeamSwitched` → `BeginTeamSwitch(A, B)`；`HoldOldTargetDelay=0` 使跟随目标立即切到 B 的主机位，位置按 `SwitchFollowSpeed=6.5` 平滑到 B 的 600cm 环绕点（0.45s 过渡），FOV 保持 75 不变。**视角继承**：`UZCTeamSubsystem::SwitchTo` 在 `Possess` 前后保存/恢复 `ControlRotation`，相机导演用同一个 `ControlRotation + DefaultPitch` 计算 B 的环绕角 —— 换人前鼠标把视角从正后方 45° 拉到正上方，换人后 B 的主机位仍是正上方俯视（Yaw、Pitch 均继承）。
- **换人表现顺序（A 退场与 B 入场同步）**：
  - `AZCPlayerCharacter::PrepareSwitchOutStandby()`：A 取消动作后进入待退场（保持显示站定、关闭碰撞、无敌 `State.Invincible`、停用移动、暂不播退场蒙太奇）。
  - `SwitchTo` 普通换人分支：`Incoming->PlaySwitchInAnimation(false)` 播放 B 入场蒙太奇 `AMT_SwitchIn_Normal`（1.7667s），同一帧紧接着 `Outgoing->BeginSwitchOutExit()` 播放 A 退场蒙太奇 `AMT_SwitchOut_Normal`（0.9333s，根运动位移约 454cm），两者同步开始；A 播完自动隐藏休眠（B 入场剩余时间继续播）。
  - 退场中/待退场若被换回场上则 `CancelSwitchOutExit()` 清计时、无敌、退场蒙太奇，并恢复 `MOVE_Walking`。`ScheduleSwitchOutExit(Delay)` 仍保留为可选延迟调度工具（默认流程不再延迟等待）。
  - 换人弹刀（`bAssistParry`）保持 A 立即退场、B 播 `Parry_H` 弹刀动画并开启招架窗口，后续新弹刀 GA 接入再调整。
- 测试更新 `ZC.Camera.Math`（默认俯仰 -45°、正后方 45°/600cm 位置、任意视角距离恒定 600cm、正上方俯视继承、换人立即切 B 阶段）与 `ZC.Camera.Defaults`（OrbitDistance=600 / DefaultPitch=-45 / HoldOldTargetDelay=0 / SwitchFOV=BaseFOV），全量 63/63。
- **测试期简化镜头（`AZCCombatCameraDirector::bEnableExtraCameraEffects` 默认 `false`）**：关闭全部额外镜头动作 —— FOV 推拉/过渡（恒定 `BaseFOV`）、镜头震动、敌人焦点构图（观察点恒为角色支点）、镜头碰撞缩进（不做球扫掠拉回）、位置/旋转缓动（严格落在 600cm 球面环绕点）；仅保留主机位环绕 + 鼠标视角 + 换人视角继承。调通基础表现后把该开关设为 `true` 即恢复全部效果。
- **换人入场可被移动输入即时打断 + 继承旧角色移动档位**：入场蒙太奇 `AMT_SwitchIn_Normal` 在 DefaultSlot 上以满权重覆盖移动状态机（RootMotionFromEverything 下根运动取自蒙太奇），所以换人后按住方向键要等 1.77s 入场播完才恢复移动。修复：`Input_Move` 收到非零移动值且 `ActiveSwitchMontage` 正在播时立即调用 `AZCPlayerCharacter::InterruptSwitchInAnimationForMove()` —— 以 `SwitchInMoveCancelBlendTime`（`FZCCharacterSwitchData`，默认 **0.08s**）`Montage_Stop` 短混出停掉入场蒙太奇并清空引用，不清速度（根运动平滑交接给 Walk/Run），角色马上进入移动；不按方向键则入场完整播完（1.77s）并带根运动进场。攻击/分支技仍走 0 秒硬停的 `StopSwitchInAnimationImmediately()`。**移动档位继承**：`ZC_Characters` 新增依赖 `ZC_Animation`；`UZCAnimInstance::QueueInheritedLocomotionState(bool bWasRunning)` 记录待继承档位（窗口 `InheritedLocomotionWindow=1.0s`，清掉上一轮起刹/折返/输入宽限残留）；`SwitchTo` 在下场前读取 `Outgoing->IsRunningLocomotion()`（`bShouldRun`，兜底 ASC `State.Running`），上场并 `SetTeamDormant(false)` 后调 `Incoming->InheritLocomotionState(bWasRunning)`。新角色在窗口内真正开始移动时应用：A 当时在跑（`bShouldRun=true`）→ B 直接置 `bShouldRun=true`、`MoveHoldTime=WalkToRunDelay`，立刻进入奔跑档（`State.Running` 同步）；A 当时在走 → B 以 `bShouldRun=false`、`MoveHoldTime=0` 正常 Walk 起步（2s 后再按规则转跑）。**奔跑继承跳过 Walk_Start**：`UZCAnimInstance` 起步上升沿原先无条件置 `bPlayWalkStart=true`（1.17s），AnimBP 会先停在 WalkStart 状态播完起步段再进 Run，表现为“走了才跑”；现改为上升沿时若 `bShouldRun` 已为 true（继承奔跑）则 `bPlayWalkStart=false、WalkStartTimer=0`，直接由 AnimBP Idle→Run 过渡起跑。无头实测（模拟 A 进入奔跑档后换人）：B 继承后 `起步=0 奔跑=1`，速度从 804 → 883 cm/s（Run 根运动速度），不再经过 Walk_Start。
- **换人视角自然过渡（简化模式新增）**：原先简化模式下换人当帧硬切到 B 主机位；现在 `AZCCombatCameraDirector::BeginTeamSwitch` 捕获换人瞬间的相机 POV 作为过渡起点（`SwitchBlendStartLocation/Rotation/FOV`），Tick 中在 `SwitchConfig.TransitionDuration`（默认 0.45s，先等 `HoldOldTargetDelay`，P1 为 0）内用 **smootherstep** `t³(6t²−15t+10)` 缓入缓出：位置对"旧相机位置 → B 当前 600cm 环绕点"做缓动直线插值（B 入场根运动期间目标点实时跟随 B 移动），旋转对"旧相机旋转 → B 主机位注视旋转（看向 B 支点）"做四元数球面插值（最短路径、跨 ±180° 不翻转）；过渡期间仍继承鼠标环绕视角，结束帧 Alpha=1 与常规硬跟随无缝衔接。日常跟随、FOV（恒 BaseFOV）、震动/焦点/碰撞仍保持关闭；关闭 `SwitchConfig.bEnableSwitchTransition` 可回到硬切。纯逻辑新增于 `ZCCameraMath`：`ComputeSwitchBlendAlpha` / `ComputeSwitchBlendLocation` / `ComputeSwitchBlendRotation`（`ZC.Camera.Math` 增补起点/中点/终点、缓入缓出、单调性、最短路径等断言，全量 63/63）。
- **退场无位移修复（两个引擎坑）**：`SK_Anbi08_Anbi_SwitchOut_Normal` 本身开启了根运动（`extract_root_track_transform` 实测累计约 666cm、净位移约 454cm）。
  1. 第一层：`PrepareSwitchOutStandby()` / `BeginSwitchOutExit()` 调 `DisableMovement()` 设为 `MOVE_None`，`UCharacterMovementComponent::PerformMovement` 开头对 `MOVE_None` 直接 `RootMotionParams.Clear()` 吞掉根运动。
  2. 第二层（第一次修复后仍原地）：`BeginSwitchOutExit` 改 `MOVE_Walking` 后，因退场期间 `SetActorEnableCollision(false)` 使胶囊 `IsQueryCollisionEnabled()==false`，`UCharacterMovementComponent::PhysWalking` 开头 `if (!UpdatedComponent->IsQueryCollisionEnabled()) { SetMovementMode(MOVE_Walking); return; }` 直接返回不位移（实测日志：速度已按根运动变化但位置恒为 0）。
  3. 最终修复：`BeginSwitchOutExit()` 在播放退场蒙太奇前 `StopMovementImmediately() + SetMovementMode(MOVE_Flying)` —— Flying 不做地面查询、不受重力、不依赖碰撞启用，由 `ApplyRootMotionToVelocity` 按根运动位移。无头 `-game`（`-DisablePlugins=AdvanceFrontUI`，`-ExecCmds` 触发换人）实测 A 位置从 (-297,-380,148) → (-751,-380,148)，净位移 454cm（先向前约 130cm 再向后回撤），全程 Z 不变。A 已被 `UnPossess` 无控制器，CMC 仅因 `!Controller && IsPlayingRootMotion()` 走 `ControlledCharacterMove`，不响应输入；退场结束 `SetTeamDormant(true)` 停用移动并隐藏。待退场阶段仍保持 `MOVE_None` 站定。
- **换人冷却（1 秒）**：`UZCTeamSubsystem::SwitchCooldown = 1.0f`（可在子系统上调，0=无冷却）；成功换人时记录 `LastSwitchTimeSeconds = World->GetTimeSeconds()`；`SwitchTo` 开头用纯逻辑 `IsSwitchCooldownActive(Now, LastSwitchTime, Cooldown)` 判断（`0 <= Now-LastSwitch < Cooldown` 时拒绝并打日志“换人冷却中（剩余 Xs）”）；`GetSwitchCooldownRemaining()` 供 UI/调试查询；冷却不影响换人弹刀/退场流程，只限制再次换人频率。
- **换人后立刻攻击不许与入场姿势混合**：`GA_Anbi_NormalAttack` 全系（普攻/分支技/冲刺攻击/完美变招等）以 `bStopAllMontages=false` 播放蒙太奇（依赖上一段主动混出来做连段交叉混合），换人入场蒙太奇 `AMT_SwitchIn_Normal` 若仍在播，会一边按 `SwitchInBlendOutTime=0.2s` 混出、一边与攻击第 1 段交叉混合，导致攻击姿势异常。修复：`AZCPlayerCharacter::StopSwitchInAnimationImmediately()`（`Montage_Stop(0.0f, ActiveSwitchMontage)` 0 秒硬停并清空引用 + `StopMovementImmediately()` 清掉入场根运动速度），在 `Input_AttackStarted` / `Input_BranchSkillStarted` 入口最先调用；随后攻击第 1 段从基础待机姿势正常混入，不再受入场姿势污染。


**招架支援 · 步骤一（换人弹刀 GA_Parry_L / GA_Parry_H，2026-12-27）：**

- **新标签（ZC_Core）**：`Ability.AssistParry`（换人弹刀 GA 分类）、`State.AssistParrying`（弹刀 GA 动作锁定：动画实例忽略移动转向/TurnBack）、`State.EnemyWindup.Heavy`（敌人重攻击前摇，与 `State.EnemyWindup` 同时存在；父标签查询仍命中）。
- **敌人轻重攻击（ZC_AI）**：`AZCBaseEnemy` 新增 `EZCEnemyAttackWeight { Light, Heavy }`、`NextAttackWeight`（默认 Light）、`bAlternateAttackWeight=true`（默认每次前摇在轻/重间交替：第 1 次轻、第 2 次重…；关闭则始终按 `NextAttackWeight`）、`CurrentAttackWeight` 与 `IsCurrentAttackHeavy()`。`EnterWindup` 锁定本次轻重并交替下一次：轻 → 只挂 `State.EnemyWindup`；重 → 同时挂 `State.EnemyWindup.Heavy`。`ExecuteAttack` / `CancelWindup` 清理两个标签；`ExecuteAttack` 调 `ResolveMeleeContact(Target, 1.0, AttackDazeMultiplier, IsCurrentAttackHeavy())`（重攻击命中玩家会走重受击 GA）。日志标明轻/重攻击。
- **换人弹刀选择与触发（ZC_Characters）**：`UZCTeamSubsystem::FindAssistThreat(Member, bOutHeavy)` 扫描范围内带 `State.EnemyWindup` 的非自身单位，存在 `State.EnemyWindup.Heavy` 时 `bOutHeavy=true`（重优先）；`IsAssistThreatActive` 委托它保持兼容；纯逻辑 `SelectAssistParryAbilityClass(bool bEnemyHeavyWindup)`：重 → `UGA_Parry_H`，轻 → `UGA_Parry_L`。`SwitchTo` 在 `CanTriggerAssistParry(支援点≥1 && 有前摇)` 成立时：A（被替换角色）`PrepareForSwitchOut + PrepareSwitchOutStandby` 后 `BeginSwitchOutExit()` 播 `AMT_SwitchOut_Normal`（无碰撞/无敌/`MOVE_Flying` 根运动位移）；B（上场角色）消耗 1 支援点后经 `IncomingASC->TryActivateAbilityByClassSafe(ParryClass)` 触发对应弹刀 GA。旧的 `Incoming->PlaySwitchInAnimation(true)` 与 `StartAssistParryWindow` 不再用于换人弹刀（方法/字段保留兼容）。
- **弹刀 GA（ZC_Combat）**：基类 `UZCAssistParryAbility : UZCGameplayAbility` + `UGA_Parry_L`（默认 `AMT_Parry_L`，约 2.967s）/ `UGA_Parry_H`（默认 `AMT_Parry_H`，约 4.90s），`IsHeavyParry()` 区分轻重；配置段 `FZCAssistParryConfig AssistParry`（`LightParryMontage` / `HeavyParryMontage` / `ParryWindow=0.6` / `PlayRate=1.0` / `BlendInTime=0.06` / `BlendOutTime=0.2` / `FallbackDuration=3.0`），经 `ApplyCharacterData` 下发。`AZCPlayerCharacter::DefaultAbilities` 授予两个 GA。
  - AssetTags：`Ability.AssistParry` + `State.Attacking`（可被 `CancelAttackingAbilities` / `CancelAllAbilities` 取消；**不含 `Ability.Parry`**，避免弹刀成功时 `NotifyAttackParried` 的 `CancelAbilitiesByTag(Ability.Parry)` 打断弹刀动作本身）；ActivationOwnedTags：`State.Attacking` + `State.AssistParrying`；BlockedTags：Dead / Hit / ChainAttacking / Ultimating / SpecialAttacking / AssistAttacking / Dodging / Attacking（防重入）。
  - 起手：`CommitAbility` → 取消残留攻击/旧招架/闪避技能 → `Montage_PlayWithBlendSettings(ParryMontage, BlendInTime, PlayRate, ..., bStopAllMontages=true)` 独占播放 → 挂 loose `State.Parrying + State.AssistParry` 开启 `ParryWindow`（0.6s）计时 → 设置蒙太奇时长结束计时。
  - 窗口内被敌人命中：`CombatComponent::NotifyAttackParried` 照旧消费（读 `State.AssistParry`、硬直攻击者、广播 `OnParrySuccess`、开支援追击窗口 1.5s），移除 loose 窗口标签；弹刀 GA **继续播完蒙太奇**（不被取消），左键在追击窗口内可触发 `UZCAssistAttackAbility`（其 `CancelAttackingAbilities(this)` 会取消弹刀 GA 并停蒙太奇）。窗口到点未命中：仅移除 loose 标签，蒙太奇继续播完。EndAbility 清计时、清 loose 标签、按 `BlendOutTime` 停未播完蒙太奇。
  - 动画实例 `bIsActionLocked` 加入 `State.AssistParrying`（弹刀期间不跟随移动转向、不触发 TurnBack）。
- **测试与实测**：`ZC.CharacterData.Defaults` 增加 `AssistParry` 默认值（AMT_Parry_L/H、0.6/1.0/0.06/0.2、兜底>0）；`ZC.Team.SwitchRules` 增加轻→GA_Parry_L / 重→GA_Parry_H 选择断言；`ZC.Team.AssistConfig` 增加新标签、两 GA 的 Asset/Owned/Blocked 标签与默认蒙太奇/窗口、玩家 DefaultAbilities 授予断言；`ZC.AI.EnemyWindupDefaults` 增加轻重交替默认值断言；全量 63/63。无头 `-game` 实测（临时 Exec 已删）：第 1 次轻攻击前摇（0.4s）触发换人 → 消耗 1 支援点（6→5）→ `GA_Parry_L` 播 `AMT_Parry_L`（2.97s），接触点 `被招架（弹刀）` + 支援追击窗口开启，GA 继续播到下次换人被取消；第 2 次重攻击前摇 → `GA_Parry_H` 播 `AMT_Parry_H`（4.90s），`被招架（弹刀）` + 追击窗口开启，4.9s 后 `正常播完`。

**敌人前摇改 1.0s（2026-12-27 晚）：**

**换人弹刀触发排查（2026-12-27 晚）：** 玩家实测“敌人前摇期间按 Q/E 只触发普通换人”——日志显示角色初始支援点为 `0/6`（`ApplyCharacterData` 把 `SupportPoints` 置 0，只有上限 6），而 `CanTriggerAssistParry(支援点, 有前摇)` 要求支援点 ≥ 1，于是退化为普通换人。修复：`ApplyCharacterData` 把初始支援点设为满值（`Attributes.MaxSupportPoints`，与初始能量/喧嚣一致），开局即可按 Q/E 弹刀；每次弹刀仍消耗 1 点，换人时随共享资源搬运。

**支援点为 0 时前摇期间 Q/E 改为触发闪避（2026-12-28）：** `UZCTeamSubsystem::ShouldDodgeInsteadOfSwitch(SupportPoints, bEnemyWindingUp)`（纯逻辑：`SupportPoints <= 0 && bEnemyWindingUp`）。`SwitchTo` 在确认双方角色有效后、换人冷却检查前执行：当前角色附近有 `State.EnemyWindup` 威胁且当前角色支援点 ≤ 0 时，不换人，改为由当前角色 `OutgoingASC->TryActivateAbilityByClassSafe(UZCDodgeAbility::StaticClass())` 触发闪避 GA（即等价于按左键Shift：走闪避 GA 的前摇闪避登记——前摇 1s 内按闪避即算闪避成功，接触点按完美闪避结算并开 1.2s 闪避反击窗口；无移动输入为后闪、有移动输入为前闪），返回 false（本次不换人、不进入冷却、不消耗支援点）。支援点 ≥ 1 时仍触发换人弹刀。测试：`ZC.Team.SwitchRules` 增加 `ShouldDodgeInsteadOfSwitch` 断言（0+前摇 true、负点+前摇 true、1/6+前摇 false、0+无前摇 false），全量 63/63。
- `AZCBaseEnemy::WindupTime` 默认 **0.4s → 1.0s**；前摇闪避（1.0s 内按闪避键 = 成功）、GameMode 提示与相关注释同步。
- 换人弹刀招架窗口 `FZCAssistParryConfig::ParryWindow` **0.6s → 1.2s**（覆盖完整 1.0s 前摇 + 0.2s 余量：前摇刚开始就按换人，1.0s 后敌人出手仍在窗口内）；`UZCTeamSubsystem::AssistParryWindow`（旧窗口工具）同步 1.2。
- 测试：`ZC.AI.EnemyWindupDefaults` 断言 1.0；`ZC.CharacterData.Defaults` / `ZC.Team.AssistConfig` 断言 1.2；全量 63/63。

**招架支援 · 步骤一补充（轻/重弹刀差异化表现 + 重击判定放大，2026-12-27）：**

- **新标签**：`State.AssistParryKnockback`（重击弹刀定格/击退 1 秒期间持有，全部操作输入无效）。
- **重击判定放大（UZCCombatComponent）**：新增 `HeavyAttackRange=560`、`HeavyAttackRadius=60`、`bUseHeavyAttackRange=false` 与 `GetCurrentAttackRange/GetCurrentAttackRadius/GetCurrentAttackMaxReach()`（`ForwardOffset + 生效范围`）；`ResolveMeleeContact` 的扫掠改用当前生效范围/半径；`AZCBaseEnemy::EnterWindup` 按本次前摇轻重切换 `CombatComponent->bUseHeavyAttackRange`（轻击 190/30，重击 560/60；日志打印判定范围）。**换人弹刀几何豁免**：`ResolveMeleeContact` 在目标落在扫掠范围外时，若目标带 `State.Parrying + State.AssistParry`（换人弹刀 0.6s 招架窗口），仍按招架结算（轻击弹刀 B 从 A 后方冲来、敌人轻击扫掠够不到时也能弹刀成功）。
- **换人弹刀落点（UZCTeamSubsystem）**：A 退场（轻击弹刀 GA_Parry_L 与重击弹刀 GA_Parry_H 一致）：`BeginSwitchOutExit(true)` 播放退场蒙太奇并保留根运动位移（`MOVE_Flying` 带走角色，与普通换人退场一致，约 454cm）；B 落点按弹刀类型：轻击 `ComputeLightParryApproachLocation(A, AForward, ApproachDistance)`（A 正后方，`ApproachDistance = Incoming->GetAssistParryLightApproachDistance()`：`AssistParry.LightParryApproachDistanceOverride` > 0 时覆盖，否则 `UZCAssistParryAbility::ComputeMontageRootMotionDistance(AMT_Parry_L)`（`ExtractRootMotionFromTrackRange(0, Length)` 实测 218cm），失败兜底 `FallbackApproachDistance=220`）—— B 从头播 AMT_Parry_L，根位移走完恰好落到 A 原位置；重击 `ComputeHeavyParryStandLocation(A, AForward, EnemyLoc, EnemyForward, HeavyAttackMaxReach)`：敌人前向判定轴最远点 `P = E + E.Forward × (ForwardOffset + HeavyAttackRange)`，把 P 投影到 A 正后方轴 `d = max(0, dot(P − A, −A.Forward))`，`B = A − A.Forward·d`（实测 A 距敌 84 → B 距 A 496，B 在敌人前向 580 最远处）；弹刀时 `InheritLocomotionState` 跳过。`FindAssistThreatActor` 返回威胁 Actor（重攻击优先）。
- **轻击弹刀 GA_Parry_L**：`UZCAssistParryAbility` 重构为公共起手（Commit → 取消残留 → `BindParrySuccess`（CombatComponent::OnParrySuccess 动态委托）→ `StartParryWindow`（State.Parrying + State.AssistParry 0.6s）→ 虚函数 `BeginParrySequence()`；`EndAbility` 清计时/解绑/清 loose 标签/停蒙太奇（暂停中也可停））。默认 `BeginParrySequence()`：从头播整段 AMT_Parry_L + 结束计时。`CancelForFollowUpAttack()`：0 秒停弹刀蒙太奇并结束 GA（移除 `State.Attacking` 等 OwnedTags）供随后激活 `GA_RushAttack`。`FindActiveAssistParry(Owner)` 查激活中的弹刀 GA。
- **重击弹刀 GA_Parry_H**：`BeginParrySequence`：播放 `AMT_Parry_Start` 并 `Montage_SetPosition(0)+Montage_Pause`（只取开头姿势定格、不走时）+ 等待超时 `HeavyWaitTimeout=2.0s`。`OnParrySuccess(Attacker)`（敌人攻击判定到达）：切 `AMT_Parry_H` 并从 `HeavyResumeTime=1.0` 定格（`Montage_Pause`）；挂 `State.AssistParryKnockback`；每 0.01s 用 `ComputeKnockbackDistance`（ease-out `1−(1−t)²`）沿远离攻击者方向在 `HeavyFreezeDuration=1.0s` 内击退 `HeavyKnockbackDistance=200cm`（`SetActorLocation` 精确推进）。`FinishKnockback`：移除输入锁、`Montage_Resume(AMT_Parry_H)` 从 1.0s 播到结尾（剩余 3.9s）、`bFollowUpAllowed=true`、`CombatComponent->OpenAssistFollowUpWindow()` 重开 1.5s 追击窗口、设剩余播放结束计时。等待超时（无招架成功）：警告并从 0 秒正常播放 AMT_Parry_H（不击退不开窗）。`CanTriggerFollowUpAttack()`：H 仅 `bFollowUpAllowed` 为真时允许（等待/定格/击退 1 秒内 false）。
- **追击输入（左键，槽位 AssistFollowUp）**：`Input_AttackStarted` 的 AssistFollowUp 分支改为：找到激活的弹刀 GA 时先问 `CanTriggerFollowUpAttack()`（false → 吞掉输入并打日志）；允许 → `CancelForFollowUpAttack()` → `TryActivateAbilityByClassSafe(UGA_Anbi_RushAttack)`（成功后 `ConsumeAssistFollowUpWindow()`）。不再激活旧 `UZCAssistAttackAbility`（类与 DefaultAbilities 保留兼容，无输入入口）。**全输入锁**：`AZCPlayerCharacter::IsAssistParryKnockbackLocked()` 检查 `State.AssistParryKnockback`，在 `Input_Move / Input_JumpStarted / Input_AttackStarted / Input_DodgeStarted / Input_ParryStarted / Input_UltimateStarted / Input_BranchSkillStarted / RequestTeamSwitch` 入口直接 return；`UZCTeamSubsystem` 的换人锁定动作判断也计入该标签。
- **配置（FZCAssistParryConfig）**：新增 `HeavyStartMontage`（默认 AMT_Parry_Start）、`HeavyResumeTime=1.0`、`HeavyFreezeDuration=1.0`、`HeavyKnockbackDistance=200`、`HeavyWaitTimeout=2.0`、`LightParryApproachDistanceOverride=0`、`FallbackApproachDistance=220`，经 `ApplyConfig/ApplyCharacterData` 下发到 GA 字段。
- **测试与实测**：`ZC.Team.SwitchRules` 增补 `ComputeHeavyParryStandLocation`（B 在 A 正后方且恰在敌人前向最远 580、A 超出时夹 0、方向自动归一化）、`ComputeLightParryApproachLocation`、`ComputeKnockbackDistance`（0/0.5→150/1.0→200/超时/负/0 距离/0 时长/单调）断言；`ZC.Team.AssistConfig` 增补新标签、GA_Parry_L 默认可追击、GA_Parry_H 新默认值与起手不可追击；`ZC.CharacterData.Defaults` 增补新配置默认值；`ZC.Defense.AbilityConfig` 增补重击判定放大默认值；全量 63/63。无头 `-game` 实测（临时 Exec 已删）：轻击弹刀 B 起点距 A 218cm、+0.6s A 位移 0、接触点被招架（弹刀）、+0.9s 按左键 → AssistFollowUp → Rush=1/Parry=0/窗口=0；重击弹刀 B 距 A 496cm（敌前向 580 最远）、起手 AMT_Parry_Start 定格、招架成功定格 1.0s、+0.7s 击退位移 102 且锁定=1/可追击=0/按左键被吞（Rush=0）、+1.0s 恢复播放剩余 3.9s、+1.5s 按左键 → Rush=1/Parry=0/窗口=0。

## 招架支援 · 步骤二：轻击弹刀（GA_Parry_L）相机镜头过渡（2026-12-28，测试 65/65）

- **相机数据资产（`UZCCameraDataAsset`，`ZC_Presentation`）**：`UPrimaryDataAsset`，集中持有 `FollowConfig`（主机位）/ `SwitchConfig`（普通换人）/ `LightParryCamera`（`FZCLightParryCameraConfig` 轻击弹刀镜头）。`UZCCameraSubsystem::CameraDataAsset` 默认软加载 `/Game/zzz/Data/DA_Camera`（已创建资产，内容浏览器可调数值），生成相机导演后 `ApplyCameraData` 覆盖默认值；资产缺失回退内置默认。
- **角色相机组件化（2026-12-29）**：`AZCPlayerCharacter` 移除旧 `CameraBoom / FollowCamera（SpringArm）`，改为 5 个挂在胶囊体上的 `UCameraComponent` 参考组件（不激活、不作为 ViewTarget；可在角色蓝图视口中直接拖动/旋转调节）：`MainViewCamera`、`ParryStartLeftCamera`、`ParryStartRightCamera`、`ParryMomentLeftCamera`、`ParryMomentRightCamera`；默认相对胶囊中心（角色支点）的局部 Transform 为：主视角 `(-424.26,0,424.26)` / `(-45°,0°,0°)`、开始左 `(-100,-100,141.42)` / `(-45°,45°,0°)`、开始右 `(-100,100,141.42)` / `(-45°,-45°,0°)`、瞬间左 `(-25,-25,35.36)` / `(-45°,45°,0°)`、瞬间右 `(-25,25,35.36)` / `(-45°,-45°,0°)`。Getter：`GetMainViewCameraTransform / GetParryStartLeft/RightCameraTransform / GetParryMomentLeft/RightCameraTransform` 返回相对胶囊的局部 Transform。
- **相机系统读取方式**：`FZCLightParryCameraConfig` 仅保留时序/缩进/保持/震动/收招回归参数（不再存相机 Transform；`DA_Camera` 已按新结构重建）。常规主机位在 Tick 中取跟随角色 `MainViewCamera` 局部 Transform：距离=位置长度、俯仰/偏航偏移=局部旋转 Pitch/Yaw，经 `ZCCameraMath::ComputeOrbitRotationWithBase` 叠加鼠标控制旋转（默认与 FollowConfig 600cm/-45° 完全一致）；轻击弹刀开始/瞬间视角取对应 `Parry*Camera` 组件局部 Transform 经 `ComputeCharacterRelativeTransform` 转世界空间，收招回归目标仍为常规主机位 `DesiredLocation/TargetDesiredRotation`。原 `AZCLightParryCameraRig` 预览 Actor 已删除（角色组件直接替代）。
- **相机导演时序（`AZCCombatCameraDirector::UpdateLightParryCamera`）**：每帧检测当前跟随目标是否激活轻击弹刀（`UZCAssistParryAbility::FindActiveAssistParry` 且 `!IsHeavyParry()`），起手时捕获上一帧主视角 POV 作为 0.2s 过渡起点并取消普通换人 0.45s 镜头时间轴。阶段：`MovingToStartView`（0.2s smootherstep 位置/球面旋转过渡到开始视角）→ `MovingToMomentView`（0.2s→瞬间视角）→ `PushingIn`（0.1s 沿指向支点方向缩进 10cm，注视点保持角色支点）→ `HoldingAfterPushIn`（0.2s 静止）→ `Shaking`（0.1s 内 2 个正弦周期沿相机右方向抖动 2cm + 旋转 0.8°）→ `WaitingAttackSequenceEnd`（静止等待攻击序列结束）→ `ReturningToMain`（收招序列内按进度 smootherstep 从瞬间机位过渡回主视角 600cm/-45° 环绕）。
- **收招与打断**：攻击序列结束时间用 `UGA_Anbi_NormalAttack::ComputeAttackPhaseDuration(Montage)`（第一段动画结束；AMT_Parry_L 实测 0.70s，总长 2.97s）。弹刀 GA 提供 `GetActiveParryMontage()` / `GetParryMontagePosition()`（`Montage_GetPosition`，停播时用起手时间×倍率兜底）。由于 AMT_Parry_L 攻击序列 0.70s 短于固定镜头时序 0.80s，先播完震动，再从当前蒙太奇位置作为回归起点（Alpha 从 0，无跳变）在剩余收招内过渡回主视角。GA 结束/收招被打断（追击 RushAttack、受击、换人等）时下一帧立刻切回主视角并结束普通换人过渡。
- **换人弹刀 B 入场朝向（2026-12-28）**：`UZCTeamSubsystem::ComputeParryFacingRotation(IncomingLocation, EnemyLocation, FallbackYaw)` 计算 B 面向被弹刀敌人的水平 Yaw（只取 Yaw，与敌人水平重合时回退 A 的朝向）；`SwitchTo` 在 `bAssistParry` 分支设置 `IncomingRotation`，B 以面向敌人的朝向入场并播放弹刀蒙太奇/根运动（轻击、重击弹刀通用）。`ZC.Team.SwitchRules` 增加朝向断言，全量 65/65。
- **测试与实测**：`ZC.Camera.LightParryMath`（左右判定、左/右后侧 200/50cm 机位与镜像、朝向旋转、缩进 10cm/夹取、阶段边界 0.2/0.2/0.1/0.2/0.1、震动 2 周期因子、收招回归 Alpha）与 `ZC.Camera.LightParryDefaults`（导演 CDO 默认值、数据资产 CDO 一致、子系统默认 `/Game/zzz/Data/DA_Camera`）；全量 65/65。无头 `-game` 实测（临时 Exec 已删）：敌人轻攻击前摇触发换人弹刀 → `DA_Camera` 生效 → 主视角右侧选右机位 → 0.20s 瞬间视角（相机 50cm/45°）→ 0.40s 缩进 → 0.50s 保持 → 0.70s 震动（0.1s×2）→ 0.80s 进入收招回归 → 蒙太奇播完切回主视角。

## 轻击弹刀新流程与相机适配（2026-12-30，测试 65/65）

- **换人弹刀站位/退场（UZCTeamSubsystem::SwitchTo）**：轻击与重击弹刀统一：B 在 A 正后方、位于敌人当前攻击判定沿敌人前向的最远处（`ComputeHeavyParryStandLocation(..., EnemyCombat->GetCurrentAttackMaxReach())`：轻击 ForwardOffset+AttackRange 实测 210cm，重击 ForwardOffset+HeavyAttackRange=580cm），B 面向敌人（`ComputeParryFacingRotation`）。A 退场：轻击 / 重击弹刀统一 `BeginSwitchOutExit(true)`，走 `MOVE_Flying` 保留退场根运动位移（`false` 原地播放预留特殊表现）。
- **GA_Parry_L（重写为等待姿势 + 通知时刻播放）**：起手同 GA_Parry_H：播放 `AMT_Parry_Start` 并 `Montage_Pause` 定格在 0 秒只取开头姿势，开 `State.Parrying+State.AssistParry` 招架窗口，`LightWaitTimeout=2.0s` 等待超时兜底；绑定动画实例 `OnPlayMontageNotifyBegin`。敌人攻击判定到达（`OnParrySuccess`）后：`FindMontageNotifyTime(AMT_Parry_L, ParryMomentNotifyName)` 查找通知（`PlayMontageNotify` 的事件 `NotifyName` 恒为 "PlayMontageNotify"，真实自定义名在 `NotifyEvent.Notify->GetNotifyName()` =「招架支援弹刀瞬间」，实测时刻 0.24s），从该时刻 `PlayMontageAt(..., bPause=false)` 正常播放到结束（轻击无击退/定格；通知只作为蒙太奇起播点，不再驱动相机）；镜头由基类 `bParrySucceeded`（仅 `OnParrySuccess` 置位）触发瞬间过渡与震动；追击窗口逻辑不变。等待超时则从 0 秒正常播放 `AMT_Parry_L`（不置位弹刀成功，不触发瞬间视角/震动）。配置新增 `FZCAssistParryConfig::ParryMomentNotifyName="招架支援弹刀瞬间"`、`LightWaitTimeout=2.0s`（ApplyConfig 下发）。
- **轻击弹刀相机适配不定时长攻击序列（FZCLightParryCameraConfig / ZCCameraMath / UpdateLightParryCamera）**：配置改为 `ToStartViewBlendDuration=0.15s`（主视角→开始视角自然过渡）、`ToMomentViewBlendDuration=0.12s`（开始视角当前缩进位置→瞬间视角自然过渡）、`WaitPushInDistance=50cm`、`WaitPushInDuration=1.0s`（smootherstep）、`ShakeLocationAmplitude=5cm`、`ShakeRotationAmplitude=1.2°`、`ShakeFrequency=20Hz`、`ReturnBlendDuration=0`。阶段：`WaitingMoment`（起手记录上一帧主视角 POV，按 smootherstep 自然过渡到开始视角；等待期间沿指向角色支点方向共缩进 50cm）→ 敌人攻击判定到达（`OnParrySuccess` → `HasParrySucceeded()`，非动画通知/固定时刻）触发 `MomentShaking`（记录上一帧当前相机 POV 为过渡起点，smootherstep 0.12s 自然过渡到瞬间视角（震动叠加在目标上），规律正弦震动 `sin(2π·F·t)×(1−Progress)`，Progress=攻击序列进度，幅度由大到小直到攻击序列结束归零）→ 攻击序列结束 `ReturningToMain`（收招期间 smootherstep 回归常规主机位）；GA 结束/收招被打断仍立刻切回主视角。过渡时长 0 = 恢复直接切换。`DA_Camera` 已按新配置重建。无头实测：0.15s 过渡到开始视角→等待缩进→敌人判定到达（OnParrySuccess）触发 0.12s 过渡到瞬间视角并震动→攻击段 0.70s 结束进入收招回归→GA 正常播完。临时调试命令已删除。

**重击弹刀（GA_Parry_H）镜头过渡（2026-12-31，测试 65/65）：** 与轻击弹刀共用同一套镜头逻辑（`UpdateLightParryCamera` 同时识别 `GA_Parry_L` / `GA_Parry_H`）：起手 0.15s 自然过渡到开始视角 → 等待缩进 50cm/0.4s → 敌人判定到达（OnParrySuccess）0.12s 过渡到瞬间视角并开始衰减震动 → 攻击序列结束在收招期间回归主视角。唯一差异：定格/击退阶段（1.0s、`State.AssistParryKnockback`、击退 200cm）相机从瞬间视角沿指向角色支点方向逐渐缩进 `FZCLightParryCameraConfig::HeavyKnockbackPushInDistance=30cm`（进度取 `UGA_Parry_H::GetParryKnockbackProgress()` 经 smootherstep，击退结束后保持缩进不回弹；收招回归从缩进后位置回到主视角），且震动前置于击退之前：从判定到达起在 `HeavyImpactShakeDuration=0.12s` 内做衰减瞬间震动（规律正弦 × (1−进度)，幅度由大到小到 0），之后击退期间及击退恢复播放后均不震动（击退期间仅保留相机向角色逐渐缩进）。同步修复 `UZCAssistParryAbility::GetParryMontagePosition()`：暂停中的蒙太奇 `Montage_IsPlaying` 为 false，改为按 `GetActiveInstanceForMontage` 是否存在读取 `Montage_GetPosition`（避免定格期间落入时间兜底导致位置虚高、提前进入收招回归）；`GA_Parry_H` 在起手定格与恢复播放时记录 `ParrySequenceWorldStartTime` 基准。`DA_Camera` 已重建（新增 `HeavyKnockbackPushInDistance=30`）。无头实测：0.15s 过渡开始视角 → 等待缩进 → 0.37s 判定到达切瞬间视角（蒙太奇 1.00s、击退缩进 0%）→ 1.35s 击退结束恢复播放 → 3.25s 攻击段结束（2.90s）进入收招回归（击退缩进 100%）→ 5.25s 正常播完切回主视角。

## 阶段六：敌人和 Boss



**目标：** 完成完整的战斗关卡。



工作内容：



- 普通敌人。

- 精英敌人。

- Boss AI。

- 攻击模式数据。

- Boss 阶段管理。

- Boss 失衡和受击。



交付物：



- 一组普通敌人。

- 一个精英敌人。

- 一个双阶段 Boss。

- 一个完整战斗测试关卡。



验收：



- 敌人能够正确感知玩家。

- 攻击模式正确执行。

- Boss 阶段切换正常。

- Boss 可以被打断或失衡。

- Boss 战斗能够正常结束。

- 死亡、重试和重新开始没有状态残留。



## 阶段七：最终表现和优化



**目标：** 形成完整的二次元动作战斗 Demo。



工作内容：



- 二次元 Shader。

- 角色描边。

- 面部阴影。

- Niagara。

- Hit Stop。

- 镜头震动。

- Slow Motion。

- 战斗 HUD。

- 音效。



交付物：



- 完整战斗场景。

- 三人小队。

- 普通敌人和 Boss。

- 完整 UI。

- 可运行的 Windows PC Demo。



验收：



- 完整战斗流程可以连续运行。

- 没有阻断流程的严重 Bug。

- 所有战斗机制符合设计。

- 视觉反馈与攻击事件同步。

- 性能达到项目目标。



---



# 6. 全项目量化验收标准



以下为项目自己的开发目标，不代表《绝区零》的内部参数。



## 6.1 功能验收



| 项目 | 验收要求 |

|---|---|

| 普攻 | 至少四段连招 |

| 特殊技 | 至少一种 |

| 强化特殊技 | 至少一种 |

| 闪避 | 具备方向和无敌窗口 |

| 极限闪避 | 可以触发反击 |

| 弹刀 | 支持独立判定 |

| 失衡 | 独立失衡值 |

| 连携 | 可以触发角色切换攻击 |

| 小队 | 三个独立角色 |

| Boss | 至少两个阶段 |

| UI | HP、失衡、技能、角色状态 |



## 6.2 性能验收



首版目标：



| 项目 | 目标 |

|---|---|

| 游戏帧率 | 60 FPS |

| 帧预算 | 16.67 ms |

| 普通战斗 | 稳定运行 |

| 多敌人战斗 | 不出现明显卡顿 |

| 命中检测 | 无明显漏判和重复结算 |

| 内存 | 无持续增长趋势 |

| GC | 无明显战斗中断 |

| 特效 | 无异常残留 |



测试平台：



- Windows PC。

- 目标分辨率 1920×1080。

- 目标帧率 60 FPS。

- 使用 Unreal Insights、stat unit、stat game、stat gpu 等工具分析。



具体硬件规格应在项目启动时锁定，避免不同机器的性能数据无法比较。



## 6.3 稳定性验收



- 连续战斗 30 分钟无崩溃。

- 连续切换角色 100 次无状态异常。

- 连续释放技能 1000 次无资源泄漏迹象。

- 反复进入和退出战斗关卡无残留状态。

- 死亡和重试后战斗状态正确重置。



---



# 7. 项目开发排期



以熟悉 UE C++ 的单人开发为初步估算：



| 阶段 | 预计时间 |

|---|---|

| 工程基础 | 1～2 周 |

| 基础战斗 | 2～4 周 |

| 闪避和弹刀 | 2～3 周 |

| 失衡和连携 | 2～3 周 |

| 三人小队 | 2～4 周 |

| 敌人和 Boss | 3～5 周 |

| 最终表现 | 3～6 周 |



整体预计约 15～27 周。



此排期不包含大规模角色建模、动画制作和原创美术资产生产。



每个阶段必须完成验收后才能进入下一阶段。



---



# 8. 第一阶段具体开发任务



建议项目正式启动时，首先实现以下文件：



```text

Source/

├── ZenlessCombat/

│

├── ZC_Core/

│   ├── ZCGameplayTags.h

│   ├── ZCGameplayTags.cpp

│   ├── ZCCombatTypes.h

│   └── ZCLogChannels.h

│

├── ZC_Combat/

│   ├── ZCAbilitySystemComponent.h

│   ├── ZCAbilitySystemComponent.cpp

│   ├── ZCAttributeSet.h

│   ├── ZCAttributeSet.cpp

│   ├── ZCCombatComponent.h

│   ├── ZCCombatComponent.cpp

│   ├── ZCComboComponent.h

│   ├── ZCComboComponent.cpp

│   ├── ZCMeleeTraceComponent.h

│   └── ZCMeleeTraceComponent.cpp

│

├── ZC_Characters/

│   ├── ZCBaseCharacter.h

│   ├── ZCBaseCharacter.cpp

│   ├── ZCPlayerCharacter.h

│   └── ZCPlayerCharacter.cpp

│

└── ZC_Tests/

    └── ZCCombatAutomationTests.cpp

```



第一阶段的最终目标：



1. 工程能够正常编译。

2. 玩家能够移动。

3. 玩家能够初始化 GAS。

4. 玩家拥有 HP、Attack、Defense 等基础属性。

5. 玩家能够激活一个测试攻击技能。

6. 测试攻击能够检测敌人。

7. 敌人能够正确扣血。

8. 所有基础模块可以独立编译和测试。



完成以上任务后，再进入连招系统开发。



---



# 9. 项目风险与注意事项



## 9.1 动画资源风险



绝区零式动作游戏非常依赖高质量动画。



技术框架完成不代表动作表现已经完成。



需要提前准备：



- 普攻动画。

- 特殊技动画。

- 闪避动画。

- 受击动画。

- 角色切换动画。

- 连携动画。

- Boss 攻击动画。



## 9.2 GAS 复杂度风险



GAS 不负责全部战斗规则。



不要把连招树、所有战斗状态和攻击判定都写进 Gameplay Ability。



需要保持独立的 Combo、Combat、Trace 和 Stagger 系统。



## 9.3 动画和战斗逻辑耦合风险



AnimNotify 只负责发送时间窗口事件。



伤害、失衡和技能判定统一由战斗模块处理。



## 9.4 性能风险



高频 Trace、动画更新和 Niagara 特效可能成为性能瓶颈。



必须定期使用 Unreal Insights 分析。



## 9.5 版权和许可证风险



本项目只复刻游戏机制和技术表现。



角色、美术、音乐、动画和原作素材必须使用自制资源或合法授权资源。



开源项目必须经过许可证审核，不得默认所有 GitHub 公开代码均可商用。



---



# 10. 最终项目交付标准



项目 V1.0 完成时必须交付：



| 交付物 | 要求 |

|---|---|

| UE5.8 C++ 工程 | 可独立打开和编译 |

| 模块源码 | 完整且有注释 |

| Combat Framework | 独立模块化 |

| 三人角色系统 | 可运行 |

| 战斗技能系统 | 可运行 |

| 连招系统 | 可运行 |

| 闪避与弹刀 | 可运行 |

| 失衡与连携 | 可运行 |

| 敌人 AI | 可运行 |

| Boss 战斗 | 可运行 |

| 战斗 UI | 可运行 |

| 自动化测试 | 可执行 |

| 技术文档 | 完整 |

| 第三方许可证清单 | 完整 |

| Windows Demo | 可以运行 |



## 最终验收条件



必须能够完成以下完整战斗流程：



```text

启动游戏

   |

   v

进入战斗关卡

   |

   v

选择初始角色

   |

   v

接近敌人

   |

   v

执行普攻连招

   |

   v

使用特殊技

   |

   v

敌人发起攻击

   |

   v

玩家极限闪避 / 弹刀

   |

   v

执行反击

   |

   v

敌人进入失衡

   |

   v

触发连携技

   |

   v

切换其他角色

   |

   v

释放终结技

   |

   v

击败敌人 / Boss

   |

   v

战斗结束

```



当以上流程稳定运行，并通过各模块的功能、稳定性和性能验收后，项目 V1.0 才算完成。



---



**文档结论**



ZenlessCombat 采用 GAS + 自研战斗框架的架构。



优先研究 Lyra、ActionSwordCombat、MeleeTrace 和 Game Animation Sample 等项目，按照模块化方式实现核心功能。



第一阶段不追求完整复刻所有战斗内容，而是优先完成一个具备普攻、特殊技、闪避、弹刀、失衡、连携和三人切换的完整战斗闭环。



以可编译、可测试、可扩展、可持续迭代作为整个工程的核心质量标准。



**项目当前状态：技术设计阶段，尚未进入正式编码。**





**攻击前摇回退 0.4s 后的判定同步（2026-12-30 晚）：**

- `FZCAssistParryConfig::ParryWindow` 1.2s → **0.6s**（覆盖完整 0.4s 前摇 + 0.2s 余量）；`UZCTeamSubsystem::AssistParryWindow` 1.2s → **0.6s**；相关注释与测试断言同步。
- 轻击弹刀相机 `FZCLightParryCameraConfig::WaitPushInDuration` 1.0s → **0.4s**（与 0.4s 前摇对齐：判定到达时 50cm 缩进恰好完成）；`DA_Camera` 重建；全量测试 65/65。
