// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "GA_Anbi_RushAttack.h"
#include "GA_Anbi_Ultimate.h"
#include "ZCAbilityConfigs.h"
#include "ZCCharacterDataAsset.h"
#include "ZCCombatTypes.h"
#include "ZCGameplayTags.h"
#include "ZCPlayerCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetZCRushUltTagContainerDefault(const UClass* Class, const TCHAR* PropertyName, FGameplayTagContainer& OutValue)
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

	bool ZCRushUltDefaultAbilitiesContain(const UClass* Class, const UClass* AbilityClass)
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
 * GA_Anbi_RushAttack（冲刺攻击 / 闪避反击）与 GA_Anbi_Ultimate（终结技）默认配置、标签与默认授予。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiRushAttackDefaultsTest,
	"ZC.AnbiRushUlt.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiRushAttackDefaultsTest::RunTest(const FString& Parameters)
{
	const UGA_Anbi_RushAttack* Rush = GetDefault<UGA_Anbi_RushAttack>();
	const UGA_Anbi_Ultimate* Ultimate = GetDefault<UGA_Anbi_Ultimate>();
	TestNotNull(TEXT("GA_Anbi_RushAttack CDO 存在"), Rush);
	TestNotNull(TEXT("GA_Anbi_Ultimate CDO 存在"), Ultimate);
	if (!Rush || !Ultimate)
	{
		return false;
	}

	// ---------- 冲刺攻击默认配置：AMT_RushAttack，攻击片段 0~1.0s ----------
	TestEqual(TEXT("RushAttack 默认单段配置"), Rush->Segments.Num(), 1);
	if (Rush->Segments.Num() > 0)
	{
		TestTrue(TEXT("RushAttack 默认蒙太奇为 AMT_RushAttack"),
			Rush->Segments[0].Montage.ToString().Contains(TEXT("AMT_RushAttack")));
		TestEqual(TEXT("RushAttack 攻击片段起始 0"), Rush->Segments[0].AttackPhaseStartTime, 0.0f);
		TestTrue(TEXT("RushAttack 攻击片段终止 1.0s（之后为收招）"),
			FMath::IsNearlyEqual(Rush->Segments[0].AttackPhaseEndTime, 1.0f, 1e-4f));
		TestEqual(TEXT("RushAttack 缓存起点比例 0"), Rush->Segments[0].BufferWindowStartRatio, 0.0f);
		TestEqual(TEXT("RushAttack 缓存终点比例 1"), Rush->Segments[0].BufferWindowEndRatio, 1.0f);
		TestTrue(TEXT("RushAttack 攻击倍率 1.2"), FMath::IsNearlyEqual(Rush->Segments[0].AttackPhasePlayRate, 1.2f, 1e-4f));
	}
	TestTrue(TEXT("RushAttack AssetTags 含 Ability.Combo.Attack"), Rush->GetAssetTags().HasTag(ZCGameplayTags::Ability_Combo_Attack));
	TestTrue(TEXT("RushAttack AssetTags 含 State.Attacking"), Rush->GetAssetTags().HasTag(ZCGameplayTags::State_Attacking));
	TestEqual(TEXT("RushAttack 默认混入时长 0（避免混入权重衰减前 0.35s 的根运动前冲）"),
		Rush->GetMontageBlendInTime(), 0.0f);
	const FGameplayTag RushTag = FGameplayTag::RequestGameplayTag(FName(TEXT("State.RushAttacking")), false);
	TestTrue(TEXT("State.RushAttacking 标签已注册（冲刺攻击期间忽略移动输入）"), RushTag.IsValid());
	TestEqual(TEXT("State.RushAttacking 路径正确"), RushTag.ToString(), FString(TEXT("State.RushAttacking")));

	// ---------- 数据资产默认值 ----------
	const UZCCharacterDataAsset* DataCDO = GetDefault<UZCCharacterDataAsset>();
	TestTrue(TEXT("数据资产 RushAttack.RushSegment 默认 AMT_RushAttack"),
		DataCDO->RushAttack.RushSegment.Montage.ToString().Contains(TEXT("AMT_RushAttack")));
	TestTrue(TEXT("数据资产 RushAttack.RushSegment 攻击终止 1.0s"),
		FMath::IsNearlyEqual(DataCDO->RushAttack.RushSegment.AttackPhaseEndTime, 1.0f, 1e-4f));
	TestEqual(TEXT("数据资产 RushAttack.BlendInTime 默认 0"), DataCDO->RushAttack.BlendInTime, 0.0f);
	TestTrue(TEXT("普通普攻 GA 混入时长仍沿用段间混合 ComboTransitionBlendTime"),
		FMath::IsNearlyEqual(GetDefault<UGA_Anbi_NormalAttack>()->GetMontageBlendInTime(),
			GetDefault<UGA_Anbi_NormalAttack>()->ComboTransitionBlendTime, 1e-4f));
	TestTrue(TEXT("数据资产 Ultimate.UltimateMontage 默认 AMT_UltimateAttack"),
		DataCDO->Ultimate.UltimateMontage.ToString().Contains(TEXT("AMT_UltimateAttack")));
	TestTrue(TEXT("终结技默认伤害倍率 6.0"), FMath::IsNearlyEqual(Ultimate->UltimateDamageMultiplier, 6.0f, 1e-4f));
	TestTrue(TEXT("终结技默认失衡倍率 3.0"), FMath::IsNearlyEqual(Ultimate->UltimateDazeMultiplier, 3.0f, 1e-4f));
	TestTrue(TEXT("终结技整段无敌默认开启"), Ultimate->bInvincibleDuringUltimate);
	TestTrue(TEXT("终结技默认重击结算"), Ultimate->bHeavyAttack);

	// ---------- 终结技标签：锁定动作 + 可打断任何状态 ----------
	TestTrue(TEXT("Ultimate AssetTags 含 Ability.Ultimate"), Ultimate->GetAssetTags().HasTag(ZCGameplayTags::Ability_Ultimate));
	TestTrue(TEXT("Ultimate AssetTags 含 Ability.Slot.Ultimate"), Ultimate->GetAssetTags().HasTag(ZCGameplayTags::Ability_Slot_Ultimate));
	TestFalse(TEXT("Ultimate AssetTags 不含 State.Attacking（避免取消自己）"), Ultimate->GetAssetTags().HasTag(ZCGameplayTags::State_Attacking));

	FGameplayTagContainer OwnedTags;
	TestTrue(TEXT("Ultimate ActivationOwnedTags 可读"),
		GetZCRushUltTagContainerDefault(UGA_Anbi_Ultimate::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
	TestTrue(TEXT("Ultimate OwnedTags 含 State.Ultimating（动作锁）"), OwnedTags.HasTag(ZCGameplayTags::State_Ultimating));

	FGameplayTagContainer BlockedTags;
	TestTrue(TEXT("Ultimate ActivationBlockedTags 可读"),
		GetZCRushUltTagContainerDefault(UGA_Anbi_Ultimate::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
	TestTrue(TEXT("Ultimate 被 State.Dead 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
	TestTrue(TEXT("Ultimate 被 State.Ultimating 阻挡（防重入）"), BlockedTags.HasTag(ZCGameplayTags::State_Ultimating));
	TestFalse(TEXT("Ultimate 不被受击硬直阻挡（可随时触发）"), BlockedTags.HasTag(ZCGameplayTags::State_Hit));
	TestFalse(TEXT("Ultimate 不被闪避阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dodging));
	TestFalse(TEXT("Ultimate 不被连携阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_ChainAttacking));
	TestFalse(TEXT("Ultimate 不被特殊技阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_SpecialAttacking));
	TestFalse(TEXT("Ultimate 不被支援突击阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_AssistAttacking));

	// ---------- 玩家默认授予 ----------
	TestTrue(TEXT("玩家默认授予 GA_Anbi_RushAttack"),
		ZCRushUltDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_RushAttack::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Anbi_Ultimate"),
		ZCRushUltDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_Ultimate::StaticClass()));

	return true;
}

/**
 * 冲刺攻击槽位规则 + 终结技可触发规则（纯逻辑）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiRushUltRulesTest,
	"ZC.AnbiRushUlt.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiRushUltRulesTest::RunTest(const FString& Parameters)
{
	// ---------- 冲刺攻击槽位识别 ----------
	TestTrue(TEXT("槽位 DodgeCounter → 走 RushAttack"), UGA_Anbi_RushAttack::IsRushAttackSlot(EZCAttackInputSlot::DodgeCounter));
	TestTrue(TEXT("槽位 DashAttack → 走 RushAttack"), UGA_Anbi_RushAttack::IsRushAttackSlot(EZCAttackInputSlot::DashAttack));
	TestFalse(TEXT("槽位 NormalAttack → 不走 RushAttack"), UGA_Anbi_RushAttack::IsRushAttackSlot(EZCAttackInputSlot::NormalAttack));
	TestFalse(TEXT("槽位 ChainAttack → 不走 RushAttack"), UGA_Anbi_RushAttack::IsRushAttackSlot(EZCAttackInputSlot::ChainAttack));
	TestFalse(TEXT("槽位 AssistFollowUp → 不走 RushAttack"), UGA_Anbi_RushAttack::IsRushAttackSlot(EZCAttackInputSlot::AssistFollowUp));

	// 冲刺攻击/闪避反击后续左键统一衔接到普通普攻第 2 段（L2，索引 1）
	TestEqual(TEXT("RushAttack 后续普攻起始段索引为 1（L2）"), UGA_Anbi_RushAttack::GetFollowUpStartSegmentIndex(), 1);

	// ---------- 槽位优先级：闪反/冲刺的触发条件 ----------
	TestEqual(TEXT("闪避反击窗口开启 → DodgeCounter"),
		ZCResolveAttackInputSlot(false, false, true, false, true), EZCAttackInputSlot::DodgeCounter);
	TestEqual(TEXT("奔跑状态且无闪反窗口 → DashAttack"),
		ZCResolveAttackInputSlot(false, false, false, false, true), EZCAttackInputSlot::DashAttack);
	TestEqual(TEXT("非奔跑状态无窗口 → NormalAttack"),
		ZCResolveAttackInputSlot(false, false, false, false, false), EZCAttackInputSlot::NormalAttack);
	TestEqual(TEXT("支援追击优先于闪反/冲刺"),
		ZCResolveAttackInputSlot(false, true, true, false, true), EZCAttackInputSlot::AssistFollowUp);

	// ---------- 终结技可随时触发（仅死亡/已处于终结技中不可） ----------
	TestTrue(TEXT("正常状态可触发"), UGA_Anbi_Ultimate::CanTriggerIgnoreOtherStates(false, false));
	TestTrue(TEXT("非死亡即可触发（不受受击/攻击等状态影响）"), UGA_Anbi_Ultimate::CanTriggerIgnoreOtherStates(false, false));
	TestFalse(TEXT("已死亡不可触发"), UGA_Anbi_Ultimate::CanTriggerIgnoreOtherStates(true, false));
	TestFalse(TEXT("已在终结技中不可重入"), UGA_Anbi_Ultimate::CanTriggerIgnoreOtherStates(false, true));
	TestFalse(TEXT("死亡且已在终结技中不可触发"), UGA_Anbi_Ultimate::CanTriggerIgnoreOtherStates(true, true));

	return true;
}

/**
 * 冲刺攻击与终结技的数据资产下发、恢复默认且不污染类 CDO。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiRushUltDataAssetApplyTest,
	"ZC.AnbiRushUlt.DataAssetApply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiRushUltDataAssetApplyTest::RunTest(const FString& Parameters)
{
	UGA_Anbi_RushAttack* Rush = NewObject<UGA_Anbi_RushAttack>(GetTransientPackage(), NAME_None, RF_Transient);
	UGA_Anbi_Ultimate* Ultimate = NewObject<UGA_Anbi_Ultimate>(GetTransientPackage(), NAME_None, RF_Transient);
	TestNotNull(TEXT("创建 RushAttack 实例"), Rush);
	TestNotNull(TEXT("创建 Ultimate 实例"), Ultimate);
	if (!Rush || !Ultimate)
	{
		return false;
	}

	UZCCharacterDataAsset* Custom = NewObject<UZCCharacterDataAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	Custom->RushAttack.RushSegment.AttackPhaseEndTime = 1.25f;
	Custom->RushAttack.RushSegment.AttackPhasePlayRate = 1.4f;
	Custom->RushAttack.RushSegment.BufferWindowEndRatio = 0.85f;
	Custom->RushAttack.BlendInTime = 0.08f;
	Custom->Ultimate.UltimateDamageMultiplier = 9.5f;
	Custom->Ultimate.UltimateDazeMultiplier = 4.2f;
	Custom->Ultimate.HitDelay = 1.8f;
	Custom->Ultimate.bHeavyAttack = false;

	Rush->ApplyCharacterData(*Custom);
	Ultimate->ApplyCharacterData(*Custom);

	// ---------- RushAttack 下发 ----------
	TestEqual(TEXT("RushAttack 段数保持 1"), Rush->Segments.Num(), 1);
	if (Rush->Segments.Num() > 0)
	{
		TestTrue(TEXT("RushAttack 攻击终止已更新 1.25"),
			FMath::IsNearlyEqual(Rush->Segments[0].AttackPhaseEndTime, 1.25f, 1e-4f));
		TestTrue(TEXT("RushAttack 攻击倍率已更新 1.4"),
			FMath::IsNearlyEqual(Rush->Segments[0].AttackPhasePlayRate, 1.4f, 1e-4f));
		TestTrue(TEXT("RushAttack 缓存终点已更新 0.85"),
			FMath::IsNearlyEqual(Rush->Segments[0].BufferWindowEndRatio, 0.85f, 1e-4f));
		TestTrue(TEXT("RushAttack 仍指向默认 AMT_RushAttack"),
			Rush->Segments[0].Montage.ToString().Contains(TEXT("AMT_RushAttack")));
	}
	TestTrue(TEXT("RushAttack 混入时长已更新 0.08"), FMath::IsNearlyEqual(Rush->GetMontageBlendInTime(), 0.08f, 1e-4f));

	// ---------- Ultimate 下发 ----------
	TestTrue(TEXT("Ultimate 伤害倍率已更新 9.5"), FMath::IsNearlyEqual(Ultimate->UltimateDamageMultiplier, 9.5f, 1e-4f));
	TestTrue(TEXT("Ultimate 失衡倍率已更新 4.2"), FMath::IsNearlyEqual(Ultimate->UltimateDazeMultiplier, 4.2f, 1e-4f));
	TestTrue(TEXT("Ultimate 命中延迟已更新 1.8"), FMath::IsNearlyEqual(Ultimate->HitDelay, 1.8f, 1e-4f));
	TestFalse(TEXT("Ultimate 重击开关已更新 false"), Ultimate->bHeavyAttack);
	TestTrue(TEXT("Ultimate 仍指向默认 AMT_UltimateAttack"),
		Ultimate->UltimateMontage.ToString().Contains(TEXT("AMT_UltimateAttack")));

	// ---------- 恢复默认数据 ----------
	const UZCCharacterDataAsset* Defaults = GetDefault<UZCCharacterDataAsset>();
	Rush->ApplyCharacterData(*Defaults);
	Ultimate->ApplyCharacterData(*Defaults);
	TestTrue(TEXT("恢复默认 RushAttack 攻击终止 1.0"),
		Rush->Segments.IsValidIndex(0) && FMath::IsNearlyEqual(Rush->Segments[0].AttackPhaseEndTime, 1.0f, 1e-4f));
	TestTrue(TEXT("恢复默认 RushAttack 攻击倍率 1.2"),
		Rush->Segments.IsValidIndex(0) && FMath::IsNearlyEqual(Rush->Segments[0].AttackPhasePlayRate, 1.2f, 1e-4f));
	TestEqual(TEXT("恢复默认 RushAttack 混入时长 0"), Rush->GetMontageBlendInTime(), 0.0f);
	TestTrue(TEXT("恢复默认 Ultimate 伤害倍率 6.0"), FMath::IsNearlyEqual(Ultimate->UltimateDamageMultiplier, 6.0f, 1e-4f));
	TestTrue(TEXT("恢复默认 Ultimate 失衡倍率 3.0"), FMath::IsNearlyEqual(Ultimate->UltimateDazeMultiplier, 3.0f, 1e-4f));
	TestTrue(TEXT("恢复默认 Ultimate 命中延迟 1.4"), FMath::IsNearlyEqual(Ultimate->HitDelay, 1.4f, 1e-4f));
	TestTrue(TEXT("恢复默认 Ultimate 重击开关 true"), Ultimate->bHeavyAttack);

	// ---------- 类 CDO 不被污染 ----------
	const UGA_Anbi_RushAttack* RushCDO = GetDefault<UGA_Anbi_RushAttack>();
	const UGA_Anbi_Ultimate* UltimateCDO = GetDefault<UGA_Anbi_Ultimate>();
	TestTrue(TEXT("RushAttack CDO 攻击终止仍为 1.0"),
		RushCDO->Segments.IsValidIndex(0) && FMath::IsNearlyEqual(RushCDO->Segments[0].AttackPhaseEndTime, 1.0f, 1e-4f));
	TestEqual(TEXT("RushAttack CDO 混入时长仍为 0"), RushCDO->GetMontageBlendInTime(), 0.0f);
	TestTrue(TEXT("Ultimate CDO 伤害倍率仍为 6.0"), FMath::IsNearlyEqual(UltimateCDO->UltimateDamageMultiplier, 6.0f, 1e-4f));
	TestTrue(TEXT("Ultimate CDO 命中延迟仍为 1.4"), FMath::IsNearlyEqual(UltimateCDO->HitDelay, 1.4f, 1e-4f));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
