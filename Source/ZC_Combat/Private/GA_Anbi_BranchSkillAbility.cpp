// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_BranchSkillAbility.h"

#include "ZCCharacterDataAsset.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UGA_Anbi_BranchSkillAbility::UGA_Anbi_BranchSkillAbility()
{
	// 分支技属于特殊技类动作：
	//   - 受击硬直 / 闪避中不可释放（其余 Dead / Chain / Ultimate / Special / Assist / Attacking 继承自普攻连段基类）
	//   - 激活期间持有 State.SpecialAttacking：动画实例据此暂停朝向跟随/TurnBack，且防其他技能重入
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Hit);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dodging);
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_SpecialAttacking);
}

bool UGA_Anbi_BranchSkillAbility::ShouldUsePerfectSkillForm(float CurrentEnergy, float InEnergyCost)
{
	return CurrentEnergy >= FMath::Max(InEnergyCost, 0.0f);
}

void UGA_Anbi_BranchSkillAbility::ApplyBranchCommonConfig(const FZCSkillBranchData& Branch)
{
	ComboTransitionBlendTime = FMath::Max(Branch.TransitionBlendTime, 0.0f);
	CancelBlendOutTime = FMath::Max(Branch.CancelBlendOutTime, 0.0f);
	EnergyCost = FMath::Max(Branch.EnergyCost, 0.0f);
}

void UGA_Anbi_BranchSkillAbility::AdvanceToNextSegment()
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// 后续普攻输入：攻击片段末尾忽略技能收招，切回普通普攻第 1 段
	UE_LOG(LogZCCombat, Log,
		TEXT("[分支技] %s 攻击片段末尾（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：检测到后续普攻输入，忽略收招，切回普攻第 1 段（%.2fs 混合）"),
		*GetName(), GetCurrentMontagePosition(), ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime, ComboTransitionBlendTime);
	bIsAdvancing = true;
	HandOffToAbility(UGA_Anbi_NormalAttack::StaticClass(), 0);
}

void UGA_Anbi_BranchSkillAbility::RestartFromFirstSegment(float CurrentPosition)
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// 收招序列中按普攻：立即忽略剩余收招，切回普通普攻第 1 段
	UE_LOG(LogZCCombat, Log,
		TEXT("[分支技] %s 收招序列中按下攻击键（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：忽略剩余收招，切回普攻第 1 段"),
		*GetName(), CurrentPosition, ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime);
	bIsAdvancing = true;
	HandOffToAbility(UGA_Anbi_NormalAttack::StaticClass(), 0);
}
