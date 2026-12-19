// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCComboAttackAbility.h"

#include "ZCAbilitySystemComponent.h"
#include "ZCComboComponent.h"
#include "ZCCombatComponent.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCComboAttackAbility::UZCComboAttackAbility()
{
	// 技能标签：便于按标签查询，也方便后续做"技能—输入"绑定表。
	// 注意：ASC::CancelAbilities 只匹配 AssetTags（AbilityTags），不匹配 ActivationOwnedTags。
	// 所以 State.Attacking 除了在激活期由 ActivationOwnedTags 挂到 ASC 上之外，
	// 还必须写进 AssetTags，CancelAttackingAbilities()（受击打断 / 闪避取消攻击）才真正能取消它；
	// 否则闪避只是蒙太奇叠在上面，结束后被打断的连招会继续续播。
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_Combo_Attack);
	AssetTags.AddTag(ZCGameplayTags::State_Attacking);
	// 槽位标签：同一技能同时承担"普通攻击"与"闪避反击"两个槽（反击由消耗反击窗口区分）
	AssetTags.AddTag(ZCGameplayTags::Ability_Slot_NormalAttack);
	AssetTags.AddTag(ZCGameplayTags::Ability_Slot_DodgeCounter);
	SetAssetTags(AssetTags);

	// 死亡 / 连携技 / 终结技 / 特殊技 / 支援突击 释放中不可起手（锁定动作，避免蒙太奇叠加）
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_ChainAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_SpecialAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_AssistAttacking);

	// 激活期间自动带上"攻击中"，用于互斥（闪避、受击打断可据此实现）
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Attacking);
}

void UZCComboAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	// 冷却/消耗/BlockedTag 统一在这里过一遍
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连招技能] 提交失败（冷却/消耗/状态限制）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AActor* AvatarActor = GetAvatarActorFromActorInfo();
	UZCComboComponent* FoundComponent = AvatarActor ? AvatarActor->FindComponentByClass<UZCComboComponent>() : nullptr;
	if (!FoundComponent)
	{
		UE_LOG(LogZCCombat, Error, TEXT("[连招技能] 角色上没有 ComboComponent，无法起手"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ComboComponent = FoundComponent;

	// 完美闪避后的反击窗口内按攻击键：本次起手按"闪避反击"处理（动作用普攻第 1 段）
	bool bDodgeCounterTriggered = false;
	if (UZCCombatComponent* CombatComponent = AvatarActor->FindComponentByClass<UZCCombatComponent>())
	{
		if (CombatComponent->ConsumeDodgeCounterWindow())
		{
			bDodgeCounterTriggered = true;

			// 若闪避还在播：取消闪避技能（其 EndAbility 会清掉无敌/完美窗口并停掉闪避蒙太奇）
			if (UZCAbilitySystemComponent* ASC = Cast<UZCAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo()))
			{
				ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Dodge);
			}

			UE_LOG(LogZCCombat, Log, TEXT("[闪避反击] %s 触发闪避反击（消耗反击窗口），使用普攻第 1 段起手"),
				*AvatarActor->GetName());
		}
	}

	// 先绑事件再起手：起手失败的极端情况下也能通过 EndAbility 统一解绑
	ComboComponent->OnComboEnded.AddDynamic(this, &UZCComboAttackAbility::HandleComboEnded);

	if (!ComboComponent->StartCombo())
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连招技能] 起手失败（可能已在连招中或未配置段）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 闪避反击具重击效果：整轮命中按重击结算（命中失衡敌人可触发连携 QTE）
	if (bDodgeCounterTriggered)
	{
		ComboComponent->MarkCurrentComboAsDodgeCounter();
	}

	// 技能保持激活直到连招结束：这样 State.Attacking 会覆盖整个连招过程
	UE_LOG(LogZCCombat, Log, TEXT("[连招技能] 起手成功"));
}

void UZCComboAttackAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	// 先解绑，避免 CancelCombo 触发的广播再次进到 HandleComboEnded 造成重入
	if (ComboComponent)
	{
		ComboComponent->OnComboEnded.RemoveDynamic(this, &UZCComboAttackAbility::HandleComboEnded);

		// 技能被外部取消（受击、闪避、切人）时，连招也必须停，不能留下"空转"的时间轴
		if (ComboComponent->IsComboActive())
		{
			ComboComponent->CancelCombo();
		}

		ComboComponent = nullptr;
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UZCComboAttackAbility::HandleComboEnded()
{
	// 连招正常收招 / 超时中断：把技能一并结束
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}
