// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GA_Anbi_NormalAttack.h"
#include "GA_Anbi_BranchSkillAbility.generated.h"

/**
 * UGA_Anbi_BranchSkillAbility：Anbi 普攻分支技的共同基类（右键释放，两种表现形式由子类实现）。
 *
 * 一个技能两种形态（按能量选择，由 AZCPlayerCharacter::Input_BranchSkillStarted 选择）：
 *   - 能量不足：GA_Anbi_Branch_Normal（普通分支，默认 AMT_Skill_Normal）
 *   - 能量足够：GA_Anbi_Skill（完美技能，默认 AMT_Skill_Perfect）
 *
 * 释放规则（与普攻连段的衔接）：
 *   - 普攻攻击序列进行中按右键：不进入输入缓存、不排队、不打断普攻，视为无效（需等攻击序列结束后再按）
 *   - 普攻收招序列中按右键（攻击序列已结束）：可打断收招，立即切换释放
 *   - 分支技自身攻击序列进行中按右键：同样无效（不进入输入缓存、不排队）
 *   - 分支技自身收招序列中再次按右键（攻击序列已结束）：打断剩余收招，按当前能量重新选择形态再次触发技能
 *   - 未处于普攻/分支技类技能（待机/移动等）：直接释放
 *
 * 表现规则（单段蒙太奇：攻击片段 + 收招序列）：
 *   - 攻击片段内按普攻：缓存输入 → 到衔接点忽略收招，切回普通普攻第 1 段
 *   - 攻击片段内检测到移动输入：到攻击片段末尾忽略收招并结束技能，交还移动
 *   - 收招序列内按普攻：立即忽略剩余收招，切回普通普攻第 1 段
 *   - 收招序列内检测到移动输入：立即结束技能（取消剩余收招）
 *   - 无后续输入：完整播放整个蒙太奇（攻击 + 收招）后结束
 */
UCLASS(Abstract, BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_BranchSkillAbility : public UGA_Anbi_NormalAttack
{
	GENERATED_BODY()

public:
	UGA_Anbi_BranchSkillAbility();

	/** 标记为分支技（普攻流程/右键请求据此识别；分支技进行中再次按右键会被忽略） */
	virtual bool IsBranchSkillAbility() const override { return true; }

	/** 是否完美技能形态（GA_Anbi_Skill=true；GA_Anbi_Branch_Normal=false） */
	virtual bool IsPerfectSkillForm() const { return false; }

	/** 能量门槛 / 完美技能释放消耗（来自数据资产 BranchSkill.EnergyCost；默认 40） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|BranchSkill", meta = (ClampMin = "0.0"))
	float EnergyCost = 40.0f;

	/** 纯逻辑：按当前能量与门槛选择形态（能量 ≥ 门槛 → 完美技能；含相等） */
	static bool ShouldUsePerfectSkillForm(float CurrentEnergy, float InEnergyCost);

	/**
	 * 完美技能形态（GA_Anbi_Skill、GA_Anbi_L4_Skill 完美形态）整段无敌（默认 true）：
	 * 激活成功后挂 State.Invincible —— 伤害结算层丢弃伤害、受击 GA 被阻挡，不受受击影响；
	 * 普通形态（IsPerfectSkillForm=false）不无敌，可被受击打断
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|BranchSkill")
	bool bInvincibleDuringPerfectSkill = true;

protected:
	/** 写入分支技公共配置（混合时长、能量门槛、完美形态无敌开关） */
	void ApplyBranchCommonConfig(const FZCSkillBranchData& Branch);

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	/** 后续普攻输入在攻击片段末尾触发：忽略技能收招，切回普通普攻第 1 段 */
	virtual void AdvanceToNextSegment() override;

	/** 收招序列中按普攻：忽略剩余收招，切回普通普攻第 1 段 */
	virtual void RestartFromFirstSegment(float CurrentPosition) override;

private:
	/** 移除完美技能无敌标签（幂等） */
	void ClearPerfectSkillInvincible();

	/** 本次激活是否已挂上完美技能无敌标签 */
	bool bPerfectSkillInvincibleApplied = false;
};
