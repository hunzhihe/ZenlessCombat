// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "ZCAttributeSet.h"
#include "ZCComboDataAsset.h"
#include "ZCComboRuntime.h"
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

	// 阶段四/五地基属性：失衡强度与资源
	TestEqual(TEXT("初始失衡强度 10"), AttributeSet->GetImpact(), 10.0f);
	TestEqual(TEXT("初始能量 0"), AttributeSet->GetEnergy(), 0.0f);
	TestEqual(TEXT("能量上限 100"), AttributeSet->GetMaxEnergy(), 100.0f);
	TestEqual(TEXT("初始喧响值 0"), AttributeSet->GetDecibel(), 0.0f);
	TestEqual(TEXT("喧响值上限 3000"), AttributeSet->GetMaxDecibel(), 3000.0f);
	TestEqual(TEXT("初始支援点数 0"), AttributeSet->GetSupportPoints(), 0.0f);
	TestEqual(TEXT("支援点数上限 6（队伍共享，参考 CodeZ/ZZZ）"), AttributeSet->GetMaxSupportPoints(), 6.0f);

	// 阶段四失衡属性
	TestEqual(TEXT("初始失衡值 0"), AttributeSet->GetDaze(), 0.0f);
	TestEqual(TEXT("失衡阈值默认 100"), AttributeSet->GetMaxDaze(), 100.0f);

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
	// 新公式（参考 CodeZ）：Attack × F / (F + Defense)，F = 50 默认
	// 攻击 10 防御 4：10 × 50 / 54 ≈ 9.259259
	TestTrue(TEXT("攻击 10 防御 4 ≈ 9.259"),
		FMath::IsNearlyEqual(UZCCombatComponent::ComputeDamage(10.0f, 4.0f), 10.0f * 50.0f / 54.0f, 0.001f));

	// 攻击 3 防御 10：3 × 50 / 60 = 2.5
	TestTrue(TEXT("攻击 3 防御 10 = 2.5"),
		FMath::IsNearlyEqual(UZCCombatComponent::ComputeDamage(3.0f, 10.0f), 2.5f, 0.001f));

	// 攻防相等：5 × 50 / 55 ≈ 4.545
	TestTrue(TEXT("攻击 5 防御 5 ≈ 4.545"),
		FMath::IsNearlyEqual(UZCCombatComponent::ComputeDamage(5.0f, 5.0f), 5.0f * 50.0f / 55.0f, 0.001f));

	// 边界：防御 0 吃满攻击；攻击 0 伤害 0；防御越高伤害越低但永不为负
	TestEqual(TEXT("防御 0 吃满攻击"), UZCCombatComponent::ComputeDamage(10.0f, 0.0f), 10.0f);
	TestEqual(TEXT("攻击 0 伤害为 0"), UZCCombatComponent::ComputeDamage(0.0f, 5.0f), 0.0f);
	TestTrue(TEXT("高防伤害低于低防"),
		UZCCombatComponent::ComputeDamage(100.0f, 100.0f) < UZCCombatComponent::ComputeDamage(100.0f, 10.0f));
	TestTrue(TEXT("高防伤害始终为正"),
		UZCCombatComponent::ComputeDamage(100.0f, 100000.0f) > 0.0f);

	// 防御因子可配：F=10、攻 10 防 10 → 10×10/20 = 5
	TestTrue(TEXT("自定义防御因子 F=10"),
		FMath::IsNearlyEqual(UZCCombatComponent::ComputeDamage(10.0f, 10.0f, 10.0f), 5.0f, 0.001f));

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

/**
 * 阶段二回归测试：默认连招数据（归一化比例模型）。
 *
 * 守住四条约定：
 *   1. 四段，与 AMT_NormalAttack 的 Attack1~Attack4 对齐
 *   2. 比例都在合法区间内
 *   3. 窗口开始不早于命中、窗口结束不早于窗口开始
 *   4. 倍率逐段递增
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboDefaultDataTest,
	"ZC.Combo.DefaultData",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboDefaultDataTest::RunTest(const FString& Parameters)
{
	const TArray<FZCComboSegment> Segments = UZCComboDataAsset::MakeDefaultCombo();

	TestEqual(TEXT("默认连招为四段（与 AMT_NormalAttack 的 Attack1~4 对齐）"), Segments.Num(), 4);

	float PreviousMultiplier = 0.0f;
	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		const FZCComboSegment& Segment = Segments[Index];

		TestTrue(FString::Printf(TEXT("第 %d 段播放比例在 (0.1, 1] 内"), Index + 1),
			Segment.PlayRatio >= 0.1f && Segment.PlayRatio <= 1.0f);

		TestTrue(FString::Printf(TEXT("第 %d 段命中比例在 [0, 1] 内"), Index + 1),
			Segment.HitRatio >= 0.0f && Segment.HitRatio <= 1.0f);

		TestTrue(FString::Printf(TEXT("第 %d 段窗口开始不早于命中"), Index + 1),
			Segment.GetEffectiveWindowStartRatio() >= Segment.HitRatio);

		TestTrue(FString::Printf(TEXT("第 %d 段窗口结束不早于窗口开始"), Index + 1),
			Segment.GetEffectiveWindowEndRatio() >= Segment.GetEffectiveWindowStartRatio());

		TestTrue(FString::Printf(TEXT("第 %d 段兜底时长为正"), Index + 1), Segment.FallbackDuration > 0.0f);

		TestTrue(FString::Printf(TEXT("第 %d 段倍率高于前一段"), Index + 1),
			Segment.DamageMultiplier > PreviousMultiplier);

		PreviousMultiplier = Segment.DamageMultiplier;
	}

	return true;
}

/**
 * 阶段二回归测试：取消后摇模式下的输入缓存。
 * 判定点 = 命中比例 × 兜底时长（0.30 × 0.60 = 0.18s），窗口从 0.35 × 0.60 = 0.21s 开始。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboInputBufferTest,
	"ZC.Combo.InputBuffer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboInputBufferTest::RunTest(const FString& Parameters)
{
	FZCComboRuntime Runtime;
	TestTrue(TEXT("连招可以起手"), Runtime.Start(UZCComboDataAsset::MakeDefaultCombo(), EZCComboChainMode::CancelWindow));
	TestEqual(TEXT("起手落在第 1 段"), Runtime.GetCurrentSegmentIndex(), 0);

	// 前摇早期按攻击键：此时窗口未开，输入应被缓存
	Runtime.Tick(0.05f);
	TestTrue(TEXT("窗口前的输入被接受"), Runtime.NotifyAttackInput());
	TestTrue(TEXT("输入进入缓存"), Runtime.HasBufferedInput());
	TestEqual(TEXT("仍在第 1 段"), Runtime.GetCurrentSegmentIndex(), 0);

	// 推进到窗口打开：应触发第 1 段判定并衔接第 2 段
	const FZCComboTickEvents Events = Runtime.Tick(0.20f);
	TestTrue(TEXT("第 1 段判定生效"), Events.bHitTriggered);
	TestEqual(TEXT("判定的段索引为 0"), Events.HitSegmentIndex, 0);
	TestTrue(TEXT("衔接到第 2 段"), Events.bSegmentStarted);
	TestEqual(TEXT("当前段为第 2 段"), Runtime.GetCurrentSegmentIndex(), 1);
	TestFalse(TEXT("缓存已被消费"), Runtime.HasBufferedInput());

	return true;
}

/**
 * 阶段二回归测试：无输入时连招会自己结束。
 * 防止"窗口过了还停在 Attacking 状态"这种卡死。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboAutoEndTest,
	"ZC.Combo.AutoEnd",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboAutoEndTest::RunTest(const FString& Parameters)
{
	FZCComboRuntime Runtime;
	Runtime.Start(UZCComboDataAsset::MakeDefaultCombo(), EZCComboChainMode::CancelWindow);

	// 直接推进到远超第一段窗口结束时刻
	const FZCComboTickEvents Events = Runtime.Tick(1.0f);

	TestTrue(TEXT("第 1 段判定生效"), Events.bHitTriggered);
	TestTrue(TEXT("连招结束"), Events.bComboEnded);
	TestFalse(TEXT("状态机回到空闲"), Runtime.IsActive());
	TestEqual(TEXT("段索引已清空"), Runtime.GetCurrentSegmentIndex(), INDEX_NONE);

	return true;
}

/**
 * 阶段二回归测试：排队模式下逐段打满，最后一段后不再循环。
 * 每段的兜底时长不同，因此逐段读取 FallbackDuration 推进。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboSegmentCapTest,
	"ZC.Combo.SegmentCap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboSegmentCapTest::RunTest(const FString& Parameters)
{
	const TArray<FZCComboSegment> Segments = UZCComboDataAsset::MakeDefaultCombo();

	FZCComboRuntime Runtime;
	Runtime.Start(Segments, EZCComboChainMode::QueueAtEnd);

	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		TestEqual(FString::Printf(TEXT("第 %d 段索引正确"), Index + 1), Runtime.GetCurrentSegmentIndex(), Index);

		// 排入下一招（排队模式整段都接受预输入）
		TestTrue(FString::Printf(TEXT("第 %d 段输入被接受"), Index + 1), Runtime.NotifyAttackInput());

		// 推进越过段末
		const FZCComboTickEvents StepEvents = Runtime.Tick(Segments[Index].FallbackDuration + 0.01f);
		TestTrue(FString::Printf(TEXT("第 %d 段判定已生效"), Index + 1), StepEvents.bHitTriggered);

		if (Index < Segments.Num() - 1)
		{
			TestTrue(FString::Printf(TEXT("第 %d 段衔接到下一段"), Index + 1), StepEvents.bSegmentStarted);
			TestTrue(TEXT("连招仍在进行"), Runtime.IsActive());
		}
		else
		{
			TestTrue(TEXT("最后一段后连招结束"), StepEvents.bComboEnded);
			TestFalse(TEXT("最后一段后不再保持激活"), Runtime.IsActive());
		}
	}

	return true;
}

/**
 * 阶段二回归测试：排队衔接（QueueAtEnd）。
 *
 * 按早了不会提前切段；到段末才消费缓存自动接下一段。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboQueueChainTest,
	"ZC.Combo.QueueChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboQueueChainTest::RunTest(const FString& Parameters)
{
	FZCComboRuntime Runtime;
	const bool bStarted = Runtime.Start(UZCComboDataAsset::MakeDefaultCombo(), EZCComboChainMode::QueueAtEnd);
	TestTrue(TEXT("排队模式可以起手"), bStarted);
	TestEqual(TEXT("衔接方式为排队"),
		static_cast<int32>(Runtime.GetChainMode()), static_cast<int32>(EZCComboChainMode::QueueAtEnd));

	// 起手后立刻按键：应当被缓存
	Runtime.Tick(0.02f);
	TestTrue(TEXT("早期输入被接受"), Runtime.NotifyAttackInput());
	TestTrue(TEXT("输入进入缓存"), Runtime.HasBufferedInput());

	// 判定已发生但还没到段末：不允许提前切段
	const FZCComboTickEvents MidEvents = Runtime.Tick(0.40f);
	TestTrue(TEXT("第 1 段判定已生效"), MidEvents.bHitTriggered);
	TestFalse(TEXT("未到段末不衔接"), MidEvents.bSegmentStarted);
	TestEqual(TEXT("仍停在第 1 段"), Runtime.GetCurrentSegmentIndex(), 0);

	// 越过段末：自动接上第 2 段
	const FZCComboTickEvents EndEvents = Runtime.Tick(0.20f);
	TestTrue(TEXT("段末自动衔接第 2 段"), EndEvents.bSegmentStarted);
	TestEqual(TEXT("当前段为第 2 段"), Runtime.GetCurrentSegmentIndex(), 1);
	TestFalse(TEXT("缓存已被消费"), Runtime.HasBufferedInput());

	// 没有输入时，第 2 段播完应自动收招
	const FZCComboTickEvents IdleEvents = Runtime.Tick(1.0f);
	TestTrue(TEXT("无输入时第 2 段结束"), IdleEvents.bComboEnded);
	TestFalse(TEXT("连招已结束"), Runtime.IsActive());

	return true;
}

/**
 * 阶段二回归测试：外部设定段时长（动画长度 × 播放比例的基础）。
 *
 * 验证：设定后段时长立刻改变；命中时刻按比例落在新时长上；
 * 非法值被忽略；换段后自动清空、回落到兜底时长。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboDurationOverrideTest,
	"ZC.Combo.DurationOverride",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboDurationOverrideTest::RunTest(const FString& Parameters)
{
	const TArray<FZCComboSegment> Segments = UZCComboDataAsset::MakeDefaultCombo();

	FZCComboRuntime Runtime;
	Runtime.Start(Segments, EZCComboChainMode::QueueAtEnd);

	// 未设定时用兜底时长
	TestEqual(TEXT("默认使用兜底时长"), Runtime.GetCurrentSegmentDuration(), Segments[0].FallbackDuration);
	TestFalse(TEXT("未使用外部时长"), Runtime.HasExternalDuration());

	// 模拟"动画 0.70s × 播放比例 0.75 = 0.525s"
	const float DerivedDuration = 0.70f * Segments[0].PlayRatio;
	Runtime.SetCurrentSegmentDuration(DerivedDuration);
	TestTrue(TEXT("段时长跟随外部设定"),
		FMath::IsNearlyEqual(Runtime.GetCurrentSegmentDuration(), DerivedDuration));

	// 命中时刻 = 命中比例 × 新时长
	const float HitTime = Segments[0].HitRatio * DerivedDuration;
	Runtime.Tick(FMath::Max(HitTime - 0.02f, 0.0f));
	TestFalse(TEXT("命中时刻之前不判定"), Runtime.GetPhase() == EZCComboPhase::Recovery);

	const FZCComboTickEvents HitEvents = Runtime.Tick(0.05f);
	TestTrue(TEXT("越过命中时刻后判定生效"), HitEvents.bHitTriggered);

	// 非法值应被忽略，不改变已有设定
	Runtime.SetCurrentSegmentDuration(0.0f);
	TestTrue(TEXT("非法时长被忽略"),
		FMath::IsNearlyEqual(Runtime.GetCurrentSegmentDuration(), DerivedDuration));

	return true;
}

/**
 * 阶段二回归测试：判定窗口（逐帧武器轨迹的时间范围）。
 *
 * 判定从 HitRatio 开始、到 TraceEndRatio 结束；这段区间内组件每帧扫掠，
 * 窗口外不应再产生命中。兜底段时长 0.60s 时：0.18s 开窗、0.27s 关窗。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboTraceWindowTest,
	"ZC.Combo.TraceWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboTraceWindowTest::RunTest(const FString& Parameters)
{
	const TArray<FZCComboSegment> Segments = UZCComboDataAsset::MakeDefaultCombo();

	FZCComboRuntime Runtime;
	Runtime.Start(Segments, EZCComboChainMode::QueueAtEnd);

	TestFalse(TEXT("起手阶段没有判定窗口"), Runtime.IsTraceWindowOpen());

	// 0.10s：仍在命中时刻之前
	Runtime.Tick(0.10f);
	TestFalse(TEXT("命中之前不判定"), Runtime.IsTraceWindowOpen());

	// 0.25s：已越过命中时刻（0.18s），窗口应打开
	Runtime.Tick(0.15f);
	TestTrue(TEXT("命中后判定窗口打开"), Runtime.IsTraceWindowOpen());

	// 0.35s：已超过窗口结束（0.27s），窗口应关闭
	Runtime.Tick(0.10f);
	TestFalse(TEXT("窗口结束后不再判定"), Runtime.IsTraceWindowOpen());

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
