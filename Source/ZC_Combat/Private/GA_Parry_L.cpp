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

	// 等待阶段：只取 AMT_Parry_Start 开头姿势（播放后立即定格在 0 秒，蒙太奇本身不走时）
	UAnimMontage* StartMontage = HeavyStartMontage.LoadSynchronous();
	ActiveWaitMontage = StartMontage;
	ActiveParryMontage = nullptr;
	PlayMontageAt(StartMontage, 0.0f, /*bPauseAtStart=*/true, BlendInTime);

	// 等待超时兜底：超时则从 0 正常播放 AMT_Parry_L（不触发瞬间视角/震动）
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
		TEXT("[换人弹刀] GA_Parry_L 起手：B 定格在 %s 开头姿势等待敌人轻攻击判定到达（等待超时 %.2fs；判定到达即 OnParrySuccess 触发相机过渡与震动）"),
		StartMontage ? *StartMontage->GetName() : TEXT("无"), LightWaitTimeout);
}

void UGA_Parry_L::OnParrySuccess(AActor* Attacker)
{
	// 仅由 CombatComponent::OnParrySuccess（敌人攻击判定到达）进入；bParrySucceeded 已在基类置位，
	// 相机据此开始 0.12s 自然过渡到瞬间视角并震动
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

	// 切到 AMT_Parry_L：从蒙太奇内"招架支援弹刀瞬间"通知时刻作为起播点正常播放（找不到通知则从 0 秒播放）
	UAnimMontage* LightMontage = ParryMontage.LoadSynchronous();
	ActiveParryMontage = LightMontage;
	ActiveWaitMontage = nullptr; // PlayMontageAt 的 bStopAllMontages=true 会把等待姿势蒙太奇停掉

	float MomentTime = FindMontageNotifyTime(LightMontage, ParryMomentNotifyName);
	if (MomentTime < 0.0f)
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
	}

	float Remaining = FMath::Max(FallbackDuration, 0.1f);
	if (LightMontage)
	{
		Remaining = FMath::Max((LightMontage->GetPlayLength() - MomentTime) / FMath::Max(PlayRate, 0.05f), 0.1f);
	}
	SetEndTimer(Remaining);

	UE_LOG(LogZCCombat, Log,
		TEXT("[换人弹刀] GA_Parry_L 弹刀成功（OnParrySuccess 判定到达）：%s 从 %s 的起播点（通知「%s」时刻 %.2fs）开始播放（轻击无击退，剩余 %.2fs；追击窗口不变；相机开始过渡到瞬间视角）"),
		*Avatar->GetName(), LightMontage ? *LightMontage->GetName() : TEXT("无"),
		*ParryMomentNotifyName.ToString(), MomentTime, Remaining);
}

void UGA_Parry_L::HandleWaitTimeout()
{
	if (!IsActive() || bParrySucceeded || bLightParryStarted)
	{
		return;
	}

	// 等待超时（敌人前摇被取消 / 判定未到达）：不置位弹刀成功、不触发瞬间视角/震动，从 0 正常播放 AMT_Parry_L
	UE_LOG(LogZCCombat, Warning,
		TEXT("[换人弹刀] GA_Parry_L 等待敌人轻攻击判定超时（%.2fs）：不触发瞬间视角，从 0 正常播放 AMT_Parry_L"),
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
