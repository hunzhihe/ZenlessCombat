// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCComboDataAsset.h"

namespace
{
	/** 组装一段连招配置的小工具：只用于内置默认数据，减少重复字段赋值 */
	FZCComboSegment MakeSegment(float Windup, float Recovery, float WindowStart, float WindowEnd, float Multiplier)
	{
		FZCComboSegment Segment;
		Segment.WindupTime = Windup;
		Segment.RecoveryTime = Recovery;
		Segment.ComboWindowStart = WindowStart;
		Segment.ComboWindowEnd = WindowEnd;
		Segment.DamageMultiplier = Multiplier;
		return Segment;
	}
}

TArray<FZCComboSegment> UZCComboDataAsset::MakeDefaultCombo()
{
	TArray<FZCComboSegment> Segments;

	// 第 1 段：最快的起手，倍率 1.0
	Segments.Add(MakeSegment(0.18f, 0.28f, 0.12f, 0.46f, 1.0f));
	// 第 2 段：略快于第 1 段的收招，衔接更顺
	Segments.Add(MakeSegment(0.16f, 0.26f, 0.11f, 0.42f, 1.1f));
	// 第 3 段：开始变重，前摇变长
	Segments.Add(MakeSegment(0.20f, 0.30f, 0.14f, 0.50f, 1.25f));
	// 第 4 段：重击，倍率提升明显
	Segments.Add(MakeSegment(0.24f, 0.34f, 0.17f, 0.58f, 1.5f));
	// 第 5 段：收尾，最慢也最重
	Segments.Add(MakeSegment(0.30f, 0.45f, 0.22f, 0.75f, 2.0f));

	return Segments;
}
