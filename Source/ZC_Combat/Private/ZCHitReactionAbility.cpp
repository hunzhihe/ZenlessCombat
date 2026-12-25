// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCHitReactionAbility.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCharacterDataAsset.h"
#include "ZCGameplayTags.h"
#include "GA_Anbi_Hit_H_Back.h"
#include "GA_Anbi_Hit_H_Front.h"
#include "GA_Anbi_Hit_L_Back.h"
#include "GA_Anbi_Hit_L_Front.h"
#include "ZCLogChannels.h"

UZCHitReactionAbility::UZCHitReactionAbility()
{
	// AssetTags：受击 GA 统一标记（不使用 State.Attacking，避免被 CancelAttackingAbilities 语义混淆）
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_HitReaction);
	SetAssetTags(AssetTags);

	// 死亡 / 无敌状态不进入受击：无敌（完美技能 / 终结技 / 闪避无敌帧 / 强化特殊技 / 连携）不受受击影响；
	// 不阻挡 State.Hit —— 连续受击时外部先取消旧受击 GA（清 State.Hit）再激活新的受击 GA 刷新动作
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Invincible);

	// 受击 GA 存续期间持有 State.Hit（受击硬直）：阻挡普攻/分支/闪避/招架/支援等，动画实例暂停移动与朝向跟随，
	// EndAbility / 被取消时由 GAS 自动移除
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Hit);
}

void UZCHitReactionAbility::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	const FZCHitReactionData& HitReaction = Data.HitReaction;

	switch (GetHitReactionKind())
	{
	case EZCHitReactionKind::HeavyBack:
		HitMontage = HitReaction.HitHeavyBackMontage;
		break;
	case EZCHitReactionKind::HeavyFront:
		HitMontage = HitReaction.HitHeavyFrontMontage;
		break;
	case EZCHitReactionKind::LightBack:
		HitMontage = HitReaction.HitLightBackMontage;
		break;
	case EZCHitReactionKind::LightFront:
	default:
		HitMontage = HitReaction.HitLightFrontMontage;
		break;
	}

	PlayRate = FMath::Clamp(HitReaction.HitReactionPlayRate, 0.05f, 4.0f);
	BlendInTime = FMath::Max(HitReaction.HitReactionBlendInTime, 0.0f);
	BlendOutTime = FMath::Max(HitReaction.HitReactionBlendOutTime, 0.0f);
}

bool UZCHitReactionAbility::IsHitFromBack(const FVector& HitDirection, const FVector& Facing)
{
	const FVector Dir2D = HitDirection.GetSafeNormal2D();
	const FVector Facing2D = Facing.GetSafeNormal2D();
	if (Dir2D.IsNearlyZero() || Facing2D.IsNearlyZero())
	{
		// 方向缺失（无攻击者位置等）：按正面受击处理
		return false;
	}

	// HitDirection = 攻击者 → 受击者（击退方向）。与受击者朝向同向 → 力从背后推来 → 背后受击
	return FVector::DotProduct(Dir2D, Facing2D) > 0.0f;
}

TSubclassOf<UZCHitReactionAbility> UZCHitReactionAbility::SelectHitReactionAbilityClass(bool bHeavyHit, bool bFromBack)
{
	if (bHeavyHit)
	{
		return bFromBack ? TSubclassOf<UZCHitReactionAbility>(UGA_Anbi_Hit_H_Back::StaticClass())
			: TSubclassOf<UZCHitReactionAbility>(UGA_Anbi_Hit_H_Front::StaticClass());
	}
	return bFromBack ? TSubclassOf<UZCHitReactionAbility>(UGA_Anbi_Hit_L_Back::StaticClass())
		: TSubclassOf<UZCHitReactionAbility>(UGA_Anbi_Hit_L_Front::StaticClass());
}

void UZCHitReactionAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[受击] %s 提交失败（死亡/无敌等限制）"), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	UZCAbilitySystemComponent* ASC = ActorInfo ? Cast<UZCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	if (!Avatar || !ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 兜底：无敌 / 死亡时不允许受击动作（正常由 BlockedTags + 伤害层无敌分支拦截）
	if (ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead)
		|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Invincible))
	{
		UE_LOG(LogZCCombat, Log, TEXT("[受击] %s 死亡或处于无敌状态，拒绝受击动作"), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 受击打断一切其他技能（排除自身；旧受击 GA 也会被取消 → State.Hit 移除后由本 GA 重新持有）
	ASC->CancelAllAbilities(this);

	UAnimMontage* Montage = HitMontage.LoadSynchronous();
	float Duration = FMath::Max(FallbackDuration, 0.05f);
	bool bPlayedMontage = false;

	if (Montage)
	{
		const float Rate = FMath::Clamp(PlayRate, 0.05f, 4.0f);
		Duration = FMath::Max(Montage->GetPlayLength() / Rate, 0.05f);

		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				ActiveMontage = Montage;
				// bStopAllMontages=true：受击动作独占槽位，立刻清掉残留的攻击/闪避/收招蒙太奇；
				// 混入默认 0，保留受击蒙太奇自带的根运动位移（104/203cm）
				AnimInstance->Montage_PlayWithBlendSettings(
					Montage,
					FMontageBlendSettings(FMath::Max(BlendInTime, 0.0f)),
					Rate,
					EMontagePlayReturnType::MontageLength,
					0.0f,
					/*bStopAllMontages=*/true);
				bPlayedMontage = true;
			}
		}
	}

	ActiveDuration = Duration;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			EndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCHitReactionAbility::FinishHitReaction),
			Duration,
			false);
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[受击] %s 播放 %s（%s，持续 %.2fs，混入 %.2fs，倍率 %.2f，已打断其他全部技能）"),
		*GetName(),
		Montage ? *Montage->GetName() : TEXT("无蒙太奇（兜底硬直）"),
		bPlayedMontage ? TEXT("已播放") : TEXT("未播放"),
		Duration,
		BlendInTime,
		PlayRate);
}

void UZCHitReactionAbility::FinishHitReaction()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UZCHitReactionAbility::StopActiveMontage(float OutBlendTime)
{
	if (!ActiveMontage)
	{
		return;
	}

	// 自然播完时蒙太奇已结束，Montage_IsPlaying 为 false，不会误停其他动作
	if (const ACharacter* Avatar = GetAvatarCharacter())
	{
		if (const USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveMontage))
				{
					AnimInstance->Montage_Stop(FMath::Max(OutBlendTime, 0.0f), ActiveMontage);
				}
			}
		}
	}

	ActiveMontage = nullptr;
}

void UZCHitReactionAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(EndTimerHandle);
	}

	// 被取消（再次受击/终结技打断等）或兜底结束时停掉受击蒙太奇；自然播完时此调用无副作用
	StopActiveMontage(BlendOutTime);

	UE_LOG(LogZCCombat, Log, TEXT("[受击] %s 受击动作结束（%s，持续 %.2fs）"),
		*GetName(), bWasCancelled ? TEXT("被打断") : TEXT("播完"), ActiveDuration);

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
