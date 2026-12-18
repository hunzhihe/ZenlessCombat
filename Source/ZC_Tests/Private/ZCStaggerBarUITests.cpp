// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "ZCCombatUISettings.h"
#include "ZCStaggerBarWidget.h"
#include "ZCStaggerBarWidgetComponent.h"
#include "ZCStaggerViewTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * 阶段四回归测试：失衡条视图数据（纯逻辑）。
 *
 * 锁住 ZCMakeStaggerBarViewData / ZCComputeStaggerRatio 的规则：
 *   - 失衡值夹在 [0, MaxDaze]，比例 0~1
 *   - 显示条件 = 可失衡 && 未死亡 && (失衡中 || 失衡值 > 0)
 *   - 失衡倒计时比例仅失衡中有效
 *   - 数据近似比较（表现层节流刷新依据）
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCStaggerBarViewDataTest,
	"ZC.StaggerBar.ViewData",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCStaggerBarViewDataTest::RunTest(const FString& Parameters)
{
	// 比例换算
	TestEqual(TEXT("0/100 -> 0"), ZCComputeStaggerRatio(0.0f, 100.0f), 0.0f);
	TestEqual(TEXT("50/100 -> 0.5"), ZCComputeStaggerRatio(50.0f, 100.0f), 0.5f);
	TestEqual(TEXT("150/100 夹到 1"), ZCComputeStaggerRatio(150.0f, 100.0f), 1.0f);
	TestEqual(TEXT("负数夹到 0"), ZCComputeStaggerRatio(-10.0f, 100.0f), 0.0f);
	TestEqual(TEXT("阈值为 0 返回 0"), ZCComputeStaggerRatio(10.0f, 0.0f), 0.0f);

	// 默认数据：不可见
	TestFalse(TEXT("默认视图数据不可见"), FZCStaggerBarViewData().bVisible);

	// 未挨打：不显示空条
	{
		const FZCStaggerBarViewData Data = ZCMakeStaggerBarViewData(0.0f, 40.0f, false, true, false);
		TestFalse(TEXT("失衡值为 0 且未失衡 -> 不显示"), Data.bVisible);
		TestEqual(TEXT("比例 0"), Data.Ratio, 0.0f);
	}

	// 命中累积：显示，比例正确
	{
		const FZCStaggerBarViewData Data = ZCMakeStaggerBarViewData(20.0f, 40.0f, false, true, false);
		TestTrue(TEXT("有失衡值 -> 显示"), Data.bVisible);
		TestEqual(TEXT("20/40 -> 0.5"), Data.Ratio, 0.5f);
		TestFalse(TEXT("未失衡"), Data.bStaggered);
		TestEqual(TEXT("未失衡倒计时比例为 0"), Data.StaggerRemainingRatio, 0.0f);
	}

	// 超出阈值：夹取
	{
		const FZCStaggerBarViewData Data = ZCMakeStaggerBarViewData(60.0f, 40.0f, true, true, false, 0.5f);
		TestEqual(TEXT("CurrentDaze 夹到 MaxDaze"), Data.CurrentDaze, 40.0f);
		TestEqual(TEXT("比例夹到 1"), Data.Ratio, 1.0f);
		TestTrue(TEXT("失衡中 -> 显示"), Data.bVisible);
		TestEqual(TEXT("失衡倒计时比例 0.5"), Data.StaggerRemainingRatio, 0.5f);
	}

	// 失衡倒计时比例夹取
	{
		const FZCStaggerBarViewData Over = ZCMakeStaggerBarViewData(40.0f, 40.0f, true, true, false, 1.7f);
		TestEqual(TEXT("倒计时比例上限 1"), Over.StaggerRemainingRatio, 1.0f);
		const FZCStaggerBarViewData Under = ZCMakeStaggerBarViewData(40.0f, 40.0f, true, true, false, -0.3f);
		TestEqual(TEXT("倒计时比例下限 0"), Under.StaggerRemainingRatio, 0.0f);
	}

	// 不可失衡（玩家当前）：永不显示，但比例如实换算
	{
		const FZCStaggerBarViewData Data = ZCMakeStaggerBarViewData(30.0f, 100.0f, false, false, false);
		TestFalse(TEXT("bCanBeStaggered=false -> 不显示"), Data.bVisible);
		TestEqual(TEXT("比例仍如实换算 0.3"), Data.Ratio, 0.3f);
	}

	// 死亡：不显示（即使失衡中 / 有累计值）
	{
		const FZCStaggerBarViewData Data = ZCMakeStaggerBarViewData(30.0f, 40.0f, true, true, true, 0.8f);
		TestFalse(TEXT("死亡 -> 不显示"), Data.bVisible);
	}

	// 阈值非法（MaxDaze <= 0）：安全返回比例 0
	{
		const FZCStaggerBarViewData Data = ZCMakeStaggerBarViewData(10.0f, 0.0f, false, true, false);
		TestEqual(TEXT("MaxDaze=0 -> 比例 0"), Data.Ratio, 0.0f);
		TestFalse(TEXT("MaxDaze=0 且未失衡 -> 不显示"), Data.bVisible);
	}

	// 近似比较：表现层靠它决定是否重复推 Widget
	{
		const FZCStaggerBarViewData A = ZCMakeStaggerBarViewData(20.0f, 40.0f, false, true, false);
		FZCStaggerBarViewData B = ZCMakeStaggerBarViewData(20.0f, 40.0f, false, true, false);
		TestTrue(TEXT("相同数据近似相等"), A.IsNearlyEqual(B));

		B = ZCMakeStaggerBarViewData(21.0f, 40.0f, false, true, false);
		TestFalse(TEXT("比例变化 -> 不相等"), A.IsNearlyEqual(B));

		B = ZCMakeStaggerBarViewData(20.0f, 40.0f, true, true, false, 0.9f);
		TestFalse(TEXT("失衡状态变化 -> 不相等"), A.IsNearlyEqual(B));

		B = ZCMakeStaggerBarViewData(20.0f, 40.0f, false, true, false);
		B.bVisible = false;
		TestFalse(TEXT("可见性变化 -> 不相等"), A.IsNearlyEqual(B));
	}

	return true;
}

/**
 * 阶段四回归测试：失衡条项目设置默认值（UZCCombatUISettings，项目设置 → 游戏 → Combat UI）。
 * 这些值是"世界空间条"的全局接入配置；默认必须是无需美术资源的兜底形态。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCStaggerBarSettingsTest,
	"ZC.StaggerBar.Settings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCStaggerBarSettingsTest::RunTest(const FString& Parameters)
{
	const UZCCombatUISettings* Settings = GetDefault<UZCCombatUISettings>();
	TestNotNull(TEXT("战斗 UI 设置 CDO 存在"), Settings);
	if (!Settings)
	{
		return false;
	}

	TestTrue(TEXT("默认启用头顶失衡条"), Settings->bEnableWorldStaggerBar);
	TestTrue(TEXT("默认未指定 WBP（走 C++ 兜底 UZCStaggerBarWidget）"), Settings->StaggerBarWidgetClass.IsNull());
	TestTrue(TEXT("条宽 > 0"), Settings->StaggerBarDrawSize.X > 0.0f);
	TestTrue(TEXT("条高 > 0"), Settings->StaggerBarDrawSize.Y > 0.0f);
	TestTrue(TEXT("横向长条（宽 > 高）"), Settings->StaggerBarDrawSize.X > Settings->StaggerBarDrawSize.Y);
	TestTrue(TEXT("偏移位于头顶上方（Z >= 100cm）"), Settings->StaggerBarOffset.Z >= 100.0f);
	TestTrue(TEXT("默认公告板面向相机"), Settings->bBillboardToCamera);

	return true;
}

/**
 * 阶段四回归测试：失衡条 Widget 兜底样式与组件默认配置。
 *
 * 锁住"以后 UI 资源就绪"的接入契约：
 *   - Widget 默认启用 C++ 兜底绘制，不依赖贴图（三张贴图默认留空）
 *   - 样式参数合法（颜色有透明度、阈值/圆角/脉动在合理区间）
 *   - 头顶条组件默认世界空间平面、Widget 类指向 UZCStaggerBarWidget、默认偏移在头顶
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCStaggerBarWidgetDefaultsTest,
	"ZC.StaggerBar.WidgetDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCStaggerBarWidgetDefaultsTest::RunTest(const FString& Parameters)
{
	// ---------- Widget 类默认值 ----------
	const UZCStaggerBarWidget* WidgetCDO = GetDefault<UZCStaggerBarWidget>();
	TestNotNull(TEXT("失衡条 Widget CDO 存在"), WidgetCDO);
	if (WidgetCDO)
	{
		TestTrue(TEXT("默认启用 C++ 兜底绘制"), WidgetCDO->bUseDefaultRender);
		TestFalse(TEXT("默认视图数据不可见"), WidgetCDO->GetViewData().bVisible);
		TestTrue(TEXT("默认不带底槽贴图"), WidgetCDO->BackgroundTexture.IsNull());
		TestTrue(TEXT("默认不带填充贴图"), WidgetCDO->FillTexture.IsNull());
		TestTrue(TEXT("默认不带外框贴图"), WidgetCDO->FrameTexture.IsNull());

		const FZCStaggerBarStyle& Style = WidgetCDO->Style;
		TestTrue(TEXT("底槽颜色透明度 > 0"), Style.TrackColor.A > 0.0f);
		TestTrue(TEXT("填充色不透明"), Style.FillColor.A >= 0.99f);
		TestTrue(TEXT("近满色不透明"), Style.NearFullFillColor.A >= 0.99f);
		TestTrue(TEXT("失衡色不透明"), Style.StaggeredFillColor.A >= 0.99f);
		TestTrue(TEXT("外框颜色透明度 > 0"), Style.OutlineColor.A > 0.0f);
		TestTrue(TEXT("近满阈值在 (0, 1]"), Style.NearFullRatio > 0.0f && Style.NearFullRatio <= 1.0f);
		TestTrue(TEXT("圆角比例在 [0, 0.5]"), Style.CornerRadiusRatio >= 0.0f && Style.CornerRadiusRatio <= 0.5f);
		TestTrue(TEXT("内边距比例在 [0, 0.5]"), Style.InnerPaddingRatio >= 0.0f && Style.InnerPaddingRatio <= 0.5f);
		TestTrue(TEXT("外框线宽比例在 [0, 0.5]"), Style.OutlineWidthRatio >= 0.0f && Style.OutlineWidthRatio <= 0.5f);
		TestTrue(TEXT("脉动频率 > 0（近满/失衡会闪烁提示）"), Style.PulseFrequencyHz > 0.0f);
		TestTrue(TEXT("脉动最低亮度在 (0, 1]"), Style.PulseMinBrightness > 0.0f && Style.PulseMinBrightness <= 1.0f);
	}

	// ---------- 头顶条组件默认值 ----------
	const UZCStaggerBarWidgetComponent* BarComponentCDO = GetDefault<UZCStaggerBarWidgetComponent>();
	TestNotNull(TEXT("失衡条组件 CDO 存在"), BarComponentCDO);
	if (BarComponentCDO)
	{
		TestTrue(TEXT("默认 Widget 类为 C++ 兜底 UZCStaggerBarWidget"),
			BarComponentCDO->GetWidgetClass() == UZCStaggerBarWidget::StaticClass());
		TestTrue(TEXT("默认世界空间（随距离透视缩放）"),
			BarComponentCDO->GetWidgetSpace() == EWidgetSpace::World);
		TestTrue(TEXT("默认双面渲染"), BarComponentCDO->GetTwoSided());
		TestTrue(TEXT("默认尺寸为横向长条"), BarComponentCDO->GetDrawSize().X > BarComponentCDO->GetDrawSize().Y);
		TestTrue(TEXT("默认偏移位于头顶上方（Z >= 100cm）"), BarComponentCDO->BarOffset.Z >= 100.0f);
		TestTrue(TEXT("默认公告板面向相机"), BarComponentCDO->bBillboardToCamera);
		TestFalse(TEXT("默认无缓存视图数据时不显示（组件隐藏由 RefreshFromOwner 控制）"),
			BarComponentCDO->GetCachedViewData().bVisible);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
