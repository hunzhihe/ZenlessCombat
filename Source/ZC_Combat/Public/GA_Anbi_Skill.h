// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GA_Anbi_BranchSkillAbility.h"
#include "GA_Anbi_Skill.generated.h"

class UAnimMontage;

/**
 * GA_Anbi_Skill：Anbi 普攻分支技 · 完美技能（右键释放，能量足够时选择）。
 *
 * 默认蒙太奇：AMT_Skill_Perfect（独立「攻击序列 + 收招序列」两段；攻击片段终止 0=自动取第一段动画序列结束）。
 * 释放时校验并消耗 EnergyCost（来自 UZCCharacterDataAsset::BranchSkill.EnergyCost，默认 40）。
 * 单段 GA，参数与普攻连段一致，由 BranchSkill.PerfectSkillSegment 下发覆盖。
 *
 * 行为见 UGA_Anbi_BranchSkillAbility：无后续输入完整播完；后续普攻/移动输入忽略收招。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_Skill : public UGA_Anbi_BranchSkillAbility
{
	GENERATED_BODY()

public:
	UGA_Anbi_Skill();

	virtual bool IsPerfectSkillForm() const override { return true; }

	/** 应用角色数据资产的完美技能配置段（BranchSkill.PerfectSkillSegment + 公共混合/能量配置） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};
