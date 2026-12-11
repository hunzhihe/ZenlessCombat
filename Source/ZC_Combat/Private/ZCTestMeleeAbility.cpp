// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCTestMeleeAbility.h"

#include "ZCCombatComponent.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCTestMeleeAbility::UZCTestMeleeAbility()
{
	// 技能标签：便于按标签查询、以及在后续的输入绑定表里引用
	// 注意：UE5.5 起 AbilityTags 已弃用，构造期统一用 SetAssetTags 设置默认标签
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_Test_MeleeAttack);
	SetAssetTags(AssetTags);

	// 死亡状态下不可再发起攻击
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);

	// 激活期间自动打上"攻击中"，后续闪避/受击可以据此打断本技能
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Attacking);
}

void UZCTestMeleeAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	// 先过一遍 GAS 的通用检查（冷却、消耗、Blocked Tag）
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[技能] 测试攻击提交失败（可能是冷却/消耗/状态限制）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	if (!CombatComponent)
	{
		UE_LOG(LogZCCombat, Error, TEXT("[技能] 角色上没有 CombatComponent，测试攻击无法执行"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 阶段一：一次判定即结束；阶段二改为由攻击窗口 Notify 驱动多帧判定
	const int32 HitCount = CombatComponent->PerformMeleeAttack(DamageMultiplier);

	UE_LOG(LogZCCombat, Log, TEXT("[技能] 测试近战攻击执行完毕，命中 %d 个目标"), HitCount);

	// 正常结束（不复制、不取消）
	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
