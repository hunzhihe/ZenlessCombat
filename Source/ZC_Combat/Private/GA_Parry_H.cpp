// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Parry_H.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "ZCAbilityConfigs.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCombatComponent.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UGA_Parry_H::UGA_Parry_H()
{
	// 默认使用重攻击弹刀蒙太奇 AMT_Parry_H；等待姿势 AMT_Parry_Start（FZCAssistParryConfig 默认值）
	const FZCAssistParryConfig Defaults;
	ApplyConfig(Defaults);
	ParryMontage = Defaults.HeavyParryMontage;
}

void UGA_Parry_H::BeginParrySequence()
{
	bKnockbackActive = false;
	bFollowUpAllowed = false;

	// 等待阶段：只取 AMT_Parry_Start 的开头姿势（播放后立即定格在 0 秒，蒙太奇本身不走时）
	UAnimMontage* StartMontage = HeavyStartMontage.LoadSynchronous();
	ActiveWaitMontage = StartMontage;
	PlayMontageAt(StartMontage, 0.0f, /*bPauseAtStart=*/true, BlendInTime);

	// 等待敌人攻击判定到达（招架成功回调 OnParrySuccess 启动定格/击退）；异常时超时兜底
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ParryWaitTimerHandle,
			FTimerDelegate::CreateUObject(this, &UGA_Parry_H::HandleWaitTimeout),
			FMath::Max(HeavyWaitTimeout, 0.1f),
			false);
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[换人弹刀] GA_Parry_H 起手：B 定格在 %s 开头姿势等待敌人重击判定到达（等待姿势=%s，超时 %.2fs）"),
		StartMontage ? *StartMontage->GetName() : TEXT("无"),
		StartMontage ? *StartMontage->GetName() : TEXT("无"), HeavyWaitTimeout);
}

void UGA_Parry_H::OnParrySuccess(AActor* Attacker)
{
	if (!IsActive() || bKnockbackActive)
	{
		return;
	}

	// 敌人攻击判定已到达并被招架：取消等待超时
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ParryWaitTimerHandle);
	}

	ACharacter* Avatar = GetAvatarCharacter();
	if (!Avatar)
	{
		return;
	}

	// 1) 切到 AMT_Parry_H：定格在攻击序列第 1 秒（HeavyResumeTime）的姿势
	UAnimMontage* HeavyMontage = ParryMontage.LoadSynchronous();
	ActiveParryMontage = HeavyMontage;
	ActiveWaitMontage = nullptr; // PlayMontageAt 的 bStopAllMontages=true 会把等待姿势蒙太奇停掉
	const float ResumeTime = FMath::Max(HeavyResumeTime, 0.0f);
	PlayMontageAt(HeavyMontage, ResumeTime, /*bPauseAtStart=*/true, BlendInTime);
	// 记录蒙太奇时间基准（定格在 ResumeTime、恢复播放后据此兜底估算；位置优先从活动实例读取）
	if (UWorld* World = GetWorld())
	{
		ParrySequenceWorldStartTime = World->GetTimeSeconds() - ResumeTime / FMath::Max(PlayRate, 0.05f);
	}

	// 2) 击退：沿远离攻击者的水平方向、HeavyFreezeDuration（1 秒）内移动 HeavyKnockbackDistance（200cm）
	KnockbackStartLocation = Avatar->GetActorLocation();
	KnockbackStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	FVector Dir = Attacker
		? (KnockbackStartLocation - Attacker->GetActorLocation()).GetSafeNormal2D()
		: FVector::ZeroVector;
	if (Dir.IsNearlyZero())
	{
		Dir = (-Avatar->GetActorForwardVector()).GetSafeNormal2D();
	}
	if (Dir.IsNearlyZero())
	{
		Dir = FVector::BackwardVector;
	}
	KnockbackDirection = Dir;

	if (UCharacterMovementComponent* Movement = Cast<UCharacterMovementComponent>(Avatar->GetMovementComponent()))
	{
		Movement->StopMovementImmediately();
	}

	// 3) 定格/击退期间：全输入锁标签（移动/闪避/攻击/分支技/终结技/换人 输入层统一拦截）+ 每帧推进击退
	if (UZCAbilitySystemComponent* ASC = GetOwnerZCASC())
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_AssistParryKnockback);
	}
	bKnockbackActive = true;

	if (UWorld* World = GetWorld())
	{
		if (HeavyFreezeDuration > KINDA_SMALL_NUMBER)
		{
			World->GetTimerManager().SetTimer(
				KnockbackTickTimerHandle,
				FTimerDelegate::CreateUObject(this, &UGA_Parry_H::TickKnockback),
				0.01f,
				true);
		}
		else
		{
			FinishKnockback();
		}
	}
	else
	{
		FinishKnockback();
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[换人弹刀] GA_Parry_H 弹刀成功：%s 切到 %s 并定格在第 %.2fs 姿势 %.2fs（期间击退 %.0fcm，全输入无效）；随后从该时刻恢复播放"),
		*Avatar->GetName(), HeavyMontage ? *HeavyMontage->GetName() : TEXT("无"),
		ResumeTime, HeavyFreezeDuration, HeavyKnockbackDistance);
}

float UGA_Parry_H::GetParryKnockbackProgress() const
{
	if (!bKnockbackActive)
	{
		return 0.0f;
	}
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.0f;
	}
	const float Duration = FMath::Max(HeavyFreezeDuration, 0.01f);
	const float Elapsed = World->GetTimeSeconds() - KnockbackStartTime;
	return FMath::Clamp(Elapsed / Duration, 0.0f, 1.0f);
}

void UGA_Parry_H::TickKnockback()
{
	if (!bKnockbackActive || !IsActive())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(KnockbackTickTimerHandle);
		}
		return;
	}

	UWorld* World = GetWorld();
	ACharacter* Avatar = GetAvatarCharacter();
	if (!World || !Avatar)
	{
		FinishKnockback();
		return;
	}

	const float Duration = FMath::Max(HeavyFreezeDuration, 0.01f);
	const float Elapsed = World->GetTimeSeconds() - KnockbackStartTime;
	const float Distance = ComputeKnockbackDistance(Elapsed, Duration, HeavyKnockbackDistance);
	Avatar->SetActorLocation(KnockbackStartLocation + KnockbackDirection * Distance, /*bSweep=*/false, nullptr, ETeleportType::None);

	if (Elapsed >= Duration)
	{
		FinishKnockback();
	}
}

void UGA_Parry_H::FinishKnockback()
{
	if (!bKnockbackActive)
	{
		return;
	}
	bKnockbackActive = false;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(KnockbackTickTimerHandle);
	}

	// 停在击退终点（消除最后一帧计时误差）
	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		Avatar->SetActorLocation(KnockbackStartLocation + KnockbackDirection * HeavyKnockbackDistance, /*bSweep=*/false, nullptr, ETeleportType::None);
	}

	// 解除全输入锁
	RemoveKnockbackLock();

	// 从定格时刻恢复播放 AMT_Parry_H（到结尾）
	UAnimMontage* HeavyMontage = ParryMontage.LoadSynchronous();
	const float ResumeTime = FMath::Max(HeavyResumeTime, 0.0f);
	bool bResumed = false;
	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				AnimInstance->Montage_Resume(HeavyMontage);
				bResumed = AnimInstance->Montage_IsPlaying(HeavyMontage);
			}
		}
	}
	if (!bResumed)
	{
		// 兜底：暂停的蒙太奇实例已丢失时，直接从定格时刻重新开始播放
		PlayMontageAt(HeavyMontage, ResumeTime, /*bPauseAtStart=*/false, 0.0f);
	}
	// 恢复播放后的时间基准（蒙太奇停播/结束时兜底估算位置 = ResumeTime + 经过时间×倍率）
	if (UWorld* World = GetWorld())
	{
		ParrySequenceWorldStartTime = World->GetTimeSeconds() - ResumeTime / FMath::Max(PlayRate, 0.05f);
	}

	// 恢复播放 → 允许后续追击输入
	bFollowUpAllowed = true;

	// 重新打开支援追击窗口（从此刻起完整 1.5s）：窗口内按左键 → GA_Anbi_RushAttack
	if (UZCCombatComponent* Combat = GetOwnerCombat())
	{
		Combat->OpenAssistFollowUpWindow();
	}

	// 剩余播放时长 = (蒙太奇总长 - 恢复时间) / 播放倍率
	float Remaining = FMath::Max(FallbackDuration, 0.1f);
	if (HeavyMontage)
	{
		Remaining = FMath::Max(
			(HeavyMontage->GetPlayLength() - ResumeTime) / FMath::Max(PlayRate, 0.05f), 0.1f);
	}
	SetEndTimer(Remaining);

	UE_LOG(LogZCCombat, Log,
		TEXT("[换人弹刀] GA_Parry_H 定格/击退结束：%s 从 %.2fs 恢复播放 %s（剩余 %.2fs），支援追击窗口重开，可输入攻击键触发 GA_RushAttack"),
		GetAvatarCharacter() ? *GetAvatarCharacter()->GetName() : TEXT("无"),
		ResumeTime, HeavyMontage ? *HeavyMontage->GetName() : TEXT("无"), Remaining);
}

void UGA_Parry_H::HandleWaitTimeout()
{
	if (!IsActive() || bParrySucceeded || bKnockbackActive)
	{
		return;
	}

	// 等待超时（敌人前摇被取消 / 判定未到达）：不击退、不开追击窗口，从 0 秒正常播放 AMT_Parry_H
	UE_LOG(LogZCCombat, Warning,
		TEXT("[换人弹刀] GA_Parry_H 等待敌人攻击判定超时（%.2fs）：未触发定格/击退，从 0 正常播放 AMT_Parry_H"),
		HeavyWaitTimeout);

	UAnimMontage* HeavyMontage = ParryMontage.LoadSynchronous();
	ActiveParryMontage = HeavyMontage;
	ActiveWaitMontage = nullptr;

	float Duration = FMath::Max(FallbackDuration, 0.1f);
	if (HeavyMontage)
	{
		Duration = FMath::Max(HeavyMontage->GetPlayLength() / FMath::Max(PlayRate, 0.05f), 0.1f);
	}
	PlayMontageAt(HeavyMontage, 0.0f, /*bPauseAtStart=*/false, BlendInTime);
	bFollowUpAllowed = true;
	SetEndTimer(Duration);
}

void UGA_Parry_H::RemoveKnockbackLock()
{
	if (UZCAbilitySystemComponent* ASC = GetOwnerZCASC())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_AssistParryKnockback);
	}
}

void UGA_Parry_H::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(KnockbackTickTimerHandle);
	}

	// 取消/结束时必须清掉输入锁标签（否则角色会一直被锁输入）
	RemoveKnockbackLock();
	bKnockbackActive = false;
	bFollowUpAllowed = false;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
