// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "Animation/AnimCompositeBase.h"
#include "Animation/AnimMontage.h"
#include "GA_Anbi_L1.h"
#include "GA_Anbi_L2.h"
#include "GA_Anbi_L3.h"
#include "GA_Anbi_L4.h"
#include "ZCAnbiLightAttackAbility.h"
#include "ZCCharacterDataAsset.h"
#include "ZCComboAttackAbility.h"
#include "ZCGameplayTags.h"
#include "ZCPlayerCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetAnbiTagContainerDefault(const UClass* Class, const TCHAR* PropertyName, FGameplayTagContainer& OutValue)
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

	bool AnbiDefaultAbilitiesContain(const UClass* Class, const UClass* AbilityClass)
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
 * 阶段五后重构回归：GA_Anbi_L1~L4 默认配置（蒙太奇、链式下一段、缓存区间、标签与默认授予）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiComboDefaultsTest,
	"ZC.AnbiCombo.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiComboDefaultsTest::RunTest(const FString& Parameters)
{
	const UGA_Anbi_L1* L1 = GetDefault<UGA_Anbi_L1>();
	const UGA_Anbi_L2* L2 = GetDefault<UGA_Anbi_L2>();
	const UGA_Anbi_L3* L3 = GetDefault<UGA_Anbi_L3>();
	const UGA_Anbi_L4* L4 = GetDefault<UGA_Anbi_L4>();
	TestNotNull(TEXT("GA_Anbi_L1 CDO 存在"), L1);
	TestNotNull(TEXT("GA_Anbi_L2 CDO 存在"), L2);
	TestNotNull(TEXT("GA_Anbi_L3 CDO 存在"), L3);
	TestNotNull(TEXT("GA_Anbi_L4 CDO 存在"), L4);
	if (!L1 || !L2 || !L3 || !L4)
	{
		return false;
	}

	// ---------- 段序号与默认蒙太奇 ----------
	TestEqual(TEXT("L1 段序号 0"), L1->GetComboSegmentIndex(), 0);
	TestEqual(TEXT("L2 段序号 1"), L2->GetComboSegmentIndex(), 1);
	TestEqual(TEXT("L3 段序号 2"), L3->GetComboSegmentIndex(), 2);
	TestEqual(TEXT("L4 段序号 3"), L4->GetComboSegmentIndex(), 3);

	TestTrue(TEXT("L1 蒙太奇指向 AMT_NormalAttack_End_1"), L1->AttackMontage.ToString().Contains(TEXT("AMT_NormalAttack_End_1")));
	TestTrue(TEXT("L2 蒙太奇指向 AMT_NormalAttack_End_2"), L2->AttackMontage.ToString().Contains(TEXT("AMT_NormalAttack_End_2")));
	TestTrue(TEXT("L3 蒙太奇指向 AMT_NormalAttack_End_3"), L3->AttackMontage.ToString().Contains(TEXT("AMT_NormalAttack_End_3")));
	TestTrue(TEXT("L4 蒙太奇指向 AMT_NormalAttack_End_4"), L4->AttackMontage.ToString().Contains(TEXT("AMT_NormalAttack_End_4")));

	// ---------- 链式衔接 ----------
	TestTrue(TEXT("L1 下一段为 L2"), L1->NextComboAbility == UGA_Anbi_L2::StaticClass());
	TestTrue(TEXT("L2 下一段为 L3"), L2->NextComboAbility == UGA_Anbi_L3::StaticClass());
	TestTrue(TEXT("L3 下一段为 L4"), L3->NextComboAbility == UGA_Anbi_L4::StaticClass());
	TestNull(TEXT("L4 为末段，无下一段"), L4->NextComboAbility.Get());

	// ---------- 缓存区间与混合时长（暴露给编辑器） ----------
	TestEqual(TEXT("L1 缓存窗口起点比例 0"), L1->BufferWindowStartRatio, 0.0f);
	TestEqual(TEXT("L2 缓存窗口终点比例 1"), L2->BufferWindowEndRatio, 1.0f);
	TestTrue(TEXT("衔接混合时长 > 0"), L1->ComboTransitionBlendTime > 0.0f);
	TestTrue(TEXT("取消混出时长 >= 0"), L1->CancelBlendOutTime >= 0.0f);

	// ---------- 标签与互斥 ----------
	const FGameplayTagContainer& AssetTags = L1->GetAssetTags();
	TestTrue(TEXT("连段 AssetTags 含 Ability.Combo.Attack"), AssetTags.HasTag(ZCGameplayTags::Ability_Combo_Attack));
	TestTrue(TEXT("连段 AssetTags 含 State.Attacking（可被闪避/弹刀/特殊技/受击取消）"),
		AssetTags.HasTag(ZCGameplayTags::State_Attacking));

	FGameplayTagContainer OwnedTags;
	TestTrue(TEXT("连段 ActivationOwnedTags 可读"),
		GetAnbiTagContainerDefault(UGA_Anbi_L1::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
	TestTrue(TEXT("连段 OwnedTags 含 State.Attacking"), OwnedTags.HasTag(ZCGameplayTags::State_Attacking));

	FGameplayTagContainer BlockedTags;
	TestTrue(TEXT("连段 ActivationBlockedTags 可读"),
		GetAnbiTagContainerDefault(UGA_Anbi_L1::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
	TestTrue(TEXT("连段被 State.Dead 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
	TestTrue(TEXT("连段被 State.ChainAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_ChainAttacking));
	TestTrue(TEXT("连段被 State.Ultimating 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Ultimating));
	TestTrue(TEXT("连段被 State.SpecialAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_SpecialAttacking));
	TestTrue(TEXT("连段被 State.AssistAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_AssistAttacking));
	TestTrue(TEXT("连段被 State.Attacking 阻挡（防重入/防叠段）"), BlockedTags.HasTag(ZCGameplayTags::State_Attacking));

	// ---------- 角色数据资产：NormalAttack 段默认 4 段 ----------
	const UZCCharacterDataAsset* Data = GetDefault<UZCCharacterDataAsset>();
	TestNotNull(TEXT("角色数据资产 CDO 存在"), Data);
	if (Data)
	{
		TestEqual(TEXT("NormalAttack 默认 4 段"), Data->NormalAttack.Segments.Num(), 4);
		for (int32 Index = 0; Index < Data->NormalAttack.Segments.Num(); ++Index)
		{
			const FString Expected = FString::Printf(TEXT("AMT_NormalAttack_End_%d"), Index + 1);
			TestTrue(FString::Printf(TEXT("第 %d 段蒙太奇指向 %s"), Index + 1, *Expected),
				Data->NormalAttack.Segments[Index].Montage.ToString().Contains(Expected));
			TestEqual(FString::Printf(TEXT("第 %d 段默认缓存窗口起点 0"), Index + 1),
				Data->NormalAttack.Segments[Index].BufferWindowStartRatio, 0.0f);
			TestEqual(FString::Printf(TEXT("第 %d 段默认缓存窗口终点 1"), Index + 1),
				Data->NormalAttack.Segments[Index].BufferWindowEndRatio, 1.0f);
		}
		TestTrue(TEXT("默认衔接混合时长 > 0"), Data->NormalAttack.ComboTransitionBlendTime > 0.0f);
		TestTrue(TEXT("默认取消混出时长 >= 0"), Data->NormalAttack.CancelBlendOutTime >= 0.0f);
	}

	// ---------- 玩家默认授予 GA_Anbi_L1~L4（替换旧连招技能） ----------
	TestTrue(TEXT("玩家默认授予 GA_Anbi_L1"), AnbiDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_L1::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Anbi_L2"), AnbiDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_L2::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Anbi_L3"), AnbiDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_L3::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Anbi_L4"), AnbiDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_L4::StaticClass()));
	TestFalse(TEXT("旧连招技能不再默认授予"), AnbiDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UZCComboAttackAbility::StaticClass()));

	return true;
}

/**
 * 阶段五后重构回归：普攻连段缓存窗口与衔接时刻（纯逻辑）。
 *
 * 以 L1 攻击序列 0.70s、缓存窗口 0~1、混合 0.10s 为例：
 *   缓存窗口 = [0.00, 0.70]s；衔接时刻 = 0.70 − 0.10 = 0.60s。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiComboBufferRulesTest,
	"ZC.AnbiCombo.BufferRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiComboBufferRulesTest::RunTest(const FString& Parameters)
{
	// ---------- 默认窗口 0~1：整个攻击序列都可缓存 ----------
	const FZCComboBufferTiming FullWindow = UZCAnbiLightAttackAbility::ComputeBufferTiming(0.7f, 0.0f, 1.0f, 0.1f);
	TestTrue(TEXT("攻击段时长 0.70s"), FMath::IsNearlyEqual(FullWindow.AttackPhaseDuration, 0.7f, 1e-4f));
	TestTrue(TEXT("缓存起点 0.00s"), FMath::IsNearlyEqual(FullWindow.BufferStartTime, 0.0f, 1e-4f));
	TestTrue(TEXT("缓存终点 = 攻击段末尾 0.70s"), FMath::IsNearlyEqual(FullWindow.BufferEndTime, 0.7f, 1e-4f));
	TestTrue(TEXT("衔接时刻 = 攻击段末尾 − 混合 = 0.60s"), FMath::IsNearlyEqual(FullWindow.TransitionTime, 0.6f, 1e-4f));

	TestTrue(TEXT("位置 0.00s 在窗口内"), UZCAnbiLightAttackAbility::IsPositionInBufferWindow(0.0f, FullWindow));
	TestTrue(TEXT("位置 0.35s 在窗口内"), UZCAnbiLightAttackAbility::IsPositionInBufferWindow(0.35f, FullWindow));
	TestTrue(TEXT("位置 0.60s（衔接点）在窗口内"), UZCAnbiLightAttackAbility::IsPositionInBufferWindow(0.6f, FullWindow));
	TestTrue(TEXT("位置 0.70s（攻击段末尾）在窗口内"), UZCAnbiLightAttackAbility::IsPositionInBufferWindow(0.7f, FullWindow));
	TestFalse(TEXT("位置 0.71s（已进入收招）不在窗口内"), UZCAnbiLightAttackAbility::IsPositionInBufferWindow(0.71f, FullWindow));
	TestFalse(TEXT("位置负数不在窗口内"), UZCAnbiLightAttackAbility::IsPositionInBufferWindow(-0.01f, FullWindow));

	// ---------- 收窄窗口 0.2~0.8（攻击段 1.0s） ----------
	const FZCComboBufferTiming Narrow = UZCAnbiLightAttackAbility::ComputeBufferTiming(1.0f, 0.2f, 0.8f, 0.15f);
	TestTrue(TEXT("收窄窗口起点 0.20s"), FMath::IsNearlyEqual(Narrow.BufferStartTime, 0.2f, 1e-4f));
	TestTrue(TEXT("收窄窗口终点 0.80s"), FMath::IsNearlyEqual(Narrow.BufferEndTime, 0.8f, 1e-4f));
	TestTrue(TEXT("衔接时刻 0.85s"), FMath::IsNearlyEqual(Narrow.TransitionTime, 0.85f, 1e-4f));
	TestFalse(TEXT("收窄窗口：0.10s 过早"), UZCAnbiLightAttackAbility::IsPositionInBufferWindow(0.1f, Narrow));
	TestTrue(TEXT("收窄窗口：0.20s 边界有效"), UZCAnbiLightAttackAbility::IsPositionInBufferWindow(0.2f, Narrow));
	TestTrue(TEXT("收窄窗口：0.80s 边界有效"), UZCAnbiLightAttackAbility::IsPositionInBufferWindow(0.8f, Narrow));
	TestFalse(TEXT("收窄窗口：0.81s 过晚"), UZCAnbiLightAttackAbility::IsPositionInBufferWindow(0.81f, Narrow));

	// ---------- 比例归一化：写反自动交换 / 超界夹取 ----------
	const FZCComboBufferTiming Swapped = UZCAnbiLightAttackAbility::ComputeBufferTiming(1.0f, 0.8f, 0.2f, 0.1f);
	TestTrue(TEXT("起止写反：起点归一为 0.20s"), FMath::IsNearlyEqual(Swapped.BufferStartTime, 0.2f, 1e-4f));
	TestTrue(TEXT("起止写反：终点归一为 0.80s"), FMath::IsNearlyEqual(Swapped.BufferEndTime, 0.8f, 1e-4f));

	const FZCComboBufferTiming Clamped = UZCAnbiLightAttackAbility::ComputeBufferTiming(1.0f, -1.0f, 2.0f, 0.1f);
	TestTrue(TEXT("比例夹到 [0,1]：起点 0"), FMath::IsNearlyEqual(Clamped.BufferStartTime, 0.0f, 1e-4f));
	TestTrue(TEXT("比例夹到 [0,1]：终点 = 攻击段长"), FMath::IsNearlyEqual(Clamped.BufferEndTime, 1.0f, 1e-4f));

	// ---------- 混合时长大于攻击段：衔接时刻夹到 0 ----------
	const FZCComboBufferTiming ShortAttack = UZCAnbiLightAttackAbility::ComputeBufferTiming(0.05f, 0.0f, 1.0f, 0.2f);
	TestTrue(TEXT("衔接时刻不会为负（夹到 0）"), FMath::IsNearlyEqual(ShortAttack.TransitionTime, 0.0f, 1e-4f));

	// ---------- 攻击序列时长提取：取蒙太奇轨道第一段（攻击段），忽略后续收招段 ----------
	UAnimMontage* SyntheticMontage = NewObject<UAnimMontage>(GetTransientPackage());
	FSlotAnimationTrack Track;
	Track.SlotName = FName(TEXT("DefaultSlot"));

	FAnimSegment AttackSegment;
	AttackSegment.StartPos = 0.0f;
	AttackSegment.AnimStartTime = 0.0f;
	AttackSegment.AnimEndTime = 0.7f;
	AttackSegment.AnimPlayRate = 1.0f;
	AttackSegment.LoopingCount = 1;
	Track.AnimTrack.AnimSegments.Add(AttackSegment);

	FAnimSegment RecoverySegment;
	RecoverySegment.StartPos = 0.7f;
	RecoverySegment.AnimStartTime = 0.0f;
	RecoverySegment.AnimEndTime = 2.0f;
	RecoverySegment.AnimPlayRate = 1.0f;
	RecoverySegment.LoopingCount = 1;
	Track.AnimTrack.AnimSegments.Add(RecoverySegment);

	SyntheticMontage->SlotAnimTracks.Add(Track);

	const float AttackPhase = UZCAnbiLightAttackAbility::ComputeAttackPhaseDuration(SyntheticMontage);
	TestTrue(TEXT("攻击序列时长只取第一段动画（0.70s），不把收招段算进去"),
		FMath::IsNearlyEqual(AttackPhase, 0.7f, 1e-4f));
	TestTrue(TEXT("空蒙太奇返回 0"), FMath::IsNearlyEqual(UZCAnbiLightAttackAbility::ComputeAttackPhaseDuration(nullptr), 0.0f, 1e-4f));

	return true;
}

/**
 * 阶段五后重构回归：角色数据资产 NormalAttack 配置段 → 对应段 GA 实例的下发链路。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiComboDataAssetApplyTest,
	"ZC.AnbiCombo.DataAssetApply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiComboDataAssetApplyTest::RunTest(const FString& Parameters)
{
	UGA_Anbi_L2* L2Instance = NewObject<UGA_Anbi_L2>(GetTransientPackage());
	TestNotNull(TEXT("创建 GA_Anbi_L2 实例"), L2Instance);
	if (!L2Instance)
	{
		return false;
	}

	// 默认构造值
	TestEqual(TEXT("默认缓存起点比例 0"), L2Instance->BufferWindowStartRatio, 0.0f);
	TestEqual(TEXT("默认缓存终点比例 1"), L2Instance->BufferWindowEndRatio, 1.0f);
	TestTrue(TEXT("默认蒙太奇为 End_2"), L2Instance->AttackMontage.ToString().Contains(TEXT("AMT_NormalAttack_End_2")));

	// 自定义数据资产：只改第 2 段（下标 1）
	UZCCharacterDataAsset* Custom = NewObject<UZCCharacterDataAsset>();
	TestTrue(TEXT("自定义资产默认含 4 段"), Custom->NormalAttack.Segments.Num() == 4);
	if (Custom->NormalAttack.Segments.Num() == 4)
	{
		Custom->NormalAttack.Segments[1].Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Test/AMT_Test.AMT_Test")));
		Custom->NormalAttack.Segments[1].BufferWindowStartRatio = 0.42f;
		Custom->NormalAttack.Segments[1].BufferWindowEndRatio = 0.88f;
		Custom->NormalAttack.ComboTransitionBlendTime = 0.2f;
		Custom->NormalAttack.CancelBlendOutTime = 0.15f;
	}

	L2Instance->ApplyCharacterData(*Custom);

	TestTrue(TEXT("L2 缓存起点已更新为 0.42"), FMath::IsNearlyEqual(L2Instance->BufferWindowStartRatio, 0.42f, 1e-4f));
	TestTrue(TEXT("L2 缓存终点已更新为 0.88"), FMath::IsNearlyEqual(L2Instance->BufferWindowEndRatio, 0.88f, 1e-4f));
	TestTrue(TEXT("L2 衔接混合时长已更新为 0.20"), FMath::IsNearlyEqual(L2Instance->ComboTransitionBlendTime, 0.2f, 1e-4f));
	TestTrue(TEXT("L2 取消混出时长已更新为 0.15"), FMath::IsNearlyEqual(L2Instance->CancelBlendOutTime, 0.15f, 1e-4f));
	TestTrue(TEXT("L2 蒙太奇已更新为 AMT_Test"), L2Instance->AttackMontage.ToString().Contains(TEXT("AMT_Test")));
	TestTrue(TEXT("L2 下一段链保持不变（GA_Anbi_L3）"), L2Instance->NextComboAbility == UGA_Anbi_L3::StaticClass());

	// 再用默认数据覆盖：应恢复内置默认
	L2Instance->ApplyCharacterData(*GetDefault<UZCCharacterDataAsset>());
	TestEqual(TEXT("默认数据恢复缓存起点 0"), L2Instance->BufferWindowStartRatio, 0.0f);
	TestTrue(TEXT("默认数据恢复蒙太奇 End_2"), L2Instance->AttackMontage.ToString().Contains(TEXT("AMT_NormalAttack_End_2")));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
