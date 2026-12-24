// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_L4_Skill.h"

#include "Animation/AnimMontage.h"
#include "GA_Anbi_L4_Perfect.h"
#include "ZCAttributeSet.h"
#include "ZCCharacterDataAsset.h"
#include "ZCCombatComponent.h"
#include "ZCLogChannels.h"

UGA_Anbi_L4_Skill::UGA_Anbi_L4_Skill()
{
	// 普通形态默认：AMT_NormalAttack_3toNormalSkill（攻击与收招合并为一条动画序列：0~0.5s 为攻击片段，之后为收招）
	NormalFormSegment = FZCNormalAttackSegmentData();
	NormalFormSegment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_3toNormalSkill.AMT_NormalAttack_3toNormalSkill")));
	NormalFormSegment.AttackPhaseStartTime = 0.0f;
	NormalFormSegment.AttackPhaseEndTime = 0.5f;
	NormalFormSegment.BufferWindowStartRatio = 0.0f;
	NormalFormSegment.BufferWindowEndRatio = 1.0f;
	NormalFormSegment.AttackPhasePlayRate = 1.2f;

	// 完美形态默认：AMT_NormalAttack_3toPerfectSkill（独立攻击序列 1.333s + 收招序列；终止 0 = 自动取第一段动画结束）
	PerfectFormSegment = FZCNormalAttackSegmentData();
	PerfectFormSegment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_3toPerfectSkill.AMT_NormalAttack_3toPerfectSkill")));
	PerfectFormSegment.AttackPhaseStartTime = 0.0f;
	PerfectFormSegment.AttackPhaseEndTime = 0.0f;
	PerfectFormSegment.BufferWindowStartRatio = 0.0f;
	PerfectFormSegment.BufferWindowEndRatio = 1.0f;
	PerfectFormSegment.AttackPhasePlayRate = 1.2f;

	// 默认先以普通形态初始化单段配置（释放时 ActivateAbility 按当时能量重新选择）
	ApplySingleSegmentConfig(NormalFormSegment);

	EnergyCost = 40.0f;
	ComboTransitionBlendTime = 0.10f;
	CancelBlendOutTime = 0.10f;
}

void UGA_Anbi_L4_Skill::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyBranchCommonConfig(Data.BranchSkill);
	NormalFormSegment = Data.BranchSkill.L4SkillNormalSegment;
	PerfectFormSegment = Data.BranchSkill.L4SkillPerfectSegment;
}

void UGA_Anbi_L4_Skill::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	const UZCAttributeSet* Attributes = CombatComponent ? CombatComponent->GetOwnerAttributeSet() : nullptr;
	const float EnergyBefore = Attributes ? Attributes->GetEnergy() : 0.0f;

	// 释放时按当前能量选择形态：不足 → 3toNormalSkill；足够 → 3toPerfectSkill（并在激活成功后消耗能量）
	bPerfectForm = ShouldUsePerfectSkillForm(EnergyBefore, EnergyCost);
	ApplySingleSegmentConfig(bPerfectForm ? PerfectFormSegment : NormalFormSegment);

	UE_LOG(LogZCCombat, Log, TEXT("[L4技能] %s 释放（能量 %.0f / 门槛 %.0f → %s形态：%s）"),
		*GetName(), EnergyBefore, EnergyCost,
		bPerfectForm ? TEXT("完美") : TEXT("普通"),
		bPerfectForm ? TEXT("AMT_NormalAttack_3toPerfectSkill") : TEXT("AMT_NormalAttack_3toNormalSkill"));

	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	// 仅在实际成功激活后消耗能量（仅完美形态）
	if (IsActive() && bPerfectForm && CombatComponent && EnergyCost > 0.0f)
	{
		CombatComponent->GrantResources(-EnergyCost, 0.0f, 0.0f);
		UE_LOG(LogZCCombat, Log, TEXT("[L4技能] %s 完美形态消耗能量 %.0f（%.0f → %.0f）"),
			*GetName(), EnergyCost, EnergyBefore, FMath::Max(EnergyBefore - EnergyCost, 0.0f));
	}
}

void UGA_Anbi_L4_Skill::AdvanceToNextSegment()
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// 技能攻击序列内按下的左键（已缓存）：攻击序列播完不播收招，改触发 GA_Anbi_L4_Perfect（完美普攻 L4）
	UE_LOG(LogZCCombat, Log,
		TEXT("[L4技能] %s %s形态 攻击序列播完（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：检测到后续左键输入，忽略收招 → 触发 GA_Anbi_L4_Perfect（%.2fs 混合）"),
		*GetName(), bPerfectForm ? TEXT("完美") : TEXT("普通"),
		GetCurrentMontagePosition(), ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime, ComboTransitionBlendTime);
	bIsAdvancing = true;
	HandOffToAbility(UGA_Anbi_L4_Perfect::StaticClass(), 0);
}
