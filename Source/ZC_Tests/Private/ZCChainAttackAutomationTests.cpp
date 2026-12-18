// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "ZCBaseEnemy.h"
#include "ZCChainAttackAbility.h"
#include "ZCCombatComponent.h"
#include "ZCCombatTypes.h"
#include "ZCComboAttackAbility.h"
#include "ZCComboDataAsset.h"
#include "ZCComboTypes.h"
#include "ZCDodgeAbility.h"
#include "ZCGameplayTags.h"
#include "ZCParryAbility.h"
#include "ZCPlayerCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetChainFloatDefault(const UClass* Class, const TCHAR* PropertyName, float& OutValue)
	{
		const FFloatProperty* Property = Class ? FindFProperty<FFloatProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	bool GetChainSoftPathDefault(const UClass* Class, const TCHAR* PropertyName, FString& OutPath)
	{
		const FSoftObjectProperty* Property = Class ? FindFProperty<FSoftObjectProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutPath = Property->GetPropertyValue_InContainer(Class->GetDefaultObject()).ToString();
		return true;
	}

	bool GetChainTagContainerDefault(const UClass* Class, const TCHAR* PropertyName, FGameplayTagContainer& OutValue)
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

	bool DefaultAbilitiesContain(const UClass* Class, const UClass* AbilityClass)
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
 * 阶段四回归：资源增量裁剪纯逻辑（能量 / 喧响值 / 支援点共用）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCResourceGainTest,
	"ZC.Combat.Resource.Gain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCResourceGainTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("0 + 5 (上限 100) = 5"), ZCApplyResourceGain(0.0f, 5.0f, 100.0f), 5.0f);
	TestEqual(TEXT("10 + 5 = 15"), ZCApplyResourceGain(10.0f, 5.0f, 100.0f), 15.0f);
	TestEqual(TEXT("95 + 20 夹到上限 100"), ZCApplyResourceGain(95.0f, 20.0f, 100.0f), 100.0f);
	TestEqual(TEXT("50 - 10 = 40"), ZCApplyResourceGain(50.0f, -10.0f, 100.0f), 40.0f);
	TestEqual(TEXT("3 - 10 夹到下限 0"), ZCApplyResourceGain(3.0f, -10.0f, 100.0f), 0.0f);
	TestEqual(TEXT("上限为 0 时保持 0"), ZCApplyResourceGain(10.0f, 5.0f, 0.0f), 0.0f);
	TestEqual(TEXT("上限为负按 0 处理"), ZCApplyResourceGain(10.0f, 5.0f, -5.0f), 0.0f);

	return true;
}

/**
 * 阶段四回归：连携窗口开启规则（纯逻辑）。
 *
 * 条件：目标处于失衡 && 本轮已用连携次数 < 上限（普通敌人 1 / 精英 2 / 首领 3）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCChainAttackRulesTest,
	"ZC.Combat.ChainAttack.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCChainAttackRulesTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("失衡中 + 未用次数 -> 可开窗"),
		UZCCombatComponent::CanOpenChainAttackOnStaggered(true, 0, 1));
	TestFalse(TEXT("未失衡 -> 不可开窗"),
		UZCCombatComponent::CanOpenChainAttackOnStaggered(false, 0, 1));
	TestFalse(TEXT("普通敌人 1 次已用完 -> 不可再开"),
		UZCCombatComponent::CanOpenChainAttackOnStaggered(true, 1, 1));
	TestTrue(TEXT("精英 2 次：已用 1 剩 1 -> 可开"),
		UZCCombatComponent::CanOpenChainAttackOnStaggered(true, 1, 2));
	TestFalse(TEXT("精英 2 次：已用 2 -> 不可再开"),
		UZCCombatComponent::CanOpenChainAttackOnStaggered(true, 2, 2));
	TestTrue(TEXT("首领 3 次：已用 2 剩 1 -> 可开"),
		UZCCombatComponent::CanOpenChainAttackOnStaggered(true, 2, 3));
	TestFalse(TEXT("首领 3 次：已用 3 -> 不可再开"),
		UZCCombatComponent::CanOpenChainAttackOnStaggered(true, 3, 3));
	TestFalse(TEXT("上限为 0 -> 不可开窗"),
		UZCCombatComponent::CanOpenChainAttackOnStaggered(true, 0, 0));
	TestFalse(TEXT("负数已用次数视为非法 -> 不可开窗"),
		UZCCombatComponent::CanOpenChainAttackOnStaggered(true, -1, 1));

	return true;
}

/**
 * 阶段四回归：连携相关标签与各技能互斥配置。
 *
 * 关键点：
 *   - 连携技能不把 State.Attacking 写进 AssetTags（否则 ActivateAbility 里 CancelAttackingAbilities() 会取消自己），
 *     改用独立 State.ChainAttacking 并在结束（EndAbility）自动移除
 *   - 闪避 / 弹刀 / 连招都被 State.ChainAttacking 阻挡（连携为不可取消的锁定动作）
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCChainAttackAbilityTagsTest,
	"ZC.Combat.ChainAttack.Tags",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCChainAttackAbilityTagsTest::RunTest(const FString& Parameters)
{
	const UZCChainAttackAbility* ChainCDO = GetDefault<UZCChainAttackAbility>();
	TestNotNull(TEXT("连携技能 CDO 存在"), ChainCDO);
	if (ChainCDO)
	{
		const FGameplayTagContainer& AssetTags = ChainCDO->GetAssetTags();
		TestTrue(TEXT("连携 AssetTags 含 Ability.ChainAttack"), AssetTags.HasTag(ZCGameplayTags::Ability_ChainAttack));
		TestTrue(TEXT("连携 AssetTags 含 Ability.Slot.ChainAttack"), AssetTags.HasTag(ZCGameplayTags::Ability_Slot_ChainAttack));
		TestFalse(TEXT("连携 AssetTags 不含 State.Attacking（避免取消链误伤自己）"),
			AssetTags.HasTag(ZCGameplayTags::State_Attacking));

		FGameplayTagContainer OwnedTags;
		TestTrue(TEXT("连携 ActivationOwnedTags 可读"),
			GetChainTagContainerDefault(UZCChainAttackAbility::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
		TestTrue(TEXT("连携 ActivationOwnedTags 含 State.ChainAttacking"),
			OwnedTags.HasTag(ZCGameplayTags::State_ChainAttacking));
		TestFalse(TEXT("连携不常驻 State.Invincible（由技能内部计时段控制）"),
			OwnedTags.HasTag(ZCGameplayTags::State_Invincible));

		FGameplayTagContainer BlockedTags;
		TestTrue(TEXT("连携 ActivationBlockedTags 可读"),
			GetChainTagContainerDefault(UZCChainAttackAbility::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(TEXT("连携被 State.Dead 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
		TestTrue(TEXT("连携被 State.Hit 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Hit));
		TestTrue(TEXT("连携被 State.ChainAttacking 阻挡（不可重入）"), BlockedTags.HasTag(ZCGameplayTags::State_ChainAttacking));
	}

	// 闪避 / 弹刀 / 连招：均被连携动作阻挡
	struct FCase
	{
		const UClass* Class;
		const TCHAR* Name;
	};
	const FCase Cases[] = {
		{ UZCComboAttackAbility::StaticClass(), TEXT("连招技能") },
		{ UZCDodgeAbility::StaticClass(), TEXT("闪避技能") },
		{ UZCParryAbility::StaticClass(), TEXT("弹刀技能") },
	};
	for (const FCase& Case : Cases)
	{
		FGameplayTagContainer BlockedTags;
		TestTrue(FString::Printf(TEXT("%s ActivationBlockedTags 可读"), Case.Name),
			GetChainTagContainerDefault(Case.Class, TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(FString::Printf(TEXT("%s 被 State.ChainAttacking 阻挡"), Case.Name),
			BlockedTags.HasTag(ZCGameplayTags::State_ChainAttacking));
	}

	return true;
}

/**
 * 阶段四回归：连携技 / 资源默认配置与玩家、敌人的接入开关。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCChainAttackConfigTest,
	"ZC.Combat.ChainAttack.Config",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCChainAttackConfigTest::RunTest(const FString& Parameters)
{
	// ---------- 连携技能参数 ----------
	float DamageMultiplier = 0.0f;
	float DazeMultiplier = 0.0f;
	float HitDelay = 0.0f;
	float IFrameDuration = 0.0f;
	float FallbackDuration = 0.0f;
	float DecibelGain = 0.0f;
	float SupportGain = 0.0f;

	TestTrue(TEXT("ChainDamageMultiplier 可读"), GetChainFloatDefault(UZCChainAttackAbility::StaticClass(), TEXT("ChainDamageMultiplier"), DamageMultiplier));
	TestTrue(TEXT("ChainDazeMultiplier 可读"), GetChainFloatDefault(UZCChainAttackAbility::StaticClass(), TEXT("ChainDazeMultiplier"), DazeMultiplier));
	TestTrue(TEXT("HitDelay 可读"), GetChainFloatDefault(UZCChainAttackAbility::StaticClass(), TEXT("HitDelay"), HitDelay));
	TestTrue(TEXT("IFrameDuration 可读"), GetChainFloatDefault(UZCChainAttackAbility::StaticClass(), TEXT("IFrameDuration"), IFrameDuration));
	TestTrue(TEXT("FallbackDuration 可读"), GetChainFloatDefault(UZCChainAttackAbility::StaticClass(), TEXT("FallbackDuration"), FallbackDuration));
	TestTrue(TEXT("ChainDecibelGain 可读"), GetChainFloatDefault(UZCChainAttackAbility::StaticClass(), TEXT("ChainDecibelGain"), DecibelGain));
	TestTrue(TEXT("ChainSupportPointGain 可读"), GetChainFloatDefault(UZCChainAttackAbility::StaticClass(), TEXT("ChainSupportPointGain"), SupportGain));

	TestTrue(TEXT("连携伤害倍率显著高于普攻（> 1.5）"), DamageMultiplier > 1.5f);
	TestTrue(TEXT("连携失衡倍率 > 0"), DazeMultiplier > 0.0f);
	TestTrue(TEXT("命中延迟 > 0"), HitDelay > 0.0f);
	TestTrue(TEXT("无敌时长覆盖命中时刻且 > 0"), IFrameDuration > 0.0f && IFrameDuration >= HitDelay);
	TestTrue(TEXT("兜底时长 > 0"), FallbackDuration > 0.0f);
	TestTrue(TEXT("连携喧响值奖励 > 0（大幅积攒）"), DecibelGain > 0.0f);
	TestEqual(TEXT("连携回复 1 点支援点"), SupportGain, 1.0f);

	FString AnimationPath;
	TestTrue(TEXT("ChainAttackAnimation 软引用可读"),
		GetChainSoftPathDefault(UZCChainAttackAbility::StaticClass(), TEXT("ChainAttackAnimation"), AnimationPath));
	TestTrue(TEXT("连携默认动画指向 ChainAttack_00_SwitchIn_Attack"),
		AnimationPath.Contains(TEXT("ChainAttack_00_SwitchIn_Attack")));

	// ---------- 战斗组件：连携与资源默认值 ----------
	const UZCCombatComponent* CombatCDO = GetDefault<UZCCombatComponent>();
	TestNotNull(TEXT("战斗组件 CDO 存在"), CombatCDO);
	if (CombatCDO)
	{
		TestTrue(TEXT("连携窗口时长 > 0"), CombatCDO->ChainAttackWindowDuration > 0.0f);
		TestTrue(TEXT("组件默认允许触发连携（敌人构造里会关闭）"), CombatCDO->bCanTriggerChainAttack);
		TestEqual(TEXT("默认每次失衡可被连携 1 次（普通敌人）"), CombatCDO->MaxChainAttacksPerStagger, 1);
		TestFalse(TEXT("组件默认不自动获得命中资源（玩家构造里开启）"), CombatCDO->bGainResourcesOnHit);
		TestTrue(TEXT("命中能量获取 > 0"), CombatCDO->EnergyGainPerHit > 0.0f);
		TestTrue(TEXT("命中喧响获取 > 0"), CombatCDO->DecibelGainPerHit > 0.0f);
	}

	// ---------- 敌人：不触发连携、不积攒资源；可被连携 1 次 ----------
	const AZCBaseEnemy* EnemyCDO = GetDefault<AZCBaseEnemy>();
	TestNotNull(TEXT("敌人 CDO 存在"), EnemyCDO);
	if (EnemyCDO && EnemyCDO->CombatComponent)
	{
		TestFalse(TEXT("敌人关闭连携触发"), EnemyCDO->CombatComponent->bCanTriggerChainAttack);
		TestFalse(TEXT("敌人不积攒命中资源"), EnemyCDO->CombatComponent->bGainResourcesOnHit);
		TestTrue(TEXT("敌人可被失衡"), EnemyCDO->CombatComponent->bCanBeStaggered);
		TestEqual(TEXT("普通敌人每次失衡最多被连携 1 次"), EnemyCDO->CombatComponent->MaxChainAttacksPerStagger, 1);
	}

	// ---------- 玩家：开启资源与连携，默认授予连携技能 ----------
	const AZCPlayerCharacter* PlayerCDO = GetDefault<AZCPlayerCharacter>();
	TestNotNull(TEXT("玩家 CDO 存在"), PlayerCDO);
	if (PlayerCDO)
	{
		const UZCCombatComponent* PlayerCombat = PlayerCDO->FindComponentByClass<UZCCombatComponent>();
		TestNotNull(TEXT("玩家持有战斗组件"), PlayerCombat);
		if (PlayerCombat)
		{
			TestFalse(TEXT("玩家暂不进入失衡"), PlayerCombat->bCanBeStaggered);
			TestTrue(TEXT("玩家命中积攒资源"), PlayerCombat->bGainResourcesOnHit);
			TestTrue(TEXT("玩家可触发连携窗口"), PlayerCombat->bCanTriggerChainAttack);
		}
	}
	TestTrue(TEXT("玩家默认授予连携技能"),
		DefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UZCChainAttackAbility::StaticClass()));

	// ---------- 连招段：尾刀默认为重击 ----------
	const FZCComboSegment DefaultSegment;
	TestFalse(TEXT("段结构体默认非重击"), DefaultSegment.bHeavyAttack);

	const TArray<FZCComboSegment> Segments = UZCComboDataAsset::MakeDefaultCombo();
	TestEqual(TEXT("默认四段"), Segments.Num(), 4);
	if (Segments.Num() == 4)
	{
		TestFalse(TEXT("第 1 段非重击"), Segments[0].bHeavyAttack);
		TestFalse(TEXT("第 2 段非重击"), Segments[1].bHeavyAttack);
		TestFalse(TEXT("第 3 段非重击"), Segments[2].bHeavyAttack);
		TestTrue(TEXT("第 4 段（尾刀）为重击"), Segments[3].bHeavyAttack);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
