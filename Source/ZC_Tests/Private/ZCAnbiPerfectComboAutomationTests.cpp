// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "GA_Anbi_L3_Perfect.h"
#include "GA_Anbi_L4_Perfect.h"
#include "GA_Anbi_NormalAttack.h"
#include "ZCCharacterDataAsset.h"
#include "ZCGameplayTags.h"
#include "ZCPlayerCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool ZCAnbiPerfectDefaultAbilitiesContain(const UClass* Class, const UClass* AbilityClass)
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
 * 完美普攻变招：GA_Anbi_L3_Perfect / GA_Anbi_L4_Perfect 默认配置、数据资产与默认授予。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiPerfectComboDefaultsTest,
	"ZC.AnbiPerfectCombo.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiPerfectComboDefaultsTest::RunTest(const FString& Parameters)
{
	const UGA_Anbi_L3_Perfect* L3 = GetDefault<UGA_Anbi_L3_Perfect>();
	const UGA_Anbi_L4_Perfect* L4 = GetDefault<UGA_Anbi_L4_Perfect>();
	const UGA_Anbi_NormalAttack* Normal = GetDefault<UGA_Anbi_NormalAttack>();
	TestNotNull(TEXT("GA_Anbi_L3_Perfect CDO 存在"), L3);
	TestNotNull(TEXT("GA_Anbi_L4_Perfect CDO 存在"), L4);
	TestNotNull(TEXT("GA_Anbi_NormalAttack CDO 存在"), Normal);
	if (!L3 || !L4 || !Normal)
	{
		return false;
	}

	// ---------- L3_Perfect：默认复用普攻 L3 蒙太奇，完美窗口 0.5s ----------
	TestEqual(TEXT("L3_Perfect 默认单段配置"), L3->Segments.Num(), 1);
	if (L3->Segments.Num() > 0)
	{
		TestTrue(TEXT("L3_Perfect 默认蒙太奇为 AMT_NormalAttack_End_3"),
			L3->Segments[0].Montage.ToString().Contains(TEXT("AMT_NormalAttack_End_3")));
		TestEqual(TEXT("L3_Perfect 默认攻击片段起始 0"), L3->Segments[0].AttackPhaseStartTime, 0.0f);
		TestEqual(TEXT("L3_Perfect 默认攻击片段终止 0（自动）"), L3->Segments[0].AttackPhaseEndTime, 0.0f);
		TestEqual(TEXT("L3_Perfect 默认缓存起点比例 0"), L3->Segments[0].BufferWindowStartRatio, 0.0f);
		TestEqual(TEXT("L3_Perfect 默认缓存终点比例 1"), L3->Segments[0].BufferWindowEndRatio, 1.0f);
		TestTrue(TEXT("L3_Perfect 默认攻击倍率 1.2"), FMath::IsNearlyEqual(L3->Segments[0].AttackPhasePlayRate, 1.2f, 1e-4f));
	}
	TestTrue(TEXT("L3_Perfect 默认完美输入窗口 0.5s"), FMath::IsNearlyEqual(L3->PerfectInputWindow, 0.5f, 1e-4f));

	// ---------- L4_Perfect：默认播放 AMT_NormalAttack_End_Perfect_4 ----------
	TestEqual(TEXT("L4_Perfect 默认单段配置"), L4->Segments.Num(), 1);
	if (L4->Segments.Num() > 0)
	{
		TestTrue(TEXT("L4_Perfect 默认蒙太奇为 AMT_NormalAttack_End_Perfect_4"),
			L4->Segments[0].Montage.ToString().Contains(TEXT("AMT_NormalAttack_End_Perfect_4")));
		TestEqual(TEXT("L4_Perfect 默认攻击片段起始 0"), L4->Segments[0].AttackPhaseStartTime, 0.0f);
		TestEqual(TEXT("L4_Perfect 默认攻击片段终止 0（自动）"), L4->Segments[0].AttackPhaseEndTime, 0.0f);
		TestTrue(TEXT("L4_Perfect 默认攻击倍率 1.2"), FMath::IsNearlyEqual(L4->Segments[0].AttackPhasePlayRate, 1.2f, 1e-4f));
	}

	// ---------- 标签与取消链继承自普攻连段 ----------
	TestTrue(TEXT("L3_Perfect AssetTags 含 Ability.Combo.Attack"), L3->GetAssetTags().HasTag(ZCGameplayTags::Ability_Combo_Attack));
	TestTrue(TEXT("L3_Perfect AssetTags 含 State.Attacking"), L3->GetAssetTags().HasTag(ZCGameplayTags::State_Attacking));
	TestTrue(TEXT("L4_Perfect AssetTags 含 Ability.Combo.Attack"), L4->GetAssetTags().HasTag(ZCGameplayTags::Ability_Combo_Attack));
	TestTrue(TEXT("L4_Perfect AssetTags 含 State.Attacking"), L4->GetAssetTags().HasTag(ZCGameplayTags::State_Attacking));

	// ---------- 正常连段默认把 L3 交给 L3_Perfect 接管 ----------
	TestTrue(TEXT("NormalAttack 默认 L3PerfectAbilityClass = GA_Anbi_L3_Perfect"),
		Normal->L3PerfectAbilityClass == UGA_Anbi_L3_Perfect::StaticClass());

	// ---------- 数据资产：完美变招默认 2 段 ----------
	const UZCCharacterDataAsset* Data = GetDefault<UZCCharacterDataAsset>();
	TestNotNull(TEXT("角色数据资产 CDO 存在"), Data);
	if (Data)
	{
		TestEqual(TEXT("数据资产 PerfectSegments 默认 2 段"), Data->NormalAttack.PerfectSegments.Num(), 2);
		TestTrue(TEXT("数据资产 PerfectInputWindow 默认 0.5s"), FMath::IsNearlyEqual(Data->NormalAttack.PerfectInputWindow, 0.5f, 1e-4f));
		if (Data->NormalAttack.PerfectSegments.Num() >= 2)
		{
			TestTrue(TEXT("PerfectSegments[0] 默认指向 AMT_NormalAttack_End_3"),
				Data->NormalAttack.PerfectSegments[0].PerfectAttackMontage.ToString().Contains(TEXT("AMT_NormalAttack_End_3")));
			TestTrue(TEXT("PerfectSegments[1] 默认指向 AMT_NormalAttack_End_Perfect_4"),
				Data->NormalAttack.PerfectSegments[1].PerfectAttackMontage.ToString().Contains(TEXT("AMT_NormalAttack_End_Perfect_4")));
			TestEqual(TEXT("PerfectSegments[0] 默认缓存起点 0"), Data->NormalAttack.PerfectSegments[0].BufferWindowStartRatio, 0.0f);
			TestEqual(TEXT("PerfectSegments[0] 默认缓存终点 1"), Data->NormalAttack.PerfectSegments[0].BufferWindowEndRatio, 1.0f);
			TestTrue(TEXT("PerfectSegments[0] 默认攻击倍率 1.2"),
				FMath::IsNearlyEqual(Data->NormalAttack.PerfectSegments[0].AttackPhasePlayRate, 1.2f, 1e-4f));
		}
	}

	// ---------- 玩家默认授予两个完美变招 GA ----------
	TestTrue(TEXT("玩家默认授予 GA_Anbi_L3_Perfect"),
		ZCAnbiPerfectDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_L3_Perfect::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Anbi_L4_Perfect"),
		ZCAnbiPerfectDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_L4_Perfect::StaticClass()));
	TestTrue(TEXT("玩家仍默认授予 GA_Anbi_NormalAttack"),
		ZCAnbiPerfectDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_NormalAttack::StaticClass()));

	return true;
}

/**
 * 完美输入窗口纯逻辑：普攻 L3 攻击序列最后 PerfectInputWindow 秒内按下攻击键。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiPerfectComboWindowRulesTest,
	"ZC.AnbiPerfectCombo.WindowRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiPerfectComboWindowRulesTest::RunTest(const FString& Parameters)
{
	// 攻击片段 [0.20, 1.20]，完美窗口 0.5s → 完美区间 [0.70, 1.20]
	TestFalse(TEXT("0.69s 不在最后 0.5s 内"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(0.69f, 0.20f, 1.20f, 0.50f));
	TestTrue(TEXT("0.70s 完美窗口起点（闭区间）"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(0.70f, 0.20f, 1.20f, 0.50f));
	TestTrue(TEXT("0.95s 完美窗口内"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(0.95f, 0.20f, 1.20f, 0.50f));
	TestTrue(TEXT("1.20s 攻击片段终点（闭区间）"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(1.20f, 0.20f, 1.20f, 0.50f));
	TestFalse(TEXT("1.21s 已进入收招，不算完美窗口"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(1.21f, 0.20f, 1.20f, 0.50f));
	TestFalse(TEXT("0.19s 攻击片段开始前不算完美窗口"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(0.19f, 0.20f, 1.20f, 0.50f));

	// 攻击片段比窗口短：整段都是完美窗口
	TestTrue(TEXT("短攻击片段（0.30s < 0.50s）：起点 0 属于完美窗口"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(0.0f, 0.0f, 0.30f, 0.50f));
	TestTrue(TEXT("短攻击片段：0.15s 属于完美窗口"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(0.15f, 0.0f, 0.30f, 0.50f));
	TestTrue(TEXT("短攻击片段：终点 0.30s 属于完美窗口"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(0.30f, 0.0f, 0.30f, 0.50f));
	TestFalse(TEXT("短攻击片段：0.31s 进入收招"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(0.31f, 0.0f, 0.30f, 0.50f));

	// 窗口时长为 0 / 负数：不触发完美判定
	TestFalse(TEXT("窗口 0s 不触发完美"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(0.95f, 0.20f, 1.20f, 0.0f));
	TestFalse(TEXT("窗口负数不触发完美"), UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(0.95f, 0.20f, 1.20f, -0.5f));

	return true;
}

/**
 * 完美变招数据资产下发：GA_Anbi_L3_Perfect 读 PerfectSegments[0]，GA_Anbi_L4_Perfect 读 PerfectSegments[1]。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiPerfectComboDataAssetApplyTest,
	"ZC.AnbiPerfectCombo.DataAssetApply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiPerfectComboDataAssetApplyTest::RunTest(const FString& Parameters)
{
	UGA_Anbi_L3_Perfect* L3Instance = NewObject<UGA_Anbi_L3_Perfect>(GetTransientPackage());
	UGA_Anbi_L4_Perfect* L4Instance = NewObject<UGA_Anbi_L4_Perfect>(GetTransientPackage());
	TestNotNull(TEXT("创建 L3_Perfect 实例"), L3Instance);
	TestNotNull(TEXT("创建 L4_Perfect 实例"), L4Instance);
	if (!L3Instance || !L4Instance)
	{
		return false;
	}

	UZCCharacterDataAsset* Custom = NewObject<UZCCharacterDataAsset>();
	TestTrue(TEXT("自定义数据资产默认含 2 个完美段"), Custom->NormalAttack.PerfectSegments.Num() == 2);
	if (Custom->NormalAttack.PerfectSegments.Num() == 2)
	{
		Custom->NormalAttack.PerfectInputWindow = 0.35f;
		Custom->NormalAttack.ComboTransitionBlendTime = 0.18f;
		Custom->NormalAttack.CancelBlendOutTime = 0.22f;

		FZCPerfectAttackSegmentData& L3Config = Custom->NormalAttack.PerfectSegments[0];
		L3Config.PerfectAttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Test/AMT_L3Perfect_Test.AMT_L3Perfect_Test")));
		L3Config.AttackStartTime = 0.05f;
		L3Config.AttackEndTime = 0.65f;
		L3Config.BufferWindowStartRatio = 0.25f;
		L3Config.BufferWindowEndRatio = 0.85f;
		L3Config.AttackPhasePlayRate = 1.4f;

		FZCPerfectAttackSegmentData& L4Config = Custom->NormalAttack.PerfectSegments[1];
		L4Config.PerfectAttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Test/AMT_L4Perfect_Test.AMT_L4Perfect_Test")));
		L4Config.AttackStartTime = 0.1f;
		L4Config.AttackEndTime = 1.2f;
		L4Config.BufferWindowStartRatio = 0.15f;
		L4Config.BufferWindowEndRatio = 0.75f;
		L4Config.AttackPhasePlayRate = 1.6f;
	}

	L3Instance->ApplyCharacterData(*Custom);
	L4Instance->ApplyCharacterData(*Custom);

	// ---------- L3_Perfect 下发 ----------
	TestEqual(TEXT("L3 下发后仍为单段"), L3Instance->Segments.Num(), 1);
	TestTrue(TEXT("L3 蒙太奇已更新"), L3Instance->Segments[0].Montage.ToString().Contains(TEXT("AMT_L3Perfect_Test")));
	TestTrue(TEXT("L3 攻击片段起始 0.05"), FMath::IsNearlyEqual(L3Instance->Segments[0].AttackPhaseStartTime, 0.05f, 1e-4f));
	TestTrue(TEXT("L3 攻击片段终止 0.65"), FMath::IsNearlyEqual(L3Instance->Segments[0].AttackPhaseEndTime, 0.65f, 1e-4f));
	TestTrue(TEXT("L3 缓存起点比例 0.25"), FMath::IsNearlyEqual(L3Instance->Segments[0].BufferWindowStartRatio, 0.25f, 1e-4f));
	TestTrue(TEXT("L3 缓存终点比例 0.85"), FMath::IsNearlyEqual(L3Instance->Segments[0].BufferWindowEndRatio, 0.85f, 1e-4f));
	TestTrue(TEXT("L3 攻击倍率 1.4"), FMath::IsNearlyEqual(L3Instance->Segments[0].AttackPhasePlayRate, 1.4f, 1e-4f));
	TestTrue(TEXT("L3 完美输入窗口已更新为 0.35"), FMath::IsNearlyEqual(L3Instance->PerfectInputWindow, 0.35f, 1e-4f));
	TestTrue(TEXT("L3 衔接混合 0.18"), FMath::IsNearlyEqual(L3Instance->ComboTransitionBlendTime, 0.18f, 1e-4f));
	TestTrue(TEXT("L3 取消混出 0.22"), FMath::IsNearlyEqual(L3Instance->CancelBlendOutTime, 0.22f, 1e-4f));

	// ---------- L4_Perfect 下发 ----------
	TestEqual(TEXT("L4 下发后仍为单段"), L4Instance->Segments.Num(), 1);
	TestTrue(TEXT("L4 蒙太奇已更新"), L4Instance->Segments[0].Montage.ToString().Contains(TEXT("AMT_L4Perfect_Test")));
	TestTrue(TEXT("L4 攻击片段起始 0.10"), FMath::IsNearlyEqual(L4Instance->Segments[0].AttackPhaseStartTime, 0.10f, 1e-4f));
	TestTrue(TEXT("L4 攻击片段终止 1.20"), FMath::IsNearlyEqual(L4Instance->Segments[0].AttackPhaseEndTime, 1.20f, 1e-4f));
	TestTrue(TEXT("L4 缓存起点比例 0.15"), FMath::IsNearlyEqual(L4Instance->Segments[0].BufferWindowStartRatio, 0.15f, 1e-4f));
	TestTrue(TEXT("L4 缓存终点比例 0.75"), FMath::IsNearlyEqual(L4Instance->Segments[0].BufferWindowEndRatio, 0.75f, 1e-4f));
	TestTrue(TEXT("L4 攻击倍率 1.6"), FMath::IsNearlyEqual(L4Instance->Segments[0].AttackPhasePlayRate, 1.6f, 1e-4f));
	TestTrue(TEXT("L4 衔接混合 0.18"), FMath::IsNearlyEqual(L4Instance->ComboTransitionBlendTime, 0.18f, 1e-4f));

	// ---------- 类 CDO 不被实例下发污染 ----------
	const UGA_Anbi_L3_Perfect* L3CDO = GetDefault<UGA_Anbi_L3_Perfect>();
	const UGA_Anbi_L4_Perfect* L4CDO = GetDefault<UGA_Anbi_L4_Perfect>();
	TestTrue(TEXT("L3 类 CDO 完美窗口仍为 0.5"), FMath::IsNearlyEqual(L3CDO->PerfectInputWindow, 0.5f, 1e-4f));
	TestTrue(TEXT("L3 类 CDO 蒙太奇仍为 End_3"), L3CDO->Segments[0].Montage.ToString().Contains(TEXT("AMT_NormalAttack_End_3")));
	TestTrue(TEXT("L4 类 CDO 蒙太奇仍为 End_Perfect_4"), L4CDO->Segments[0].Montage.ToString().Contains(TEXT("AMT_NormalAttack_End_Perfect_4")));

	// ---------- 用默认数据回刷：恢复默认 ----------
	L3Instance->ApplyCharacterData(*GetDefault<UZCCharacterDataAsset>());
	L4Instance->ApplyCharacterData(*GetDefault<UZCCharacterDataAsset>());
	TestTrue(TEXT("默认数据恢复 L3 完美窗口 0.5"), FMath::IsNearlyEqual(L3Instance->PerfectInputWindow, 0.5f, 1e-4f));
	TestTrue(TEXT("默认数据恢复 L3 蒙太奇 End_3"), L3Instance->Segments[0].Montage.ToString().Contains(TEXT("AMT_NormalAttack_End_3")));
	TestTrue(TEXT("默认数据恢复 L4 蒙太奇 End_Perfect_4"), L4Instance->Segments[0].Montage.ToString().Contains(TEXT("AMT_NormalAttack_End_Perfect_4")));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
