// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "GA_Anbi_L3_Perfect.h"
#include "GA_Anbi_L4_Perfect.h"
#include "GA_Anbi_L4_Skill.h"
#include "GA_Anbi_NormalAttack.h"
#include "ZCCharacterDataAsset.h"
#include "ZCGameplayTags.h"
#include "ZCPlayerCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetZCL4SkillTagContainerDefault(const UClass* Class, const TCHAR* PropertyName, FGameplayTagContainer& OutValue)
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

	bool ZCL4SkillDefaultAbilitiesContain(const UClass* Class, const UClass* AbilityClass)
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
 * GA_Anbi_L4_Skill：L3 → L4 变招技能（右键在 L3 缓存窗口内触发）默认配置、标签与默认授予。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiL4SkillDefaultsTest,
	"ZC.AnbiL4Skill.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiL4SkillDefaultsTest::RunTest(const FString& Parameters)
{
	const UGA_Anbi_L4_Skill* L4Skill = GetDefault<UGA_Anbi_L4_Skill>();
	TestNotNull(TEXT("GA_Anbi_L4_Skill CDO 存在"), L4Skill);
	if (!L4Skill)
	{
		return false;
	}

	// ---------- 继承分支技（技能变体） ----------
	TestTrue(TEXT("L4_Skill 是分支技 GA"), L4Skill->IsBranchSkillAbility());
	TestFalse(TEXT("CDO 默认不是完美形态"), L4Skill->IsPerfectSkillForm());
	TestTrue(TEXT("默认能量门槛/消耗 40"), FMath::IsNearlyEqual(L4Skill->EnergyCost, 40.0f, 1e-4f));
	TestTrue(TEXT("默认衔接混合 0.1s"), FMath::IsNearlyEqual(L4Skill->ComboTransitionBlendTime, 0.1f, 1e-4f));
	TestTrue(TEXT("默认取消混合 0.1s"), FMath::IsNearlyEqual(L4Skill->CancelBlendOutTime, 0.1f, 1e-4f));

	// ---------- 普通形态：AMT_NormalAttack_3toNormalSkill（合并序列 0~0.5s 为攻击片段） ----------
	TestEqual(TEXT("L4_Skill 默认单段配置"), L4Skill->Segments.Num(), 1);
	if (L4Skill->Segments.Num() > 0)
	{
		TestTrue(TEXT("默认段蒙太奇为 AMT_NormalAttack_3toNormalSkill"),
			L4Skill->Segments[0].Montage.ToString().Contains(TEXT("AMT_NormalAttack_3toNormalSkill")));
		TestTrue(TEXT("默认段攻击片段终止 0.5s（之后为收招）"),
			FMath::IsNearlyEqual(L4Skill->Segments[0].AttackPhaseEndTime, 0.5f, 1e-4f));
	}
	TestTrue(TEXT("NormalFormSegment 默认 AMT_NormalAttack_3toNormalSkill"),
		L4Skill->NormalFormSegment.Montage.ToString().Contains(TEXT("AMT_NormalAttack_3toNormalSkill")));
	TestEqual(TEXT("NormalFormSegment 起始 0"), L4Skill->NormalFormSegment.AttackPhaseStartTime, 0.0f);
	TestTrue(TEXT("NormalFormSegment 攻击终止 0.5s"),
		FMath::IsNearlyEqual(L4Skill->NormalFormSegment.AttackPhaseEndTime, 0.5f, 1e-4f));
	TestEqual(TEXT("NormalFormSegment 缓存起点比例 0"), L4Skill->NormalFormSegment.BufferWindowStartRatio, 0.0f);
	TestEqual(TEXT("NormalFormSegment 缓存终点比例 1"), L4Skill->NormalFormSegment.BufferWindowEndRatio, 1.0f);
	TestTrue(TEXT("NormalFormSegment 攻击倍率 1.2"), FMath::IsNearlyEqual(L4Skill->NormalFormSegment.AttackPhasePlayRate, 1.2f, 1e-4f));

	// ---------- 完美形态：AMT_NormalAttack_3toPerfectSkill（含独立攻击 + 收招序列，终止 0=自动） ----------
	TestTrue(TEXT("PerfectFormSegment 默认 AMT_NormalAttack_3toPerfectSkill"),
		L4Skill->PerfectFormSegment.Montage.ToString().Contains(TEXT("AMT_NormalAttack_3toPerfectSkill")));
	TestEqual(TEXT("PerfectFormSegment 起始 0"), L4Skill->PerfectFormSegment.AttackPhaseStartTime, 0.0f);
	TestEqual(TEXT("PerfectFormSegment 攻击终止 0（自动取第一段动画结束）"), L4Skill->PerfectFormSegment.AttackPhaseEndTime, 0.0f);
	TestEqual(TEXT("PerfectFormSegment 缓存起点比例 0"), L4Skill->PerfectFormSegment.BufferWindowStartRatio, 0.0f);
	TestEqual(TEXT("PerfectFormSegment 缓存终点比例 1"), L4Skill->PerfectFormSegment.BufferWindowEndRatio, 1.0f);
	TestTrue(TEXT("PerfectFormSegment 攻击倍率 1.2"), FMath::IsNearlyEqual(L4Skill->PerfectFormSegment.AttackPhasePlayRate, 1.2f, 1e-4f));

	// ---------- 数据资产默认值一致 ----------
	const FZCSkillBranchData DefaultBranch;
	TestTrue(TEXT("数据资产 L4SkillNormalSegment 默认 AMT_NormalAttack_3toNormalSkill"),
		DefaultBranch.L4SkillNormalSegment.Montage.ToString().Contains(TEXT("AMT_NormalAttack_3toNormalSkill")));
	TestTrue(TEXT("数据资产 L4SkillNormalSegment 攻击终止 0.5s"),
		FMath::IsNearlyEqual(DefaultBranch.L4SkillNormalSegment.AttackPhaseEndTime, 0.5f, 1e-4f));
	TestTrue(TEXT("数据资产 L4SkillPerfectSegment 默认 AMT_NormalAttack_3toPerfectSkill"),
		DefaultBranch.L4SkillPerfectSegment.Montage.ToString().Contains(TEXT("AMT_NormalAttack_3toPerfectSkill")));
	TestEqual(TEXT("数据资产 L4SkillPerfectSegment 攻击终止 0（自动）"), DefaultBranch.L4SkillPerfectSegment.AttackPhaseEndTime, 0.0f);

	// ---------- 标签继承 ----------
	TestTrue(TEXT("L4_Skill AssetTags 含 Ability.Combo.Attack"), L4Skill->GetAssetTags().HasTag(ZCGameplayTags::Ability_Combo_Attack));
	TestTrue(TEXT("L4_Skill AssetTags 含 State.Attacking"), L4Skill->GetAssetTags().HasTag(ZCGameplayTags::State_Attacking));
	FGameplayTagContainer OwnedTags;
	TestTrue(TEXT("L4_Skill ActivationOwnedTags 可读"),
		GetZCL4SkillTagContainerDefault(UGA_Anbi_L4_Skill::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
	TestTrue(TEXT("L4_Skill OwnedTags 含 State.Attacking"), OwnedTags.HasTag(ZCGameplayTags::State_Attacking));
	TestTrue(TEXT("L4_Skill OwnedTags 含 State.SpecialAttacking（动作锁/防重入）"),
		OwnedTags.HasTag(ZCGameplayTags::State_SpecialAttacking));

	// ---------- 玩家默认授予 ----------
	TestTrue(TEXT("AZCPlayerCharacter 默认授予 GA_Anbi_L4_Skill"),
		ZCL4SkillDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_L4_Skill::StaticClass()));

	return true;
}

/**
 * GA_Anbi_L4_Skill：L3 缓存窗口右键规则、形态选择、攻击片段区间与阶段判断。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiL4SkillRulesTest,
	"ZC.AnbiL4Skill.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiL4SkillRulesTest::RunTest(const FString& Parameters)
{
	// ---------- 右键请求 L4 变招技能：仅 L3 + 攻击序列内 + 在缓存窗口内 ----------
	TestTrue(TEXT("L3 + 未收招 + 窗口内 → 可请求"),
		UGA_Anbi_NormalAttack::CanRequestL4Skill(true, false, true));
	TestFalse(TEXT("非 L3 阶段 → 不可请求"),
		UGA_Anbi_NormalAttack::CanRequestL4Skill(false, false, true));
	TestFalse(TEXT("已进入收招 → 不可请求"),
		UGA_Anbi_NormalAttack::CanRequestL4Skill(true, true, true));
	TestFalse(TEXT("不在缓存窗口（过早）→ 不可请求"),
		UGA_Anbi_NormalAttack::CanRequestL4Skill(true, false, false));

	// ---------- 阶段判断 ----------
	TestTrue(TEXT("GA_Anbi_L3_Perfect 恒为 L3 阶段"), GetDefault<UGA_Anbi_L3_Perfect>()->IsL3AttackStage());
	TestFalse(TEXT("GA_Anbi_L4_Perfect 默认非 L3 阶段"), GetDefault<UGA_Anbi_L4_Perfect>()->IsL3AttackStage());
	TestFalse(TEXT("GA_Anbi_L4_Skill 默认非 L3 阶段"), GetDefault<UGA_Anbi_L4_Skill>()->IsL3AttackStage());
	TestFalse(TEXT("GA_Anbi_NormalAttack 未激活时非 L3 阶段"), GetDefault<UGA_Anbi_NormalAttack>()->IsL3AttackStage());

	// ---------- 能量形态选择（复用分支技门槛规则） ----------
	TestFalse(TEXT("能量 39.9 < 40 → 普通形态"),
		UGA_Anbi_L4_Skill::ShouldUsePerfectSkillForm(39.9f, 40.0f));
	TestTrue(TEXT("能量 40 达到门槛 → 完美形态"),
		UGA_Anbi_L4_Skill::ShouldUsePerfectSkillForm(40.0f, 40.0f));
	TestTrue(TEXT("能量 100 → 完美形态"),
		UGA_Anbi_L4_Skill::ShouldUsePerfectSkillForm(100.0f, 40.0f));

	// ---------- 攻击片段区间解析 ----------
	// 3toNormalSkill：总长 2.3s，配置终止 0.5s → [0, 0.5]，之后为合并的收招
	const FZCComboAttackPhaseRange NormalRange = UGA_Anbi_NormalAttack::ResolveAttackPhaseRange(2.3f, 2.3f, 0.0f, 0.5f);
	TestTrue(TEXT("3toNormalSkill 攻击片段起始 0"), FMath::IsNearlyEqual(NormalRange.StartTime, 0.0f, 1e-4f));
	TestTrue(TEXT("3toNormalSkill 攻击片段终止 0.5"), FMath::IsNearlyEqual(NormalRange.EndTime, 0.5f, 1e-4f));
	TestTrue(TEXT("3toNormalSkill 有效攻击时长 0.5"), FMath::IsNearlyEqual(NormalRange.Duration, 0.5f, 1e-4f));

	// 3toPerfectSkill：总长 3.333s，自动终止 = 第一段动画结束（1.333333s）
	const FZCComboAttackPhaseRange PerfectRange = UGA_Anbi_NormalAttack::ResolveAttackPhaseRange(3.333333f, 1.333333f, 0.0f, 0.0f);
	TestTrue(TEXT("3toPerfectSkill 攻击片段起始 0"), FMath::IsNearlyEqual(PerfectRange.StartTime, 0.0f, 1e-4f));
	TestTrue(TEXT("3toPerfectSkill 攻击片段终止 = 第一段动画结束 1.333"),
		FMath::IsNearlyEqual(PerfectRange.EndTime, 1.333333f, 1e-3f));

	// 缓存窗口与衔接点：0.5s 攻击片段 + 0.1s 混合 → 衔接点 0.4s，窗口 0~0.5s
	const FZCComboBufferTiming Timing = UGA_Anbi_NormalAttack::ComputeBufferTiming(0.5f, 0.0f, 1.0f, 0.1f, 0.0f);
	TestTrue(TEXT("3toNormalSkill 衔接点 = 0.5 - 0.1 = 0.4s"), FMath::IsNearlyEqual(Timing.TransitionTime, 0.4f, 1e-4f));
	TestTrue(TEXT("3toNormalSkill 缓存窗口 0~0.5s"),
		FMath::IsNearlyEqual(Timing.BufferStartTime, 0.0f, 1e-4f) && FMath::IsNearlyEqual(Timing.BufferEndTime, 0.5f, 1e-4f));
	TestTrue(TEXT("0.45s（攻击片段内衔接点后）仍在缓存窗口"),
		UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.45f, Timing));
	TestFalse(TEXT("0.6s（关闭收招）不在缓存窗口"),
		UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.6f, Timing));

	// 收招判定：0.5s 之后算收招
	TestFalse(TEXT("3toNormalSkill 0.45s 仍在攻击片段"), UGA_Anbi_NormalAttack::IsInRecoveryPhase(0.45f, 0.5f, false));
	TestTrue(TEXT("3toNormalSkill 0.6s 已进入收招"), UGA_Anbi_NormalAttack::IsInRecoveryPhase(0.6f, 0.5f, false));

	return true;
}

/**
 * GA_Anbi_L4_Skill：数据资产下发形态段配置与恢复默认，且不污染类 CDO。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiL4SkillDataAssetApplyTest,
	"ZC.AnbiL4Skill.DataAssetApply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiL4SkillDataAssetApplyTest::RunTest(const FString& Parameters)
{
	UGA_Anbi_L4_Skill* Instance = NewObject<UGA_Anbi_L4_Skill>(GetTransientPackage(), NAME_None, RF_Transient);
	TestNotNull(TEXT("创建 L4_Skill 实例"), Instance);
	if (!Instance)
	{
		return false;
	}

	// ---------- 应用自定义数据资产 ----------
	UZCCharacterDataAsset* Custom = NewObject<UZCCharacterDataAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	Custom->BranchSkill.EnergyCost = 55.0f;
	Custom->BranchSkill.TransitionBlendTime = 0.2f;
	Custom->BranchSkill.CancelBlendOutTime = 0.15f;
	Custom->BranchSkill.L4SkillNormalSegment.AttackPhaseEndTime = 0.65f;
	Custom->BranchSkill.L4SkillNormalSegment.AttackPhasePlayRate = 1.35f;
	Custom->BranchSkill.L4SkillNormalSegment.BufferWindowEndRatio = 0.9f;
	Custom->BranchSkill.L4SkillPerfectSegment.AttackPhaseEndTime = 1.1f;
	Custom->BranchSkill.L4SkillPerfectSegment.AttackPhasePlayRate = 1.45f;
	Custom->BranchSkill.L4SkillPerfectSegment.BufferWindowStartRatio = 0.1f;

	Instance->ApplyCharacterData(*Custom);

	TestTrue(TEXT("EnergyCost 已更新为 55"), FMath::IsNearlyEqual(Instance->EnergyCost, 55.0f, 1e-4f));
	TestTrue(TEXT("TransitionBlendTime 已更新为 0.2"), FMath::IsNearlyEqual(Instance->ComboTransitionBlendTime, 0.2f, 1e-4f));
	TestTrue(TEXT("CancelBlendOutTime 已更新为 0.15"), FMath::IsNearlyEqual(Instance->CancelBlendOutTime, 0.15f, 1e-4f));

	TestTrue(TEXT("普通形态攻击终止已更新 0.65"),
		FMath::IsNearlyEqual(Instance->NormalFormSegment.AttackPhaseEndTime, 0.65f, 1e-4f));
	TestTrue(TEXT("普通形态攻击倍率已更新 1.35"),
		FMath::IsNearlyEqual(Instance->NormalFormSegment.AttackPhasePlayRate, 1.35f, 1e-4f));
	TestTrue(TEXT("普通形态缓存终点已更新 0.9"),
		FMath::IsNearlyEqual(Instance->NormalFormSegment.BufferWindowEndRatio, 0.9f, 1e-4f));

	TestTrue(TEXT("完美形态攻击终止已更新 1.1"),
		FMath::IsNearlyEqual(Instance->PerfectFormSegment.AttackPhaseEndTime, 1.1f, 1e-4f));
	TestTrue(TEXT("完美形态攻击倍率已更新 1.45"),
		FMath::IsNearlyEqual(Instance->PerfectFormSegment.AttackPhasePlayRate, 1.45f, 1e-4f));
	TestTrue(TEXT("完美形态缓存起点已更新 0.1"),
		FMath::IsNearlyEqual(Instance->PerfectFormSegment.BufferWindowStartRatio, 0.1f, 1e-4f));
	TestTrue(TEXT("形态段仍指向默认蒙太奇（普通）"),
		Instance->NormalFormSegment.Montage.ToString().Contains(TEXT("AMT_NormalAttack_3toNormalSkill")));
	TestTrue(TEXT("形态段仍指向默认蒙太奇（完美）"),
		Instance->PerfectFormSegment.Montage.ToString().Contains(TEXT("AMT_NormalAttack_3toPerfectSkill")));

	// ---------- 恢复默认数据 ----------
	const UZCCharacterDataAsset* Defaults = GetDefault<UZCCharacterDataAsset>();
	Instance->ApplyCharacterData(*Defaults);
	TestTrue(TEXT("恢复默认 EnergyCost 40"), FMath::IsNearlyEqual(Instance->EnergyCost, 40.0f, 1e-4f));
	TestTrue(TEXT("恢复默认普通形态攻击终止 0.5"),
		FMath::IsNearlyEqual(Instance->NormalFormSegment.AttackPhaseEndTime, 0.5f, 1e-4f));
	TestTrue(TEXT("恢复默认普通形态攻击倍率 1.2"),
		FMath::IsNearlyEqual(Instance->NormalFormSegment.AttackPhasePlayRate, 1.2f, 1e-4f));
	TestTrue(TEXT("恢复默认完美形态攻击终止 0（自动）"),
		FMath::IsNearlyEqual(Instance->PerfectFormSegment.AttackPhaseEndTime, 0.0f, 1e-4f));
	TestTrue(TEXT("恢复默认完美形态攻击倍率 1.2"),
		FMath::IsNearlyEqual(Instance->PerfectFormSegment.AttackPhasePlayRate, 1.2f, 1e-4f));

	// ---------- 类 CDO 不被污染 ----------
	const UGA_Anbi_L4_Skill* CDO = GetDefault<UGA_Anbi_L4_Skill>();
	TestTrue(TEXT("CDO EnergyCost 仍为 40"), FMath::IsNearlyEqual(CDO->EnergyCost, 40.0f, 1e-4f));
	TestTrue(TEXT("CDO 普通形态攻击终止仍为 0.5"),
		FMath::IsNearlyEqual(CDO->NormalFormSegment.AttackPhaseEndTime, 0.5f, 1e-4f));
	TestTrue(TEXT("CDO 完美形态攻击终止仍为 0"),
		FMath::IsNearlyEqual(CDO->PerfectFormSegment.AttackPhaseEndTime, 0.0f, 1e-4f));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
