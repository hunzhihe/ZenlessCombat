// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCComboAttackAbility.generated.h"

class UZCComboComponent;

/**
 * 连招技能：负责"一次连招"的技能生命周期。
 *
 * 关键设计：连招规则不写在技能里。技能只做三件事：
 *   1. 通过 GAS 检查能否起手（冷却、消耗、BlockedTag）
 *   2. 启动/停止连招组件
 *   3. 连招结束时把自己结束掉（保证 State.Attacking 之类的 OwnedTag 被正确清理）
 *
 * 这样连招时间轴、输入缓存、段间衔接全部留在 FZCComboRuntime / UZCComboComponent，
 * 后续接蒙太奇时只需让组件订阅动画事件，不用改技能逻辑。
 */
UCLASS()
class ZC_COMBAT_API UZCComboAttackAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCComboAttackAbility();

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

	/** 连招结束时回调：把技能自己收掉，释放 OwnedTag 与后续可激活状态 */
	UFUNCTION()
	void HandleComboEnded();

	/** 当前连招组件（激活期间有效） */
	UPROPERTY(Transient)
	TObjectPtr<UZCComboComponent> ComboComponent;
};
