// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCAssistParryAbility.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "ZCAbilityConfigs.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCharacterDataAsset.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCAssistParryAbility::UZCAssistParryAbility()
{
	// AssetTags：换人弹刀分类 + State.Attacking（可被闪避/支援突击/连携/终结技/换人的 CancelAttackingAbilities 取消；
	// 注意不含 Ability.Parry —— 弹刀成功时 NotifyAttackParried 的 CancelAbilitiesByTag(Ability.Parry) 不应打断弹刀动作本身）
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_AssistParry);
	AssetTags.AddTag(ZCGameplayTags::State_Attacking);
	SetAssetTags(AssetTags);

	// 死亡 / 受击 / 连携 / 终结技 / 特殊技 / 支援突击 / 闪避 / 已有攻击动作（含再次弹刀）不可起手
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Hit);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_ChainAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_SpecialAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_AssistAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dodging);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Attacking);

	// 激活期间锁定动作：State.Attacking（阻挡普攻/分支技等）+ State.AssistParrying（动画实例忽略移动转向/TurnBack）
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Attacking);
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_AssistParrying);

	// 默认配置（子类构造时再按自重/轻覆盖蒙太奇）
	ApplyConfig(FZCAssistParryConfig());
}

void UZCAssistParryAbility::ApplyConfig(const FZCAssistParryConfig& Config)
{
	ParryMontage = Config.LightParryMontage;
	ParryWindow = FMath::Max(Config.ParryWindow, 0.05f);
	PlayRate = FMath::Clamp(Config.PlayRate, 0.05f, 4.0f);
	BlendInTime = FMath::Max(Config.BlendInTime, 0.0f);
	BlendOutTime = FMath::Max(Config.BlendOutTime, 0.0f);
	FallbackDuration = FMath::Max(Config.FallbackDuration, 0.1f);
}

void UZCAssistParryAbility::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	const FZCAssistParryConfig& Config = Data.AssistParry;
	ApplyConfig(Config);
	ParryMontage = IsHeavyParry() ? Config.HeavyParryMontage : Config.LightParryMontage;
}

UZCAbilitySystemComponent* UZCAssistParryAbility::GetOwnerZCASC() const
{
	if (CurrentActorInfo)
	{
		if (UZCAbilitySystemComponent* ASC = Cast<UZCAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get()))
		{
			return ASC;
		}
	}
	if (const IAbilitySystemInterface* ASI = Cast<IAbilitySystemInterface>(GetAvatarCharacter()))
	{
		return Cast<UZCAbilitySystemComponent>(ASI->GetAbilitySystemComponent());
	}
	return nullptr;
}

void UZCAssistParryAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[换人弹刀] 提交失败（死亡/硬直/锁定动作中）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	UZCAbilitySystemComponent* ASC = GetOwnerZCASC();
	if (!Avatar || !ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 独占动作：先取消残留的攻击/招架/闪避动作（排除自己）并停掉它们的蒙太奇，避免与弹刀蒙太奇叠加
	ASC->CancelAttackingAbilities(this);
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Parry);
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Dodge);

	// 播放对应弹刀蒙太奇（独占槽位：清掉残留蒙太奇，完整播完）
	UAnimMontage* Montage = ParryMontage.LoadSynchronous();
	float Duration = FMath::Max(FallbackDuration, 0.1f);
	if (Montage)
	{
		Duration = FMath::Max(Montage->GetPlayLength() / PlayRate, 0.1f);
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				ActiveParryMontage = Montage;
				AnimInstance->Montage_PlayWithBlendSettings(
					Montage,
					FMontageBlendSettings(BlendInTime),
					PlayRate,
					EMontagePlayReturnType::MontageLength,
					0.0f,
					/*bStopAllMontages=*/true);
			}
		}
	}
	else
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[换人弹刀] %s 找不到弹刀蒙太奇（ParryMontage），仅执行逻辑与计时"),
			*GetName());
	}

	// 招架窗口：loose 标签（窗口内敌人攻击命中 → 伤害层归类为招架 → NotifyAttackParried 消费并清掉）
	ASC->AddLooseGameplayTag(ZCGameplayTags::State_Parrying);
	ASC->AddLooseGameplayTag(ZCGameplayTags::State_AssistParry);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ParryWindowTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCAssistParryAbility::ClearParryWindow),
			FMath::Max(ParryWindow, 0.05f),
			false);

		World->GetTimerManager().SetTimer(
			ParryEndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCAssistParryAbility::FinishParryMontage),
			Duration,
			false);
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[换人弹刀] %s 触发 %s（%s攻击，蒙太奇=%s，时长 %.2fs，招架窗口 %.2fs，倍率 %.2f，混入 %.2fs）"),
		*Avatar->GetName(), *GetName(), IsHeavyParry() ? TEXT("重") : TEXT("轻"),
		Montage ? *Montage->GetName() : TEXT("无"), Duration, ParryWindow, PlayRate, BlendInTime);
}

void UZCAssistParryAbility::ClearParryWindow()
{
	UZCAbilitySystemComponent* ASC = GetOwnerZCASC();
	if (!ASC)
	{
		return;
	}

	// 仍在窗口内（未被 NotifyAttackParried 提前消费）才清理；已弹刀成功时标签已被对方移除，不重复打日志
	const bool bWindowStillOpen = ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Parrying)
		|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_AssistParry);

	ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Parrying);
	ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_AssistParry);

	if (bWindowStillOpen && IsActive())
	{
		UE_LOG(LogZCCombat, Log, TEXT("[换人弹刀] %s %s 招架窗口结束（%.2fs 内未弹到攻击，蒙太奇继续播完）"),
			*GetName(), IsHeavyParry() ? TEXT("GA_Parry_H") : TEXT("GA_Parry_L"), ParryWindow);
	}
}

void UZCAssistParryAbility::FinishParryMontage()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UZCAssistParryAbility::StopParryMontage(float OutBlendTime)
{
	if (!ActiveParryMontage)
	{
		return;
	}

	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveParryMontage))
				{
					AnimInstance->Montage_Stop(FMath::Max(OutBlendTime, 0.0f), ActiveParryMontage);
				}
			}
		}
	}

	ActiveParryMontage = nullptr;
}

void UZCAssistParryAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ParryWindowTimerHandle);
		World->GetTimerManager().ClearTimer(ParryEndTimerHandle);
	}

	// 清理 loose 窗口标签（正常/取消都要清，避免 State.Parrying 残留）
	if (UZCAbilitySystemComponent* ASC = GetOwnerZCASC())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Parrying);
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_AssistParry);
	}

	// 被取消/中断时停掉还没播完的弹刀蒙太奇（正常播完时 Montage_IsPlaying 已为 false，不会重复停）
	StopParryMontage(BlendOutTime);

	UE_LOG(LogZCCombat, Log, TEXT("[换人弹刀] %s 结束（%s）"),
		*GetName(), bWasCancelled ? TEXT("被取消/中断") : TEXT("正常播完"));

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
