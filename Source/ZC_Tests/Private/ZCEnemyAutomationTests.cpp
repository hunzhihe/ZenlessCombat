// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "Components/TextRenderComponent.h"
#include "ZCBaseEnemy.h"
#include "ZCCombatComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetEnemyFloatDefault(const UClass* Class, const TCHAR* PropertyName, float& OutValue)
	{
		const FFloatProperty* Property = Class ? FindFProperty<FFloatProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	bool GetEnemyBoolDefault(const UClass* Class, const TCHAR* PropertyName, bool& OutValue)
	{
		const FBoolProperty* Property = Class ? FindFProperty<FBoolProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	bool GetEnemyStringDefault(const UClass* Class, const TCHAR* PropertyName, FString& OutValue)
	{
		const FStrProperty* Property = Class ? FindFProperty<FStrProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}
}

/**
 * 阶段三 1B 回归测试：敌人攻击预警默认配置（纯 CDO 检查，不依赖 World）。
 *
 * 守住三件事：
 *   1. 前摇时长/触发距离/收招时长等攻击节奏参数非零
 *   2. 头顶预警标组件存在且默认隐藏，文案/尺寸/高度合法
 *   3. 敌人持有 CombatComponent（出手共用统一伤害管线）
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCEnemyWindupDefaultsTest,
	"ZC.AI.EnemyWindupDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCEnemyWindupDefaultsTest::RunTest(const FString& Parameters)
{
	const AZCBaseEnemy* EnemyCDO = GetDefault<AZCBaseEnemy>();
	TestNotNull(TEXT("敌人 CDO 存在"), EnemyCDO);
	if (!EnemyCDO)
	{
		return false;
	}

	TestNotNull(TEXT("敌人持有 CombatComponent（攻击走统一伤害管线）"), EnemyCDO->CombatComponent.Get());
	if (EnemyCDO->CombatComponent)
	{
		TestTrue(TEXT("敌人攻击判定范围 > 0"), EnemyCDO->CombatComponent->AttackRange > 0.0f);
	}

	// 攻击节奏参数
	float WindupTime = 0.0f;
	float TriggerRange = 0.0f;
	float RecoverTime = 0.0f;
	TestTrue(TEXT("WindupTime 可读"), GetEnemyFloatDefault(AZCBaseEnemy::StaticClass(), TEXT("WindupTime"), WindupTime));
	TestTrue(TEXT("AttackTriggerRange 可读"), GetEnemyFloatDefault(AZCBaseEnemy::StaticClass(), TEXT("AttackTriggerRange"), TriggerRange));
	TestTrue(TEXT("RecoverTime 可读"), GetEnemyFloatDefault(AZCBaseEnemy::StaticClass(), TEXT("RecoverTime"), RecoverTime));
	TestTrue(TEXT("攻击前摇时长 > 0（玩家有可读的预警窗口）"), WindupTime > 0.0f);
	TestEqual(TEXT("攻击前摇时长为 1.0s（这 1.0s 内按闪避键即算闪避成功）"), WindupTime, 1.0f);
	TestTrue(TEXT("攻击触发距离 > 0"), TriggerRange > 0.0f);
	TestTrue(TEXT("收招时长 > 0"), RecoverTime > 0.0f);

	// 头顶预警标组件
	TestNotNull(TEXT("预警标组件存在"), EnemyCDO->WindupIndicator.Get());
	if (EnemyCDO->WindupIndicator)
	{
		TestFalse(TEXT("预警标默认隐藏"), EnemyCDO->WindupIndicator->IsVisible());
		TestTrue(TEXT("预警标不投射阴影"), !EnemyCDO->WindupIndicator->CastShadow);
		TestTrue(TEXT("预警标无碰撞"), EnemyCDO->WindupIndicator->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	}

	// 预警参数
	bool bShowIndicator = false;
	TestTrue(TEXT("bShowWindupIndicator 可读"),
		GetEnemyBoolDefault(AZCBaseEnemy::StaticClass(), TEXT("bShowWindupIndicator"), bShowIndicator));
	TestTrue(TEXT("默认显示头顶预警标"), bShowIndicator);

	float IndicatorSize = 0.0f;
	float IndicatorHeight = 0.0f;
	TestTrue(TEXT("WindupIndicatorSize 可读"),
		GetEnemyFloatDefault(AZCBaseEnemy::StaticClass(), TEXT("WindupIndicatorSize"), IndicatorSize));
	TestTrue(TEXT("WindupIndicatorHeight 可读"),
		GetEnemyFloatDefault(AZCBaseEnemy::StaticClass(), TEXT("WindupIndicatorHeight"), IndicatorHeight));
	TestTrue(TEXT("预警标字号 > 0"), IndicatorSize > 0.0f);
	TestTrue(TEXT("预警标位于头顶上方（高度 >= 100cm）"), IndicatorHeight >= 100.0f);
	FString WarningText;
	TestTrue(TEXT("WindupWarningText 可读"),
		GetEnemyStringDefault(AZCBaseEnemy::StaticClass(), TEXT("WindupWarningText"), WarningText));
	TestFalse(TEXT("预警文案非空"), WarningText.IsEmpty());

	// 攻击轻重（换人弹刀 GA_Parry_L/H 选择依据）
	bool bAlternateWeight = false;
	TestTrue(TEXT("bAlternateAttackWeight 可读"),
		GetEnemyBoolDefault(AZCBaseEnemy::StaticClass(), TEXT("bAlternateAttackWeight"), bAlternateWeight));
	TestTrue(TEXT("默认每次前摇轻重攻击交替（便于测试两种弹刀）"), bAlternateWeight);
	TestFalse(TEXT("CDO 初始当前攻击为轻攻击"), EnemyCDO->IsCurrentAttackHeavy());

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
