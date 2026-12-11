// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCTestMeleeAbility.generated.h"

/**
 * 阶段一验证用近战攻击技能。
 *
 * 目的只有一个：打通"技能授予 → 激活 → 命中判定 → 伤害结算 → 属性变化"这条链路。
 * 因此它刻意保持简单：激活时立即做一次攻击判定，随后立即结束。
 *
 * 阶段二会由正式的多段普攻（Montage 驱动 + 攻击窗口 Notify）取代，
 * 该类届时保留为调试/自动化测试用的最小技能。
 */
UCLASS()
class ZC_COMBAT_API UZCTestMeleeAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCTestMeleeAbility();

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 本次攻击的伤害倍率，调它可以在不改代码的情况下观察伤害变化 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Attack", meta = (ClampMin = "0.0"))
	float DamageMultiplier = 1.0f;
};
