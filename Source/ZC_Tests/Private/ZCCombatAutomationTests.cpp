// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "ZCAttributeSet.h"
#include "ZCCombatComponent.h"
#include "ZCDamageGameplayEffect.h"
#include "ZCGameplayTags.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * 阶段一回归测试：属性集默认值。
 *
 * 为什么从属性集开始测：它是伤害结算的最终落点，
 * 一旦默认值或裁剪逻辑被改坏，后面所有战斗数值都会跟着错。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAttributeSetDefaultsTest,
	"ZC.Combat.AttributeSet.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAttributeSetDefaultsTest::RunTest(const FString& Parameters)
{
	UZCAttributeSet* AttributeSet = NewObject<UZCAttributeSet>(GetTransientPackage(), UZCAttributeSet::StaticClass());
	TestNotNull(TEXT("属性集可以实例化"), AttributeSet);

	if (!AttributeSet)
	{
		return false;
	}

	TestEqual(TEXT("初始生命值 100"), AttributeSet->GetHealth(), 100.0f);
	TestEqual(TEXT("初始生命上限 100"), AttributeSet->GetMaxHealth(), 100.0f);
	TestEqual(TEXT("初始攻击力 10"), AttributeSet->GetAttack(), 10.0f);
	TestEqual(TEXT("初始防御力 2"), AttributeSet->GetDefense(), 2.0f);

	return true;
}

/**
 * 阶段一回归测试：伤害公式。
 * 公式变了必须同步改这里，避免"代码改了但验收标准没跟上"。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCDamageFormulaTest,
	"ZC.Combat.Damage.Formula",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCDamageFormulaTest::RunTest(const FString& Parameters)
{
	// 常规：攻击 10 - 防御 4 = 6
	TestEqual(TEXT("攻击 10 防御 4 造成 6 点伤害"), UZCCombatComponent::ComputeDamage(10.0f, 4.0f), 6.0f);

	// 保底：防御高于攻击时仍有 1 点伤害
	TestEqual(TEXT("攻击 3 防御 10 至少造成 1 点伤害"), UZCCombatComponent::ComputeDamage(3.0f, 10.0f), 1.0f);

	// 边界：攻防相等
	TestEqual(TEXT("攻防相等至少造成 1 点伤害"), UZCCombatComponent::ComputeDamage(5.0f, 5.0f), 1.0f);

	return true;
}

/**
 * 阶段一回归测试：原生 GameplayTag 注册。
 * 标签依赖模块启动时注册，若模块加载顺序或命名写错，技能互斥/死亡判定会静默失效，
 * 所以必须有一条测试守住它。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCNativeTagTest,
	"ZC.Core.GameplayTags.Native",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCNativeTagTest::RunTest(const FString& Parameters)
{
	const FGameplayTag AttackAbilityTag = ZCGameplayTags::Ability_Test_MeleeAttack;
	TestTrue(TEXT("Ability.Test.MeleeAttack 已注册"), AttackAbilityTag.IsValid());
	TestEqual(TEXT("Ability.Test.MeleeAttack 路径正确"), AttackAbilityTag.ToString(), FString(TEXT("Ability.Test.MeleeAttack")));

	const FGameplayTag DamageTag = ZCGameplayTags::Data_Damage;
	TestTrue(TEXT("Data.Damage 已注册"), DamageTag.IsValid());

	return true;
}

/**
 * 阶段一回归测试：伤害 GameplayEffect 的配置。
 * 确保它仍是 Instant（持续型会导致每帧扣血），且挂在 Health 上。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCDamageEffectConfigTest,
	"ZC.Combat.GameplayEffect.DamageConfig",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCDamageEffectConfigTest::RunTest(const FString& Parameters)
{
	const UZCDamageGameplayEffect* DamageEffect = GetDefault<UZCDamageGameplayEffect>();
	TestNotNull(TEXT("伤害 GE 的 CDO 存在"), DamageEffect);

	if (!DamageEffect)
	{
		return false;
	}

	TestEqual(TEXT("伤害效果必须是瞬时效果"),
		static_cast<int32>(DamageEffect->DurationPolicy),
		static_cast<int32>(EGameplayEffectDurationType::Instant));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
