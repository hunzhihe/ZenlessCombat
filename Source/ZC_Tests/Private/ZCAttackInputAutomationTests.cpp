// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "ZCCombatTypes.h"
#include "ZCComboAttackAbility.h"
#include "ZCGameplayTags.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * 阶段四回归：单攻击键槽位优先级（纯逻辑）。
 *
 * 参考 CodeZ / 知乎《绝区零》拆解：
 *   连携技 QTE（阶段四）> 支援追击 > 闪避反击 > 角色专属派生 > 冲刺攻击 > 普通攻击；
 * 第一个可用项生效，未实现槽位传 false 不影响当前行为。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAttackInputSlotPriorityTest,
	"ZC.Combat.AttackInput.SlotPriority",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAttackInputSlotPriorityTest::RunTest(const FString& Parameters)
{
	// 全部不可用 -> 普攻
	TestEqual(TEXT("全不可用 -> NormalAttack"),
		ZCResolveAttackInputSlot(false, false, false, false, false), EZCAttackInputSlot::NormalAttack);

	// 单槽可用
	TestEqual(TEXT("仅冲刺可用 -> DashAttack"),
		ZCResolveAttackInputSlot(false, false, false, false, true), EZCAttackInputSlot::DashAttack);
	TestEqual(TEXT("仅角色专属可用 -> CharacterSpecific"),
		ZCResolveAttackInputSlot(false, false, false, true, true), EZCAttackInputSlot::CharacterSpecific);
	TestEqual(TEXT("仅闪避反击可用 -> DodgeCounter"),
		ZCResolveAttackInputSlot(false, false, true, true, true), EZCAttackInputSlot::DodgeCounter);
	TestEqual(TEXT("仅支援追击可用 -> AssistFollowUp"),
		ZCResolveAttackInputSlot(false, true, true, true, true), EZCAttackInputSlot::AssistFollowUp);
	TestEqual(TEXT("仅连携 QTE 可用 -> ChainAttack"),
		ZCResolveAttackInputSlot(true, true, true, true, true), EZCAttackInputSlot::ChainAttack);

	// 完整优先级链：逐个摘掉最高优先项
	TestEqual(TEXT("连携+支援+反击+专属+冲刺 -> ChainAttack"),
		ZCResolveAttackInputSlot(true, true, true, true, true), EZCAttackInputSlot::ChainAttack);
	TestEqual(TEXT("支援+反击+专属+冲刺 -> AssistFollowUp"),
		ZCResolveAttackInputSlot(false, true, true, true, true), EZCAttackInputSlot::AssistFollowUp);
	TestEqual(TEXT("反击+专属+冲刺 -> DodgeCounter"),
		ZCResolveAttackInputSlot(false, false, true, true, true), EZCAttackInputSlot::DodgeCounter);
	TestEqual(TEXT("专属+冲刺 -> CharacterSpecific"),
		ZCResolveAttackInputSlot(false, false, false, true, true), EZCAttackInputSlot::CharacterSpecific);
	TestEqual(TEXT("仅冲刺 -> DashAttack"),
		ZCResolveAttackInputSlot(false, false, false, false, true), EZCAttackInputSlot::DashAttack);

	// 槽位名日志辅助
	TestEqual(TEXT("槽位名 NormalAttack"), FString(ZCAttackInputSlotToString(EZCAttackInputSlot::NormalAttack)), FString(TEXT("NormalAttack")));
	TestEqual(TEXT("槽位名 DodgeCounter"), FString(ZCAttackInputSlotToString(EZCAttackInputSlot::DodgeCounter)), FString(TEXT("DodgeCounter")));
	TestEqual(TEXT("槽位名 AssistFollowUp"), FString(ZCAttackInputSlotToString(EZCAttackInputSlot::AssistFollowUp)), FString(TEXT("AssistFollowUp")));
	TestEqual(TEXT("槽位名 ChainAttack"), FString(ZCAttackInputSlotToString(EZCAttackInputSlot::ChainAttack)), FString(TEXT("ChainAttack")));

	return true;
}

/**
 * 阶段四回归：技能槽位标签与失衡/连携标签注册、连招技能槽位归属。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAttackSlotTagsTest,
	"ZC.Combat.AttackInput.SlotTags",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAttackSlotTagsTest::RunTest(const FString& Parameters)
{
	struct FEntry
	{
		FGameplayTag Tag;
		const TCHAR* Expected;
	};

	const FEntry Entries[] = {
		{ ZCGameplayTags::Ability_Slot_ChainAttack, TEXT("Ability.Slot.ChainAttack") },
		{ ZCGameplayTags::Ability_Slot_AssistFollowUp, TEXT("Ability.Slot.AssistFollowUp") },
		{ ZCGameplayTags::Ability_Slot_DodgeCounter, TEXT("Ability.Slot.DodgeCounter") },
		{ ZCGameplayTags::Ability_Slot_DashAttack, TEXT("Ability.Slot.DashAttack") },
		{ ZCGameplayTags::Ability_Slot_NormalAttack, TEXT("Ability.Slot.NormalAttack") },
		{ ZCGameplayTags::Ability_Slot_Special, TEXT("Ability.Slot.Special") },
		{ ZCGameplayTags::Ability_Slot_Ultimate, TEXT("Ability.Slot.Ultimate") },
		{ ZCGameplayTags::State_Staggered, TEXT("State.Staggered") },
		{ ZCGameplayTags::State_ChainAttackWindow, TEXT("State.ChainAttackWindow") },
		{ ZCGameplayTags::State_ChainAttacking, TEXT("State.ChainAttacking") },
		{ ZCGameplayTags::Ability_ChainAttack, TEXT("Ability.ChainAttack") },
	};

	for (const FEntry& Entry : Entries)
	{
		TestTrue(FString::Printf(TEXT("%s 已注册"), Entry.Expected), Entry.Tag.IsValid());
		TestEqual(FString::Printf(TEXT("%s 路径正确"), Entry.Expected), Entry.Tag.ToString(), FString(Entry.Expected));
	}

	// 连招技能同时承担普攻与闪避反击两个槽位
	const UZCComboAttackAbility* ComboCDO = GetDefault<UZCComboAttackAbility>();
	TestNotNull(TEXT("连招技能 CDO 存在"), ComboCDO);
	if (ComboCDO)
	{
		TestTrue(TEXT("连招 AssetTags 含 Ability.Slot.NormalAttack"),
			ComboCDO->GetAssetTags().HasTag(ZCGameplayTags::Ability_Slot_NormalAttack));
		TestTrue(TEXT("连招 AssetTags 含 Ability.Slot.DodgeCounter（反击复用同一技能）"),
			ComboCDO->GetAssetTags().HasTag(ZCGameplayTags::Ability_Slot_DodgeCounter));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
