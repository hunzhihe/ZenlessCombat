// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Parry_L.h"

#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "ZCAbilityConfigs.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UGA_Parry_L::UGA_Parry_L()
{
	// 默认使用轻攻击弹刀蒙太奇 AMT_Parry_L 与等待姿势 AMT_Parry_Start（FZCAssistParryConfig 默认值）
	ApplyConfig(FZCAssistParryConfig());
}

void UGA_Parry_L::BeginParrySequence()
{
	bLightParryStarted = false;
	bParryMomentTriggered = false;
	ParryMomentWorldTime = 0.0f;

	// 等待阶段：只取 AMT_Parry_Start 开头姿势（播放后立即定格在 0 秒，蒙太奇本身不走时）
	UAnimMontage* StartMontage = HeavyStartMontage.LoadSynchronous();
	ActiveWaitMontage = StartMontage;
	ActiveParryMontage = nullptr;
	PlayMontageAt(StartMontage, 0.0f, /*bPauseAtStart=*/true, BlendInTime);

	// 绑定蒙太奇通知（PlayMontageNotify）：捕获"招架支援弹刀瞬间"
	if (UAnimInstance* AnimInstance = GetOwnerAnimInstance())
	{
		if (!bNotifyBound)
		{
			AnimInstance->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &UGA_Parry_L::HandlePlayMontageNotifyBegin);
			bNotifyBound = true;
		}
	}

	// 等待超时兜底：超时则从 0 正常播放 AMT_Parry_L（不击退/不定格）
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ParryWaitTimerHandle);
		World->GetTimerManager().SetTimer(
			ParryWaitTimerHandle,
			FTimerDelegate::CreateUObject(this, &UGA_Parry_L::HandleWaitTimeout),
			LightWaitTimeout,
			false);
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[换人弹刀] GA_Parry_L 起手：B 定格在 %s 开头姿势等待敌人轻攻击判定到达（等待超时 %.2fs；弹刀瞬间通知=%s）"),
		StartMontage ? *StartMontage->GetName() : TEXT("无"), LightWaitTimeout, *ParryMomentNotifyName.ToString());
}

void UGA_Parry_L::OnParrySuccess(AActor* Attacker)
{
	if (!IsActive() || bLightParryStarted)
	{
		return;
	}
	bLightParryStarted = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ParryWaitTimerHandle);
	}

	ACharacter* Avatar = GetAvatarCharacter();
	if (!Avatar)
	{
		return;
	}

	// 切到 AMT_Parry_L：从蒙太奇内"招架支援弹刀瞬间"通知时刻开始播放（找不到通知则回退从 0 秒播放）
	UAnimMontage* LightMontage = ParryMontage.LoadSynchronous();
	ActiveParryMontage = LightMontage;
	ActiveWaitMontage = nullptr; // PlayMontageAt 的 bStopAllMontages=true 会把等待姿势蒙太奇停掉

	float MomentTime = FindMontageNotifyTime(LightMontage, ParryMomentNotifyName);
	bool bHasMomentNotify = MomentTime >= 0.0f;
	if (!bHasMomentNotify)
	{
		UE_LOG(LogZCCombat, Warning,
			TEXT("[换人弹刀] GA_Parry_L 在 %s 中找不到通知「%s」，回退从 0 秒开始播放"),
			LightMontage ? *LightMontage->GetName() : TEXT("无"), *ParryMomentNotifyName.ToString());
		MomentTime = 0.0f;
	}

	PlayMontageAt(LightMontage, MomentTime, /*bPauseAtStart=*/false, BlendInTime);

	// 记录蒙太奇起播时间（供 GetParryMontagePosition 在蒙太奇停播时兜底）
	if (UWorld* World = GetWorld())
	{
		const float Rate = FMath::Max(PlayRate, 0.05f);
		ParrySequenceWorldStartTime = World->GetTimeSeconds() - MomentTime / Rate;
		ParryMomentWorldTime = World->GetTimeSeconds();
	}
	// 开始即处于瞬间（从通知时刻起播）→ 相机切瞬间视角并开始规律震动
	bParryMomentTriggered = true;

	float Remaining = FMath::Max(FallbackDuration, 0.1f);
	if (LightMontage)
	{
		Remaining = FMath::Max((LightMontage->GetPlayLength() - MomentTime) / FMath::Max(PlayRate, 0.05f), 0.1f);
	}
	SetEndTimer(Remaining);

	UE_LOG(LogZCCombat, Log,
		TEXT("[换人弹刀] GA_Parry_L 弹刀成功：%s 从 %s 的通知「%s」时刻 %.2fs 开始播放（轻击无击退，剩余 %.2fs；追击窗口不变）"),
		*Avatar->GetName(), LightMontage ? *LightMontage->GetName() : TEXT("无"),
		*ParryMomentNotifyName.ToString(), MomentTime, Remaining);
}

void UGA_Parry_L::HandleWaitTimeout()
{
	if (!IsActive() || bParrySucceeded || bLightParryStarted)
	{
		return;
	}

	// 等待超时（敌人前摇被取消 / 判定未到达）：不触发瞬间通知置位，从 0 正常播放 AMT_Parry_L
	UE_LOG(LogZCCombat, Warning,
		TEXT("[换人弹刀] GA_Parry_L 等待敌人轻攻击判定超时（%.2fs）：从 0 正常播放 AMT_Parry_L"),
		LightWaitTimeout);

	UAnimMontage* LightMontage = ParryMontage.LoadSynchronous();
	ActiveParryMontage = LightMontage;
	ActiveWaitMontage = nullptr;

	float Duration = FMath::Max(FallbackDuration, 0.1f);
	if (LightMontage)
	{
		Duration = FMath::Max(LightMontage->GetPlayLength() / FMath::Max(PlayRate, 0.05f), 0.1f);
	}
	if (UWorld* World = GetWorld())
	{
		ParrySequenceWorldStartTime = World->GetTimeSeconds();
	}
	PlayMontageAt(LightMontage, 0.0f, /*bPauseAtStart=*/false, BlendInTime);
	SetEndTimer(Duration);
}

void UGA_Parry_L::HandlePlayMontageNotifyBegin(FName NotifyName, const FBranchingPointNotifyPayload& BranchingPointPayload)
{
	// PlayMontageNotify 的委托可能传出自定义名或通用事件名 "PlayMontageNotify"，两者都接受
	if (!IsActive() || (NotifyName != ParryMomentNotifyName && NotifyName != FName(TEXT("PlayMontageNotify"))))
	{
		return;
	}
	if (!bParryMomentTriggered)
	{
		bParryMomentTriggered = true;
		ParryMomentWorldTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
		UE_LOG(LogZCCombat, Log, TEXT("[换人弹刀] GA_Parry_L 触发动画通知「%s」→ 弹刀瞬间（相机切瞬间视角）"),
			*NotifyName.ToString());
	}
}

void UGA_Parry_L::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UAnimInstance* AnimInstance = GetOwnerAnimInstance())
	{
		AnimInstance->OnPlayMontageNotifyBegin.RemoveDynamic(this, &UGA_Parry_L::HandlePlayMontageNotifyBegin);
	}
	bNotifyBound = false;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
