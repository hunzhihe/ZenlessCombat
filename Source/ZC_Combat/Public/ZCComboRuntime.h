// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCComboTypes.h"

/**
 * 一次推进产生的事件集合。
 *
 * 状态机本身不做任何副作用（不攻击、不播动画、不发网络消息），
 * 只把"这一帧发生了什么"回传出去，由组件决定怎么处理。
 * 这样连招规则可以脱离 UWorld、脱离动画被单元测试直接驱动。
 */
struct ZC_COMBAT_API FZCComboTickEvents
{
	/** 本帧是否进入了新的一段 */
	bool bSegmentStarted = false;
	int32 StartedSegmentIndex = INDEX_NONE;

	/** 本帧是否有判定生效（该做攻击检测了） */
	bool bHitTriggered = false;
	int32 HitSegmentIndex = INDEX_NONE;
	float HitDamageMultiplier = 0.0f;

	/** 本帧连招是否结束（正常收招 / 无输入中断 / 被打断） */
	bool bComboEnded = false;
};

/**
 * 连招状态机（纯逻辑，无 UObject、无 Tick 依赖）。
 *
 * 时间轴（每段独立计时，Elapsed 从 0 开始）：
 *
 *   Elapsed:  0 ──────── WindupTime ──────── WindowStart ──────── WindowEnd
 *             |  前摇      |   判定生效        |   可衔接窗口        |  结束
 *
 * 规则：
 *   1. 到 WindupTime 触发一次判定（攻击检测 + 伤害结算）
 *   2. 窗口内按攻击键 → 立刻衔接下一段（剩余后摇被取消，手感更跟手）
 *   3. 窗口之前按攻击键 → 缓存，等窗口打开时自动衔接（输入缓存）
 *   4. 到 WindowEnd 仍没有输入 → 连招结束
 *   5. 已是最后一段时再按 → 连招结束，不循环
 *
 * 之所以把"窗口开始"钳制到不早于"判定生效"，是为了避免出现
 * "还没打出去就被下一段取消"这种违反直觉的结果。
 */
struct ZC_COMBAT_API FZCComboRuntime
{
public:
	/**
	 * 用给定段配置启动连招。
	 * @param InSegments  段配置
	 * @param InChainMode 衔接方式（取消后摇 / 排队衔接），默认取消后摇以保持向后兼容
	 * @return 是否成功进入连招（段数组为空时返回 false）
	 */
	bool Start(const TArray<FZCComboSegment>& InSegments,
		EZCComboChainMode InChainMode = EZCComboChainMode::CancelWindow);

	/** 强制停止（受击、闪避、切人时调用），不产生"正常结束"事件 */
	void Stop();

	/** 推进时间并取出本帧事件；未激活时返回空事件 */
	FZCComboTickEvents Tick(float DeltaTime);

	/**
	 * 玩家按下攻击键。
	 * @return 输入是否被接受（窗口内或窗口前的有效输入返回 true；已停止/已过窗口返回 false）
	 */
	bool NotifyAttackInput();

	// ---------------- 查询 ----------------
	bool IsActive() const { return bActive; }
	bool IsWindowOpen() const { return bWindowOpen; }
	bool HasBufferedInput() const { return bBufferedInput; }
	int32 GetCurrentSegmentIndex() const { return CurrentIndex; }
	int32 GetSegmentCount() const { return Segments.Num(); }
	float GetElapsed() const { return Elapsed; }
	EZCComboPhase GetPhase() const { return Phase; }
	EZCComboChainMode GetChainMode() const { return ChainMode; }

	/** 当前段总时长（已按时间缩放）：取"窗口结束"与"前摇+后摇"的较大者 */
	float GetCurrentSegmentDuration() const;

	/** 未缩放的段时长（纯数据配置），外部按动画长度算缩放系数时用它做分母 */
	float GetRawCurrentSegmentDuration() const;

	/**
	 * 设定当前段的时间缩放：段时长、判定时刻、窗口全部按同一系数缩放。
	 * 用途：动画长度与数据不一致时，用「动画长度 / 原始段时长」把逻辑对齐到动画。
	 * 传入 <= 0 视为 1（不缩放）。切换段时由运行时自动重置为 1。
	 */
	void SetCurrentSegmentTimeScale(float InScale);

	float GetCurrentSegmentTimeScale() const { return CurrentTimeScale; }

	/** 当前段的配置；未激活时返回 nullptr */
	const FZCComboSegment* GetCurrentSegment() const;

private:
	/** 进入下一段；没有下一段则结束连招 */
	void AdvanceOrEnd(FZCComboTickEvents& OutEvents);

	/** 段配置副本（避免资产被卸载或外部修改导致时间轴跳动） */
	TArray<FZCComboSegment> Segments;

	/** 当前段索引 */
	int32 CurrentIndex = INDEX_NONE;

	/** 当前段已过时间（秒） */
	float Elapsed = 0.0f;

	/** 当前阶段 */
	EZCComboPhase Phase = EZCComboPhase::Idle;

	/** 衔接方式，Start 时确定，整段连招保持不变 */
	EZCComboChainMode ChainMode = EZCComboChainMode::CancelWindow;

	/** 当前段的时间缩放系数（1 表示按数据原样走） */
	float CurrentTimeScale = 1.0f;

	/** 是否处于连招中 */
	bool bActive = false;

	/** 窗口是否处于打开状态（每帧刷新） */
	bool bWindowOpen = false;

	/** 窗口打开前的输入缓存 */
	bool bBufferedInput = false;

	/** 窗口内即时输入（下一帧立即推进，保证一帧内多输入不会连跳） */
	bool bWindowInputRequested = false;
};
