// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_RushAttack.h"

#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "ZCCharacterDataAsset.h"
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
}

bool UGA_Anbi_RushAttack::IsRushAttackSlot(EZCAttackInputSlot Slot)
{
	// 闪避反击与冲刺攻击共用 AMT_RushAttack 蒙太奇
	return Slot == EZCAttackInputSlot::DodgeCounter || Slot == EZCAttackInputSlot::DashAttack;
}

void UGA_Anbi_RushAttack::ApplyPawnCollisionIgnore(bool bIgnore)
{
	ACharacter* Avatar = GetAvatarCharacter();
	UWorld* World = GetWorld();
	if (!Avatar || !World)
	{
		return;
	}

	UCapsuleComponent* Capsule = Avatar->GetCapsuleComponent();
	if (!Capsule)
	{
		return;
	}

	if (bIgnore)
	{
		// 只忽略"移动碰撞"（IgnoreActorWhenMoving）：不改变查询/攻击扫掠通道，
		// 避免影响敌人的命中判定；冲刺结束后逐个恢复
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			AActor* Other = *It;
			if (Other && Other != Avatar)
			{
				Capsule->IgnoreActorWhenMoving(Other, true);
				IgnoredPawnActors.AddUnique(TWeakObjectPtr<AActor>(Other));
			}
		}
		bPawnIgnoreApplied = true;
		UE_LOG(LogZCCombat, Log,
			TEXT("[冲刺攻击] %s 根运动前冲期间忽略 %d 个 Pawn 的移动碰撞（避免贴身敌人胶囊挡死根运动位移）"),
			*GetName(), IgnoredPawnActors.Num());
	}
	else if (bPawnIgnoreApplied)
	{
		for (const TWeakObjectPtr<AActor>& WeakActor : IgnoredPawnActors)
		{
			if (AActor* Other = WeakActor.Get())
			{
				Capsule->IgnoreActorWhenMoving(Other, false);
			}
		}
		IgnoredPawnActors.Reset();
		bPawnIgnoreApplied = false;
	}
}

void UGA_Anbi_RushAttack::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (IsActive() && bIgnorePawnCollisionDuringRush)
	{
		ApplyPawnCollisionIgnore(true);
	}
}

void UGA_Anbi_RushAttack::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	// 恢复被忽略的 Pawn 移动碰撞（正常结束/取消/被切段都要恢复）
	ApplyPawnCollisionIgnore(false);
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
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
