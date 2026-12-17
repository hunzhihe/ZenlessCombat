// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCParryAbility.generated.h"

/**
 * 弹刀/招架技能（阶段三 T4-lite：单角色原地招架窗口，不含换人）。
 *
 * 流程：
 *   1. CommitAbility（死亡 / 受击硬直 / 闪避中不可招架）
 *   2. 取消当前攻击技能（ASC->CancelAttackingAbilities，连招蒙太奇/收招一并收掉）
 *   3. 进入招架窗口 ParryWindow 秒：期间自己持有 State.Parrying（ActivationOwnedTags）
 *      - 敌人攻击命中（ApplyDamageToActor）发现目标带 State.Parrying：
 *          伤害直接丢弃 → 调用受击方 CombatComponent::NotifyAttackParried
 *          → 弹刀成功：消耗窗口（取消本技能）→ 攻击者硬直 → 广播 OnParrySuccess
 *      - 窗口内无人打中：计时结束正常 EndAbility（失败/空挥）
 *   4. 结束后 State.Parrying 自动移除，不存在残留窗口
 *
 * 后续换人弹刀：把"打开窗口"的时机从 Q/E 按键改到换人切入瞬间即可，判定逻辑复用。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCParryAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCParryAbility();

protected:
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

	/** 招架窗口计时到点：失败（窗口内未弹到）正常结束 */
	void FinishParryWindow();

	/** 招架窗口时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Parry", meta = (ClampMin = "0.05"))
	float ParryWindow = 0.30f;

private:
	FTimerHandle ParryEndTimerHandle;

	/** 本次窗口是否已成功弹刀（成功时由 CombatComponent 取消本技能，仅用于日志区分） */
	bool bParrySucceeded = false;
};
