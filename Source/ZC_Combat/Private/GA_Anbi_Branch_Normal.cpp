// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_Branch_Normal.h"

#include "Animation/AnimMontage.h"
#include "ZCCharacterDataAsset.h"

UGA_Anbi_Branch_Normal::UGA_Anbi_Branch_Normal()
{
	// 默认普通分支：AMT_Skill_Normal 单条动画序列（前 1.0s 为攻击片段，之后属于收招）
	FZCNormalAttackSegmentData DefaultSegment;
	DefaultSegment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_Skill_Normal.AMT_Skill_Normal")));
	DefaultSegment.AttackPhaseStartTime = 0.0f;
	DefaultSegment.AttackPhaseEndTime = 1.0f;
	DefaultSegment.BufferWindowStartRatio = 0.0f;
	DefaultSegment.BufferWindowEndRatio = 1.0f;
	DefaultSegment.AttackPhasePlayRate = 1.2f;
	ApplySingleSegmentConfig(DefaultSegment);

	EnergyCost = 40.0f;
	ComboTransitionBlendTime = 0.10f;
	CancelBlendOutTime = 0.10f;
}

void UGA_Anbi_Branch_Normal::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyBranchCommonConfig(Data.BranchSkill);
	ApplySingleSegmentConfig(Data.BranchSkill.BranchNormalSegment);
}
