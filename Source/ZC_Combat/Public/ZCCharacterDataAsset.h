// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ZCAbilityConfigs.h"
#include "ZCComboTypes.h"
#include "ZCCharacterDataAsset.generated.h"

class UAnimMontage;
class UAnimSequenceBase;
class UZCComboDataAsset;

/**
 * 玩家角色数据资产（阶段五后统一配置入口）。
 *
 * 一个 Data Asset 管完一名可操作角色的"属性 + 战斗参数 + 受击/连招/换人/技能动画与数值"：
 *   - 属性：最大生命 / 攻击 / 防御 / 失衡强度 / 最大能量 / 最大喧响 / 最大支援点 / 最大失衡值
 *   - 战斗：判定范围与采样 Socket、攻防与失衡规则、资源获取、闪避反击/弹刀/连携/支援追击窗口
 *   - 动画：受击蒙太奇、连招蒙太奇与普攻收招、换人入场与换人弹刀、以及 6 个技能各自的动画/时序/数值
 *
 * 用法：在内容浏览器右键 → 杂项 → 数据资产 → 选择 ZCCharacterDataAsset 新建资产，
 * 在角色蓝图（如 BP_ZCPlayerCharacter）的 CharacterData 属性里指定即可。
 * 留空时使用 C++ 内置默认数据（GetDefault<UZCCharacterDataAsset>()），行为与原硬编码一致。
 *
 * 应用时机：AZCPlayerCharacter::PostInitializeComponents（GAS 初始化并授予技能之后）调用 ApplyCharacterData：
 *   - 属性写入 UZCAttributeSet（ASC SetNumericAttributeBase）
 *   - 组件参数写入 UZCCombatComponent / UZCComboComponent / 基类受击字段
 *   - 技能配置通过 UZCAbilitySystemComponent::ApplyCharacterDataToAbilities 分发给各技能实例
 */

// ---------------- 基础属性 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCCharacterAttributeData
{
	GENERATED_BODY()

	/** 最大生命值（同时作为初始生命值） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "属性", meta = (ClampMin = "1.0"))
	float MaxHealth = 100.0f;

	/** 攻击力 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "属性", meta = (ClampMin = "0.0"))
	float Attack = 10.0f;

	/** 防御力 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "属性", meta = (ClampMin = "0.0"))
	float Defense = 2.0f;

	/** 失衡强度（Impact）：命中累积失衡值 = Impact × 失衡倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "属性", meta = (ClampMin = "0.0"))
	float Impact = 10.0f;

	/** 最大能量（能量独立于角色，强化特殊技消耗） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "属性", meta = (ClampMin = "1.0"))
	float MaxEnergy = 100.0f;

	/** 最大喧响值（全队共享，终结技释放门槛） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "属性", meta = (ClampMin = "1.0"))
	float MaxDecibel = 3000.0f;

	/** 最大支援点（全队共享，换人弹刀消耗） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "属性", meta = (ClampMin = "1.0"))
	float MaxSupportPoints = 6.0f;

	/** 自身失衡阈值（玩家一般不进入失衡，保留属性上限） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "属性", meta = (ClampMin = "1.0"))
	float MaxDaze = 100.0f;
};

// ---------------- 战斗组件参数 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCCharacterCombatData
{
	GENERATED_BODY()

	// ----- 攻击判定 -----
	/** 防御因子：伤害 = Attack × F / (F + Defense) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "判定", meta = (ClampMin = "0.01"))
	float DefenseFactor = 50.0f;

	/** 判定向前偏移（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "判定", meta = (ClampMin = "0.0"))
	float ForwardOffset = 40.0f;

	/** 攻击距离（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "判定", meta = (ClampMin = "0.0"))
	float AttackRange = 200.0f;

	/** 球形扫描半径（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "判定", meta = (ClampMin = "1.0"))
	float AttackRadius = 25.0f;

	/** 武器 Socket 名前缀（自动收集刀身采样点） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "判定")
	FName WeaponSocketPrefix = TEXT("Anbi_Weapon_02");

	/** 手动指定采样 Socket 列表（非空时忽略前缀） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "判定")
	TArray<FName> WeaponSocketNames;

	/** 是否绘制逐帧扫掠轨迹 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "判定")
	bool bDrawWeaponTrail = true;

	// ----- 失衡 -----
	/** 失衡持续时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "失衡", meta = (ClampMin = "0.0"))
	float StaggerDuration = 3.0f;

	/** 失衡易伤倍率（目标失衡时伤害乘以该值） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "失衡", meta = (ClampMin = "1.0"))
	float StaggeredDamageMultiplier = 1.5f;

	/** 自身是否可进入失衡（玩家默认关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "失衡")
	bool bCanBeStaggered = false;

	// ----- 资源 -----
	/** 命中是否自动获得能量/喧响值 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "资源")
	bool bGainResourcesOnHit = true;

	/** 每次命中获得的能量 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "资源", meta = (ClampMin = "0.0"))
	float EnergyGainPerHit = 3.0f;

	/** 每次命中获得的喧响值 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "资源", meta = (ClampMin = "0.0"))
	float DecibelGainPerHit = 20.0f;

	// ----- 防御 / 连携 / 支援窗口 -----
	/** 闪避反击窗口时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "窗口", meta = (ClampMin = "0.0"))
	float DodgeCounterWindowDuration = 1.2f;

	/** 弹刀成功给攻击者的硬直时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "窗口", meta = (ClampMin = "0.0"))
	float ParryStaggerDuration = 0.6f;

	/** 连携技 QTE 窗口时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "窗口", meta = (ClampMin = "0.1"))
	float ChainAttackWindowDuration = 2.0f;

	/** 重击失衡敌人是否打开连携窗口 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "窗口")
	bool bCanTriggerChainAttack = true;

	/** 每次失衡最多被连携次数（普通 1 / 精英 2 / 首领 3） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "窗口", meta = (ClampMin = "0"))
	int32 MaxChainAttacksPerStagger = 1;

	/** 支援追击窗口时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "窗口", meta = (ClampMin = "0.1"))
	float AssistFollowUpWindowDuration = 1.5f;

	/** 换人弹刀成功是否打开支援追击窗口 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "窗口")
	bool bCanTriggerAssistFollowUp = true;
};

// ---------------- 受击反馈 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCHitReactionData
{
	GENERATED_BODY()

	FZCHitReactionData();

	/** 旧单受击蒙太奇（兼容敌人/未授予受击 GA 的兜底；可留空） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "受击|旧兜底")
	TSoftObjectPtr<UAnimMontage> HitReactMontage;

	/**
	 * 四个受击动作蒙太奇（对应 GA_Anbi_Hit_H_Back / H_Front / L_Back / L_Front）：
	 *   - H = 重击受击（DamageInfo.bHeavyAttack）；L = 轻击
	 *   - Back = 背后受击（攻击从背后打来，力朝角色前方）；Front = 正面受击
	 * 由对应受击 GA 的 ApplyCharacterData 按自身类型读取；默认指向 AMT_Hit_* 资产
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "受击|蒙太奇")
	TSoftObjectPtr<UAnimMontage> HitHeavyBackMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "受击|蒙太奇")
	TSoftObjectPtr<UAnimMontage> HitHeavyFrontMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "受击|蒙太奇")
	TSoftObjectPtr<UAnimMontage> HitLightBackMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "受击|蒙太奇")
	TSoftObjectPtr<UAnimMontage> HitLightFrontMontage;

	/** 受击蒙太奇播放倍率（默认 1.0） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "受击|参数", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float HitReactionPlayRate = 1.0f;

	/**
	 * 受击蒙太奇混入时长（秒）：默认 0。
	 * RootMotionFromEverything 下混入期间根运动会按混合权重衰减；受击动画自带 104/203cm 位移，
	 * 混入 0 可完整保留击退位移并让受击动作立即打断当前姿态
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "受击|参数", meta = (ClampMin = "0.0"))
	float HitReactionBlendInTime = 0.0f;

	/** 受击蒙太奇混出时长（秒；被取消/兜底停止时用） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "受击|参数", meta = (ClampMin = "0.0"))
	float HitReactionBlendOutTime = 0.10f;

	/** 旧兜底：受击硬直时长（秒；仅未授予受击 GA 的角色/敌人使用） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "受击|旧兜底", meta = (ClampMin = "0.0"))
	float HitStunDuration = 0.25f;

	/** 旧兜底：击退强度（cm/s，仅未授予受击 GA 时施加；授予受击 GA 时位移由动画根运动提供） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "受击|旧兜底", meta = (ClampMin = "0.0"))
	float KnockbackStrength = 260.0f;
};

// ---------------- 连招与收招动画 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCComboAnimationData
{
	GENERATED_BODY()

	FZCComboAnimationData();

	/** 连招段配置资产（DA_Combo_Anbi） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "连招")
	TSoftObjectPtr<UZCComboDataAsset> ComboData;

	/** 单蒙太奇多 Section 连招动画（AMT_NormalAttack） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "连招")
	TSoftObjectPtr<UAnimMontage> ComboMontage;

	/** 每段普攻对应的收招动画（下标 0 = 第 1 段） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "收招")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> RecoveryAnimations;

	/** 收招动画混入时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "收招", meta = (ClampMin = "0.0"))
	float RecoveryBlendInTime = 0.18f;

	/** 收招动画混出时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "收招", meta = (ClampMin = "0.0"))
	float RecoveryBlendOutTime = 0.2f;

	/** 有收招动画的段是否先播完整攻击动画再接收招 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "收招")
	bool bPlayFullAttackBeforeRecovery = false;

	/** 停连招蒙太奇的混出时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "连招", meta = (ClampMin = "0.0"))
	float MontageBlendOutTime = 0.15f;

	/** 段时长是否由动画长度反推 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "连招")
	bool bDeriveSegmentDurationFromAnimation = true;

	/** 是否按段时长缩放蒙太奇播放速率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "连招")
	bool bSyncMontageRateToSegment = true;

	/** 连招衔接方式（取消后摇 / 排队衔接） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "连招")
	EZCComboChainMode ChainMode = EZCComboChainMode::QueueAtEnd;
};

// ---------------- 换人动画 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCCharacterSwitchData
{
	GENERATED_BODY()

	FZCCharacterSwitchData();

	/** 常规换人入场蒙太奇（默认 AMT_SwitchIn_Normal，内含入场动画 SK_Anbi08_Anbi_SwitchIn_Normal） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|入场")
	TSoftObjectPtr<UAnimMontage> SwitchInNormalMontage;

	/** 常规换人退场蒙太奇（默认 AMT_SwitchOut_Normal，内含退场动画 SK_Anbi08_Anbi_SwitchOut_Normal） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|退场")
	TSoftObjectPtr<UAnimMontage> SwitchOutNormalMontage;

	/** 换人弹刀动画（Parry_H_00_SwitchIn_Attack_Ex，Slot 动态蒙太奇） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|弹刀")
	TSoftObjectPtr<UAnimSequenceBase> AssistParryAnimation;

	/** 入场蒙太奇播放倍率（默认 1.0，夹到 [0.05, 4.0]） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|入场", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float SwitchInPlayRate = 1.0f;

	/** 入场蒙太奇混入时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|入场", meta = (ClampMin = "0.0"))
	float SwitchInBlendInTime = 0.06f;

	/** 入场蒙太奇混出时间（秒；被取消/被新动作顶替时停用） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|入场", meta = (ClampMin = "0.0"))
	float SwitchInBlendOutTime = 0.2f;

	/** 入场期间被移动输入打断时的快速混出时间（秒）：越小移动恢复越快，默认 0.08s */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|入场", meta = (ClampMin = "0.0"))
	float SwitchInMoveCancelBlendTime = 0.08f;

	/**
	 * 入场期间推着方向键时，入场蒙太奇先播到该时刻（秒）后才开始淡出（默认 1.0s）：
	 * 例如 1.0s 时开始 0.08s 混出，约 1.08s 恢复移动；超过该时刻才按方向键则立即淡出。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|入场", meta = (ClampMin = "0.0"))
	float SwitchInMoveCancelTime = 1.0f;

	/** 退场蒙太奇播放倍率（默认 1.0，夹到 [0.05, 4.0]） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|退场", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float SwitchOutPlayRate = 1.0f;

	/** 退场蒙太奇混入时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|退场", meta = (ClampMin = "0.0"))
	float SwitchOutBlendInTime = 0.06f;

	/** 退场蒙太奇混出时间（秒；退场被提前取消时停用蒙太奇用） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|退场", meta = (ClampMin = "0.0"))
	float SwitchOutBlendOutTime = 0.2f;

	/** 退场蒙太奇缺失/加载失败时的兜底时长（秒；退场期间无碰撞无敌，到点隐藏休眠） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "换人|退场", meta = (ClampMin = "0.05"))
	float SwitchOutFallbackDuration = 0.9333f;
};

// ---------------- 普攻连段（GA_Anbi_L1~L4） ----------------
/**
 * 普攻单段配置（新规范：一段普攻 = 一个 GA + 一个蒙太奇）。
 * 蒙太奇内部已包含「攻击序列 + 收招序列」两段（如 AMT_NormalAttack_End_1 = L1_00_Attack + L1_01_End）；
 * 攻击序列结束时若已缓存下一次攻击输入，就不播收招序列，直接混合衔接到下一段 GA 的蒙太奇。
 */
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCNormalAttackSegmentData
{
	GENERATED_BODY()

	/** 该段普攻蒙太奇（默认 AMT_NormalAttack_End_1~4） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimMontage> Montage;

	/**
	 * 攻击片段播放起始时间点（秒，蒙太奇时间轴）：蒙太奇从此处开始播放（InTimeToStartMontageAt）。
	 * 默认 0 = 从蒙太奇开头播放；用于跳过蒙太奇开头不需要的部分。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画", meta = (ClampMin = "0.0"))
	float AttackPhaseStartTime = 0.0f;

	/**
	 * 攻击片段播放终止时间点（秒，蒙太奇时间轴）：到达该时刻视为攻击序列结束、进入收招序列。
	 * 默认 0 = 自动取蒙太奇第一段动画序列结束时间（与旧行为一致）；
	 * 填 > 0 的秒数则使用该值（夹到蒙太奇总长），可提前/延后结束攻击片段。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画", meta = (ClampMin = "0.0"))
	float AttackPhaseEndTime = 0.0f;

	/**
	 * 输入缓存窗口起点（占有效攻击片段时长的比例 0~1；有效时长 = 终止 − 起始）。
	 * 早于该时刻按攻击键视为"过早"，不缓存；0 表示攻击片段一开始就接受缓存。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "输入缓存", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BufferWindowStartRatio = 0.0f;

	/**
	 * 输入缓存窗口终点（占有效攻击片段时长的比例 0~1；有效时长 = 终止 − 起始）。
	 * 窗口内按攻击键会缓存并在攻击片段末尾衔接到下一段；晚于该时刻（已进入收招）视为"过晚"，不缓存，完整播放收招后结束。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "输入缓存", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BufferWindowEndRatio = 1.0f;

	/**
	 * 有下一步操作输入（本段攻击输入已缓存）时，本段蒙太奇「第一段动画序列（攻击序列）」的播放倍率。
	 * 没有缓存下一步输入时攻击序列按完整比例 1.0 播放；进入收招序列后始终按 1.0 播放（收招不受此倍率影响）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float AttackPhasePlayRate = 1.2f;
};
// ---------------- 完美普攻变招 ----------------
/**
 * 完美变招单段配置（参数含义参考普攻连段 FZCNormalAttackSegmentData）。
 * 蒙太奇内部同样包含「攻击序列 + 收招序列」两段，例如：
 *   [0] GA_Anbi_L3_Perfect：默认复用普攻 L3 蒙太奇 AMT_NormalAttack_End_3；
 *   [1] GA_Anbi_L4_Perfect：默认播放 AMT_NormalAttack_End_Perfect_4。
 * 触发：在普攻 L3 攻击序列最后 PerfectInputWindow 秒内按攻击键 → 不走正常 L4，改走完美变招链。
 */
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCPerfectAttackSegmentData
{
	GENERATED_BODY()

	/** 该完美变招段蒙太奇（默认：L3_Perfect=AMT_NormalAttack_End_3；L4_Perfect=AMT_NormalAttack_End_Perfect_4） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimMontage> PerfectAttackMontage;

	/**
	 * 攻击片段播放起始时间点（秒，蒙太奇时间轴）：蒙太奇从此处开始播放（InTimeToStartMontageAt）。
	 * 默认 0 = 从蒙太奇开头播放；用于跳过蒙太奇开头不需要的部分。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画", meta = (ClampMin = "0.0"))
	float AttackStartTime = 0.0f;

	/**
	 * 攻击片段播放终止时间点（秒，蒙太奇时间轴）：到达该时刻视为攻击序列结束、进入收招序列。
	 * 默认 0 = 自动取蒙太奇第一段动画序列结束时间（与旧行为一致）；
	 * 填 > 0 的秒数则使用该值（夹到蒙太奇总长），可提前/延后结束攻击片段。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画", meta = (ClampMin = "0.0"))
	float AttackEndTime = 0.0f;

	/**
	 * 输入缓存窗口起点（占有效攻击片段时长的比例 0~1；有效时长 = 终止 − 起始）。
	 * 早于该时刻按攻击键视为"过早"，不缓存；0 表示攻击片段一开始就接受缓存。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "输入缓存", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BufferWindowStartRatio = 0.0f;

	/**
	 * 输入缓存窗口终点（占有效攻击片段时长的比例 0~1；有效时长 = 终止 − 起始）。
	 * 窗口内按攻击键会缓存并在攻击片段末尾衔接到下一段；晚于该时刻（已进入收招）视为"过晚"，不缓存，完整播放收招后结束。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "输入缓存", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BufferWindowEndRatio = 1.0f;

	/**
	 * 有下一步操作输入（本段攻击输入已缓存）时，本段蒙太奇「第一段动画序列（攻击序列）」的播放倍率。
	 * 没有缓存下一步输入时攻击序列按完整比例 1.0 播放；进入收招序列后始终按 1.0 播放（收招不受此倍率影响）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float AttackPhasePlayRate = 1.2f;
};

/** 普攻连段配置（L1~L4 依次衔接） */
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCNormalAttackComboData
{
	GENERATED_BODY()

	FZCNormalAttackComboData();

	/** L1~L4 各段配置（按顺序，开局默认填好 4 段蒙太奇与缓存窗口） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "连段")
	TArray<FZCNormalAttackSegmentData> Segments;

	/** 衔接下一段时的交叉混合时长（秒）：本段蒙太奇混出与下一段蒙太奇混入共用 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "连段", meta = (ClampMin = "0.0"))
	float ComboTransitionBlendTime = 0.10f;

	/** 被外部取消（受击 / 闪避 / 特殊技 / 换人等）时本段蒙太奇混出时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "连段", meta = (ClampMin = "0.0"))
	float CancelBlendOutTime = 0.10f;

	/** 完美变招普攻配置：[0]=L3_Perfect（普攻 L3 完美输入判定），[1]=L4_Perfect（完美普攻 L4） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "完美变招")
	TArray<FZCPerfectAttackSegmentData> PerfectSegments;

	/**
	 * 完美普攻输入窗口（秒）：在普攻 L3 攻击序列最后该时长内按攻击键，
	 * 不触发正常普攻 L4，而是触发 GA_Anbi_L4_Perfect（默认 0.5s）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "完美变招", meta = (ClampMin = "0.0"))
	float PerfectInputWindow = 0.5f;
};

// ---------------- 普攻分支技（右键：普通分支 / 完美技能） ----------------
/**
 * 普攻分支技配置（两种表现形式，按能量选择）：
 *   - 能量不足 → GA_Anbi_Branch_Normal（普通分支，默认播放 AMT_Skill_Normal）
 *   - 能量足够 → GA_Anbi_Skill（完美技能，默认播放 AMT_Skill_Perfect；释放时消耗 EnergyCost）
 * 攻击片段（[AttackPhaseStartTime, AttackPhaseEndTime]）结束后为收招式序列：
 *   - 无后续输入（普攻 / 移动）→ 完整播放整个蒙太奇
 *   - 有后续输入 → 跳过/打断收招部分（普攻输入接回普通普攻第 1 段，移动输入结束技能交还移动）
 */
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCSkillBranchData
{
	GENERATED_BODY()

	FZCSkillBranchData();

	/** 完美技能能量门槛与消耗：能量 ≥ 本值释放 GA_Anbi_Skill（并消耗该值），不足则释放 GA_Anbi_Branch_Normal */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "能量", meta = (ClampMin = "0.0"))
	float EnergyCost = 40.0f;

	/** 普通分支段配置（GA_Anbi_Branch_Normal；默认 AMT_Skill_Normal，攻击片段 0~1.0s，1s 后为合并的收招） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "普通分支", meta = (ShowOnlyInnerProperties))
	FZCNormalAttackSegmentData BranchNormalSegment;

	/** 完美技能段配置（GA_Anbi_Skill；默认 AMT_Skill_Perfect，攻击片段终止 0=自动取第一段动画序列结束） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "完美技能", meta = (ShowOnlyInnerProperties))
	FZCNormalAttackSegmentData PerfectSkillSegment;

	/**
	 * L3 变招技能（GA_Anbi_L4_Skill）普通形态：能量不足时播放。
	 * 默认 AMT_NormalAttack_3toNormalSkill（攻击与收招合并在同一条动画序列：0~0.5s 为攻击片段、之后为收招）
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "L3变招技能", meta = (ShowOnlyInnerProperties))
	FZCNormalAttackSegmentData L4SkillNormalSegment;

	/**
	 * L3 变招技能（GA_Anbi_L4_Skill）完美形态：能量足够时播放并消耗 EnergyCost。
	 * 默认 AMT_NormalAttack_3toPerfectSkill（含独立攻击序列 + 收招序列；终止 0 = 自动取第一段动画序列结束）
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "L3变招技能", meta = (ShowOnlyInnerProperties))
	FZCNormalAttackSegmentData L4SkillPerfectSegment;

	/** 切到分支技 / 接回普攻 / 被打断时的混合时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float TransitionBlendTime = 0.10f;

	/** 技能被取消/结束时混出时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float CancelBlendOutTime = 0.10f;

	/**
	 * 完美技能形态是否整段无敌（默认 true）：GA_Anbi_Skill 与 GA_Anbi_L4_Skill 的完美形态
	 * 激活期间挂 State.Invincible（伤害丢弃、受击 GA 被阻挡）；普通形态不无敌，可被受击打断
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "完美技能", meta = (DisplayName = "完美技能整段无敌"))
	bool bInvincibleDuringPerfectSkill = true;
};

// ---------------- 冲刺攻击 / 闪避反击（GA_Anbi_RushAttack） ----------------
/**
 * 冲刺攻击与闪避反击共用的单段段配置：
 *   - 触发：闪避反击窗口内按左键（DodgeCounter），或奔跑状态（State.Running）下第一次按左键（DashAttack）
 *   - 默认蒙太奇 AMT_RushAttack：第一条动画序列前 1.0s 为攻击片段，之后为收招
 *   - 后续普攻输入 → 攻击片段末尾忽略收招，切回普通普攻第 2 段（L2）；无输入 → 完整播完
 */
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCRushAttackData
{
	GENERATED_BODY()

	FZCRushAttackData();

	/** 冲刺攻击 / 闪避反击段配置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "冲刺攻击", meta = (ShowOnlyInnerProperties))
	FZCNormalAttackSegmentData RushSegment;

	/**
	 * 冲刺攻击蒙太奇的混入时长（秒，从 Run/Idle 切入 AMT_RushAttack 时）。
	 *
	 * 注意：RootMotionFromEverything 模式下，蒙太奇混入期间提取的根运动按混合权重（0→1）缩放；
	 * 而 AMT_RushAttack 的前冲根位移几乎全部集中在前 0.35s（约 475cm / 总计约 520cm）。
	 * 若沿用普攻段间混合时长（0.3s 左右）作为混入，这段位移会被权重衰减掉一大截。
	 * 默认 0 = 立即进入蒙太奇（完整保留全部前冲位移）；调大可使动作姿势过渡更柔和，但会相应减少实际前冲距离。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "冲刺攻击|混合", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BlendInTime = 0.0f;
};

/**
 * 玩家角色数据资产（统一配置入口，详见文件顶部说明）。
 */
UCLASS(BlueprintType)
class ZC_COMBAT_API UZCCharacterDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** 基础属性 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|基础属性", meta = (ShowOnlyInnerProperties))
	FZCCharacterAttributeData Attributes;

	/** 战斗组件参数（判定 / 失衡 / 资源 / 窗口） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|战斗参数", meta = (ShowOnlyInnerProperties))
	FZCCharacterCombatData Combat;

	/** 受击反馈 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|受击", meta = (ShowOnlyInnerProperties))
	FZCHitReactionData HitReaction;

	/** 连招与收招动画（旧 UZCComboComponent 使用，保留兼容） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|连招动画", meta = (ShowOnlyInnerProperties))
	FZCComboAnimationData Combo;

	/** 换人动画 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|换人动画", meta = (ShowOnlyInnerProperties))
	FZCCharacterSwitchData Switch;

	/** 普攻连段（GA_Anbi_L1~L4：逐段蒙太奇与输入缓存区间） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|普攻连段", meta = (ShowOnlyInnerProperties))
	FZCNormalAttackComboData NormalAttack;

	/** 闪避技能配置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|技能", meta = (ShowOnlyInnerProperties))
	FZCDodgeAbilityConfig Dodge;

	/** 弹刀 / 招架技能配置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|技能", meta = (ShowOnlyInnerProperties))
	FZCParryAbilityConfig Parry;

	/** 连携技配置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|技能", meta = (ShowOnlyInnerProperties))
	FZCChainAttackConfig ChainAttack;

	/** 终结技配置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|技能", meta = (ShowOnlyInnerProperties))
	FZCUltimateConfig Ultimate;

	/** 支援突击配置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|技能", meta = (ShowOnlyInnerProperties))
	FZCAssistAttackConfig AssistAttack;

	/** 普攻分支技（右键：能量不足 GA_Anbi_Branch_Normal，能量足够 GA_Anbi_Skill） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|技能", meta = (ShowOnlyInnerProperties))
	FZCSkillBranchData BranchSkill;

	/** 冲刺攻击 / 闪避反击（GA_Anbi_RushAttack，默认 AMT_RushAttack） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|技能", meta = (ShowOnlyInnerProperties))
	FZCRushAttackData RushAttack;
};
