// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "ZCBaseEnemy.h"
#include "ZCAssistAttackAbility.h"
#include "ZCChainAttackAbility.h"
#include "ZCCombatComponent.h"
#include "ZCComboAttackAbility.h"
#include "ZCDodgeAbility.h"
#include "ZCGameplayTags.h"
#include "ZCParryAbility.h"
#include "ZCPlayerCharacter.h"
#include "ZCSpecialAttackAbility.h"
#include "ZCTeamSubsystem.h"
#include "ZCUltimateAbility.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetTeamFloatDefault(const UClass* Class, const TCHAR* PropertyName, float& OutValue)
	{
		const FFloatProperty* Property = Class ? FindFProperty<FFloatProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	bool GetTeamBoolDefault(const UClass* Class, const TCHAR* PropertyName, bool& OutValue)
	{
		const FBoolProperty* Property = Class ? FindFProperty<FBoolProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	bool GetTeamSoftPathDefault(const UClass* Class, const TCHAR* PropertyName, FString& OutPath)
	{
		const FSoftObjectProperty* Property = Class ? FindFProperty<FSoftObjectProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutPath = Property->GetPropertyValue_InContainer(Class->GetDefaultObject()).ToString();
		return true;
	}

	bool GetTeamTagContainerDefault(const UClass* Class, const TCHAR* PropertyName, FGameplayTagContainer& OutValue)
	{
		const FStructProperty* Property = Class ? FindFProperty<FStructProperty>(Class, PropertyName) : nullptr;
		if (!Property || !Property->Struct)
		{
			return false;
		}
		const FGameplayTagContainer* Value = Property->ContainerPtrToValuePtr<FGameplayTagContainer>(Class->GetDefaultObject());
		if (!Value)
		{
			return false;
		}
		OutValue = *Value;
		return true;
	}

	bool TeamDefaultAbilitiesContain(const UClass* Class, const UClass* AbilityClass)
	{
		const FArrayProperty* Property = Class ? FindFProperty<FArrayProperty>(Class, TEXT("DefaultAbilities")) : nullptr;
		const FObjectPropertyBase* Inner = Property ? CastField<FObjectPropertyBase>(Property->Inner) : nullptr;
		if (!Property || !Inner)
		{
			return false;
		}

		FScriptArrayHelper Helper(Property, Property->ContainerPtrToValuePtr<void>(Class->GetDefaultObject()));
		for (int32 Index = 0; Index < Helper.Num(); ++Index)
		{
			if (Inner->GetObjectPropertyValue(Helper.GetRawPtr(Index)) == AbilityClass)
			{
				return true;
			}
		}
		return false;
	}
}

/**
 * 阶段五回归：小队换人规则 / 极限支援触发条件（纯逻辑）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCTeamSwitchRulesTest,
	"ZC.Team.SwitchRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCTeamSwitchRulesTest::RunTest(const FString& Parameters)
{
	// ---------- 默认三人小队 ----------
	TestEqual(TEXT("默认小队人数为 3"), UZCTeamSubsystem::DefaultTeamSize, 3);

	// ---------- 换人规则 ----------
	TestTrue(TEXT("0 → 1 可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 1, 3, true, true, false));
	TestTrue(TEXT("2 → 0 可切换"), UZCTeamSubsystem::CanSwitchCharacter(2, 0, 3, true, true, false));
	TestFalse(TEXT("同槽位不可切换"), UZCTeamSubsystem::CanSwitchCharacter(1, 1, 3, true, true, false));
	TestFalse(TEXT("From 越界（索引 3）不可切换"), UZCTeamSubsystem::CanSwitchCharacter(3, 0, 3, true, true, false));
	TestFalse(TEXT("To 越界（索引 3）不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 3, 3, true, true, false));
	TestFalse(TEXT("负数索引不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, -1, 3, true, true, false));
	TestFalse(TEXT("队伍为空不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 1, 0, true, true, false));
	TestFalse(TEXT("当前角色死亡不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 1, 3, false, true, false));
	TestFalse(TEXT("目标角色死亡不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 1, 3, true, false, false));
	TestFalse(TEXT("当前处于锁定动作（终结技/连携/支援突击）不可切换"),
		UZCTeamSubsystem::CanSwitchCharacter(0, 1, 3, true, true, true));
	TestFalse(TEXT("双方都死亡不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 1, 3, false, false, false));

	// ---------- 极限支援（换人弹刀）触发条件 ----------
	TestTrue(TEXT("敌人前摇中 + 支援点 1 → 触发换人弹刀"),
		UZCTeamSubsystem::CanTriggerAssistParry(1, true));
	TestTrue(TEXT("敌人前摇中 + 支援点 6 → 触发换人弹刀"),
		UZCTeamSubsystem::CanTriggerAssistParry(6, true));
	TestFalse(TEXT("支援点 0 → 退化为普通换人"),
		UZCTeamSubsystem::CanTriggerAssistParry(0, true));
	TestFalse(TEXT("无敌人前摇 → 普通换人"),
		UZCTeamSubsystem::CanTriggerAssistParry(3, false));
	TestFalse(TEXT("无敌人前摇 + 支援点 0 → 普通换人"),
		UZCTeamSubsystem::CanTriggerAssistParry(0, false));
	TestFalse(TEXT("负支援点视为无资源"),
		UZCTeamSubsystem::CanTriggerAssistParry(-1, true));

	return true;
}

/**
 * 阶段五回归：支援突击技能标签、互斥与默认配置；换人动画与默认授予。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCTeamAssistConfigTest,
	"ZC.Team.AssistConfig",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCTeamAssistConfigTest::RunTest(const FString& Parameters)
{
	// ---------- 新标签注册 ----------
	struct FEntry
	{
		FGameplayTag Tag;
		const TCHAR* Expected;
	};
	const FEntry Entries[] = {
		{ ZCGameplayTags::Ability_AssistAttack, TEXT("Ability.AssistAttack") },
		{ ZCGameplayTags::State_AssistFollowUpWindow, TEXT("State.AssistFollowUpWindow") },
		{ ZCGameplayTags::State_AssistAttacking, TEXT("State.AssistAttacking") },
		{ ZCGameplayTags::State_AssistParry, TEXT("State.AssistParry") },
	};
	for (const FEntry& Entry : Entries)
	{
		TestTrue(FString::Printf(TEXT("%s 已注册"), Entry.Expected), Entry.Tag.IsValid());
		TestEqual(FString::Printf(TEXT("%s 路径正确"), Entry.Expected), Entry.Tag.ToString(), FString(Entry.Expected));
	}

	// ---------- 支援突击技能 ----------
	const UZCAssistAttackAbility* AssistCDO = GetDefault<UZCAssistAttackAbility>();
	TestNotNull(TEXT("支援突击 CDO 存在"), AssistCDO);
	if (AssistCDO)
	{
		const FGameplayTagContainer& AssetTags = AssistCDO->GetAssetTags();
		TestTrue(TEXT("支援突击 AssetTags 含 Ability.AssistAttack"), AssetTags.HasTag(ZCGameplayTags::Ability_AssistAttack));
		TestTrue(TEXT("支援突击 AssetTags 含 Ability.Slot.AssistFollowUp"), AssetTags.HasTag(ZCGameplayTags::Ability_Slot_AssistFollowUp));
		TestTrue(TEXT("支援突击 AssetTags 含 State.Attacking（受击/终结技可打断、起手可取消连招）"),
			AssetTags.HasTag(ZCGameplayTags::State_Attacking));

		FGameplayTagContainer OwnedTags;
		TestTrue(TEXT("支援突击 ActivationOwnedTags 可读"),
			GetTeamTagContainerDefault(UZCAssistAttackAbility::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
		TestTrue(TEXT("支援突击 OwnedTags 含 State.Attacking"), OwnedTags.HasTag(ZCGameplayTags::State_Attacking));
		TestTrue(TEXT("支援突击 OwnedTags 含 State.AssistAttacking"), OwnedTags.HasTag(ZCGameplayTags::State_AssistAttacking));

		FGameplayTagContainer BlockedTags;
		TestTrue(TEXT("支援突击 ActivationBlockedTags 可读"),
			GetTeamTagContainerDefault(UZCAssistAttackAbility::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(TEXT("支援突击被 State.Dead 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
		TestTrue(TEXT("支援突击被 State.Hit 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Hit));
		TestTrue(TEXT("支援突击被 State.ChainAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_ChainAttacking));
		TestTrue(TEXT("支援突击被 State.Ultimating 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Ultimating));
		TestTrue(TEXT("支援突击被 State.AssistAttacking 阻挡（防重入）"),
			BlockedTags.HasTag(ZCGameplayTags::State_AssistAttacking));
	}

	float Damage = 0.0f;
	float Daze = 0.0f;
	float HitDelay = 0.0f;
	float ActiveDuration = 0.0f;
	float Fallback = 0.0f;
	TestTrue(TEXT("DamageMultiplier 可读"), GetTeamFloatDefault(UZCAssistAttackAbility::StaticClass(), TEXT("DamageMultiplier"), Damage));
	TestTrue(TEXT("DazeMultiplier 可读"), GetTeamFloatDefault(UZCAssistAttackAbility::StaticClass(), TEXT("DazeMultiplier"), Daze));
	TestTrue(TEXT("HitDelay 可读"), GetTeamFloatDefault(UZCAssistAttackAbility::StaticClass(), TEXT("HitDelay"), HitDelay));
	TestTrue(TEXT("ActiveDuration 可读"), GetTeamFloatDefault(UZCAssistAttackAbility::StaticClass(), TEXT("ActiveDuration"), ActiveDuration));
	TestTrue(TEXT("FallbackDuration 可读"), GetTeamFloatDefault(UZCAssistAttackAbility::StaticClass(), TEXT("FallbackDuration"), Fallback));
	TestTrue(TEXT("支援突击伤害倍率显著高于普攻（> 1.5）"), Damage > 1.5f);
	TestTrue(TEXT("支援突击失衡倍率 > 1.5（高失衡）"), Daze > 1.5f);
	TestTrue(TEXT("命中延迟 > 0"), HitDelay > 0.0f);
	TestTrue(TEXT("有效动作时长 > 命中延迟"), ActiveDuration > HitDelay);
	TestTrue(TEXT("兜底时长 > 0"), Fallback > 0.0f);

	bool bHeavy = false;
	TestTrue(TEXT("bHeavyAttack 可读"), GetTeamBoolDefault(UZCAssistAttackAbility::StaticClass(), TEXT("bHeavyAttack"), bHeavy));
	TestTrue(TEXT("支援突击默认按重击结算"), bHeavy);

	FString AssistAnimPath;
	TestTrue(TEXT("AssistAttackAnimation 可读"), GetTeamSoftPathDefault(UZCAssistAttackAbility::StaticClass(), TEXT("AssistAttackAnimation"), AssistAnimPath));
	TestTrue(TEXT("支援突击动画指向 SwitchIn_Attack_Ex"), AssistAnimPath.Contains(TEXT("SwitchIn_Attack_Ex")));

	// ---------- 战斗组件：支援追击窗口配置 ----------
	const UZCCombatComponent* CombatCDO = GetDefault<UZCCombatComponent>();
	TestNotNull(TEXT("战斗组件 CDO 存在"), CombatCDO);
	if (CombatCDO)
	{
		TestTrue(TEXT("支援追击窗口时长 > 0"), CombatCDO->AssistFollowUpWindowDuration > 0.0f);
		TestTrue(TEXT("组件默认允许换人弹刀后开支援追击窗口（敌人构造里关闭）"), CombatCDO->bCanTriggerAssistFollowUp);
	}

	const AZCBaseEnemy* EnemyCDO = GetDefault<AZCBaseEnemy>();
	TestNotNull(TEXT("敌人 CDO 存在"), EnemyCDO);
	if (EnemyCDO && EnemyCDO->CombatComponent)
	{
		TestFalse(TEXT("敌人不触发支援追击窗口"), EnemyCDO->CombatComponent->bCanTriggerAssistFollowUp);
	}

	// ---------- 玩家：默认授予支援突击 + 换人动画配置 ----------
	TestTrue(TEXT("玩家默认授予支援突击技能"),
		TeamDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UZCAssistAttackAbility::StaticClass()));

	FString SwitchInPath;
	FString AssistParryPath;
	TestTrue(TEXT("SwitchInNormalAnimation 可读"), GetTeamSoftPathDefault(AZCPlayerCharacter::StaticClass(), TEXT("SwitchInNormalAnimation"), SwitchInPath));
	TestTrue(TEXT("AssistParryAnimation 可读"), GetTeamSoftPathDefault(AZCPlayerCharacter::StaticClass(), TEXT("AssistParryAnimation"), AssistParryPath));
	TestTrue(TEXT("常规入场动画指向 SwitchIn_Normal"), SwitchInPath.Contains(TEXT("SwitchIn_Normal")));
	TestTrue(TEXT("换人弹刀动画指向 Parry_H_00_SwitchIn_Attack_Ex"), AssistParryPath.Contains(TEXT("Parry_H_00_SwitchIn_Attack_Ex")));

	return true;
}

/**
 * 阶段五回归：支援突击期间的动作互斥（不可闪避/弹刀/连招/特殊技/连携/换人取消）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCTeamActionLocksTest,
	"ZC.Team.ActionLocks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCTeamActionLocksTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const UClass* Class;
		const TCHAR* Name;
	};
	const FCase Cases[] = {
		{ UZCComboAttackAbility::StaticClass(), TEXT("连招技能") },
		{ UZCDodgeAbility::StaticClass(), TEXT("闪避技能") },
		{ UZCParryAbility::StaticClass(), TEXT("弹刀技能") },
		{ UZCSpecialAttackAbility::StaticClass(), TEXT("特殊技技能") },
		{ UZCChainAttackAbility::StaticClass(), TEXT("连携技能") },
	};
	for (const FCase& Case : Cases)
	{
		FGameplayTagContainer BlockedTags;
		TestTrue(FString::Printf(TEXT("%s ActivationBlockedTags 可读"), Case.Name),
			GetTeamTagContainerDefault(Case.Class, TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(FString::Printf(TEXT("%s 被 State.AssistAttacking 阻挡（支援突击期间不可释放）"), Case.Name),
			BlockedTags.HasTag(ZCGameplayTags::State_AssistAttacking));
	}

	// 终结技不被阻挡：起手 CancelAttackingAbilities 可以取消支援突击（终结技可打断）
	FGameplayTagContainer UltimateBlockedTags;
	TestTrue(TEXT("终结技 ActivationBlockedTags 可读"),
		GetTeamTagContainerDefault(UZCUltimateAbility::StaticClass(), TEXT("ActivationBlockedTags"), UltimateBlockedTags));
	TestFalse(TEXT("终结技不被 State.AssistAttacking 阻挡（可取消支援突击）"),
		UltimateBlockedTags.HasTag(ZCGameplayTags::State_AssistAttacking));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
