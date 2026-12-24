// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "Animation/AnimCompositeBase.h"
#include "Animation/AnimMontage.h"
#include "GA_Anbi_NormalAttack.h"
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
 * 阶段五后重构回归：GA_Anbi_NormalAttack（单 GA 承载 L1~L4 整段连段）默认配置、标签与默认授予。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiComboDefaultsTest,
	"ZC.AnbiCombo.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiComboDefaultsTest::RunTest(const FString& Parameters)
{
	const UGA_Anbi_NormalAttack* GA = GetDefault<UGA_Anbi_NormalAttack>();
	TestNotNull(TEXT("GA_Anbi_NormalAttack CDO 存在"), GA);
	if (!GA)
	{
		return false;
	}

	// ---------- 一个 GA 内含 4 段，默认蒙太奇 End_1~End_4 ----------
	TestEqual(TEXT("默认连段 4 段"), GA->Segments.Num(), 4);
	for (int32 Index = 0; Index < GA->Segments.Num(); ++Index)
	{
		const FString Expected = FString::Printf(TEXT("AMT_NormalAttack_End_%d"), Index + 1);
		TestTrue(FString::Printf(TEXT("第 %d 段蒙太奇指向 %s"), Index + 1, *Expected),
			GA->Segments[Index].Montage.ToString().Contains(Expected));
		TestEqual(FString::Printf(TEXT("第 %d 段默认缓存窗口起点比例 0"), Index + 1),
			GA->Segments[Index].BufferWindowStartRatio, 0.0f);
		TestEqual(FString::Printf(TEXT("第 %d 段默认缓存窗口终点比例 1"), Index + 1),
			GA->Segments[Index].BufferWindowEndRatio, 1.0f);
		TestTrue(FString::Printf(TEXT("第 %d 段默认缓存输入时攻击序列倍率 1.2"), Index + 1),
			FMath::IsNearlyEqual(GA->Segments[Index].AttackPhasePlayRate, 1.2f, 1e-4f));
		TestEqual(FString::Printf(TEXT("第 %d 段默认攻击片段起始时间 0（蒙太奇开头）"), Index + 1),
			GA->Segments[Index].AttackPhaseStartTime, 0.0f);
		TestEqual(FString::Printf(TEXT("第 %d 段默认攻击片段终止时间 0（自动取第一段动画结束）"), Index + 1),
			GA->Segments[Index].AttackPhaseEndTime, 0.0f);
	}

	// ---------- 缓存窗口/混合时长（暴露给编辑器） ----------
	TestTrue(TEXT("衔接混合时长 > 0"), GA->ComboTransitionBlendTime > 0.0f);
	TestTrue(TEXT("取消混出时长 >= 0"), GA->CancelBlendOutTime >= 0.0f);

	// ---------- 标签与互斥 ----------
	const FGameplayTagContainer& AssetTags = GA->GetAssetTags();
	TestTrue(TEXT("连段 AssetTags 含 Ability.Combo.Attack"), AssetTags.HasTag(ZCGameplayTags::Ability_Combo_Attack));
	TestTrue(TEXT("连段 AssetTags 含 State.Attacking（可被闪避/弹刀/特殊技/受击取消）"),
		AssetTags.HasTag(ZCGameplayTags::State_Attacking));

	FGameplayTagContainer OwnedTags;
	TestTrue(TEXT("连段 ActivationOwnedTags 可读"),
		GetAnbiTagContainerDefault(UGA_Anbi_NormalAttack::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
	TestTrue(TEXT("连段 OwnedTags 含 State.Attacking"), OwnedTags.HasTag(ZCGameplayTags::State_Attacking));

	FGameplayTagContainer BlockedTags;
	TestTrue(TEXT("连段 ActivationBlockedTags 可读"),
		GetAnbiTagContainerDefault(UGA_Anbi_NormalAttack::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
	TestTrue(TEXT("连段被 State.Dead 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
	TestTrue(TEXT("连段被 State.ChainAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_ChainAttacking));
	TestTrue(TEXT("连段被 State.Ultimating 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Ultimating));
	TestTrue(TEXT("连段被 State.SpecialAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_SpecialAttacking));
	TestTrue(TEXT("连段被 State.AssistAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_AssistAttacking));
	TestTrue(TEXT("连段被 State.Attacking 阻挡（防重入）"), BlockedTags.HasTag(ZCGameplayTags::State_Attacking));

	// ---------- 角色数据资产：NormalAttack 默认 4 段且与 GA 类默认一致 ----------
	const UZCCharacterDataAsset* Data = GetDefault<UZCCharacterDataAsset>();
	TestNotNull(TEXT("角色数据资产 CDO 存在"), Data);
	if (Data)
	{
		TestEqual(TEXT("数据资产 NormalAttack 默认 4 段"), Data->NormalAttack.Segments.Num(), 4);
		TestEqual(TEXT("数据资产与 GA 默认段数一致"), Data->NormalAttack.Segments.Num(), GA->Segments.Num());
		for (int32 Index = 0; Index < Data->NormalAttack.Segments.Num() && Index < GA->Segments.Num(); ++Index)
		{
			TestEqual(FString::Printf(TEXT("第 %d 段数据资产蒙太奇与 GA 默认一致"), Index + 1),
				Data->NormalAttack.Segments[Index].Montage.ToString(), GA->Segments[Index].Montage.ToString());
			TestEqual(FString::Printf(TEXT("第 %d 段缓存起点一致"), Index + 1),
				Data->NormalAttack.Segments[Index].BufferWindowStartRatio, GA->Segments[Index].BufferWindowStartRatio);
			TestEqual(FString::Printf(TEXT("第 %d 段缓存终点一致"), Index + 1),
				Data->NormalAttack.Segments[Index].BufferWindowEndRatio, GA->Segments[Index].BufferWindowEndRatio);
			TestEqual(FString::Printf(TEXT("第 %d 段缓存输入攻击倍率一致"), Index + 1),
				Data->NormalAttack.Segments[Index].AttackPhasePlayRate, GA->Segments[Index].AttackPhasePlayRate);
			TestEqual(FString::Printf(TEXT("第 %d 段攻击片段起始时间一致"), Index + 1),
				Data->NormalAttack.Segments[Index].AttackPhaseStartTime, GA->Segments[Index].AttackPhaseStartTime);
			TestEqual(FString::Printf(TEXT("第 %d 段攻击片段终止时间一致"), Index + 1),
				Data->NormalAttack.Segments[Index].AttackPhaseEndTime, GA->Segments[Index].AttackPhaseEndTime);
		}
		TestEqual(TEXT("数据资产与 GA 默认衔接混合时长一致"), Data->NormalAttack.ComboTransitionBlendTime, GA->ComboTransitionBlendTime);
		TestEqual(TEXT("数据资产与 GA 默认取消混出时长一致"), Data->NormalAttack.CancelBlendOutTime, GA->CancelBlendOutTime);
	}

	// ---------- 玩家默认授予 GA_Anbi_NormalAttack（替换旧连招技能） ----------
	TestTrue(TEXT("玩家默认授予 GA_Anbi_NormalAttack"),
		AnbiDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_NormalAttack::StaticClass()));
	TestFalse(TEXT("旧连招技能不再默认授予"),
		AnbiDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UZCComboAttackAbility::StaticClass()));

	return true;
}

/**
 * 阶段五后重构回归：普攻连段缓存窗口、衔接时刻与段推进规则（纯逻辑）。
 *
 * 以 L1 攻击序列 0.70s、缓存窗口 0~1、混合 0.10s 为例：
 *   缓存窗口 = [0.00, 0.70]s；衔接时刻 = 0.70 − 0.10 = 0.60s。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiComboBufferRulesTest,
	"ZC.AnbiCombo.BufferRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiComboBufferRulesTest::RunTest(const FString& Parameters)
{
	// ---------- 段推进规则：4 段循环 0→1→2→3→0（末段缓存后回第 1 段开启新循环） ----------
	TestEqual(TEXT("第 1 段(0) 下一段为 1"), UGA_Anbi_NormalAttack::GetNextSegmentIndex(0, 4), 1);
	TestEqual(TEXT("第 2 段(1) 下一段为 2"), UGA_Anbi_NormalAttack::GetNextSegmentIndex(1, 4), 2);
	TestEqual(TEXT("第 3 段(2) 下一段为 3"), UGA_Anbi_NormalAttack::GetNextSegmentIndex(2, 4), 3);
	TestEqual(TEXT("第 4 段(3) 末段循环回第 1 段(0)"), UGA_Anbi_NormalAttack::GetNextSegmentIndex(3, 4), 0);
	TestEqual(TEXT("越界索引无下一段"), UGA_Anbi_NormalAttack::GetNextSegmentIndex(4, 4), INDEX_NONE);
	TestEqual(TEXT("负数索引无下一段"), UGA_Anbi_NormalAttack::GetNextSegmentIndex(-1, 4), INDEX_NONE);
	TestEqual(TEXT("段数为 0 时无下一段"), UGA_Anbi_NormalAttack::GetNextSegmentIndex(0, 0), INDEX_NONE);
	TestEqual(TEXT("单段配置循环回自身"), UGA_Anbi_NormalAttack::GetNextSegmentIndex(0, 1), 0);
	TestEqual(TEXT("3 段配置末段循环回 0"), UGA_Anbi_NormalAttack::GetNextSegmentIndex(2, 3), 0);

	// ---------- 攻击序列播放倍率：有缓存下一步输入按配置倍率；无输入/收招按完整比例 1.0 ----------
	TestTrue(TEXT("攻击序列 + 已缓存下一步输入 + 配置 1.25 → 1.25"),
		FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ResolveAttackPlayRate(true, 1.25f, true), 1.25f, 1e-4f));
	TestTrue(TEXT("攻击序列 + 无下一步输入 → 完整比例 1.0"),
		FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ResolveAttackPlayRate(false, 1.25f, true), 1.0f, 1e-4f));
	TestTrue(TEXT("收招序列 + 已缓存下一步输入 → 固定 1.0"),
		FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ResolveAttackPlayRate(true, 1.25f, false), 1.0f, 1e-4f));
	TestTrue(TEXT("配置倍率超上限夹到 4.0"),
		FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ResolveAttackPlayRate(true, 9.0f, true), 4.0f, 1e-4f));
	TestTrue(TEXT("配置倍率低于下限夹到 0.1"),
		FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ResolveAttackPlayRate(true, 0.0f, true), 0.1f, 1e-4f));

	// ---------- 真实时间折算：倍率变化后计时器按新倍率重排 ----------
	TestTrue(TEXT("位置 0.20s 按 1.5 倍播到 0.70s 衔接点需 0.5/1.5s"),
		FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ComputeRealTimeRemaining(0.2f, 0.7f, 1.5f), 0.5f / 1.5f, 1e-4f));
	TestTrue(TEXT("目标位置已过：剩余时间为 0"),
		FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ComputeRealTimeRemaining(0.8f, 0.7f, 1.5f), 0.0f, 1e-4f));
	TestTrue(TEXT("攻击段内按 1.2 倍播完整段：0.7/1.2 + 收招 2.27"),
		FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ComputeRealTimeToMontageEnd(0.0f, 0.7f, 2.97f, 1.2f), 0.7f / 1.2f + 2.27f, 1e-3f));
	TestTrue(TEXT("收招阶段整段剩余时间按 1.0 计算"),
		FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ComputeRealTimeToMontageEnd(1.0f, 0.7f, 2.97f, 1.2f), 1.97f, 1e-4f));

	// ---------- 移动输入忽略收招：有移动输入且未缓存下一段攻击输入 ----------
	TestTrue(TEXT("有移动输入 + 无缓存攻击 → 忽略收招"),
		UGA_Anbi_NormalAttack::ShouldSkipRecoveryByMoveInput(true, false));
	TestFalse(TEXT("有移动输入 + 已缓存攻击 → 优先衔接下一段，不忽略收招"),
		UGA_Anbi_NormalAttack::ShouldSkipRecoveryByMoveInput(true, true));
	TestFalse(TEXT("无移动输入 → 不忽略收招"),
		UGA_Anbi_NormalAttack::ShouldSkipRecoveryByMoveInput(false, false));

	// ---------- 非攻击序列（收招）判定：收招中按攻击键 → 立即切换到第 1 段 ----------
	TestFalse(TEXT("攻击序列内（0.50s / 0.70s）不属于收招"),
		UGA_Anbi_NormalAttack::IsInRecoveryPhase(0.5f, 0.7f, false));
	TestFalse(TEXT("攻击序列末端边界（0.70s）仍按攻击序列处理"),
		UGA_Anbi_NormalAttack::IsInRecoveryPhase(0.7f, 0.7f, false));
	TestTrue(TEXT("超过攻击序列时长（0.71s）属于收招"),
		UGA_Anbi_NormalAttack::IsInRecoveryPhase(0.71f, 0.7f, false));
	TestTrue(TEXT("收招阶段标记已置位（计时器略早）按收招处理"),
		UGA_Anbi_NormalAttack::IsInRecoveryPhase(0.69f, 0.7f, true));

	// ---------- 攻击片段起止时间解析：配置起始/终止；终止 0 = 自动取第一段动画结束 ----------
	const FZCComboAttackPhaseRange AutoRange = UGA_Anbi_NormalAttack::ResolveAttackPhaseRange(2.97f, 0.70f, 0.0f, 0.0f);
	TestTrue(TEXT("默认起止：起点 0"), FMath::IsNearlyEqual(AutoRange.StartTime, 0.0f, 1e-4f));
	TestTrue(TEXT("默认起止：终点自动取第一段动画结束 0.70s"), FMath::IsNearlyEqual(AutoRange.EndTime, 0.70f, 1e-4f));
	TestTrue(TEXT("默认起止：有效时长 0.70s"), FMath::IsNearlyEqual(AutoRange.Duration, 0.70f, 1e-4f));

	const FZCComboAttackPhaseRange Trimmed = UGA_Anbi_NormalAttack::ResolveAttackPhaseRange(2.97f, 0.70f, 0.20f, 0.90f);
	TestTrue(TEXT("配置起止：起点 0.20s"), FMath::IsNearlyEqual(Trimmed.StartTime, 0.20f, 1e-4f));
	TestTrue(TEXT("配置起止：终点 0.90s"), FMath::IsNearlyEqual(Trimmed.EndTime, 0.90f, 1e-4f));
	TestTrue(TEXT("配置起止：有效时长 0.70s"), FMath::IsNearlyEqual(Trimmed.Duration, 0.70f, 1e-4f));

	const FZCComboAttackPhaseRange LateStartAutoEnd = UGA_Anbi_NormalAttack::ResolveAttackPhaseRange(2.97f, 0.70f, 0.30f, 0.0f);
	TestTrue(TEXT("只配起点 + 终止自动：起点 0.30s"), FMath::IsNearlyEqual(LateStartAutoEnd.StartTime, 0.30f, 1e-4f));
	TestTrue(TEXT("只配起点 + 终止自动：终点 0.70s"), FMath::IsNearlyEqual(LateStartAutoEnd.EndTime, 0.70f, 1e-4f));
	TestTrue(TEXT("只配起点 + 终止自动：有效时长 0.40s"), FMath::IsNearlyEqual(LateStartAutoEnd.Duration, 0.40f, 1e-4f));

	const FZCComboAttackPhaseRange ClampEnd = UGA_Anbi_NormalAttack::ResolveAttackPhaseRange(2.97f, 0.70f, 0.0f, 9.0f);
	TestTrue(TEXT("终止超过蒙太奇总长：夹到 2.97s"), FMath::IsNearlyEqual(ClampEnd.EndTime, 2.97f, 1e-4f));

	const FZCComboAttackPhaseRange Fallback = UGA_Anbi_NormalAttack::ResolveAttackPhaseRange(2.97f, 0.70f, 0.80f, 0.0f);
	TestTrue(TEXT("起点越过自动终点（非法区间）：回退为播完剩余整段 [0.80, 2.97]"),
		FMath::IsNearlyEqual(Fallback.StartTime, 0.80f, 1e-4f) && FMath::IsNearlyEqual(Fallback.EndTime, 2.97f, 1e-4f));
	const FZCComboAttackPhaseRange FallbackClamped = UGA_Anbi_NormalAttack::ResolveAttackPhaseRange(2.97f, 0.70f, 9.0f, 0.0f);
	TestTrue(TEXT("起点超总长且退化：回退整段 [0, 2.97]"),
		FMath::IsNearlyEqual(FallbackClamped.StartTime, 0.0f, 1e-4f) && FMath::IsNearlyEqual(FallbackClamped.EndTime, 2.97f, 1e-4f));

	// 带起始偏移的缓存窗口/衔接点：Start=0.20、时长 0.70、窗口 0~1、混合 0.10
	const FZCComboBufferTiming OffsetTiming = UGA_Anbi_NormalAttack::ComputeBufferTiming(0.70f, 0.0f, 1.0f, 0.10f, 0.20f);
	TestTrue(TEXT("偏移时间轴：起始时间 0.20"), FMath::IsNearlyEqual(OffsetTiming.AttackPhaseStartTime, 0.20f, 1e-4f));
	TestTrue(TEXT("偏移时间轴：有效时长 0.70"), FMath::IsNearlyEqual(OffsetTiming.AttackPhaseDuration, 0.70f, 1e-4f));
	TestTrue(TEXT("偏移时间轴：缓存起点 = 0.20"), FMath::IsNearlyEqual(OffsetTiming.BufferStartTime, 0.20f, 1e-4f));
	TestTrue(TEXT("偏移时间轴：缓存终点 = 0.90"), FMath::IsNearlyEqual(OffsetTiming.BufferEndTime, 0.90f, 1e-4f));
	TestTrue(TEXT("偏移时间轴：衔接点 = 0.80"), FMath::IsNearlyEqual(OffsetTiming.TransitionTime, 0.80f, 1e-4f));
	TestTrue(TEXT("偏移时间轴：窗口内 0.55s 有效"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.55f, OffsetTiming));
	TestFalse(TEXT("偏移时间轴：起点前 0.10s 无效"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.10f, OffsetTiming));

	// 带终止偏移的收招判定与真实时间折算（攻击片段 0.50~1.00，蒙太奇 3.00）
	TestFalse(TEXT("终止 1.00s 前（0.90s）未进入收招"), UGA_Anbi_NormalAttack::IsInRecoveryPhase(0.90f, 1.00f, false));
	TestTrue(TEXT("超过终止 1.00s（1.01s）进入收招"), UGA_Anbi_NormalAttack::IsInRecoveryPhase(1.01f, 1.00f, false));
	TestTrue(TEXT("终止偏移整段剩余时间：(1.0-0.5)/1.5 + 收招 2.0"),
		FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ComputeRealTimeToMontageEnd(0.5f, 1.0f, 3.0f, 1.5f), 0.5f / 1.5f + 2.0f, 1e-4f));

	// ---------- 默认窗口 0~1：整个攻击序列都可缓存 ----------
	const FZCComboBufferTiming FullWindow = UGA_Anbi_NormalAttack::ComputeBufferTiming(0.7f, 0.0f, 1.0f, 0.1f);
	TestTrue(TEXT("攻击段时长 0.70s"), FMath::IsNearlyEqual(FullWindow.AttackPhaseDuration, 0.7f, 1e-4f));
	TestTrue(TEXT("缓存起点 0.00s"), FMath::IsNearlyEqual(FullWindow.BufferStartTime, 0.0f, 1e-4f));
	TestTrue(TEXT("缓存终点 = 攻击段末尾 0.70s"), FMath::IsNearlyEqual(FullWindow.BufferEndTime, 0.7f, 1e-4f));
	TestTrue(TEXT("衔接时刻 = 攻击段末尾 − 混合 = 0.60s"), FMath::IsNearlyEqual(FullWindow.TransitionTime, 0.6f, 1e-4f));

	TestTrue(TEXT("位置 0.00s 在窗口内"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.0f, FullWindow));
	TestTrue(TEXT("位置 0.35s 在窗口内"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.35f, FullWindow));
	TestTrue(TEXT("位置 0.60s（衔接点）在窗口内"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.6f, FullWindow));
	TestTrue(TEXT("位置 0.70s（攻击段末尾）在窗口内"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.7f, FullWindow));
	TestFalse(TEXT("位置 0.71s（已进入收招）不在窗口内"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.71f, FullWindow));
	TestFalse(TEXT("位置负数不在窗口内"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(-0.01f, FullWindow));

	// ---------- 收窄窗口 0.2~0.8（攻击段 1.0s） ----------
	const FZCComboBufferTiming Narrow = UGA_Anbi_NormalAttack::ComputeBufferTiming(1.0f, 0.2f, 0.8f, 0.15f);
	TestTrue(TEXT("收窄窗口起点 0.20s"), FMath::IsNearlyEqual(Narrow.BufferStartTime, 0.2f, 1e-4f));
	TestTrue(TEXT("收窄窗口终点 0.80s"), FMath::IsNearlyEqual(Narrow.BufferEndTime, 0.8f, 1e-4f));
	TestTrue(TEXT("衔接时刻 0.85s"), FMath::IsNearlyEqual(Narrow.TransitionTime, 0.85f, 1e-4f));
	TestFalse(TEXT("收窄窗口：0.10s 过早"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.1f, Narrow));
	TestTrue(TEXT("收窄窗口：0.20s 边界有效"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.2f, Narrow));
	TestTrue(TEXT("收窄窗口：0.80s 边界有效"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.8f, Narrow));
	TestFalse(TEXT("收窄窗口：0.81s 过晚"), UGA_Anbi_NormalAttack::IsPositionInBufferWindow(0.81f, Narrow));

	// ---------- 比例归一化：写反自动交换 / 超界夹取 ----------
	const FZCComboBufferTiming Swapped = UGA_Anbi_NormalAttack::ComputeBufferTiming(1.0f, 0.8f, 0.2f, 0.1f);
	TestTrue(TEXT("起止写反：起点归一为 0.20s"), FMath::IsNearlyEqual(Swapped.BufferStartTime, 0.2f, 1e-4f));
	TestTrue(TEXT("起止写反：终点归一为 0.80s"), FMath::IsNearlyEqual(Swapped.BufferEndTime, 0.8f, 1e-4f));

	const FZCComboBufferTiming Clamped = UGA_Anbi_NormalAttack::ComputeBufferTiming(1.0f, -1.0f, 2.0f, 0.1f);
	TestTrue(TEXT("比例夹到 [0,1]：起点 0"), FMath::IsNearlyEqual(Clamped.BufferStartTime, 0.0f, 1e-4f));
	TestTrue(TEXT("比例夹到 [0,1]：终点 = 攻击段长"), FMath::IsNearlyEqual(Clamped.BufferEndTime, 1.0f, 1e-4f));

	// ---------- 混合时长大于攻击段：衔接时刻夹到 0 ----------
	const FZCComboBufferTiming ShortAttack = UGA_Anbi_NormalAttack::ComputeBufferTiming(0.05f, 0.0f, 1.0f, 0.2f);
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

	const float AttackPhase = UGA_Anbi_NormalAttack::ComputeAttackPhaseDuration(SyntheticMontage);
	TestTrue(TEXT("攻击序列时长只取第一段动画（0.70s），不把收招段算进去"),
		FMath::IsNearlyEqual(AttackPhase, 0.7f, 1e-4f));
	TestTrue(TEXT("空蒙太奇返回 0"), FMath::IsNearlyEqual(UGA_Anbi_NormalAttack::ComputeAttackPhaseDuration(nullptr), 0.0f, 1e-4f));

	return true;
}

/**
 * 阶段五后重构回归：角色数据资产 NormalAttack 配置段 → GA_Anbi_NormalAttack 实例的下发链路。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiComboDataAssetApplyTest,
	"ZC.AnbiCombo.DataAssetApply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiComboDataAssetApplyTest::RunTest(const FString& Parameters)
{
	UGA_Anbi_NormalAttack* Instance = NewObject<UGA_Anbi_NormalAttack>(GetTransientPackage());
	TestNotNull(TEXT("创建 GA_Anbi_NormalAttack 实例"), Instance);
	if (!Instance)
	{
		return false;
	}

	// 默认构造值
	TestEqual(TEXT("默认 4 段"), Instance->Segments.Num(), 4);
	TestEqual(TEXT("默认第 1 段缓存起点 0"), Instance->Segments[0].BufferWindowStartRatio, 0.0f);
	TestEqual(TEXT("默认第 1 段缓存终点 1"), Instance->Segments[0].BufferWindowEndRatio, 1.0f);
	TestTrue(TEXT("默认第 1 段缓存输入攻击倍率 1.2"), FMath::IsNearlyEqual(Instance->Segments[0].AttackPhasePlayRate, 1.2f, 1e-4f));
	TestTrue(TEXT("默认第 2 段蒙太奇为 End_2"), Instance->Segments[1].Montage.ToString().Contains(TEXT("AMT_NormalAttack_End_2")));
	TestEqual(TEXT("默认段序号未激活为 INDEX_NONE"), Instance->GetCurrentSegmentIndex(), INDEX_NONE);
	TestEqual(TEXT("默认段数为 4"), Instance->GetSegmentCount(), 4);

	// 自定义数据资产：改第 2 段（下标 1）的蒙太奇与缓存窗口，以及全局混合时长
	UZCCharacterDataAsset* Custom = NewObject<UZCCharacterDataAsset>();
	TestTrue(TEXT("自定义资产默认含 4 段"), Custom->NormalAttack.Segments.Num() == 4);
	if (Custom->NormalAttack.Segments.Num() == 4)
	{
		Custom->NormalAttack.Segments[1].Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Test/AMT_Test.AMT_Test")));
		Custom->NormalAttack.Segments[1].BufferWindowStartRatio = 0.42f;
		Custom->NormalAttack.Segments[1].BufferWindowEndRatio = 0.88f;
		Custom->NormalAttack.Segments[1].AttackPhasePlayRate = 1.35f;
		Custom->NormalAttack.Segments[1].AttackPhaseStartTime = 0.15f;
		Custom->NormalAttack.Segments[1].AttackPhaseEndTime = 0.68f;
		Custom->NormalAttack.ComboTransitionBlendTime = 0.2f;
		Custom->NormalAttack.CancelBlendOutTime = 0.15f;
	}

	Instance->ApplyCharacterData(*Custom);

	TestTrue(TEXT("第 2 段蒙太奇已更新为 AMT_Test"), Instance->Segments[1].Montage.ToString().Contains(TEXT("AMT_Test")));
	TestTrue(TEXT("第 2 段缓存起点已更新为 0.42"), FMath::IsNearlyEqual(Instance->Segments[1].BufferWindowStartRatio, 0.42f, 1e-4f));
	TestTrue(TEXT("第 2 段缓存终点已更新为 0.88"), FMath::IsNearlyEqual(Instance->Segments[1].BufferWindowEndRatio, 0.88f, 1e-4f));
	TestTrue(TEXT("第 2 段缓存输入攻击倍率已更新为 1.35"), FMath::IsNearlyEqual(Instance->Segments[1].AttackPhasePlayRate, 1.35f, 1e-4f));
	TestTrue(TEXT("第 2 段攻击片段起始时间已更新为 0.15"), FMath::IsNearlyEqual(Instance->Segments[1].AttackPhaseStartTime, 0.15f, 1e-4f));
	TestTrue(TEXT("第 2 段攻击片段终止时间已更新为 0.68"), FMath::IsNearlyEqual(Instance->Segments[1].AttackPhaseEndTime, 0.68f, 1e-4f));
	TestTrue(TEXT("衔接混合时长已更新为 0.20"), FMath::IsNearlyEqual(Instance->ComboTransitionBlendTime, 0.2f, 1e-4f));
	TestTrue(TEXT("取消混出时长已更新为 0.15"), FMath::IsNearlyEqual(Instance->CancelBlendOutTime, 0.15f, 1e-4f));
	TestTrue(TEXT("第 3 段蒙太奇保持默认 End_3"), Instance->Segments[2].Montage.ToString().Contains(TEXT("AMT_NormalAttack_End_3")));

	// 再用默认数据覆盖：应恢复内置默认
	Instance->ApplyCharacterData(*GetDefault<UZCCharacterDataAsset>());
	TestEqual(TEXT("默认数据恢复第 2 段缓存起点 0"), Instance->Segments[1].BufferWindowStartRatio, 0.0f);
	TestTrue(TEXT("默认数据恢复第 2 段缓存输入攻击倍率 1.2"), FMath::IsNearlyEqual(Instance->Segments[1].AttackPhasePlayRate, 1.2f, 1e-4f));
	TestEqual(TEXT("默认数据恢复第 2 段攻击片段起始时间 0"), Instance->Segments[1].AttackPhaseStartTime, 0.0f);
	TestEqual(TEXT("默认数据恢复第 2 段攻击片段终止时间 0（自动）"), Instance->Segments[1].AttackPhaseEndTime, 0.0f);
	TestTrue(TEXT("默认数据恢复第 2 段蒙太奇 End_2"), Instance->Segments[1].Montage.ToString().Contains(TEXT("AMT_NormalAttack_End_2")));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
