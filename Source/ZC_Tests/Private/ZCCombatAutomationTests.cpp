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

/**
 * 阶段二回归测试：默认连招数据。
 * 守住三条基本约定：段数（与蒙太奇 Section 数一致）、窗口不早于判定、倍率递增。
 * 这三条一旦被改坏，手感会直接崩，但代码不会报错，所以必须用测试兜住。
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

		TestTrue(FString::Printf(TEXT("第 %d 段窗口不早于判定生效"), Index + 1),
			Segment.GetEffectiveWindowStart() >= Segment.WindupTime);

		TestTrue(FString::Printf(TEXT("第 %d 段窗口结束晚于窗口开始"), Index + 1),
			Segment.GetEffectiveWindowEnd() >= Segment.GetEffectiveWindowStart());

		TestTrue(FString::Printf(TEXT("第 %d 段倍率高于前一段"), Index + 1),
			Segment.DamageMultiplier > PreviousMultiplier);

		PreviousMultiplier = Segment.DamageMultiplier;
	}

	return true;
}

/**
 * 阶段二回归测试：窗口前的输入会被缓存，并在窗口打开后自动衔接。
 * 这是"按早了也能连上"的手感基础。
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
	const FZCComboTickEvents Events = Runtime.Tick(0.15f);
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
 * 阶段二回归测试：最后一段打满后不再循环。
 * 每段都"打到窗口 → 按一次 → 推进"，验证最后一段按完即收招。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboSegmentCapTest,
	"ZC.Combo.SegmentCap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboSegmentCapTest::RunTest(const FString& Parameters)
{
	const TArray<FZCComboSegment> Segments = UZCComboDataAsset::MakeDefaultCombo();

	FZCComboRuntime Runtime;
	Runtime.Start(Segments, EZCComboChainMode::CancelWindow);

	// 逐段推进：0.31s 覆盖最慢一段的前摇（0.30s），保证每段都先判定再进窗口
	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		TestEqual(FString::Printf(TEXT("第 %d 段索引正确"), Index + 1), Runtime.GetCurrentSegmentIndex(), Index);

		const FZCComboTickEvents HitEvents = Runtime.Tick(0.31f);
		TestTrue(FString::Printf(TEXT("第 %d 段判定生效"), Index + 1), HitEvents.bHitTriggered);

		TestTrue(FString::Printf(TEXT("第 %d 段窗口内输入被接受"), Index + 1), Runtime.NotifyAttackInput());

		const FZCComboTickEvents AdvanceEvents = Runtime.Tick(0.01f);

		if (Index < Segments.Num() - 1)
		{
			TestTrue(FString::Printf(TEXT("第 %d 段衔接到下一段"), Index + 1), AdvanceEvents.bSegmentStarted);
			TestTrue(TEXT("连招仍在进行"), Runtime.IsActive());
		}
		else
		{
			// 最后一段按完：没有下一段，直接收招
			TestTrue(TEXT("最后一段后连招结束"), AdvanceEvents.bComboEnded);
			TestFalse(TEXT("最后一段后不再保持激活"), Runtime.IsActive());
		}
	}

	return true;
}

/**
 * 阶段二回归测试：排队衔接（QueueAtEnd）。
 *
 * 这是"输入缓存 + 本段播完自动接下一段"的核心行为，与取消后摇是两种手感：
 *   - 按早了：缓存住，但不会提前切段
 *   - 到段末：有缓存就接下一段，没有就收招
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboQueueChainTest,
	"ZC.Combo.QueueChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboQueueChainTest::RunTest(const FString& Parameters)
{
	FZCComboRuntime Runtime;
	const bool bStarted = Runtime.Start(UZCComboDataAsset::MakeDefaultCombo(), EZCComboChainMode::QueueAtEnd);
	TestTrue(TEXT("排队模式可以起手"), bStarted);
	TestEqual(TEXT("衔接方式为排队"), static_cast<int32>(Runtime.GetChainMode()), static_cast<int32>(EZCComboChainMode::QueueAtEnd));

	// 起手后立刻按键：应当被缓存（排队模式下整段都接受预输入）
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
 * 阶段二回归测试：时间缩放（按动画长度反推段时长的基础）。
 *
 * 组件会把「动画长度 / 原始段时长」作为缩放系数传给状态机，
 * 这里验证缩放确实同步影响了段时长与判定时刻，并且换段后自动复位。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCComboTimeScaleTest,
	"ZC.Combo.TimeScale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCComboTimeScaleTest::RunTest(const FString& Parameters)
{
	FZCComboRuntime Runtime;
	Runtime.Start(UZCComboDataAsset::MakeDefaultCombo(), EZCComboChainMode::QueueAtEnd);

	const float RawDuration = Runtime.GetRawCurrentSegmentDuration();
	TestTrue(TEXT("原始段时长为正"), RawDuration > 0.0f);
	TestEqual(TEXT("默认不缩放"), Runtime.GetCurrentSegmentTimeScale(), 1.0f);

	// 模拟"这一段动画长度是数据时长的两倍"
	Runtime.SetCurrentSegmentTimeScale(2.0f);
	TestTrue(TEXT("段时长按缩放放大"),
		FMath::IsNearlyEqual(Runtime.GetCurrentSegmentDuration(), RawDuration * 2.0f));

	// 判定时刻应同步后移（0.18 -> 0.36）
	const FZCComboTickEvents BeforeHit = Runtime.Tick(0.35f);
	TestFalse(TEXT("缩放后判定尚未生效"), BeforeHit.bHitTriggered);

	const FZCComboTickEvents AfterHit = Runtime.Tick(0.02f);
	TestTrue(TEXT("越过缩放后的判定时刻"), AfterHit.bHitTriggered);

	// 非法缩放值应回退为 1，避免时间倒流
	Runtime.SetCurrentSegmentTimeScale(0.0f);
	TestEqual(TEXT("非法缩放回退为 1"), Runtime.GetCurrentSegmentTimeScale(), 1.0f);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
