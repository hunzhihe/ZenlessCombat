// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCAbilityConfigs.generated.h"

class UAnimSequenceBase;
class UAnimMontage;

/**
 * 玩家技能配置段（由 UZCCharacterDataAsset 统一持有）。
 *
 * 每个技能把自己的动画引用、时序与数值参数收拢到一个 USTRUCT 里：
 *   - 技能类构造时用默认配置初始化自身字段（C++ 内置默认值）
 *   - 运行时角色数据资产通过 UZCGameplayAbility::ApplyCharacterData 下发给技能实例
 * 这样策划只需在角色数据资产的细节面板里改一处，不用改代码，也不用为每个技能建蓝图子类。
 */

// ---------------- 闪避 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCDodgeAbilityConfig
{
	GENERATED_BODY()

	FZCDodgeAbilityConfig();

	/** 无移动输入时播放的后闪动画 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimSequenceBase> BackEvadeAnimation;

	/** 有移动输入时播放的前冲闪避动画 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimSequenceBase> FrontEvadeAnimation;

	/** 前闪持续时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.05"))
	float FrontDodgeDuration = 0.4f;

	/** 后闪持续时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.05"))
	float BackDodgeDuration = 0.55f;

	/** 无敌帧时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.0"))
	float IFrameDuration = 0.35f;

	/** 完美闪避窗口（秒，从起手开始计） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.0"))
	float PerfectDodgeWindow = 0.30f;

	/**
	 * 闪避反击输入缓存窗口（秒，从按下闪避起手开始计）。
	 * 只要按下闪避键就无条件开启（无论本次闪避是否挡下攻击/是否完美闪避）：
	 * 窗口内按左键即进入 DodgeCounter 槽位触发 GA_Anbi_RushAttack（闪避反击），消耗本窗口。
	 * 若期间触发完美闪避，兜底按 Combat.DodgeCounterWindowDuration（默认 1.2s）重开/延长。
	 * 默认 0.55s 覆盖后闪全程（0.55s），前闪（0.4s）结束后仍留一点输入缓冲。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.0"))
	float DodgeCounterInputWindow = 0.55f;

	/**
	 * 敌人攻击前摇（预警，默认 1.0s，State.EnemyWindup）期间按下闪避键是否直接算闪避成功：
	 * 开启时闪避起手会给所有处于前摇的攻击者登记"前摇期间已闪避"，
	 * 本次攻击接触点确认时无论无敌帧是否结束，都按完美闪避结算（开闪避反击窗口）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "规则")
	bool bGuaranteeDodgeDuringEnemyWindup = true;

	/** 动画混入时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.05f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.18f;
};

// ---------------- 弹刀 / 招架 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCParryAbilityConfig
{
	GENERATED_BODY()

	FZCParryAbilityConfig();

	/** 招架窗口时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.05"))
	float ParryWindow = 0.30f;

	/** 招架姿态动画 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimSequenceBase> ParryWindowAnimation;

	/** 弹刀成功动作 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimSequenceBase> ParrySuccessAnimation;

	/** 动画混入时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.05f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.15f;
};

// ---------------- 换人弹刀（招架支援 GA_Parry_L / GA_Parry_H） ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCAssistParryConfig
{
	GENERATED_BODY()

	FZCAssistParryConfig();

	/** 轻攻击前摇对应的弹刀蒙太奇（GA_Parry_L，默认 AMT_Parry_L，约 2.97s） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimMontage> LightParryMontage;

	/** 重攻击前摇对应的弹刀蒙太奇（GA_Parry_H，默认 AMT_Parry_H，约 4.90s） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimMontage> HeavyParryMontage;

	/**
	 * 招架支援弹刀瞬间通知名（轻击弹刀 AMT_Parry_L 中的 PlayMontageNotify 名称）：
	 * 敌人攻击判定到达后从该通知时刻开始播放 AMT_Parry_L；相机在收到该通知瞬间切到弹刀瞬间视角并开始震动。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	FName ParryMomentNotifyName = TEXT("招架支援弹刀瞬间");

	/**
	 * 招架判定窗口（秒，从 GA 起手开始计）：窗口内被敌人命中即弹刀成功。
	 * 默认 1.2s：覆盖敌人完整 1.0s 前摇（前摇刚开始就按换人，1.0s 后敌人出手时仍在窗口内）+ 0.2s 余量
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.05"))
	float ParryWindow = 1.2f;

	/** 弹刀蒙太奇播放倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "参数", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float PlayRate = 1.0f;

	/** 蒙太奇混入时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.06f;

	/** 蒙太奇混出时间（秒；被取消/中断时停止蒙太奇用） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.2f;

	/** 蒙太奇缺失/加载失败时的兜底时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "参数", meta = (ClampMin = "0.1"))
	float FallbackDuration = 3.0f;

	// ---------------- 轻击弹刀（GA_Parry_L）：B 从 A 正后方出发的位移距离 ----------------
	/**
	 * 轻击弹刀 B 的出发距离（cm，B 位于 A 正后方该距离处，AMT_Parry_L 的根运动位移走完恰好到达 A 原位置）。
	 * 0 = 自动按整段 AMT_Parry_L 的根运动总位移计算（实测约 222cm）；> 0 时用该值覆盖。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "轻击弹刀", meta = (ClampMin = "0.0"))
	float LightParryApproachDistanceOverride = 0.0f;

	/** 根运动总位移自动计算失败时的兜底距离（cm，默认 220，对应 AMT_Parry_L） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "轻击弹刀", meta = (ClampMin = "0.0"))
	float FallbackApproachDistance = 220.0f;

	// ---------------- 重击弹刀（GA_Parry_H）：等待姿势 → 定格击退 1 秒 → 恢复播放 ----------------
	/** 重击弹刀等待姿势蒙太奇（默认 AMT_Parry_Start；只取开头姿势定格，蒙太奇本身不播放走时） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "重击弹刀")
	TSoftObjectPtr<UAnimMontage> HeavyStartMontage;

	/** 重击弹刀：AMT_Parry_H 恢复播放的起始时间点（秒，攻击序列第 1 秒的时刻 = 1.0） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "重击弹刀", meta = (ClampMin = "0.0"))
	float HeavyResumeTime = 1.0f;

	/** 重击弹刀：在恢复时间点定格（被重击击退）的时长（秒，默认 1.0） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "重击弹刀", meta = (ClampMin = "0.0"))
	float HeavyFreezeDuration = 1.0f;

	/** 重击弹刀：定格期间被击退的距离（cm，默认 200） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "重击弹刀", meta = (ClampMin = "0.0"))
	float HeavyKnockbackDistance = 200.0f;

	/** 重击弹刀：等待敌人攻击判定到达（招架成功）的最长等待时间（秒；超时则从 0 秒正常播放 AMT_Parry_H） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "重击弹刀", meta = (ClampMin = "0.1"))
	float HeavyWaitTimeout = 2.0f;

	/** 轻击弹刀：等待敌人攻击判定到达（招架成功）的最长等待时间（秒；超时则从 0 秒正常播放 AMT_Parry_L） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "轻击弹刀", meta = (ClampMin = "0.1"))
	float LightWaitTimeout = 2.0f;
};

// ---------------- 连携技 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCChainAttackConfig
{
	GENERATED_BODY()

	FZCChainAttackConfig();

	/** 连携技动画 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimSequenceBase> ChainAttackAnimation;

	/** 连携伤害倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float ChainDamageMultiplier = 2.5f;

	/** 连携失衡倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float ChainDazeMultiplier = 1.0f;

	/** 命中延迟（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.0"))
	float HitDelay = 0.38f;

	/** 无敌持续时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.0"))
	float IFrameDuration = 1.6f;

	/** 缺少动画时的兜底时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.1"))
	float FallbackDuration = 1.0f;

	/** 连携奖励：喧响值 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float ChainDecibelGain = 300.0f;

	/** 连携奖励：支援点数 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float ChainSupportPointGain = 1.0f;

	/** 动画混入时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.08f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.2f;
};

// ---------------- 终结技 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCUltimateConfig
{
	GENERATED_BODY()

	FZCUltimateConfig();

	/** 终结技动画（旧 UZCUltimateAbility：单条动画序列） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimSequenceBase> UltimateAnimation;

	/** 终结技蒙太奇（新 GA_Anbi_Ultimate：默认 AMT_UltimateAttack，攻击序列 2.9s + 收招序列 2.0s） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimMontage> UltimateMontage;

	/** 伤害倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float UltimateDamageMultiplier = 6.0f;

	/** 失衡倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float UltimateDazeMultiplier = 3.0f;

	/** 命中延迟（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.0"))
	float HitDelay = 1.4f;

	/** 缺少动画时的兜底时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.1"))
	float FallbackDuration = 2.9f;

	/** 动画混入时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.1f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.25f;

	/** 整段无敌 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "规则")
	bool bInvincibleDuringUltimate = true;

	/** 是否按重击结算 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "规则")
	bool bHeavyAttack = true;
};

// ---------------- 支援突击 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCAssistAttackConfig
{
	GENERATED_BODY()

	FZCAssistAttackConfig();

	/** 支援突击动画 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimSequenceBase> AssistAttackAnimation;

	/** 伤害倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float DamageMultiplier = 2.4f;

	/** 失衡倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float DazeMultiplier = 2.8f;

	/** 命中延迟（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.0"))
	float HitDelay = 0.6f;

	/** 有效动作时长（秒；≤0 用整段动画长度） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.0"))
	float ActiveDuration = 1.8f;

	/** 缺少动画时的兜底时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.1"))
	float FallbackDuration = 2.9f;

	/** 动画混入时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.08f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.2f;

	/** 是否按重击结算 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "规则")
	bool bHeavyAttack = true;
};
