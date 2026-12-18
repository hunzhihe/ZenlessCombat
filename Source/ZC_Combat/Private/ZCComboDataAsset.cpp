// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCComboDataAsset.h"

namespace
{
	/**
	 * 组装一段连招配置的小工具：只用于内置默认数据，减少重复字段赋值。
	 * 参数顺序：播放比例、命中比例、窗口开始比例、窗口结束比例、兜底时长、倍率。
	 */
	FZCComboSegment MakeSegment(
		float InPlayRatio, float InHitRatio, float InWindowStart, float InWindowEnd,
		float InFallbackDuration, float InMultiplier, float InDazeMultiplier = 1.0f, bool bInHeavyAttack = false)
	{
		FZCComboSegment Segment;
		Segment.PlayRatio = InPlayRatio;
		Segment.HitRatio = InHitRatio;
		Segment.WindowStartRatio = InWindowStart;
		Segment.WindowEndRatio = InWindowEnd;
		Segment.FallbackDuration = InFallbackDuration;
		Segment.DamageMultiplier = InMultiplier;
		Segment.DazeMultiplier = InDazeMultiplier;
		Segment.bHeavyAttack = bInHeavyAttack;
		return Segment;
	}
}

TArray<FZCComboSegment> UZCComboDataAsset::MakeDefaultCombo()
{
	TArray<FZCComboSegment> Segments;

	// 说明：比例是"占本段时长"，不是秒。
	// 段时长由动画长度 × 播放比例决定，所以改动画不用重调这张表。
	// FallbackDuration 只在没有动画时生效（纯逻辑调试 / 自动化测试）。

	// 第 1 段：起手，倍率 1.0；只播动画前 65%（更脆，砍掉更多收招）
	Segments.Add(MakeSegment(0.65f, 0.30f, 0.35f, 0.95f, 0.60f, 1.0f, 1.0f));
	// 第 2 段：衔接段，倍率 1.1；同样只播 65%
	Segments.Add(MakeSegment(0.65f, 0.32f, 0.38f, 0.95f, 0.42f, 1.1f, 1.2f));
	// 第 3 段：开始变重，倍率 1.25
	Segments.Add(MakeSegment(0.75f, 0.35f, 0.42f, 0.95f, 0.50f, 1.25f, 1.5f));
	// 第 4 段：收尾最重，倍率 1.6；允许播到 80%，收招留一点余量；尾刀重击（可触发连携 QTE）
	Segments.Add(MakeSegment(0.80f, 0.38f, 0.45f, 0.98f, 0.72f, 1.6f, 2.0f, true));

	return Segments;
}

void UZCComboDataAsset::ResetToDefaultCombo()
{
	Segments = MakeDefaultCombo();
}
