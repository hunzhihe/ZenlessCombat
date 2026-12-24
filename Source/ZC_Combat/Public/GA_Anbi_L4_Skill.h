// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GA_Anbi_BranchSkillAbility.h"
#include "GA_Anbi_L4_Skill.generated.h"

class UAnimMontage;

/**
 * GA_Anbi_L4_Skill：Anbi 普攻 L3 → L4 变招技能（分支技 GA 的变体）。
 *
 * 触发（右键）：
 *   - 普攻进行到 L3 阶段（GA_Anbi_L3_Perfect 或普通 GA 内部第 3 段）时，
 *     在 L3 攻击序列的输入缓存窗口内按鼠标右键 → 记录请求（不打断 L3 攻击序列）
 *   - L3 攻击序列播完后（衔接点）切换到本 GA（以 ComboTransitionBlendTime 交叉混合）
 *   - 不在 L3 缓存窗口内/收招中按右键不触发本 GA（收招中右键仍按分支技规则）
 *
 * 释放时按当时能量选择蒙太奇（能量门槛 = BranchSkill.EnergyCost）：
 *   - 能量不足 → 普通形态：AMT_NormalAttack_3toNormalSkill
 *       （攻击与收招合并在同一条动画序列：0~0.5s 为攻击片段，之后为收招，AttackPhaseEndTime=0.5s 可调）
 *   - 能量足够 → 完美形态：AMT_NormalAttack_3toPerfectSkill（并消耗 EnergyCost）
 *       （含独立攻击序列 + 收招序列，AttackPhaseEndTime=0 自动取第一段动画序列结束）
 *
 * 后续输入（继承 UGA_Anbi_BranchSkillAbility 的单段规则）：
 *   - 攻击片段内按左键 → 缓存；攻击片段播完（衔接点）不播收招，改触发 GA_Anbi_L4_Perfect（完美普攻 L4）
 *   - 无后续输入 → 完整播完整个蒙太奇（攻击片段 + 收招序列）
 *   - 移动输入 → 攻击片段末尾跳过收招结束技能（收招中检测到则立即取消收招）
 *   - 收招中按左键 → 按分支技基类规则切回普通普攻第 1 段
 *   - 收招中再次按右键 → 按分支技规则重新选择形态再次触发技能（GA_Anbi_Skill / GA_Anbi_Branch_Normal）
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_L4_Skill : public UGA_Anbi_BranchSkillAbility
{
	GENERATED_BODY()

public:
	UGA_Anbi_L4_Skill();

	/** 应用角色数据资产的 L3 变招技能配置（BranchSkill.L4SkillNormal/PerfectSegment + 公共混合/能量配置） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/** 本次激活是否为完美形态（能量足够） */
	virtual bool IsPerfectSkillForm() const override { return bPerfectForm; }

	/** 普通形态段配置（能量不足；默认 AMT_NormalAttack_3toNormalSkill，合并序列 0~0.5s 为攻击片段） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|L4Skill", meta = (ShowOnlyInnerProperties))
	FZCNormalAttackSegmentData NormalFormSegment;

	/** 完美形态段配置（能量足够并消耗 EnergyCost；默认 AMT_NormalAttack_3toPerfectSkill，含独立攻击 + 收招序列） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|L4Skill", meta = (ShowOnlyInnerProperties))
	FZCNormalAttackSegmentData PerfectFormSegment;

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 攻击片段末尾有后续左键输入 → 触发 GA_Anbi_L4_Perfect（完美普攻 L4） */
	virtual void AdvanceToNextSegment() override;

private:
	/** 本次激活是否为完美形态（按激活时能量判定） */
	bool bPerfectForm = false;
};
