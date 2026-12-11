// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCGameplayAbility.h"

#include "GameFramework/Character.h"
#include "ZCCombatComponent.h"

UZCGameplayAbility::UZCGameplayAbility()
{
	// 每个角色各持有一份技能实例，便于保存"当前连段"等状态
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	// 单机项目，预测执行即可，不涉及服务器回滚
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
}

ACharacter* UZCGameplayAbility::GetAvatarCharacter() const
{
	return Cast<ACharacter>(GetAvatarActorFromActorInfo());
}

UZCCombatComponent* UZCGameplayAbility::GetAvatarCombatComponent() const
{
	const AActor* AvatarActor = GetAvatarActorFromActorInfo();
	return AvatarActor ? AvatarActor->FindComponentByClass<UZCCombatComponent>() : nullptr;
}
