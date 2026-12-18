// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "ZCBaseEnemy.h"
#include "ZCAttributeSet.h"
#include "ZCCombatComponent.h"
#include "ZCComboDataAsset.h"
#include "ZCComboTypes.h"
#include "ZCDazeGameplayEffect.h"
#include "ZCGameplayTags.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetStaggerFloatDefault(const UClass* Class, const TCHAR* PropertyName, float& OutValue)
	{
		const FFloatProperty* Property = Class ? FindFProperty<FFloatProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}
}

/**
 * 阶段四回归测试：失衡链路纯逻辑（Impact × DazeMultiplier / 失衡易伤倍率）。
 *
 * 用 CodeZ 参考数据验证量纲：Impact 118 × DazeMultiplier 0.156 = 18.408。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCStaggerFormulaTest,
	"ZC.Combat.Stagger.Formula",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCStaggerFormulaTest::RunTest(const FString& Parameters)
{
	// 失衡增量 = 攻方 Impact × DazeMultiplier
	TestTrue(TEXT("Impact 10 × 倍率 1.5 = 15"),
		FMath::IsNearlyEqual(UZCCombatComponent::ComputeDazeDelta(10.0f, 1.5f), 15.0f, 0.001f));
	TestTrue(TEXT("Impact 118 × 倍率 0.156 ≈ 18.408（参考 CodeZ 数值）"),
		FMath::IsNearlyEqual(UZCCombatComponent::ComputeDazeDelta(118.0f, 0.156f), 18.408f, 0.01f));
	TestEqual(TEXT("倍率 0 不累积失衡"), UZCCombatComponent::ComputeDazeDelta(10.0f, 0.0f), 0.0f);
	TestEqual(TEXT("负 Impact 按 0 处理"), UZCCombatComponent::ComputeDazeDelta(-5.0f, 1.0f), 0.0f);
	TestEqual(TEXT("负倍率按 0 处理"), UZCCombatComponent::ComputeDazeDelta(10.0f, -2.0f), 0.0f);

	// 失衡易伤倍率
	TestEqual(TEXT("目标未失衡：伤害不变"),
		UZCCombatComponent::ApplyStaggerDamageMultiplier(100.0f, false, 1.5f), 100.0f);
	TestEqual(TEXT("目标失衡：× 1.5"), UZCCombatComponent::ApplyStaggerDamageMultiplier(100.0f, true, 1.5f), 150.0f);
	TestEqual(TEXT("倍率 < 1 按 1 处理（失衡不会减伤）"),
		UZCCombatComponent::ApplyStaggerDamageMultiplier(100.0f, true, 0.5f), 100.0f);
	TestEqual(TEXT("倍率 2.0：× 2"), UZCCombatComponent::ApplyStaggerDamageMultiplier(100.0f, true, 2.0f), 200.0f);

	return true;
}

/**
 * 阶段四回归测试：失衡值 GameplayEffect 配置 + Data.Daze 标签。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCDazeEffectConfigTest,
	"ZC.Combat.Stagger.DazeEffectConfig",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCDazeEffectConfigTest::RunTest(const FString& Parameters)
{
	const UZCDazeGameplayEffect* DazeEffect = GetDefault<UZCDazeGameplayEffect>();
	TestNotNull(TEXT("失衡值 GE 的 CDO 存在"), DazeEffect);
	if (!DazeEffect)
	{
		return false;
	}

	TestEqual(TEXT("失衡值 GE 必须是瞬时效果"),
		static_cast<int32>(DazeEffect->DurationPolicy),
		static_cast<int32>(EGameplayEffectDurationType::Instant));

	TestEqual(TEXT("失衡值 GE 只有一条属性修改"), DazeEffect->Modifiers.Num(), 1);
	if (DazeEffect->Modifiers.Num() == 1)
	{
		TestEqual(TEXT("修改属性为 Daze"),
			DazeEffect->Modifiers[0].Attribute, UZCAttributeSet::GetDazeAttribute());
		TestEqual(TEXT("修改操作为加法（SetByCaller 正值累积）"),
			static_cast<int32>(DazeEffect->Modifiers[0].ModifierOp),
			static_cast<int32>(EGameplayModOp::Additive));
	}

	const FGameplayTag DazeTag = ZCGameplayTags::Data_Daze;
	TestTrue(TEXT("Data.Daze 标签已注册"), DazeTag.IsValid());
	TestEqual(TEXT("Data.Daze 路径正确"), DazeTag.ToString(), FString(TEXT("Data.Daze")));

	return true;
}

/**
 * 阶段四回归测试：连招各段默认 DazeMultiplier。
 * 4 段默认值递增（1.0 / 1.2 / 1.5 / 2.0），保证越重的收尾段越容易打出失衡。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboDazeMultiplierTest,
	"ZC.Combo.DazeMultiplier",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboDazeMultiplierTest::RunTest(const FString& Parameters)
{
	const FZCComboSegment DefaultSegment;
	TestEqual(TEXT("结构体默认 DazeMultiplier = 1.0"), DefaultSegment.DazeMultiplier, 1.0f);

	const TArray<FZCComboSegment> Segments = UZCComboDataAsset::MakeDefaultCombo();
	TestEqual(TEXT("默认四段"), Segments.Num(), 4);

	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		TestTrue(FString::Printf(TEXT("第 %d 段失衡倍率 > 0"), Index + 1), Segments[Index].DazeMultiplier > 0.0f);
		if (Index > 0)
		{
			TestTrue(FString::Printf(TEXT("第 %d 段失衡倍率 >= 前一段"), Index + 1),
				Segments[Index].DazeMultiplier >= Segments[Index - 1].DazeMultiplier);
		}
	}
	TestTrue(TEXT("收尾段失衡倍率高于起手段"),
		Segments.Last().DazeMultiplier > Segments[0].DazeMultiplier);

	return true;
}

/**
 * 阶段四回归测试：失衡相关默认参数（组件 / 敌人阈值）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCStaggerDefaultsTest,
	"ZC.Combat.Stagger.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCStaggerDefaultsTest::RunTest(const FString& Parameters)
{
	const UZCCombatComponent* CombatCDO = GetDefault<UZCCombatComponent>();
	TestNotNull(TEXT("战斗组件 CDO 存在"), CombatCDO);
	if (CombatCDO)
	{
		TestTrue(TEXT("失衡持续时长 > 0"), CombatCDO->StaggerDuration > 0.0f);
		TestTrue(TEXT("失衡易伤倍率 >= 1"), CombatCDO->StaggeredDamageMultiplier >= 1.0f);
		TestTrue(TEXT("组件默认允许进入失衡（玩家由角色关闭）"), CombatCDO->bCanBeStaggered);
	}

	const AZCBaseEnemy* EnemyCDO = GetDefault<AZCBaseEnemy>();
	TestNotNull(TEXT("敌人 CDO 存在"), EnemyCDO);
	if (EnemyCDO)
	{
		float EnemyMaxDaze = 0.0f;
		float AttackDazeMultiplier = 0.0f;
		TestTrue(TEXT("EnemyMaxDaze 可读"),
			GetStaggerFloatDefault(AZCBaseEnemy::StaticClass(), TEXT("EnemyMaxDaze"), EnemyMaxDaze));
		TestTrue(TEXT("AttackDazeMultiplier 可读"),
			GetStaggerFloatDefault(AZCBaseEnemy::StaticClass(), TEXT("AttackDazeMultiplier"), AttackDazeMultiplier));
		TestTrue(TEXT("敌人失衡阈值 > 0"), EnemyMaxDaze > 0.0f);
		TestTrue(TEXT("敌人攻击失衡倍率 >= 0"), AttackDazeMultiplier >= 0.0f);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
