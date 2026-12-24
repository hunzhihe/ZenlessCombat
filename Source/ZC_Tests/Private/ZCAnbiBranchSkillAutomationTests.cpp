// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "Animation/AnimMontage.h"
#include "GA_Anbi_Branch_Normal.h"
#include "GA_Anbi_BranchSkillAbility.h"
#include "GA_Anbi_NormalAttack.h"
#include "GA_Anbi_Skill.h"
#include "ZCCharacterDataAsset.h"
#include "ZCGameplayTags.h"
#include "ZCPlayerCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetZCBranchTagContainerDefault(const UClass* Class, const TCHAR* PropertyName, FGameplayTagContainer& OutValue)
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

	bool ZCBranchDefaultAbilitiesContain(const UClass* Class, const UClass* AbilityClass)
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
 * 普攻分支技（右键）：GA_Anbi_Branch_Normal / GA_Anbi_Skill 默认动画、能量门槛、配置资产与默认授予。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiBranchSkillDefaultsTest,
	"ZC.AnbiBranchSkill.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiBranchSkillDefaultsTest::RunTest(const FString& Parameters)
{
	const UGA_Anbi_Branch_Normal* BranchNormal = GetDefault<UGA_Anbi_Branch_Normal>();
	const UGA_Anbi_Skill* Skill = GetDefault<UGA_Anbi_Skill>();
	TestNotNull(TEXT("GA_Anbi_Branch_Normal CDO 存在"), BranchNormal);
	TestNotNull(TEXT("GA_Anbi_Skill CDO 存在"), Skill);
	if (!BranchNormal || !Skill)
	{
		return false;
	}

	// ---------- 形态与基类标记 ----------
	TestTrue(TEXT("Branch_Normal 是分支技 GA"), BranchNormal->IsBranchSkillAbility());
	TestFalse(TEXT("Branch_Normal 不是完美技能形态"), BranchNormal->IsPerfectSkillForm());
	TestTrue(TEXT("Skill 是分支技 GA"), Skill->IsBranchSkillAbility());
	TestTrue(TEXT("Skill 是完美技能形态"), Skill->IsPerfectSkillForm());

	// ---------- 普通分支：默认 AMT_Skill_Normal，合并序列 0~1.0s 属攻击 ----------
	TestEqual(TEXT("Branch_Normal 默认单段配置"), BranchNormal->Segments.Num(), 1);
	if (BranchNormal->Segments.Num() > 0)
	{
		TestTrue(TEXT("Branch_Normal 默认蒙太奇为 AMT_Skill_Normal"),
			BranchNormal->Segments[0].Montage.ToString().Contains(TEXT("AMT_Skill_Normal")));
		TestEqual(TEXT("Branch_Normal 攻击片段起始 0"), BranchNormal->Segments[0].AttackPhaseStartTime, 0.0f);
		TestTrue(TEXT("Branch_Normal 攻击片段终止 1.0s（1s 后为合并的收招序列）"),
			FMath::IsNearlyEqual(BranchNormal->Segments[0].AttackPhaseEndTime, 1.0f, 1e-4f));
		TestEqual(TEXT("Branch_Normal 缓存起点比例 0"), BranchNormal->Segments[0].BufferWindowStartRatio, 0.0f);
		TestEqual(TEXT("Branch_Normal 缓存终点比例 1"), BranchNormal->Segments[0].BufferWindowEndRatio, 1.0f);
		TestTrue(TEXT("Branch_Normal 攻击倍率 1.2"), FMath::IsNearlyEqual(BranchNormal->Segments[0].AttackPhasePlayRate, 1.2f, 1e-4f));
	}
	TestTrue(TEXT("Branch_Normal 默认能量门槛 40"), FMath::IsNearlyEqual(BranchNormal->EnergyCost, 40.0f, 1e-4f));

	// ---------- 完美技能：默认 AMT_Skill_Perfect（终止 0=自动取第一段动画结束） ----------
	TestEqual(TEXT("Skill 默认单段配置"), Skill->Segments.Num(), 1);
	if (Skill->Segments.Num() > 0)
	{
		TestTrue(TEXT("Skill 默认蒙太奇为 AMT_Skill_Perfect"),
			Skill->Segments[0].Montage.ToString().Contains(TEXT("AMT_Skill_Perfect")));
		TestEqual(TEXT("Skill 攻击片段起始 0"), Skill->Segments[0].AttackPhaseStartTime, 0.0f);
		TestEqual(TEXT("Skill 攻击片段终止 0（自动取第一段动画结束）"), Skill->Segments[0].AttackPhaseEndTime, 0.0f);
		TestEqual(TEXT("Skill 缓存起点比例 0"), Skill->Segments[0].BufferWindowStartRatio, 0.0f);
		TestEqual(TEXT("Skill 缓存终点比例 1"), Skill->Segments[0].BufferWindowEndRatio, 1.0f);
		TestTrue(TEXT("Skill 攻击倍率 1.2"), FMath::IsNearlyEqual(Skill->Segments[0].AttackPhasePlayRate, 1.2f, 1e-4f));
	}
	TestTrue(TEXT("Skill 默认能量门槛/消耗 40"), FMath::IsNearlyEqual(Skill->EnergyCost, 40.0f, 1e-4f));

	// ---------- 标签继承：攻击中 + 分支技动作锁（State.SpecialAttacking） ----------
	TestTrue(TEXT("Branch_Normal AssetTags 含 Ability.Combo.Attack"), BranchNormal->GetAssetTags().HasTag(ZCGameplayTags::Ability_Combo_Attack));
	TestTrue(TEXT("Branch_Normal AssetTags 含 State.Attacking"), BranchNormal->GetAssetTags().HasTag(ZCGameplayTags::State_Attacking));
	TestTrue(TEXT("Skill AssetTags 含 State.Attacking"), Skill->GetAssetTags().HasTag(ZCGameplayTags::State_Attacking));

	FGameplayTagContainer BranchOwnedTags;
	TestTrue(TEXT("Branch_Normal ActivationOwnedTags 可读"),
		GetZCBranchTagContainerDefault(UGA_Anbi_Branch_Normal::StaticClass(), TEXT("ActivationOwnedTags"), BranchOwnedTags));
	TestTrue(TEXT("Branch_Normal OwnedTags 含 State.Attacking"), BranchOwnedTags.HasTag(ZCGameplayTags::State_Attacking));
	TestTrue(TEXT("Branch_Normal OwnedTags 含 State.SpecialAttacking（动作锁/防重入）"),
		BranchOwnedTags.HasTag(ZCGameplayTags::State_SpecialAttacking));

	FGameplayTagContainer SkillOwnedTags;
	TestTrue(TEXT("Skill ActivationOwnedTags 可读"),
		GetZCBranchTagContainerDefault(UGA_Anbi_Skill::StaticClass(), TEXT("ActivationOwnedTags"), SkillOwnedTags));
	TestTrue(TEXT("Skill OwnedTags 含 State.SpecialAttacking"), SkillOwnedTags.HasTag(ZCGameplayTags::State_SpecialAttacking));

	FGameplayTagContainer BranchBlockedTags;
	TestTrue(TEXT("Branch_Normal ActivationBlockedTags 可读"),
		GetZCBranchTagContainerDefault(UGA_Anbi_Branch_Normal::StaticClass(), TEXT("ActivationBlockedTags"), BranchBlockedTags));
	TestTrue(TEXT("Branch_Normal 被 State.Hit 阻挡"), BranchBlockedTags.HasTag(ZCGameplayTags::State_Hit));
	TestTrue(TEXT("Branch_Normal 被 State.Dodging 阻挡"), BranchBlockedTags.HasTag(ZCGameplayTags::State_Dodging));
	TestTrue(TEXT("Branch_Normal 被 State.Dead 阻挡"), BranchBlockedTags.HasTag(ZCGameplayTags::State_Dead));

	// ---------- 数据资产 BranchSkill 默认配置 ----------
	const UZCCharacterDataAsset* Data = GetDefault<UZCCharacterDataAsset>();
	TestNotNull(TEXT("角色数据资产 CDO 存在"), Data);
	if (Data)
	{
		TestTrue(TEXT("数据资产 BranchSkill.EnergyCost 默认 40"), FMath::IsNearlyEqual(Data->BranchSkill.EnergyCost, 40.0f, 1e-4f));
		TestTrue(TEXT("数据资产 BranchNormalSegment 默认指向 AMT_Skill_Normal"),
			Data->BranchSkill.BranchNormalSegment.Montage.ToString().Contains(TEXT("AMT_Skill_Normal")));
		TestTrue(TEXT("数据资产 BranchNormalSegment 攻击片段终止 1.0s"),
			FMath::IsNearlyEqual(Data->BranchSkill.BranchNormalSegment.AttackPhaseEndTime, 1.0f, 1e-4f));
		TestTrue(TEXT("数据资产 PerfectSkillSegment 默认指向 AMT_Skill_Perfect"),
			Data->BranchSkill.PerfectSkillSegment.Montage.ToString().Contains(TEXT("AMT_Skill_Perfect")));
		TestEqual(TEXT("数据资产 PerfectSkillSegment 攻击片段终止 0（自动）"),
			Data->BranchSkill.PerfectSkillSegment.AttackPhaseEndTime, 0.0f);
		TestTrue(TEXT("数据资产分支技衔接混合 0.10"), FMath::IsNearlyEqual(Data->BranchSkill.TransitionBlendTime, 0.10f, 1e-4f));
		TestTrue(TEXT("数据资产分支技取消混出 0.10"), FMath::IsNearlyEqual(Data->BranchSkill.CancelBlendOutTime, 0.10f, 1e-4f));
	}

	// ---------- 玩家默认授予两个分支技 GA ----------
	TestTrue(TEXT("玩家默认授予 GA_Anbi_Branch_Normal"),
		ZCBranchDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_Branch_Normal::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Anbi_Skill"),
		ZCBranchDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_Skill::StaticClass()));

	return true;
}

/**
 * 分支技规则：能量形态选择 + 合并动画序列的攻击/收招分界（AMT_Skill_Normal 1s 前攻击、1s 后收招）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiBranchSkillRulesTest,
	"ZC.AnbiBranchSkill.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiBranchSkillRulesTest::RunTest(const FString& Parameters)
{
	// ---------- 能量形态选择：能量 ≥ 门槛 → 完美技能 ----------
	TestTrue(TEXT("能量 40 = 门槛 40 → 完美技能"), UGA_Anbi_BranchSkillAbility::ShouldUsePerfectSkillForm(40.0f, 40.0f));
	TestTrue(TEXT("能量 100 > 门槛 40 → 完美技能"), UGA_Anbi_BranchSkillAbility::ShouldUsePerfectSkillForm(100.0f, 40.0f));
	TestFalse(TEXT("能量 39.9 < 门槛 40 → 普通分支"), UGA_Anbi_BranchSkillAbility::ShouldUsePerfectSkillForm(39.9f, 40.0f));
	TestFalse(TEXT("能量 0 < 门槛 40 → 普通分支"), UGA_Anbi_BranchSkillAbility::ShouldUsePerfectSkillForm(0.0f, 40.0f));
	TestTrue(TEXT("门槛 0 → 能量 0 也走完美技能"), UGA_Anbi_BranchSkillAbility::ShouldUsePerfectSkillForm(0.0f, 0.0f));
	TestTrue(TEXT("负门槛按 0 处理：能量 0 → 完美技能"), UGA_Anbi_BranchSkillAbility::ShouldUsePerfectSkillForm(0.0f, -10.0f));

	// ---------- AMT_Skill_Normal：合并序列，攻击片段 [0, 1.0]；1.0 之后属于收招 ----------
	TestFalse(TEXT("AMT_Skill_Normal 0.50s 仍在攻击片段"), UGA_Anbi_NormalAttack::IsInRecoveryPhase(0.50f, 1.0f, false));
	TestFalse(TEXT("AMT_Skill_Normal 1.00s 攻击片段终点边界仍不算收招"), UGA_Anbi_NormalAttack::IsInRecoveryPhase(1.00f, 1.0f, false));
	TestTrue(TEXT("AMT_Skill_Normal 1.01s 已进入收招"), UGA_Anbi_NormalAttack::IsInRecoveryPhase(1.01f, 1.0f, false));
	TestTrue(TEXT("收招阶段标记置位时按收招处理"), UGA_Anbi_NormalAttack::IsInRecoveryPhase(0.95f, 1.0f, true));

	// ---------- 右键时机：不进入普攻输入缓存；攻击序列中无效，攻击序列结束后（收招）才有效 ----------
	TestTrue(TEXT("未处于普攻类 GA → 右键有效"), UGA_Anbi_NormalAttack::IsBranchSkillInputTimingValid(false, false));
	TestTrue(TEXT("未处于普攻类 GA（收招标记无关）→ 右键有效"), UGA_Anbi_NormalAttack::IsBranchSkillInputTimingValid(false, true));
	TestFalse(TEXT("普攻攻击序列中按右键 → 无效（不进入输入缓存）"), UGA_Anbi_NormalAttack::IsBranchSkillInputTimingValid(true, false));
	TestTrue(TEXT("普攻收招序列（攻击序列已结束）按右键 → 有效"), UGA_Anbi_NormalAttack::IsBranchSkillInputTimingValid(true, true));

	return true;
}

/**
 * 分支技数据资产下发：两个 GA 各自读取 BranchSkill 的对应段配置与公共参数，不污染 CDO。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiBranchSkillDataAssetApplyTest,
	"ZC.AnbiBranchSkill.DataAssetApply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiBranchSkillDataAssetApplyTest::RunTest(const FString& Parameters)
{
	UGA_Anbi_Branch_Normal* BranchNormalInstance = NewObject<UGA_Anbi_Branch_Normal>(GetTransientPackage());
	UGA_Anbi_Skill* SkillInstance = NewObject<UGA_Anbi_Skill>(GetTransientPackage());
	TestNotNull(TEXT("创建 GA_Anbi_Branch_Normal 实例"), BranchNormalInstance);
	TestNotNull(TEXT("创建 GA_Anbi_Skill 实例"), SkillInstance);
	if (!BranchNormalInstance || !SkillInstance)
	{
		return false;
	}

	UZCCharacterDataAsset* Custom = NewObject<UZCCharacterDataAsset>();
	Custom->BranchSkill.EnergyCost = 55.0f;
	Custom->BranchSkill.TransitionBlendTime = 0.17f;
	Custom->BranchSkill.CancelBlendOutTime = 0.21f;

	Custom->BranchSkill.BranchNormalSegment.Montage = TSoftObjectPtr<UAnimMontage>(
		FSoftObjectPath(TEXT("/Game/Test/AMT_BranchNormal_Test.AMT_BranchNormal_Test")));
	Custom->BranchSkill.BranchNormalSegment.AttackPhaseStartTime = 0.10f;
	Custom->BranchSkill.BranchNormalSegment.AttackPhaseEndTime = 0.95f;
	Custom->BranchSkill.BranchNormalSegment.BufferWindowStartRatio = 0.20f;
	Custom->BranchSkill.BranchNormalSegment.BufferWindowEndRatio = 0.80f;
	Custom->BranchSkill.BranchNormalSegment.AttackPhasePlayRate = 1.35f;

	Custom->BranchSkill.PerfectSkillSegment.Montage = TSoftObjectPtr<UAnimMontage>(
		FSoftObjectPath(TEXT("/Game/Test/AMT_SkillPerfect_Test.AMT_SkillPerfect_Test")));
	Custom->BranchSkill.PerfectSkillSegment.AttackPhaseStartTime = 0.05f;
	Custom->BranchSkill.PerfectSkillSegment.AttackPhaseEndTime = 1.10f;
	Custom->BranchSkill.PerfectSkillSegment.BufferWindowStartRatio = 0.15f;
	Custom->BranchSkill.PerfectSkillSegment.BufferWindowEndRatio = 0.90f;
	Custom->BranchSkill.PerfectSkillSegment.AttackPhasePlayRate = 1.50f;

	BranchNormalInstance->ApplyCharacterData(*Custom);
	SkillInstance->ApplyCharacterData(*Custom);

	// ---------- Branch_Normal 下发 ----------
	TestEqual(TEXT("Branch_Normal 下发后仍为单段"), BranchNormalInstance->Segments.Num(), 1);
	TestTrue(TEXT("Branch_Normal 蒙太奇已更新"), BranchNormalInstance->Segments[0].Montage.ToString().Contains(TEXT("AMT_BranchNormal_Test")));
	TestTrue(TEXT("Branch_Normal 攻击起始 0.10"), FMath::IsNearlyEqual(BranchNormalInstance->Segments[0].AttackPhaseStartTime, 0.10f, 1e-4f));
	TestTrue(TEXT("Branch_Normal 攻击终止 0.95"), FMath::IsNearlyEqual(BranchNormalInstance->Segments[0].AttackPhaseEndTime, 0.95f, 1e-4f));
	TestTrue(TEXT("Branch_Normal 缓存起点 0.20"), FMath::IsNearlyEqual(BranchNormalInstance->Segments[0].BufferWindowStartRatio, 0.20f, 1e-4f));
	TestTrue(TEXT("Branch_Normal 缓存终点 0.80"), FMath::IsNearlyEqual(BranchNormalInstance->Segments[0].BufferWindowEndRatio, 0.80f, 1e-4f));
	TestTrue(TEXT("Branch_Normal 攻击倍率 1.35"), FMath::IsNearlyEqual(BranchNormalInstance->Segments[0].AttackPhasePlayRate, 1.35f, 1e-4f));
	TestTrue(TEXT("Branch_Normal 能量门槛 55"), FMath::IsNearlyEqual(BranchNormalInstance->EnergyCost, 55.0f, 1e-4f));
	TestTrue(TEXT("Branch_Normal 衔接混合 0.17"), FMath::IsNearlyEqual(BranchNormalInstance->ComboTransitionBlendTime, 0.17f, 1e-4f));
	TestTrue(TEXT("Branch_Normal 取消混出 0.21"), FMath::IsNearlyEqual(BranchNormalInstance->CancelBlendOutTime, 0.21f, 1e-4f));

	// ---------- Skill 下发 ----------
	TestEqual(TEXT("Skill 下发后仍为单段"), SkillInstance->Segments.Num(), 1);
	TestTrue(TEXT("Skill 蒙太奇已更新"), SkillInstance->Segments[0].Montage.ToString().Contains(TEXT("AMT_SkillPerfect_Test")));
	TestTrue(TEXT("Skill 攻击起始 0.05"), FMath::IsNearlyEqual(SkillInstance->Segments[0].AttackPhaseStartTime, 0.05f, 1e-4f));
	TestTrue(TEXT("Skill 攻击终止 1.10"), FMath::IsNearlyEqual(SkillInstance->Segments[0].AttackPhaseEndTime, 1.10f, 1e-4f));
	TestTrue(TEXT("Skill 缓存起点 0.15"), FMath::IsNearlyEqual(SkillInstance->Segments[0].BufferWindowStartRatio, 0.15f, 1e-4f));
	TestTrue(TEXT("Skill 缓存终点 0.90"), FMath::IsNearlyEqual(SkillInstance->Segments[0].BufferWindowEndRatio, 0.90f, 1e-4f));
	TestTrue(TEXT("Skill 攻击倍率 1.50"), FMath::IsNearlyEqual(SkillInstance->Segments[0].AttackPhasePlayRate, 1.50f, 1e-4f));
	TestTrue(TEXT("Skill 能量门槛/消耗 55"), FMath::IsNearlyEqual(SkillInstance->EnergyCost, 55.0f, 1e-4f));

	// ---------- 类 CDO 不被污染 ----------
	const UGA_Anbi_Branch_Normal* BranchNormalCDO = GetDefault<UGA_Anbi_Branch_Normal>();
	const UGA_Anbi_Skill* SkillCDO = GetDefault<UGA_Anbi_Skill>();
	TestTrue(TEXT("Branch_Normal CDO 蒙太奇仍为 AMT_Skill_Normal"),
		BranchNormalCDO->Segments[0].Montage.ToString().Contains(TEXT("AMT_Skill_Normal")));
	TestTrue(TEXT("Skill CDO 蒙太奇仍为 AMT_Skill_Perfect"),
		SkillCDO->Segments[0].Montage.ToString().Contains(TEXT("AMT_Skill_Perfect")));
	TestTrue(TEXT("Skill CDO 能量门槛仍为 40"), FMath::IsNearlyEqual(SkillCDO->EnergyCost, 40.0f, 1e-4f));

	// ---------- 用默认数据回刷恢复默认 ----------
	const UZCCharacterDataAsset* DefaultData = GetDefault<UZCCharacterDataAsset>();
	BranchNormalInstance->ApplyCharacterData(*DefaultData);
	SkillInstance->ApplyCharacterData(*DefaultData);
	TestTrue(TEXT("默认数据恢复 Branch_Normal 蒙太奇 AMT_Skill_Normal"),
		BranchNormalInstance->Segments[0].Montage.ToString().Contains(TEXT("AMT_Skill_Normal")));
	TestTrue(TEXT("默认数据恢复 Branch_Normal 攻击终止 1.0"),
		FMath::IsNearlyEqual(BranchNormalInstance->Segments[0].AttackPhaseEndTime, 1.0f, 1e-4f));
	TestTrue(TEXT("默认数据恢复 Skill 蒙太奇 AMT_Skill_Perfect"),
		SkillInstance->Segments[0].Montage.ToString().Contains(TEXT("AMT_Skill_Perfect")));
	TestTrue(TEXT("默认数据恢复 Skill 能量门槛 40"), FMath::IsNearlyEqual(SkillInstance->EnergyCost, 40.0f, 1e-4f));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
