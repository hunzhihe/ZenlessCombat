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
	// 窗口刻意放宽到 0.18–0.60（0.42 秒），让"第一下按得不快"的玩家也能连上第二段
	Segments.Add(MakeSegment(0.18f, 0.28f, 0.18f, 0.60f, 1.0f));
	// 第 2 段：略快于第 1 段的收招，衔接更顺
	Segments.Add(MakeSegment(0.16f, 0.26f, 0.11f, 0.42f, 1.1f));
	// 第 3 段：开始变重，前摇变长
	Segments.Add(MakeSegment(0.20f, 0.30f, 0.14f, 0.50f, 1.25f));
	// 第 4 段：收尾，最慢也最重（对应 AMT_NormalAttack 的 Attack4）
	Segments.Add(MakeSegment(0.30f, 0.42f, 0.22f, 0.72f, 1.6f));

	return Segments;
}
