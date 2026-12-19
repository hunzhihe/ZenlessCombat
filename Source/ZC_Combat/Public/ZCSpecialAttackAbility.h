// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCSpecialAttackAbility.generated.h"

class UAnimSequenceBase;
class UAnimMontage;
class UZCCharacterDataAsset;
struct FZCSpecialAttackConfig;

/**
 * 特殊技 / 强化特殊技（阶段四扩展：E 键触发）。
 *
 * 规则（参考 ZZZ 大小循环：普攻积攒能量 → 强化特殊技 → 攒失衡）：
 *   - 按 E 时按当前能量自动判定：能量 ≥ EnhancedEnergyCost → 强化特殊技（消耗能量，高倍率/高失衡/重击/无敌帧）；
 *     能量不足 → 普通特殊技（不消耗能量，倍率与失衡倍率较低，非重击）
 *   - 重击（强化特殊技）：命中"失衡中"的敌人可触发连携 QTE 窗口（复用 CombatComponent 既有重击链路）
 *   - 动画：默认 SK_Anbi04_Anbi_Skill_Normal_00_Attack_Branch_04（1.70s，根运动前冲）；
 *     安比暂无强化专用动画，EnhancedSpecialAnimation 默认与普通共用（后续角色可单独配）
 *   - 打断关系：
 *       · 起手可打断当前攻击（连招/收招）与招架姿态（CancelAttackingAbilities(this) 排除自己 + CancelAbilitiesByTag(Ability.Parry)）
 *       · 本技能 AssetTags 含 State.Attacking（闪避/弹刀/受击的 CancelAttackingAbilities 能取消它）
 *       · ActivationOwnedTags 含 State.SpecialAttacking：动画实例据此暂停朝向跟随/TurnBack，且防止 E 连按重入
 *
 * 动画播放走 DefaultSlot 动态蒙太奇；命中时刻（HitDelay）做一次身前扫掠（CombatComponent::PerformMeleeAttack）。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCSpecialAttackAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCSpecialAttackAbility();

	/** 本次释放是否为强化特殊技（ActivateAbility 时按当前能量判定） */
	UFUNCTION(BlueprintPure, Category = "ZC|Special")
	bool IsEnhancedSpecial() const { return bEnhancedSpecial; }

	/** 应用角色数据资产中的特殊技配置段（普通/强化动画、倍率、能耗、时序、混合） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

protected:
	/** 把一份特殊技配置写入技能字段（构造时用默认配置，运行时用数据资产） */
	void ApplyConfig(const FZCSpecialAttackConfig& Config);
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	/** 命中时刻：身前近战判定（伤害/失衡/重击按本次普通或强化取值） */
	void ApplySpecialHit();

	/** 动画播完：正常结束技能恢复操作 */
	void FinishSpecial();

	/** 清理无敌标签（幂等） */
	void ClearInvincible();

	/** 停掉特殊技动画（技能被取消/结束时） */
	void StopSpecialMontage();

	// ---------------- 配置：动画 ----------------
	/** 普通特殊技动画（默认 SK_Anbi04_Anbi_Skill_Normal_00_Attack_Branch_04，1.70s） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special")
	TSoftObjectPtr<UAnimSequenceBase> SpecialAnimation;

	/**
	 * 强化特殊技专用动画（可选）。
	 * 留空或未配置时复用 SpecialAnimation；安比暂只有 Skill_Normal_00 一套技能动作。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special")
	TSoftObjectPtr<UAnimSequenceBase> EnhancedSpecialAnimation;

	// ---------------- 配置：数值 ----------------
	/** 普通特殊技伤害倍率 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special", meta = (ClampMin = "0.0"))
	float NormalDamageMultiplier = 1.6f;

	/** 普通特殊技失衡倍率（Impact × 本值） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special", meta = (ClampMin = "0.0"))
	float NormalDazeMultiplier = 1.8f;

	/** 强化特殊技伤害倍率 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special", meta = (ClampMin = "0.0"))
	float EnhancedDamageMultiplier = 3.0f;

	/** 强化特殊技失衡倍率（核心循环：快速积攒失衡值） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special", meta = (ClampMin = "0.0"))
	float EnhancedDazeMultiplier = 2.8f;

	/** 强化特殊技能量消耗（当前能量 ≥ 本值才升级为强化） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special", meta = (ClampMin = "0.0"))
	float EnhancedEnergyCost = 40.0f;

	// ---------------- 配置：时序 ----------------
	/** 命中延迟（秒）：动画中段做一次近战判定 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special", meta = (ClampMin = "0.0"))
	float HitDelay = 0.5f;

	/** 强化特殊技无敌帧时长（秒）：起手挂 State.Invincible，到点或技能结束移除 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special", meta = (ClampMin = "0.0"))
	float EnhancedIFrameDuration = 0.8f;

	/** 缺少动画时的兜底持续时长（秒；与 Skill_Normal_00 实际长度 1.70s 对齐） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special", meta = (ClampMin = "0.1"))
	float FallbackDuration = 1.7f;

	/** 动画混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.08f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.2f;

	/** 强化特殊技是否按重击结算（命中失衡敌人可开连携 QTE 窗口） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Special")
	bool bEnhancedHeavyAttack = true;

private:
	/** 当前正在播的特殊技动态蒙太奇 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveSpecialMontage;

	/** 本次是否为强化特殊技 */
	bool bEnhancedSpecial = false;

	/** 本次命中使用的伤害/失衡倍率（起手时按普通/强化固化） */
	float ActiveDamageMultiplier = 1.6f;
	float ActiveDazeMultiplier = 1.8f;

	/** 是否已挂上无敌标签（避免重复加/重复删） */
	bool bInvincibleApplied = false;

	FTimerHandle HitTimerHandle;
	FTimerHandle EndTimerHandle;
	FTimerHandle InvincibleTimerHandle;
};
