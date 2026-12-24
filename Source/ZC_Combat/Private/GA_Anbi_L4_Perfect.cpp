// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_L4_Perfect.h"

#include "Animation/AnimMontage.h"
#include "ZCCharacterDataAsset.h"
#include "ZCLogChannels.h"

UGA_Anbi_L4_Perfect::UGA_Anbi_L4_Perfect()
{
	// 默认单段配置：AMT_NormalAttack_End_Perfect_4（攻击序列 + 收招序列）
	FZCPerfectAttackSegmentData DefaultSegment;
	DefaultSegment.PerfectAttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_End_Perfect_4.AMT_NormalAttack_End_Perfect_4")));
	DefaultSegment.AttackStartTime = 0.0f;
	DefaultSegment.AttackEndTime = 0.0f;
	DefaultSegment.BufferWindowStartRatio = 0.0f;
	DefaultSegment.BufferWindowEndRatio = 1.0f;
	DefaultSegment.AttackPhasePlayRate = 1.2f;
	ApplyPerfectSegmentConfig(DefaultSegment);
}

void UGA_Anbi_L4_Perfect::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ComboTransitionBlendTime = FMath::Max(Data.NormalAttack.ComboTransitionBlendTime, 0.0f);
	CancelBlendOutTime = FMath::Max(Data.NormalAttack.CancelBlendOutTime, 0.0f);

	// 完美变招链第 2 段 = L4_Perfect；配置缺失时保留类默认值
	if (Data.NormalAttack.PerfectSegments.IsValidIndex(1))
	{
		ApplyPerfectSegmentConfig(Data.NormalAttack.PerfectSegments[1]);
	}
}

void UGA_Anbi_L4_Perfect::AdvanceToNextSegment()
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// 普攻 L4 攻击序列期间排队了右键分支技：衔接点优先释放分支技（忽略普攻收招）
	if (TryExecutePendingBranchSkill())
	{
		return;
	}

	// 完美 L4 的攻击片段末尾衔接：按普攻循环规则接回正常普攻第 1 段（GA_Anbi_NormalAttack L1）
	UE_LOG(LogZCCombat, Log,
		TEXT("[Anbi完美变招] %s 攻击片段末尾（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：按缓存输入衔接回普攻第 1 段（以 %.2fs 混合切回 GA_Anbi_NormalAttack）"),
		*GetName(), GetCurrentMontagePosition(), ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime, ComboTransitionBlendTime);
	bIsAdvancing = true;
	HandOffToAbility(UGA_Anbi_NormalAttack::StaticClass(), 0);
}

void UGA_Anbi_L4_Perfect::RestartFromFirstSegment(float CurrentPosition)
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// 收招序列中按攻击键：按普攻连段规则切回第 1 段重新开始
	UE_LOG(LogZCCombat, Log,
		TEXT("[Anbi完美变招] %s 收招序列中按下攻击键（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：忽略剩余收招，切回普攻第 1 段"),
		*GetName(), CurrentPosition, ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime);
	bIsAdvancing = true;
	HandOffToAbility(UGA_Anbi_NormalAttack::StaticClass(), 0);
}
