// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GA_Anbi_BranchSkillAbility.h"
#include "GA_Anbi_Branch_Normal.generated.h"

class UAnimMontage;

/**
 * GA_Anbi_Branch_Normal：Anbi 普攻分支技 · 普通分支（右键释放，能量不足时选择）。
 *
 * 默认蒙太奇：AMT_Skill_Normal（攻击与收招合并在同一条动画序列里：0~1.0s 为攻击片段，之后为收招序列）。
 * 单段 GA，参数与普攻连段一致（攻击片段起止时间、输入缓存窗口比例、攻击倍率、混合时长），
 * 由 UZCCharacterDataAsset::BranchSkill.BranchNormalSegment 下发覆盖。
 *
 * 行为见 UGA_Anbi_BranchSkillAbility：无后续输入完整播完；后续普攻/移动输入忽略收招。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_Branch_Normal : public UGA_Anbi_BranchSkillAbility
{
	GENERATED_BODY()

public:
	UGA_Anbi_Branch_Normal();

	/** 应用角色数据资产的普通分支配置段（BranchSkill.BranchNormalSegment + 公共混合/能量配置） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;
};
