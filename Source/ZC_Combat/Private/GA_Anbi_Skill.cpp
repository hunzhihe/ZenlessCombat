// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_Skill.h"

#include "Animation/AnimMontage.h"
#include "GameFramework/Character.h"
#include "ZCAttributeSet.h"
#include "ZCCharacterDataAsset.h"
#include "ZCCombatComponent.h"
#include "ZCLogChannels.h"

UGA_Anbi_Skill::UGA_Anbi_Skill()
{
	// 默认完美技能：AMT_Skill_Perfect（第一段动画序列为攻击片段，之后为收招序列；终止 0=自动取第一段结束）
	FZCNormalAttackSegmentData DefaultSegment;
	DefaultSegment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_Skill_Perfect.AMT_Skill_Perfect")));
	DefaultSegment.AttackPhaseStartTime = 0.0f;
	DefaultSegment.AttackPhaseEndTime = 0.0f;
	DefaultSegment.BufferWindowStartRatio = 0.0f;
	DefaultSegment.BufferWindowEndRatio = 1.0f;
	DefaultSegment.AttackPhasePlayRate = 1.2f;
	ApplySingleSegmentConfig(DefaultSegment);

	EnergyCost = 40.0f;
	ComboTransitionBlendTime = 0.10f;
	CancelBlendOutTime = 0.10f;
}

void UGA_Anbi_Skill::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyBranchCommonConfig(Data.BranchSkill);
	ApplySingleSegmentConfig(Data.BranchSkill.PerfectSkillSegment);
}

void UGA_Anbi_Skill::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	const UZCAttributeSet* Attributes = CombatComponent ? CombatComponent->GetOwnerAttributeSet() : nullptr;
	const float EnergyBefore = Attributes ? Attributes->GetEnergy() : 0.0f;

	// 能量不足时不允许以完美技能形态释放（输入层通常已分流到 GA_Anbi_Branch_Normal，这里做二重校验）
	if (EnergyBefore < EnergyCost)
	{
		UE_LOG(LogZCCombat, Log, TEXT("[分支技] %s 完美技能能量不足（%.0f / 需要 %.0f），取消释放"),
			*GetName(), EnergyBefore, EnergyCost);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	// 仅在实际成功激活后扣能量（Commit 失败/被结束不扣）
	if (IsActive() && CombatComponent && EnergyCost > 0.0f)
	{
		CombatComponent->GrantResources(-EnergyCost, 0.0f, 0.0f);
		UE_LOG(LogZCCombat, Log, TEXT("[分支技] %s 完美技能消耗能量 %.0f（%.0f → %.0f）"),
			*GetName(), EnergyCost, EnergyBefore, FMath::Max(EnergyBefore - EnergyCost, 0.0f));
	}
}
