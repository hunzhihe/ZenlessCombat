// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCUltimateAbility.generated.h"

class UAnimSequenceBase;
class UAnimMontage;
class UZCCharacterDataAsset;
struct FZCUltimateConfig;

/**
 * 终结技（阶段四扩展：R 键触发）。
 *
 * 规则（参考 ZZZ 核心循环：连携/强化特殊技积攒喧响值 → 满值释放终结技 → 清空量表）：
 *   - 资源门槛：喧响值（Decibel）必须达到上限（MaxDecibel，默认 3000）才可释放；
 *     在 CanActivateAbility 里用 CombatComponent::IsUltimateReady() 拦截未满时的激活
 *   - 释放即清空全部喧响值（CombatComponent::ConsumeUltimateCharge → Decibel = 0）
 *   - 表现：SK_Anbi04_Anbi_Ultimate_00_SwitchIn_Attack_Ex（2.90s，根运动入场攻击）
 *   - 整段无敌（State.Invincible 由技能起止成对加/删）：终结技为锁定动作，不可被闪避/弹刀/受击打断
 *   - 起手会取消当前攻击（连招/收招）、闪避、招架姿态；OwnedTag State.Ultimating：
 *     闪避/弹刀/连招/连携/特殊技的 ActivationBlockedTags 均含它，动画实例也据此暂停朝向跟随/TurnBack
 *   - 命中时刻（HitDelay）做一次身前近战扫掠，重击结算（命中失衡敌人可开连携窗口）
 *
 * 不把 State.Attacking 写入 AssetTags：避免起手时 CancelAttackingAbilities() 误取消自己；
 * 打断其余动作改由 State.Ultimating 阻挡 + 起手主动 Cancel 实现。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCUltimateAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCUltimateAbility();

	/** 喧响值未满 / 被状态阻挡时不允许激活 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** 应用角色数据资产中的终结技配置段（动画、倍率、时序、无敌/重击开关） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

protected:
	/** 把一份终结技配置写入技能字段（构造时用默认配置，运行时用数据资产） */
	void ApplyConfig(const FZCUltimateConfig& Config);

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

	/** 命中时刻：身前近战判定（高倍率、高失衡、重击） */
	void ApplyUltimateHit();

	/** 动画播完：正常结束技能恢复操作 */
	void FinishUltimate();

	/** 清理无敌标签（幂等） */
	void ClearInvincible();

	/** 停掉终结技动画（技能被取消/结束时） */
	void StopUltimateMontage();

	// ---------------- 配置 ----------------
	/** 终结技动画（默认 SK_Anbi04_Anbi_Ultimate_00_SwitchIn_Attack_Ex，2.90s，根运动入场） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Ultimate")
	TSoftObjectPtr<UAnimSequenceBase> UltimateAnimation;

	/** 伤害倍率（终结技为最高爆发） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Ultimate", meta = (ClampMin = "0.0"))
	float UltimateDamageMultiplier = 6.0f;

	/** 失衡倍率（Impact × 本值） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Ultimate", meta = (ClampMin = "0.0"))
	float UltimateDazeMultiplier = 3.0f;

	/** 命中延迟（秒）：动画中段做一次近战判定 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Ultimate", meta = (ClampMin = "0.0"))
	float HitDelay = 1.4f;

	/** 缺少动画时的兜底持续时长（秒；与 Ultimate_00 实际长度 2.90s 对齐） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Ultimate", meta = (ClampMin = "0.1"))
	float FallbackDuration = 2.9f;

	/** 动画混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Ultimate", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.1f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Ultimate", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.25f;

	/** 整段无敌：起手挂 State.Invincible，技能结束移除 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Ultimate")
	bool bInvincibleDuringUltimate = true;

	/** 是否按重击结算（命中失衡敌人可开连携窗口） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Ultimate")
	bool bHeavyAttack = true;

private:
	/** 当前正在播的终结技动态蒙太奇 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveUltimateMontage;

	/** 是否已挂上无敌标签（避免重复加/重复删） */
	bool bInvincibleApplied = false;

	FTimerHandle HitTimerHandle;
	FTimerHandle EndTimerHandle;
};
