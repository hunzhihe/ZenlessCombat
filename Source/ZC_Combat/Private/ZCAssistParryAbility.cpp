// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCAssistParryAbility.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimTypes.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimationAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "ZCAbilityConfigs.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCharacterDataAsset.h"
#include "ZCCombatComponent.h"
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

	// 默认配置（子类构造时再按重/轻覆盖蒙太奇）
	ApplyConfig(FZCAssistParryConfig());
}

void UZCAssistParryAbility::ApplyConfig(const FZCAssistParryConfig& Config)
{
	ParryMontage = Config.LightParryMontage;
	HeavyStartMontage = Config.HeavyStartMontage;
	ParryWindow = FMath::Max(Config.ParryWindow, 0.05f);
	PlayRate = FMath::Clamp(Config.PlayRate, 0.05f, 4.0f);
	BlendInTime = FMath::Max(Config.BlendInTime, 0.0f);
	BlendOutTime = FMath::Max(Config.BlendOutTime, 0.0f);
	FallbackDuration = FMath::Max(Config.FallbackDuration, 0.1f);
	HeavyResumeTime = FMath::Max(Config.HeavyResumeTime, 0.0f);
	HeavyFreezeDuration = FMath::Max(Config.HeavyFreezeDuration, 0.0f);
	HeavyKnockbackDistance = FMath::Max(Config.HeavyKnockbackDistance, 0.0f);
	HeavyWaitTimeout = FMath::Max(Config.HeavyWaitTimeout, 0.1f);
	FallbackApproachDistance = FMath::Max(Config.FallbackApproachDistance, 0.0f);
	ParryMomentNotifyName = Config.ParryMomentNotifyName;
	LightWaitTimeout = FMath::Max(Config.LightWaitTimeout, 0.1f);
}

void UZCAssistParryAbility::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	const FZCAssistParryConfig& Config = Data.AssistParry;
	ApplyConfig(Config);
	ParryMontage = IsHeavyParry() ? Config.HeavyParryMontage : Config.LightParryMontage;
}

UZCAssistParryAbility* UZCAssistParryAbility::FindActiveAssistParry(const AActor* Owner)
{
	if (!Owner)
	{
		return nullptr;
	}

	const IAbilitySystemInterface* AbilitySystemInterface = Cast<IAbilitySystemInterface>(Owner);
	const UZCAbilitySystemComponent* ASC = AbilitySystemInterface
		? Cast<UZCAbilitySystemComponent>(AbilitySystemInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!ASC)
	{
		return nullptr;
	}

	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (!Spec.IsActive())
		{
			continue;
		}

		UZCAssistParryAbility* Ability = Cast<UZCAssistParryAbility>(Spec.GetPrimaryInstance());
		if (Ability && Ability->IsActive())
		{
			return Ability;
		}
	}
	return nullptr;
}

float UZCAssistParryAbility::ComputeKnockbackDistance(float Elapsed, float Duration, float Distance)
{
	if (Distance <= 0.0f || Elapsed <= 0.0f)
	{
		return 0.0f;
	}
	if (Duration <= 0.0f || Elapsed >= Duration)
	{
		return Distance;
	}
	// 先快后慢（ease-out）：被重击击退的冲击感 —— 1 - (1 - t)^2
	const float T = Elapsed / Duration;
	return Distance * (1.0f - (1.0f - T) * (1.0f - T));
}

float UZCAssistParryAbility::ComputeMontageRootMotionDistance(const UAnimMontage* Montage)
{
	if (!Montage)
	{
		return 0.0f;
	}

	const float Length = Montage->GetPlayLength();
	if (Length <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}

	// 引擎蒙太奇轨道根运动提取：内部按段顺序处理多段动画的根运动累积
	const FTransform RootMotion = Montage->ExtractRootMotionFromTrackRange(0.0f, Length, FAnimExtractContext());
	return RootMotion.GetLocation().Size2D();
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

UZCCombatComponent* UZCAssistParryAbility::GetOwnerCombat() const
{
	if (const ACharacter* Avatar = GetAvatarCharacter())
	{
		return Avatar->FindComponentByClass<UZCCombatComponent>();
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

	bParrySucceeded = false;
	ActiveParryMontage = nullptr;
	ActiveWaitMontage = nullptr;

	// 先绑定弹刀成功回调（重击弹刀依赖它启动定格/击退）
	BindParrySuccess();

	// 招架窗口：loose 标签（窗口内敌人攻击命中 → 伤害层归类为招架 → NotifyAttackParried 消费并清掉）
	StartParryWindow();

	// 子类表现序列（轻击：整段 AMT_Parry_L；重击：AMT_Parry_Start 开头姿势定格等待）
	BeginParrySequence();

	UE_LOG(LogZCCombat, Log, TEXT("[换人弹刀] %s 触发 %s（%s攻击，招架窗口 %.2fs，蒙太奇=%s）"),
		*Avatar->GetName(), *GetName(), IsHeavyParry() ? TEXT("重") : TEXT("轻"),
		ParryWindow, ParryMontage.IsNull() ? TEXT("无") : *ParryMontage.ToString());
}

void UZCAssistParryAbility::BeginParrySequence()
{
	// 默认（轻击弹刀）：从头完整播放 ParryMontage（AMT_Parry_L），播完结束 GA
	UAnimMontage* Montage = ParryMontage.LoadSynchronous();
	ActiveParryMontage = Montage;
	ParrySequenceWorldStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;

	float Duration = FMath::Max(FallbackDuration, 0.1f);
	if (Montage)
	{
		Duration = FMath::Max(Montage->GetPlayLength() / PlayRate, 0.1f);
		PlayMontageAt(Montage, 0.0f, /*bPauseAtStart=*/false, BlendInTime);
	}
	else
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[换人弹刀] %s 找不到弹刀蒙太奇（ParryMontage），仅执行逻辑与计时"),
			*GetName());
	}

	SetEndTimer(Duration);

	UE_LOG(LogZCCombat, Log, TEXT("[换人弹刀] %s 从头播放 %s（时长 %.2fs，倍率 %.2f，混入 %.2fs）"),
		*GetName(), Montage ? *Montage->GetName() : TEXT("无"), Duration, PlayRate, BlendInTime);
}

float UZCAssistParryAbility::FindMontageNotifyTime(const UAnimMontage* Montage, FName NotifyName)
{
	if (!Montage || NotifyName.IsNone())
	{
		return -1.0f;
	}
	const float Length = Montage->GetPlayLength();
	const FString TargetName = NotifyName.ToString();
	for (const FAnimNotifyEvent& NotifyEvent : Montage->Notifies)
	{
		bool bMatch = NotifyEvent.NotifyName == NotifyName;
		if (!bMatch && NotifyEvent.Notify)
		{
			// PlayMontageNotify 的 NotifyEvent.NotifyName 恒为 "PlayMontageNotify"，
			// 真正的自定义通知名保存在通知对象的 NotifyName 属性，GetNotifyName() 返回它
			bMatch = NotifyEvent.Notify->GetNotifyName().Equals(TargetName, ESearchCase::CaseSensitive);
		}
		if (bMatch)
		{
			return FMath::Clamp(NotifyEvent.GetTime(), 0.0f, FMath::Max(Length, 0.0f));
		}
	}
	return -1.0f;
}

UAnimInstance* UZCAssistParryAbility::GetOwnerAnimInstance() const
{
	if (const ACharacter* Avatar = GetAvatarCharacter())
	{
		if (const USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			return Mesh->GetAnimInstance();
		}
	}
	return nullptr;
}

float UZCAssistParryAbility::GetParryMontagePosition() const
{
	if (!ActiveParryMontage)
	{
		return 0.0f;
	}

	// 优先读动画实例上的蒙太奇当前时间（含播放倍率换算后的蒙太奇时间轴位置）
	if (ActiveParryMontage)
	{
		if (const ACharacter* Avatar = GetAvatarCharacter())
		{
			if (const USkeletalMeshComponent* Mesh = Avatar->GetMesh())
			{
				if (const UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
				{
					// 注意：暂停中的蒙太奇（重击弹刀定格等待/定格击退）Montage_IsPlaying 返回 false，
					// 但活动实例仍在（位置固定在定格时刻）；用活动实例存在与否判断，避免落入时间兜底导致位置虚高
					if (AnimInstance->GetActiveInstanceForMontage(ActiveParryMontage) != nullptr)
					{
						return AnimInstance->Montage_GetPosition(ActiveParryMontage);
					}
				}
			}
		}
	}

	// 兜底：蒙太奇已停止（临近结尾自动结束）/ 实例丢失 → 用起手经过的真实时间 × 播放倍率估算
	if (const UWorld* World = GetWorld())
	{
		const float Elapsed = FMath::Max(World->GetTimeSeconds() - ParrySequenceWorldStartTime, 0.0f);
		const float Position = Elapsed * FMath::Max(PlayRate, 0.05f);
		if (ActiveParryMontage)
		{
			return FMath::Min(Position, ActiveParryMontage->GetPlayLength());
		}
		return Position;
	}
	return 0.0f;
}

void UZCAssistParryAbility::HandleOwnerParrySuccess(AActor* Attacker)
{
	if (!IsActive())
	{
		return;
	}

	bParrySucceeded = true;
	OnParrySuccess(Attacker);
}

void UZCAssistParryAbility::StartParryWindow()
{
	UZCAbilitySystemComponent* ASC = GetOwnerZCASC();
	if (!ASC)
	{
		return;
	}

	ASC->AddLooseGameplayTag(ZCGameplayTags::State_Parrying);
	ASC->AddLooseGameplayTag(ZCGameplayTags::State_AssistParry);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ParryWindowTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCAssistParryAbility::ClearParryWindow),
			FMath::Max(ParryWindow, 0.05f),
			false);
	}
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
		UE_LOG(LogZCCombat, Log, TEXT("[换人弹刀] %s %s 招架窗口结束（%.2fs 内未弹到攻击）"),
			*GetName(), IsHeavyParry() ? TEXT("GA_Parry_H") : TEXT("GA_Parry_L"), ParryWindow);
	}
}

void UZCAssistParryAbility::BindParrySuccess()
{
	if (UZCCombatComponent* Combat = GetOwnerCombat())
	{
		Combat->OnParrySuccess.AddUniqueDynamic(this, &UZCAssistParryAbility::HandleOwnerParrySuccess);
	}
}

void UZCAssistParryAbility::UnbindParrySuccess()
{
	if (UZCCombatComponent* Combat = GetOwnerCombat())
	{
		Combat->OnParrySuccess.RemoveDynamic(this, &UZCAssistParryAbility::HandleOwnerParrySuccess);
	}
}

void UZCAssistParryAbility::PlayMontageAt(UAnimMontage* Montage, float FromTime, bool bPauseAtStart, float BlendIn)
{
	if (!Montage)
	{
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	USkeletalMeshComponent* Mesh = Avatar ? Avatar->GetMesh() : nullptr;
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		return;
	}

	// 起点夹到蒙太奇有效范围内（留出一点余量，避免直接落在结尾被判定为播完）
	const float EndTime = FMath::Max(Montage->GetPlayLength() - 0.01f, 0.0f);
	const float StartTime = FMath::Clamp(FromTime, 0.0f, EndTime);

	AnimInstance->Montage_PlayWithBlendSettings(
		Montage,
		FMontageBlendSettings(FMath::Max(BlendIn, 0.0f)),
		PlayRate,
		EMontagePlayReturnType::MontageLength,
		StartTime,
		/*bStopAllMontages=*/true);

	if (bPauseAtStart)
	{
		// 只取该时刻的姿势：设置位置后立刻暂停蒙太奇（不走时、不推进根运动）
		AnimInstance->Montage_SetPosition(Montage, StartTime);
		AnimInstance->Montage_Pause(Montage);
	}
}

void UZCAssistParryAbility::StopMontageSafe(UAnimMontage* Montage, float OutBlendTime)
{
	if (!Montage)
	{
		return;
	}

	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				// 不判断 Montage_IsPlaying：定格中的蒙太奇（Pause 后 bPlaying=false）也需要能停掉
				AnimInstance->Montage_Stop(FMath::Max(OutBlendTime, 0.0f), Montage);
			}
		}
	}
}

void UZCAssistParryAbility::ClearAllTimers()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		TimerManager.ClearTimer(ParryWindowTimerHandle);
		TimerManager.ClearTimer(ParryEndTimerHandle);
		TimerManager.ClearTimer(ParryWaitTimerHandle);
	}
}

void UZCAssistParryAbility::SetEndTimer(float Seconds)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ParryEndTimerHandle);
		World->GetTimerManager().SetTimer(
			ParryEndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCAssistParryAbility::FinishParryMontage),
			FMath::Max(Seconds, 0.05f),
			false);
	}
}

void UZCAssistParryAbility::FinishParryMontage()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UZCAssistParryAbility::CancelForFollowUpAttack()
{
	if (!IsActive())
	{
		return;
	}

	// 追击输入触发：0 秒硬停弹刀蒙太奇（不与随后激活的 GA_Anbi_RushAttack 交叉混合），清理计时与待播状态
	ClearAllTimers();
	StopMontageSafe(ActiveParryMontage, 0.0f);
	if (ActiveWaitMontage && ActiveWaitMontage != ActiveParryMontage)
	{
		StopMontageSafe(ActiveWaitMontage, 0.0f);
	}
	ActiveParryMontage = nullptr;
	ActiveWaitMontage = nullptr;

	// EndAbility 会解绑委托、移除 State.Attacking / State.AssistParrying 等 OwnedTags（之后 RushAttack 才可激活）
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, /*bWasCancelled=*/true);
}

void UZCAssistParryAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	ClearAllTimers();
	UnbindParrySuccess();

	// 清理 loose 窗口标签（正常/取消都要清，避免 State.Parrying / State.AssistParry 残留）
	if (UZCAbilitySystemComponent* ASC = GetOwnerZCASC())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Parrying);
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_AssistParry);
	}

	// 被取消/中断时停掉还没播完的弹刀蒙太奇（正常播完时已自行结束，Montage_Stop 对不存在实例为空操作）
	if (ActiveParryMontage)
	{
		StopMontageSafe(ActiveParryMontage, BlendOutTime);
		ActiveParryMontage = nullptr;
	}
	if (ActiveWaitMontage)
	{
		StopMontageSafe(ActiveWaitMontage, BlendOutTime);
		ActiveWaitMontage = nullptr;
	}

	UE_LOG(LogZCCombat, Log, TEXT("[换人弹刀] %s 结束（%s）"),
		*GetName(), bWasCancelled ? TEXT("被取消/中断") : TEXT("正常播完"));

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
