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

// ---------------- 特殊技 / 强化特殊技 ----------------
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCSpecialAttackConfig
{
	GENERATED_BODY()

	FZCSpecialAttackConfig();

	/** 普通特殊技动画 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimSequenceBase> SpecialAnimation;

	/** 强化特殊技专用动画（留空则复用普通特殊技动画） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "动画")
	TSoftObjectPtr<UAnimSequenceBase> EnhancedSpecialAnimation;

	/** 普通特殊技伤害倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float NormalDamageMultiplier = 1.6f;

	/** 普通特殊技失衡倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float NormalDazeMultiplier = 1.8f;

	/** 强化特殊技伤害倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float EnhancedDamageMultiplier = 3.0f;

	/** 强化特殊技失衡倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float EnhancedDazeMultiplier = 2.8f;

	/** 强化特殊技能耗（能量 ≥ 本值自动升级） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "数值", meta = (ClampMin = "0.0"))
	float EnhancedEnergyCost = 40.0f;

	/** 命中延迟（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.0"))
	float HitDelay = 0.5f;

	/** 强化特殊技无敌帧时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.0"))
	float EnhancedIFrameDuration = 0.8f;

	/** 缺少动画时的兜底时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "时序", meta = (ClampMin = "0.1"))
	float FallbackDuration = 1.7f;

	/** 动画混入时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.08f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "混合", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.2f;

	/** 强化特殊技是否按重击结算 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "规则")
	bool bEnhancedHeavyAttack = true;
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
