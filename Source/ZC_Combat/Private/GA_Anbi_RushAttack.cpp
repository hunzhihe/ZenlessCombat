// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_RushAttack.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/Character.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCharacterDataAsset.h"
#include "ZCDodgeAbility.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UGA_Anbi_RushAttack::UGA_Anbi_RushAttack()
{
	// 默认单段配置：AMT_RushAttack（单条动画序列：前 1.0s 为攻击片段，之后为收招）
	FZCNormalAttackSegmentData DefaultSegment;
	DefaultSegment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_RushAttack.AMT_RushAttack")));
	DefaultSegment.AttackPhaseStartTime = 0.0f;
	DefaultSegment.AttackPhaseEndTime = 1.0f;
	DefaultSegment.BufferWindowStartRatio = 0.0f;
	DefaultSegment.BufferWindowEndRatio = 1.0f;
	DefaultSegment.AttackPhasePlayRate = 1.2f;
	ApplySingleSegmentConfig(DefaultSegment);
}

void UGA_Anbi_RushAttack::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	// 与普攻连段共用段间/取消混合时长；本技能只取跑攻/闪反这一段的配置
	ComboTransitionBlendTime = FMath::Max(Data.NormalAttack.ComboTransitionBlendTime, 0.0f);
	CancelBlendOutTime = FMath::Max(Data.NormalAttack.CancelBlendOutTime, 0.0f);
	ApplySingleSegmentConfig(Data.RushAttack.RushSegment);

	// 入场混入时长独立配置：默认 0，避免根运动在混入权重渐变期间被衰减（前 0.35s 集中约 90% 前冲位移）
	RushBlendInTime = FMath::Clamp(Data.RushAttack.BlendInTime, 0.0f, 1.0f);
}

bool UGA_Anbi_RushAttack::IsRushAttackSlot(EZCAttackInputSlot Slot)
{
	// 闪避反击与冲刺攻击共用 AMT_RushAttack 蒙太奇
	return Slot == EZCAttackInputSlot::DodgeCounter || Slot == EZCAttackInputSlot::DashAttack;
}

void UGA_Anbi_RushAttack::ApplyRushAttackTag(bool bEnable)
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC)
	{
		return;
	}

	if (bEnable)
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_RushAttacking);
		bRushTagApplied = true;
	}
	else if (bRushTagApplied)
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_RushAttacking);
		bRushTagApplied = false;
	}
}

void UGA_Anbi_RushAttack::StopActiveDodgeAbility()
{
	UZCAbilitySystemComponent* ASC = Cast<UZCAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo());
	if (!ASC)
	{
		return;
	}

	// 闪避可能在激活列表中：普通闪避起手窗口内反击、完美闪避后反击均在闪避动作未结束时进入本 GA
	for (FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (!Spec.IsActive() || !Spec.Ability || !Spec.Ability->IsA(UZCDodgeAbility::StaticClass()))
		{
			continue;
		}

		if (UZCDodgeAbility* DodgeAbility = Cast<UZCDodgeAbility>(Spec.GetPrimaryInstance()))
		{
			// 0 混出立即停止闪避：不残留闪避根运动，清掉 State.Invincible / State.PerfectDodgeWindow / 计时器
			DodgeAbility->StopForDodgeCounter();
			UE_LOG(LogZCCombat, Log,
				TEXT("[冲刺攻击] %s 起手：闪避尚未结束，已立即停止闪避技能（无混出）再播放 %s"),
				*GetName(), Segments.IsValidIndex(0) && Segments[0].Montage ? *Segments[0].Montage.GetAssetName() : TEXT("冲刺攻击蒙太奇"));
		}
		else
		{
			// 兜底（非 InstancedPerActor 实例时）：按标签取消
			ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Dodge);
		}
	}
}

void UGA_Anbi_RushAttack::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (IsActive())
	{
		// 闪避反击：先干净地结束仍在激活的闪避技能（无混出、清无敌/完美窗口），再做冲刺攻击的锁定与位移
		StopActiveDodgeAbility();

		// 攻击片段期间挂 State.RushAttacking：动画实例完全忽略移动输入（不转向/不刹车/TurnBack/走跑状态机）
		ApplyRushAttackTag(true);

		RushStartLocation = FVector::ZeroVector;
		bHasRushStartLocation = false;
		if (const ACharacter* Avatar = GetAvatarCharacter())
		{
			RushStartLocation = Avatar->GetActorLocation();
			bHasRushStartLocation = true;
			UE_LOG(LogZCCombat, Log,
				TEXT("[冲刺攻击] %s 开始：攻击片段期间忽略移动输入（State.RushAttacking），起点 %s，混入时长 %.2fs（0=完整保留根运动前冲）"),
				*GetName(), *RushStartLocation.ToCompactString(), RushBlendInTime);
		}
	}
}

void UGA_Anbi_RushAttack::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (bHasRushStartLocation)
	{
		if (const ACharacter* Avatar = GetAvatarCharacter())
		{
			const FVector EndLocation = Avatar->GetActorLocation();
			const FVector Delta = EndLocation - RushStartLocation;
			UE_LOG(LogZCCombat, Log,
				TEXT("[冲刺攻击] %s 结束：实际根位移 = %.0f cm（%s → %s）"),
				*GetName(), Delta.Size2D(), *RushStartLocation.ToCompactString(), *EndLocation.ToCompactString());
		}
		bHasRushStartLocation = false;
	}

	// 移除“忽略移动输入”标签（取消/被打断/切段都必须清理）
	ApplyRushAttackTag(false);
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGA_Anbi_RushAttack::HandleAttackPhaseEnded()
{
	if (!IsActive() || bIsAdvancing || !ActiveMontage)
	{
		return;
	}

	// 攻击片段结束进入收招：恢复响应移动输入（移除 State.RushAttacking），之后由 HandleMoveInputPoll 决定是否取消收招；
	// 与基类不同：攻击片段期间已经忽略移动输入，这里不因移动输入跳过收招
	ApplyRushAttackTag(false);
	bRecoveryPhase = true;
	if (!FMath::IsNearlyEqual(ActivePlayRate, 1.0f, KINDA_SMALL_NUMBER))
	{
		ApplyActivePlayRate(1.0f);
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[冲刺攻击] %s 攻击片段结束（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：进入收招并恢复响应移动输入"),
		*GetName(), GetCurrentMontagePosition(), ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime);
}

void UGA_Anbi_RushAttack::HandleMoveInputPoll()
{
	if (!IsActive() || bIsAdvancing || !ActiveMontage)
	{
		return;
	}

	if (!HasMoveInput())
	{
		return;
	}

	// 攻击片段期间完全忽略移动输入：不标记、不跳过收招、不结束技能
	if (!IsInRecoveryPhase(GetCurrentMontagePosition(), ActiveAttackPhaseEndTime, bRecoveryPhase))
	{
		return;
	}

	// 收招阶段检测到移动输入：立即取消剩余收招并结束技能，把控制权交还移动
	bEndedByMoveInput = true;
	UE_LOG(LogZCCombat, Log,
		TEXT("[冲刺攻击] %s 收招阶段检测到移动输入（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：立即取消剩余收招并结束技能"),
		*GetName(), GetCurrentMontagePosition(), ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime);
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_Anbi_RushAttack::AdvanceToNextSegment()
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// 冲刺攻击/闪避反击攻击片段末尾检测到后续左键输入：跳过收招，接普通普攻第 2 段（L2，索引 1）
	UE_LOG(LogZCCombat, Log,
		TEXT("[冲刺攻击] %s 攻击片段末尾（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：检测到后续普攻输入，忽略收招 → 切回普通普攻第 2 段（L2，%.2fs 混合）"),
		*GetName(), GetCurrentMontagePosition(), ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime, ComboTransitionBlendTime);
	bIsAdvancing = true;
	HandOffToAbility(UGA_Anbi_NormalAttack::StaticClass(), GetFollowUpStartSegmentIndex());
}

void UGA_Anbi_RushAttack::RestartFromFirstSegment(float CurrentPosition)
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// 收招序列中按左键：忽略剩余收招，接回普通普攻第 2 段（L2，索引 1）
	UE_LOG(LogZCCombat, Log,
		TEXT("[冲刺攻击] %s 收招序列中按下攻击键（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：忽略剩余收招，切回普通普攻第 2 段（L2）"),
		*GetName(), CurrentPosition, ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime);
	bIsAdvancing = true;
	HandOffToAbility(UGA_Anbi_NormalAttack::StaticClass(), GetFollowUpStartSegmentIndex());
}
