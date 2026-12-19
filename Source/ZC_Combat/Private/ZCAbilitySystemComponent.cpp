// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCAbilitySystemComponent.h"

#include "AbilitySystemGlobals.h"
#include "GameplayAbilitySpec.h"
#include "GameplayTagContainer.h"
#include "ZCCharacterDataAsset.h"
#include "ZCGameplayAbility.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCAbilitySystemComponent::UZCAbilitySystemComponent()
{
	// 单机项目：不参与网络复制，避免无谓的带宽与激活预测开销
	SetIsReplicatedByDefault(false);

	// 阶段一不使用 GameplayCue 的批量转发，保持默认即可；
	// 后续 ZC_Presentation 接管表现时再统一打开。
}

void UZCAbilitySystemComponent::GrantAbility(TSubclassOf<UGameplayAbility> AbilityClass)
{
	if (!AbilityClass)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[ASC] GrantAbility 收到空技能类，已忽略"));
		return;
	}

	// GrantAbility 内部会对同类技能做去重，重复调用不会叠加授予
	FGameplayAbilitySpec Spec(AbilityClass, 1, INDEX_NONE, this);
	GiveAbility(Spec);

	UE_LOG(LogZCCombat, Verbose, TEXT("[ASC] 已授予技能 %s"), *AbilityClass->GetName());
}

void UZCAbilitySystemComponent::GrantAbilities(const TArray<TSubclassOf<UGameplayAbility>>& AbilityClasses)
{
	// 逐个授予；GrantAbility 内部已做空指针检查与去重，这里无需再判断
	for (const TSubclassOf<UGameplayAbility>& AbilityClass : AbilityClasses)
	{
		GrantAbility(AbilityClass);
	}
}

bool UZCAbilitySystemComponent::TryActivateAbilityByClassSafe(TSubclassOf<UGameplayAbility> AbilityClass)
{
	if (!AbilityClass)
	{
		return false;
	}

	const bool bActivated = TryActivateAbilityByClass(AbilityClass);
	UE_LOG(LogZCCombat, Verbose, TEXT("[ASC] 尝试激活 %s：%s"),
		*AbilityClass->GetName(), bActivated ? TEXT("成功") : TEXT("失败（可能未授予或被 Tag 阻塞）"));
	return bActivated;
}

void UZCAbilitySystemComponent::CancelAbilitiesByTag(const FGameplayTag& Tag)
{
	FGameplayTagContainer Tags;
	Tags.AddTag(Tag);
	CancelAbilities(&Tags);
}

void UZCAbilitySystemComponent::CancelAttackingAbilities(UGameplayAbility* IgnoreAbility)
{
	FGameplayTagContainer Tags;
	Tags.AddTag(ZCGameplayTags::State_Attacking);
	CancelAbilities(&Tags, nullptr, IgnoreAbility);
}

void UZCAbilitySystemComponent::ApplyCharacterDataToAbilities(const UZCCharacterDataAsset& Data)
{
	int32 AppliedCount = 0;

	for (FGameplayAbilitySpec& Spec : GetActivatableAbilities())
	{
		// 只改 InstancedPerActor 的实例：没有实例（未激活创建）时不碰 CDO，避免污染其他角色
		UGameplayAbility* Instance = Spec.GetPrimaryInstance();
		UZCGameplayAbility* ZCAbility = Cast<UZCGameplayAbility>(Instance);
		if (!ZCAbility)
		{
			continue;
		}

		ZCAbility->ApplyCharacterData(Data);
		++AppliedCount;
	}

	UE_LOG(LogZCCombat, Verbose, TEXT("[角色数据] 已向 %d 个技能实例下发数据配置（%s）"),
		AppliedCount, *Data.GetName());
}
