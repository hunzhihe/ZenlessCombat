// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCParryAbility.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCAbilityConfigs.h"
#include "ZCCharacterDataAsset.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCParryAbility::UZCParryAbility()
{
	// AssetTags 必须含 Ability.Parry：闪避/其他技能可用 CancelAbilitiesByTag(Ability.Parry) 取消它
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_Parry);
	SetAssetTags(AssetTags);

	// 死亡 / 受击硬直 / 闪避中 / 连携技 / 终结技 / 支援突击 释放中不能招架；
	// 特殊技不阻挡：招架可取消特殊技（起手 CancelAttackingAbilities 会收掉它）
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Hit);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dodging);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_ChainAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_AssistAttacking);

	// 技能激活期间 ASC 持有 State.Parrying：伤害结算层看到它就进入弹刀判定分支；
	// EndAbility 时自动移除，不会残留窗口
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Parrying);

	// 默认配置：招架姿态 / 弹刀成功动作 / 时序（可由角色数据资产的 Parry 配置段覆盖）
	ApplyConfig(FZCParryAbilityConfig());
}

void UZCParryAbility::ApplyConfig(const FZCParryAbilityConfig& Config)
{
	ParryWindow = Config.ParryWindow;
	ParryWindowAnimation = Config.ParryWindowAnimation;
	ParrySuccessAnimation = Config.ParrySuccessAnimation;
	BlendInTime = Config.BlendInTime;
	BlendOutTime = Config.BlendOutTime;
}

void UZCParryAbility::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyConfig(Data.Parry);
}

UAnimMontage* UZCParryAbility::PlaySlotSequence(UAnimSequenceBase* Sequence, float InBlendIn, float InBlendOut) const
{
	if (!Sequence)
	{
		return nullptr;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	if (!Avatar)
	{
		return nullptr;
	}

	USkeletalMeshComponent* Mesh = Avatar->GetMesh();
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		return nullptr;
	}

	return AnimInstance->PlaySlotAnimationAsDynamicMontage(
		Sequence, TEXT("DefaultSlot"), InBlendIn, InBlendOut, 1.0f, 1);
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

	// 招架姿态：举刀戒备（Slot 动态蒙太奇；窗口结束时在本技能 EndAbility 里混出）
	UAnimSequenceBase* WindowAnimation = ParryWindowAnimation.LoadSynchronous();
	if (WindowAnimation)
	{
		ActiveWindowMontage = PlaySlotSequence(WindowAnimation, BlendInTime, BlendOutTime);
	}
	else
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[弹刀] 找不到招架姿态动画（ParryWindowAnimation），仅逻辑窗口"));
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ParryEndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCParryAbility::FinishParryWindow),
			FMath::Max(ParryWindow, 0.05f),
			false);
	}

	UE_LOG(LogZCCombat, Log, TEXT("[弹刀] %s 进入招架窗口（%.2fs，姿态=%s）"),
		*Avatar->GetName(), ParryWindow, WindowAnimation ? *WindowAnimation->GetName() : TEXT("无"));
}

void UZCParryAbility::PlayParrySuccessAnimation()
{
	UAnimSequenceBase* SuccessAnimation = ParrySuccessAnimation.LoadSynchronous();
	if (!SuccessAnimation)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[弹刀] 找不到弹刀成功动作（ParrySuccessAnimation）"));
		return;
	}

	// 成功动作独立播放（不存到 ActiveWindowMontage）：随后 EndAbility 只停窗口姿态
	PlaySlotSequence(SuccessAnimation, BlendInTime, BlendOutTime);

	UE_LOG(LogZCCombat, Log, TEXT("[弹刀] 播放弹刀成功动作：%s"), *SuccessAnimation->GetName());
}

void UZCParryAbility::FinishParryWindow()
{
	if (IsActive())
	{
		// 窗口内没有敌人打中：正常结束（失败/空挥）
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UZCParryAbility::StopWindowMontage()
{
	if (!ActiveWindowMontage)
	{
		return;
	}

	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveWindowMontage))
				{
					AnimInstance->Montage_Stop(BlendOutTime, ActiveWindowMontage);
				}
			}
		}
	}

	ActiveWindowMontage = nullptr;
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

	// 只停"招架姿态"；弹刀成功动作由 PlayParrySuccessAnimation 另播，不归这里清理
	StopWindowMontage();

	// 弹刀成功时由 CombatComponent::NotifyAttackParried 取消本技能（bWasCancelled=true）
	UE_LOG(LogZCCombat, Log, TEXT("[弹刀] 招架窗口结束（%s）"),
		bWasCancelled ? TEXT("弹刀成功/被取消") : TEXT("未命中"));

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
