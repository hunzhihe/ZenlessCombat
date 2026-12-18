// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCStaggerViewTypes.generated.h"

/**
 * 失衡条视图数据（战斗层 → 表现层 / UI 的唯一数据契约）。
 *
 * 方向固定：UZCCombatComponent 生成并广播（GetStaggerBarViewData / OnStaggerBarUpdated），
 * 表现层（头顶世界空间条 UZCStaggerBarWidgetComponent、未来 CommonUI HUD / WBP）
 * 只读这份快照，不允许反向修改战斗数据（设计文档"表现层只订阅战斗事件"红线）。
 */
USTRUCT(BlueprintType)
struct ZC_CORE_API FZCStaggerBarViewData
{
	GENERATED_BODY()

	/** 当前失衡值（AttributeSet.Daze） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|UI|StaggerBar")
	float CurrentDaze = 0.0f;

	/** 失衡阈值（AttributeSet.MaxDaze） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|UI|StaggerBar")
	float MaxDaze = 100.0f;

	/** 归一化累积进度 0~1（未失衡时给进度条用） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|UI|StaggerBar")
	float Ratio = 0.0f;

	/** 是否处于失衡状态（State.Staggered）：条切为"剩余失衡时间"倒计时表现 */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|UI|StaggerBar")
	bool bStaggered = false;

	/** 目标是否允许进入失衡（bCanBeStaggered）；false 时永远不显示 */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|UI|StaggerBar")
	bool bCanBeStaggered = false;

	/** 失衡剩余时间比例 0~1（仅 bStaggered 时有效，其余为 0） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|UI|StaggerBar")
	float StaggerRemainingRatio = 0.0f;

	/** 是否应该显示：可失衡 && 未死亡 && (已失衡 || 失衡值 > 0) */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|UI|StaggerBar")
	bool bVisible = false;

	/** 近似比较（表现层用来判断"数据是否变化"，避免每帧重复刷新 Widget） */
	bool IsNearlyEqual(const FZCStaggerBarViewData& Other, float Tolerance = 0.0001f) const
	{
		return FMath::IsNearlyEqual(CurrentDaze, Other.CurrentDaze, Tolerance)
			&& FMath::IsNearlyEqual(MaxDaze, Other.MaxDaze, Tolerance)
			&& FMath::IsNearlyEqual(Ratio, Other.Ratio, Tolerance)
			&& FMath::IsNearlyEqual(StaggerRemainingRatio, Other.StaggerRemainingRatio, Tolerance)
			&& bStaggered == Other.bStaggered
			&& bCanBeStaggered == Other.bCanBeStaggered
			&& bVisible == Other.bVisible;
	}
};

/** 纯逻辑：失衡进度 0~1（阈值 <= 0 或非法值返回 0） */
inline float ZCComputeStaggerRatio(float CurrentDaze, float MaxDaze)
{
	if (MaxDaze <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}
	return FMath::Clamp(CurrentDaze / MaxDaze, 0.0f, 1.0f);
}

/**
 * 纯逻辑：由战斗层原始状态组装视图数据（UZCCombatComponent::GetStaggerBarViewData 与自动化测试共用）。
 *
 * 规则：
 *   - CurrentDaze 夹在 [0, MaxDaze]，Ratio 同步换算
 *   - bVisible = 可失衡 && 未死亡 && (失衡中 || 失衡值 > 0.01)
 *     未挨打不显示空条；失衡结束清零后条自动消失，下次命中再出现
 *   - StaggerRemainingRatio 仅失衡中保留（夹在 0~1），其余情况为 0
 */
inline FZCStaggerBarViewData ZCMakeStaggerBarViewData(
	float CurrentDaze,
	float MaxDaze,
	bool bStaggered,
	bool bCanBeStaggered,
	bool bDead,
	float InStaggerRemainingRatio = 0.0f)
{
	FZCStaggerBarViewData Data;
	Data.MaxDaze = FMath::Max(MaxDaze, 0.0f);
	Data.CurrentDaze = FMath::Clamp(CurrentDaze, 0.0f, Data.MaxDaze);
	Data.Ratio = ZCComputeStaggerRatio(Data.CurrentDaze, Data.MaxDaze);
	Data.bStaggered = bStaggered;
	Data.bCanBeStaggered = bCanBeStaggered;
	Data.StaggerRemainingRatio = bStaggered ? FMath::Clamp(InStaggerRemainingRatio, 0.0f, 1.0f) : 0.0f;
	Data.bVisible = bCanBeStaggered && !bDead && (bStaggered || Data.CurrentDaze > 0.01f);
	return Data;
}
