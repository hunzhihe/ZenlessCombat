// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCAnbiLightAttackAbility.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Animation/AnimCompositeBase.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameplayAbilitySpec.h"
#include "TimerManager.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCharacterDataAsset.h"
#include "ZCCombatTypes.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCAnbiLightAttackAbility::UZCAnbiLightAttackAbility()
{
	// 与旧连招技能一致：AssetTags 含 State.Attacking 供闪避/弹刀/特殊技/受击的 CancelAttackingAbilities 取消本技能
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_Combo_Attack);
	AssetTags.AddTag(ZCGameplayTags::State_Attacking);
	SetAssetTags(AssetTags);

	// 死亡 / 连携 / 终结技 / 特殊技 / 支援突击 / 已有攻击技能（含连段上一段未结束时）不可起手
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_ChainAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_SpecialAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_AssistAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Attacking);

	// 激活期间持有 State.Attacking：可被受击/闪避/弹刀/特殊技/终结技打断
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Attacking);
}

void UZCAnbiLightAttackAbility::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	const int32 SegmentIndex = GetComboSegmentIndex();
	if (Data.NormalAttack.Segments.IsValidIndex(SegmentIndex))
	{
		ApplySegmentConfig(Data.NormalAttack.Segments[SegmentIndex], Data.NormalAttack);
	}
}

void UZCAnbiLightAttackAbility::ApplySegmentConfig(const FZCNormalAttackSegmentData& Segment, const FZCNormalAttackComboData& Combo)
{
	AttackMontage = Segment.Montage;
	BufferWindowStartRatio = Segment.BufferWindowStartRatio;
	BufferWindowEndRatio = Segment.BufferWindowEndRatio;
	ComboTransitionBlendTime = FMath::Max(Combo.ComboTransitionBlendTime, 0.0f);
	CancelBlendOutTime = FMath::Max(Combo.CancelBlendOutTime, 0.0f);
}

UZCAnbiLightAttackAbility* UZCAnbiLightAttackAbility::FindActiveAttack(const AActor* Owner)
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

		UZCAnbiLightAttackAbility* Ability = Cast<UZCAnbiLightAttackAbility>(Spec.GetPrimaryInstance());
		if (Ability && Ability->IsActive())
		{
			return Ability;
		}
	}
	return nullptr;
}

// ---------------------------------------------------------------------------
// 纯逻辑
// ---------------------------------------------------------------------------

FZCComboBufferTiming UZCAnbiLightAttackAbility::ComputeBufferTiming(float AttackPhaseDuration, float BufferStartRatio, float BufferEndRatio, float TransitionBlendTime)
{
	FZCComboBufferTiming Timing;
	Timing.AttackPhaseDuration = FMath::Max(AttackPhaseDuration, 0.0f);

	// 缓存比例夹到 [0,1]；起止写反时自动交换，避免区间为空
	const float StartRatio = FMath::Clamp(FMath::Min(BufferStartRatio, BufferEndRatio), 0.0f, 1.0f);
	const float EndRatio = FMath::Clamp(FMath::Max(BufferStartRatio, BufferEndRatio), 0.0f, 1.0f);

	Timing.BufferStartTime = Timing.AttackPhaseDuration * StartRatio;
	Timing.BufferEndTime = Timing.AttackPhaseDuration * EndRatio;
	// 衔接时刻 = 攻击序列末尾 − 混合时长（混合在攻击序列快结束时发生，之后不再播收招）
	Timing.TransitionTime = FMath::Max(Timing.AttackPhaseDuration - FMath::Max(TransitionBlendTime, 0.0f), 0.0f);
	return Timing;
}

bool UZCAnbiLightAttackAbility::IsPositionInBufferWindow(float Position, const FZCComboBufferTiming& Timing)
{
	return Position >= Timing.BufferStartTime && Position <= Timing.BufferEndTime;
}

float UZCAnbiLightAttackAbility::ComputeAttackPhaseDuration(const UAnimMontage* Montage)
{
	if (!Montage)
	{
		return 0.0f;
	}

	// 蒙太奇轨道结构：[攻击序列 | 收招序列]，第一段动画（GetEndPos 为它在蒙太奇上的结束时间）即攻击序列
	for (const FSlotAnimationTrack& Track : Montage->SlotAnimTracks)
	{
		for (const FAnimSegment& Segment : Track.AnimTrack.AnimSegments)
		{
			const float SegmentEnd = Segment.GetEndPos();
			if (SegmentEnd > KINDA_SMALL_NUMBER)
			{
				return SegmentEnd;
			}
		}
	}

	// 没有轨道信息（异常资产）：退回整段蒙太奇长度
	return Montage->GetPlayLength();
}

// ---------------------------------------------------------------------------
// 技能流程
// ---------------------------------------------------------------------------

void UZCAnbiLightAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] %s 提交失败（死亡/硬直/锁定动作等限制）"), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	UZCAbilitySystemComponent* ASC = ActorInfo ? Cast<UZCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	if (!Avatar || !ASC)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] %s 缺少角色或 ASC，无法释放"), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 防叠加：取消其他"攻击中"的技能（排除自己，AssetTags 里的 State.Attacking 会匹配到自己）
	ASC->CancelAttackingAbilities(this);

	UAnimMontage* Montage = AttackMontage.LoadSynchronous();
	if (!Montage)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] %s 未配置或找不到蒙太奇（AttackMontage），无法播放"), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	USkeletalMeshComponent* Mesh = Avatar->GetMesh();
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] %s 角色没有可用的 AnimInstance，无法播放蒙太奇"), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveMontage = Montage;
	bBufferedAttackInput = false;
	bHandedOff = false;

	ActiveAttackPhaseDuration = ComputeAttackPhaseDuration(Montage);
	const float MontageLength = FMath::Max3(Montage->GetPlayLength(), ActiveAttackPhaseDuration, 0.05f);
	const FZCComboBufferTiming Timing = ComputeBufferTiming(
		ActiveAttackPhaseDuration, BufferWindowStartRatio, BufferWindowEndRatio, ComboTransitionBlendTime);
	TransitionTime = Timing.TransitionTime;

	// 播放本段蒙太奇（攻击序列 + 收招序列一整条）：
	// 用 ComboTransitionBlendTime 作为混入；bStopAllMontages=false 让上一段正在混出的蒙太奇自然淡出，形成交叉混合
	AnimInstance->Montage_PlayWithBlendSettings(
		Montage,
		FMontageBlendSettings(FMath::Max(ComboTransitionBlendTime, 0.0f)),
		1.0f,
		EMontagePlayReturnType::MontageLength,
		0.0f,
		/*bStopAllMontages=*/false);

	if (UWorld* World = GetWorld())
	{
		StartTimeSeconds = World->GetTimeSeconds();

		// 衔接时刻：若缓存了攻击输入 → 跳过收招，混合到下一段
		World->GetTimerManager().SetTimer(
			TransitionTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCAnbiLightAttackAbility::HandleTransitionTimeReached),
			FMath::Max(TransitionTime, 0.01f),
			false);

		// 整段（含收招）播完：自然结束
		World->GetTimerManager().SetTimer(
			EndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCAnbiLightAttackAbility::HandleMontageFinished),
			MontageLength,
			false);
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[Anbi连段] %s 播放 %s（攻击段 %.2fs / 总长 %.2fs，缓存窗口 %.2fs~%.2fs，衔接点 %.2fs，混合 %.2fs，下一段=%s）"),
		*GetName(),
		*Montage->GetName(),
		ActiveAttackPhaseDuration,
		MontageLength,
		Timing.BufferStartTime,
		Timing.BufferEndTime,
		Timing.TransitionTime,
		ComboTransitionBlendTime,
		NextComboAbility ? *NextComboAbility->GetName() : TEXT("无（末段）"));
}

bool UZCAnbiLightAttackAbility::NotifyAttackInput()
{
	if (!IsActive() || bHandedOff || !ActiveMontage)
	{
		return false;
	}

	// 末段没有下一段：不接受缓存输入，完整播完攻击 + 收招
	if (!NextComboAbility)
	{
		UE_LOG(LogZCCombat, Verbose, TEXT("[Anbi连段] %s 已是末段，忽略攻击输入"), *GetName());
		return false;
	}

	const float Position = GetCurrentMontagePosition();
	const FZCComboBufferTiming Timing = ComputeBufferTiming(
		ActiveAttackPhaseDuration, BufferWindowStartRatio, BufferWindowEndRatio, ComboTransitionBlendTime);

	if (!IsPositionInBufferWindow(Position, Timing))
	{
		UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s 忽略攻击输入：位置 %.2fs 不在缓存窗口 [%.2fs, %.2fs]（%s）"),
			*GetName(), Position, Timing.BufferStartTime, Timing.BufferEndTime,
			Position < Timing.BufferStartTime ? TEXT("过早") : TEXT("过晚/已进入收招"));
		return false;
	}

	bBufferedAttackInput = true;
	UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s 缓存攻击输入（位置 %.2fs，缓存窗口 %.2fs~%.2fs，衔接点 %.2fs）"),
		*GetName(), Position, Timing.BufferStartTime, Timing.BufferEndTime, Timing.TransitionTime);

	// 输入到达时已到/过了衔接点（例如窗口末端才按）：立即衔接，不等计时器
	if (Position >= Timing.TransitionTime)
	{
		AdvanceToNextCombo();
	}
	return true;
}

void UZCAnbiLightAttackAbility::HandleTransitionTimeReached()
{
	if (!IsActive() || bHandedOff)
	{
		return;
	}

	// 只有缓存了攻击输入才跳过收招；没有输入则继续播完攻击序列 → 收招，等整段结束计时器
	if (bBufferedAttackInput)
	{
		AdvanceToNextCombo();
	}
}

void UZCAnbiLightAttackAbility::AdvanceToNextCombo()
{
	if (bHandedOff || !IsActive())
	{
		return;
	}

	const TSubclassOf<UZCAnbiLightAttackAbility> NextClass = NextComboAbility;
	if (!NextClass)
	{
		return;
	}
	bHandedOff = true;

	UZCAbilitySystemComponent* ASC = CurrentActorInfo
		? Cast<UZCAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	const float Position = GetCurrentMontagePosition();

	UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s → %s：攻击序列末尾（位置 %.2fs / 攻击段 %.2fs）以 %.2fs 混合衔接，跳过收招"),
		*GetName(), *NextClass->GetName(), Position, ActiveAttackPhaseDuration, ComboTransitionBlendTime);

	// 结束本段：EndAbility 里按 bHandedOff 用衔接混合时长混出本段蒙太奇
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);

	// 激活下一段：下一段 ActivateAbility 用同样的混合时长混入，与上一段的混出形成交叉混合
	if (ASC)
	{
		if (!ASC->TryActivateAbilityByClass(NextClass))
		{
			UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] 衔接到下一段 %s 激活失败（可能被状态阻挡）"), *NextClass->GetName());
		}
	}
}

void UZCAnbiLightAttackAbility::HandleMontageFinished()
{
	if (IsActive() && !bHandedOff)
	{
		// 攻击 + 收招完整播完：正常结束
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

float UZCAnbiLightAttackAbility::GetCurrentMontagePosition() const
{
	if (ActiveMontage)
	{
		if (ACharacter* Avatar = GetAvatarCharacter())
		{
			if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
			{
				if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
				{
					if (AnimInstance->Montage_IsPlaying(ActiveMontage))
					{
						return AnimInstance->Montage_GetPosition(ActiveMontage);
					}
				}
			}
		}
	}

	// 兜底：读不到 AnimInstance / 蒙太奇时，用激活后经过的世界时间估算
	if (const UWorld* World = GetWorld())
	{
		if (StartTimeSeconds >= 0.0)
		{
			return FMath::Max(static_cast<float>(World->GetTimeSeconds() - StartTimeSeconds), 0.0f);
		}
	}
	return 0.0f;
}

void UZCAnbiLightAttackAbility::StopActiveMontage(float BlendOutTime)
{
	if (!ActiveMontage)
	{
		return;
	}

	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveMontage))
				{
					AnimInstance->Montage_Stop(FMath::Max(BlendOutTime, 0.0f), ActiveMontage);
				}
			}
		}
	}
}

void UZCAnbiLightAttackAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TransitionTimerHandle);
		World->GetTimerManager().ClearTimer(EndTimerHandle);
	}

	const bool bWasHandoff = bHandedOff;

	// 衔接下一段：用衔接混合时长混出（与下一段的混入交叉）；
	// 被取消/自然播完：用取消混合时长（自然播完时蒙太奇通常已结束，无副作用）
	StopActiveMontage(bWasHandoff ? ComboTransitionBlendTime : CancelBlendOutTime);

	UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s 结束（%s）"),
		*GetName(),
		bWasHandoff ? TEXT("衔接到下一段/跳过收招") : (bWasCancelled ? TEXT("被取消") : TEXT("攻击+收招播完")));

	bHandedOff = false;
	bBufferedAttackInput = false;
	ActiveMontage = nullptr;
	ActiveAttackPhaseDuration = 0.0f;
	TransitionTime = 0.0f;
	StartTimeSeconds = -1.0;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
