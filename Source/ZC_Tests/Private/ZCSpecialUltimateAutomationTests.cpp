// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "ZCChainAttackAbility.h"
#include "GA_Anbi_Ultimate.h"
#include "ZCCombatComponent.h"
#include "ZCCombatTypes.h"
#include "ZCComboAttackAbility.h"
#include "ZCDodgeAbility.h"
#include "ZCGameplayTags.h"
#include "ZCParryAbility.h"
#include "ZCPlayerCharacter.h"
#include "ZCSpecialAttackAbility.h"
#include "ZCUltimateAbility.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetSpecialFloatDefault(const UClass* Class, const TCHAR* PropertyName, float& OutValue)
	{
		const FFloatProperty* Property = Class ? FindFProperty<FFloatProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	bool GetSpecialBoolDefault(const UClass* Class, const TCHAR* PropertyName, bool& OutValue)
	{
		const FBoolProperty* Property = Class ? FindFProperty<FBoolProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	bool GetSpecialSoftPathDefault(const UClass* Class, const TCHAR* PropertyName, FString& OutPath)
	{
		const FSoftObjectProperty* Property = Class ? FindFProperty<FSoftObjectProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutPath = Property->GetPropertyValue_InContainer(Class->GetDefaultObject()).ToString();
		return true;
	}

	bool GetSpecialTagContainerDefault(const UClass* Class, const TCHAR* PropertyName, FGameplayTagContainer& OutValue)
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

	bool SpecialDefaultAbilitiesContain(const UClass* Class, const UClass* AbilityClass)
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
 * 阶段四扩展回归：强化特殊技能量门槛 / 终结技喧响值门槛（纯逻辑）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCSpecialUltimateRulesTest,
	"ZC.Combat.SpecialUltimate.ResourceRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCSpecialUltimateRulesTest::RunTest(const FString& Parameters)
{
	// ---------- 强化特殊技：能量 ≥ 消耗才升级 ----------
	TestFalse(TEXT("能量 0 / 消耗 40 -> 普通特殊技"), ZCCanUseEnhancedSpecial(0.0f, 40.0f));
	TestFalse(TEXT("能量 39.9 / 消耗 40 -> 差一点仍为普通"), ZCCanUseEnhancedSpecial(39.9f, 40.0f));
	TestTrue(TEXT("能量恰好 40 / 消耗 40 -> 强化"), ZCCanUseEnhancedSpecial(40.0f, 40.0f));
	TestTrue(TEXT("能量 100 / 消耗 40 -> 强化"), ZCCanUseEnhancedSpecial(100.0f, 40.0f));
	TestFalse(TEXT("消耗配置为 0 -> 不启用强化"), ZCCanUseEnhancedSpecial(100.0f, 0.0f));
	TestFalse(TEXT("消耗配置为负 -> 不启用强化"), ZCCanUseEnhancedSpecial(100.0f, -10.0f));
	TestFalse(TEXT("负能量不满足 -> 普通"), ZCCanUseEnhancedSpecial(-5.0f, 40.0f));

	// ---------- 终结技：喧响值满值才可释放 ----------
	TestTrue(TEXT("喧响 3000 / 上限 3000 -> 可释放"), ZCIsUltimateReady(3000.0f, 3000.0f));
	TestFalse(TEXT("喧响 2999 / 上限 3000 -> 不可释放"), ZCIsUltimateReady(2999.0f, 3000.0f));
	TestFalse(TEXT("喧响 0 / 上限 3000 -> 不可释放"), ZCIsUltimateReady(0.0f, 3000.0f));
	TestFalse(TEXT("上限为 0 -> 不可释放"), ZCIsUltimateReady(0.0f, 0.0f));
	TestTrue(TEXT("任意满值（100/100）-> 可释放"), ZCIsUltimateReady(100.0f, 100.0f));

	return true;
}

/**
 * 阶段四扩展回归：特殊技 / 强化特殊技技能标签、互斥与默认配置。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCSpecialAttackConfigTest,
	"ZC.Combat.SpecialAttack.Config",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCSpecialAttackConfigTest::RunTest(const FString& Parameters)
{
	const UZCSpecialAttackAbility* SpecialCDO = GetDefault<UZCSpecialAttackAbility>();
	TestNotNull(TEXT("特殊技 CDO 存在"), SpecialCDO);
	if (SpecialCDO)
	{
		const FGameplayTagContainer& AssetTags = SpecialCDO->GetAssetTags();
		TestTrue(TEXT("特殊技 AssetTags 含 Ability.SpecialAttack"), AssetTags.HasTag(ZCGameplayTags::Ability_SpecialAttack));
		TestTrue(TEXT("特殊技 AssetTags 含 Ability.Slot.Special"), AssetTags.HasTag(ZCGameplayTags::Ability_Slot_Special));
		TestTrue(TEXT("特殊技 AssetTags 含 State.Attacking（可被闪避/弹刀/受击取消）"),
			AssetTags.HasTag(ZCGameplayTags::State_Attacking));

		FGameplayTagContainer OwnedTags;
		TestTrue(TEXT("特殊技 ActivationOwnedTags 可读"),
			GetSpecialTagContainerDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
		TestTrue(TEXT("特殊技 OwnedTags 含 State.Attacking"), OwnedTags.HasTag(ZCGameplayTags::State_Attacking));
		TestTrue(TEXT("特殊技 OwnedTags 含 State.SpecialAttacking"), OwnedTags.HasTag(ZCGameplayTags::State_SpecialAttacking));

		FGameplayTagContainer BlockedTags;
		TestTrue(TEXT("特殊技 ActivationBlockedTags 可读"),
			GetSpecialTagContainerDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(TEXT("特殊技被 State.Dead 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
		TestTrue(TEXT("特殊技被 State.Hit 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Hit));
		TestTrue(TEXT("特殊技被 State.Dodging 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dodging));
		TestTrue(TEXT("特殊技被 State.ChainAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_ChainAttacking));
		TestTrue(TEXT("特殊技被 State.Ultimating 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Ultimating));
		TestTrue(TEXT("特殊技被 State.SpecialAttacking 阻挡（防连按重入）"),
			BlockedTags.HasTag(ZCGameplayTags::State_SpecialAttacking));
		TestFalse(TEXT("特殊技不被 State.Parrying 阻挡（起手可取消招架姿态）"),
			BlockedTags.HasTag(ZCGameplayTags::State_Parrying));
	}

	float NormalDamage = 0.0f;
	float NormalDaze = 0.0f;
	float EnhancedDamage = 0.0f;
	float EnhancedDaze = 0.0f;
	float EnergyCost = 0.0f;
	float HitDelay = 0.0f;
	float IFrame = 0.0f;
	float Fallback = 0.0f;
	float BlendIn = 0.0f;
	float BlendOut = 0.0f;
	TestTrue(TEXT("NormalDamageMultiplier 可读"), GetSpecialFloatDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("NormalDamageMultiplier"), NormalDamage));
	TestTrue(TEXT("NormalDazeMultiplier 可读"), GetSpecialFloatDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("NormalDazeMultiplier"), NormalDaze));
	TestTrue(TEXT("EnhancedDamageMultiplier 可读"), GetSpecialFloatDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("EnhancedDamageMultiplier"), EnhancedDamage));
	TestTrue(TEXT("EnhancedDazeMultiplier 可读"), GetSpecialFloatDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("EnhancedDazeMultiplier"), EnhancedDaze));
	TestTrue(TEXT("EnhancedEnergyCost 可读"), GetSpecialFloatDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("EnhancedEnergyCost"), EnergyCost));
	TestTrue(TEXT("HitDelay 可读"), GetSpecialFloatDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("HitDelay"), HitDelay));
	TestTrue(TEXT("EnhancedIFrameDuration 可读"), GetSpecialFloatDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("EnhancedIFrameDuration"), IFrame));
	TestTrue(TEXT("FallbackDuration 可读"), GetSpecialFloatDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("FallbackDuration"), Fallback));
	TestTrue(TEXT("BlendInTime 可读"), GetSpecialFloatDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("BlendInTime"), BlendIn));
	TestTrue(TEXT("BlendOutTime 可读"), GetSpecialFloatDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("BlendOutTime"), BlendOut));

	TestTrue(TEXT("普通特殊技倍率 > 1"), NormalDamage > 1.0f);
	TestTrue(TEXT("强化特殊技倍率 > 普通"), EnhancedDamage > NormalDamage);
	TestTrue(TEXT("普通特殊技失衡倍率 > 1（失衡效率高于普攻）"), NormalDaze > 1.0f);
	TestTrue(TEXT("强化特殊技失衡倍率 > 普通（快速攒失衡）"), EnhancedDaze > NormalDaze);
	TestTrue(TEXT("强化特殊技能量消耗 > 0"), EnergyCost > 0.0f);
	TestTrue(TEXT("命中延迟 > 0"), HitDelay > 0.0f);
	TestTrue(TEXT("命中延迟落在兜底时长内"), HitDelay < Fallback);
	TestTrue(TEXT("强化特殊技无敌帧 > 0"), IFrame > 0.0f);
	TestTrue(TEXT("兜底时长 > 0"), Fallback > 0.0f);
	TestTrue(TEXT("混入/混出时间非负"), BlendIn >= 0.0f && BlendOut >= 0.0f);

	bool bEnhancedHeavy = false;
	TestTrue(TEXT("bEnhancedHeavyAttack 可读"), GetSpecialBoolDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("bEnhancedHeavyAttack"), bEnhancedHeavy));
	TestTrue(TEXT("强化特殊技默认按重击结算（命中失衡可开连携窗口）"), bEnhancedHeavy);

	FString SpecialAnim;
	FString EnhancedAnim;
	TestTrue(TEXT("SpecialAnimation 可读"), GetSpecialSoftPathDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("SpecialAnimation"), SpecialAnim));
	TestTrue(TEXT("EnhancedSpecialAnimation 可读"), GetSpecialSoftPathDefault(UZCSpecialAttackAbility::StaticClass(), TEXT("EnhancedSpecialAnimation"), EnhancedAnim));
	TestTrue(TEXT("普通特殊技默认动画指向 Skill_Normal_00_Attack_Branch_04"), SpecialAnim.Contains(TEXT("Skill_Normal_00_Attack_Branch_04")));
	TestTrue(TEXT("强化特殊技默认动画复用 Skill_Normal_00_Attack_Branch_04"), EnhancedAnim.Contains(TEXT("Skill_Normal_00_Attack_Branch_04")));

	return true;
}

/**
 * 阶段四扩展回归：终结技标签、互斥与默认配置。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCUltimateConfigTest,
	"ZC.Combat.Ultimate.Config",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCUltimateConfigTest::RunTest(const FString& Parameters)
{
	const UZCUltimateAbility* UltimateCDO = GetDefault<UZCUltimateAbility>();
	TestNotNull(TEXT("终结技 CDO 存在"), UltimateCDO);
	if (UltimateCDO)
	{
		const FGameplayTagContainer& AssetTags = UltimateCDO->GetAssetTags();
		TestTrue(TEXT("终结技 AssetTags 含 Ability.Ultimate"), AssetTags.HasTag(ZCGameplayTags::Ability_Ultimate));
		TestTrue(TEXT("终结技 AssetTags 含 Ability.Slot.Ultimate"), AssetTags.HasTag(ZCGameplayTags::Ability_Slot_Ultimate));
		TestFalse(TEXT("终结技 AssetTags 不含 State.Attacking（避免起手误取消自己）"),
			AssetTags.HasTag(ZCGameplayTags::State_Attacking));

		FGameplayTagContainer OwnedTags;
		TestTrue(TEXT("终结技 ActivationOwnedTags 可读"),
			GetSpecialTagContainerDefault(UZCUltimateAbility::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
		TestTrue(TEXT("终结技 OwnedTags 含 State.Ultimating"), OwnedTags.HasTag(ZCGameplayTags::State_Ultimating));
		TestFalse(TEXT("终结技不常驻 State.Invincible（由技能内部起止成对控制）"),
			OwnedTags.HasTag(ZCGameplayTags::State_Invincible));

		FGameplayTagContainer BlockedTags;
		TestTrue(TEXT("终结技 ActivationBlockedTags 可读"),
			GetSpecialTagContainerDefault(UZCUltimateAbility::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(TEXT("终结技被 State.Dead 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
		TestTrue(TEXT("终结技被 State.Hit 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Hit));
		TestTrue(TEXT("终结技被 State.ChainAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_ChainAttacking));
		TestTrue(TEXT("终结技被 State.Ultimating 阻挡（防重入）"), BlockedTags.HasTag(ZCGameplayTags::State_Ultimating));
	}

	float Damage = 0.0f;
	float Daze = 0.0f;
	float HitDelay = 0.0f;
	float Fallback = 0.0f;
	float BlendIn = 0.0f;
	float BlendOut = 0.0f;
	TestTrue(TEXT("UltimateDamageMultiplier 可读"), GetSpecialFloatDefault(UZCUltimateAbility::StaticClass(), TEXT("UltimateDamageMultiplier"), Damage));
	TestTrue(TEXT("UltimateDazeMultiplier 可读"), GetSpecialFloatDefault(UZCUltimateAbility::StaticClass(), TEXT("UltimateDazeMultiplier"), Daze));
	TestTrue(TEXT("HitDelay 可读"), GetSpecialFloatDefault(UZCUltimateAbility::StaticClass(), TEXT("HitDelay"), HitDelay));
	TestTrue(TEXT("FallbackDuration 可读"), GetSpecialFloatDefault(UZCUltimateAbility::StaticClass(), TEXT("FallbackDuration"), Fallback));
	TestTrue(TEXT("BlendInTime 可读"), GetSpecialFloatDefault(UZCUltimateAbility::StaticClass(), TEXT("BlendInTime"), BlendIn));
	TestTrue(TEXT("BlendOutTime 可读"), GetSpecialFloatDefault(UZCUltimateAbility::StaticClass(), TEXT("BlendOutTime"), BlendOut));

	TestTrue(TEXT("终结技倍率显著高于连携（> 2.5）"), Damage > 2.5f);
	TestTrue(TEXT("终结技失衡倍率 > 0"), Daze > 0.0f);
	TestTrue(TEXT("命中延迟 > 0"), HitDelay > 0.0f);
	TestTrue(TEXT("命中延迟 < 兜底时长"), HitDelay < Fallback);
	TestTrue(TEXT("兜底时长 > 0"), Fallback > 0.0f);
	TestTrue(TEXT("混入/混出时间非负"), BlendIn >= 0.0f && BlendOut >= 0.0f);

	bool bInvincible = false;
	bool bHeavy = false;
	TestTrue(TEXT("bInvincibleDuringUltimate 可读"), GetSpecialBoolDefault(UZCUltimateAbility::StaticClass(), TEXT("bInvincibleDuringUltimate"), bInvincible));
	TestTrue(TEXT("bHeavyAttack 可读"), GetSpecialBoolDefault(UZCUltimateAbility::StaticClass(), TEXT("bHeavyAttack"), bHeavy));
	TestTrue(TEXT("终结技默认整段无敌"), bInvincible);
	TestTrue(TEXT("终结技默认按重击结算"), bHeavy);

	FString AnimationPath;
	TestTrue(TEXT("UltimateAnimation 可读"), GetSpecialSoftPathDefault(UZCUltimateAbility::StaticClass(), TEXT("UltimateAnimation"), AnimationPath));
	TestTrue(TEXT("终结技默认动画指向 Ultimate_00_SwitchIn_Attack_Ex"), AnimationPath.Contains(TEXT("Ultimate_00_SwitchIn_Attack_Ex")));

	return true;
}

/**
 * 阶段四扩展回归：新标签注册、玩家默认授予与动作互斥。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCSpecialUltimateTagsTest,
	"ZC.Combat.SpecialUltimate.TagsAndGrants",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCSpecialUltimateTagsTest::RunTest(const FString& Parameters)
{
	struct FEntry
	{
		FGameplayTag Tag;
		const TCHAR* Expected;
	};
	const FEntry Entries[] = {
		{ ZCGameplayTags::Ability_SpecialAttack, TEXT("Ability.SpecialAttack") },
		{ ZCGameplayTags::Ability_Ultimate, TEXT("Ability.Ultimate") },
		{ ZCGameplayTags::State_SpecialAttacking, TEXT("State.SpecialAttacking") },
		{ ZCGameplayTags::State_Ultimating, TEXT("State.Ultimating") },
	};
	for (const FEntry& Entry : Entries)
	{
		TestTrue(FString::Printf(TEXT("%s 已注册"), Entry.Expected), Entry.Tag.IsValid());
		TestEqual(FString::Printf(TEXT("%s 路径正确"), Entry.Expected), Entry.Tag.ToString(), FString(Entry.Expected));
	}

	// 玩家默认授予特殊技与终结技
	TestTrue(TEXT("玩家默认授予特殊技"),
		SpecialDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UZCSpecialAttackAbility::StaticClass()));
	TestTrue(TEXT("玩家默认授予终结技（新 GA_Anbi_Ultimate）"),
		SpecialDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_Ultimate::StaticClass()));

	// 终结技为锁定动作：闪避/弹刀/连招/连携/特殊技都被 State.Ultimating 阻挡
	struct FCase
	{
		const UClass* Class;
		const TCHAR* Name;
		bool bBlockedBySpecialAttacking;
	};
	const FCase Cases[] = {
		{ UZCComboAttackAbility::StaticClass(), TEXT("连招技能"), true },
		{ UZCDodgeAbility::StaticClass(), TEXT("闪避技能"), false },
		{ UZCParryAbility::StaticClass(), TEXT("弹刀技能"), false },
		{ UZCChainAttackAbility::StaticClass(), TEXT("连携技能"), false },
		{ UZCSpecialAttackAbility::StaticClass(), TEXT("特殊技技能"), true },
	};
	for (const FCase& Case : Cases)
	{
		FGameplayTagContainer BlockedTags;
		TestTrue(FString::Printf(TEXT("%s ActivationBlockedTags 可读"), Case.Name),
			GetSpecialTagContainerDefault(Case.Class, TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(FString::Printf(TEXT("%s 被 State.Ultimating 阻挡"), Case.Name),
			BlockedTags.HasTag(ZCGameplayTags::State_Ultimating));

		const bool bHasSpecialBlock = BlockedTags.HasTag(ZCGameplayTags::State_SpecialAttacking);
		if (Case.bBlockedBySpecialAttacking)
		{
			TestTrue(FString::Printf(TEXT("%s 被 State.SpecialAttacking 阻挡"), Case.Name), bHasSpecialBlock);
		}
		else
		{
			TestFalse(FString::Printf(TEXT("%s 不被 State.SpecialAttacking 阻挡（可取消特殊技）"), Case.Name), bHasSpecialBlock);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
