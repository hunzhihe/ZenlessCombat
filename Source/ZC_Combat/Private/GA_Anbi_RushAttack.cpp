// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_RushAttack.h"

#include "Animation/AnimMontage.h"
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
