// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCParryAbility.h"

#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCParryAbility::UZCParryAbility()
{
	// AssetTags 必须含 Ability.Parry：闪避/其他技能可用 CancelAbilitiesByTag(Ability.Parry) 取消它
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_Parry);
	SetAssetTags(AssetTags);

	// 死亡 / 受击硬直 / 闪避中不能招架
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Hit);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dodging);

	// 技能激活期间 ASC 持有 State.Parrying：伤害结算层看到它就进入弹刀判定分支；
	// EndAbility 时自动移除，不会残留窗口
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Parrying);
}

void UZCParryAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[弹刀] 提交失败（死亡/硬直/闪避等限制）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UZCAbilitySystemComponent* ASC = ActorInfo ? Cast<UZCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	ACharacter* Avatar = GetAvatarCharacter();
	if (!ASC || !Avatar)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 弹刀取消链：取消当前攻击技能（连招蒙太奇/收招一并收掉）
	ASC->CancelAttackingAbilities();

	bParrySucceeded = false;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ParryEndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCParryAbility::FinishParryWindow),
			FMath::Max(ParryWindow, 0.05f),
			false);
	}

	UE_LOG(LogZCCombat, Log, TEXT("[弹刀] %s 进入招架窗口（%.2fs）"), *Avatar->GetName(), ParryWindow);
}

void UZCParryAbility::FinishParryWindow()
{
	if (IsActive())
	{
		// 窗口内没有敌人打中：正常结束（失败/空挥）
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UZCParryAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ParryEndTimerHandle);
	}

	// 弹刀成功时由 CombatComponent::NotifyAttackParried 取消本技能（bWasCancelled=true）；
	// 窗口到点正常结束则是"未弹到"
	UE_LOG(LogZCCombat, Log, TEXT("[弹刀] 招架窗口结束（%s）"),
		bWasCancelled ? TEXT("弹刀成功/被取消") : TEXT("未命中"));

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
