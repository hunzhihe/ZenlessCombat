// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCComboRuntime.h"

bool FZCComboRuntime::Start(const TArray<FZCComboSegment>& InSegments, EZCComboChainMode InChainMode)
{
	Stop();

	// 空配置视为非法：不进入连招，避免出现"激活了但永远不结束"的僵尸状态
	if (InSegments.Num() == 0)
	{
		return false;
	}

	Segments = InSegments;
	ChainMode = InChainMode;
	CurrentIndex = 0;
	Elapsed = 0.0f;
	CurrentDurationOverride = 0.0f;
	Phase = EZCComboPhase::Windup;
	bActive = true;
	bWindowOpen = false;
	bTraceWindowOpen = false;
	bBufferedInput = false;
	bWindowInputRequested = false;

	return true;
}

void FZCComboRuntime::Stop()
{
	Segments.Reset();
	CurrentIndex = INDEX_NONE;
	Elapsed = 0.0f;
	CurrentDurationOverride = 0.0f;
	Phase = EZCComboPhase::Idle;
	bActive = false;
	bWindowOpen = false;
	bTraceWindowOpen = false;
	bBufferedInput = false;
	bWindowInputRequested = false;
}

float FZCComboRuntime::GetCurrentSegmentDuration() const
{
	// 外部（组件）已按动画设定过时长，优先采用
	if (CurrentDurationOverride > 0.0f)
	{
		return CurrentDurationOverride;
	}

	// 否则回落到数据里的兜底时长（纯逻辑模式）
	const FZCComboSegment* Segment = GetCurrentSegment();
	return Segment ? FMath::Max(Segment->FallbackDuration, KINDA_SMALL_NUMBER) : 0.0f;
}

void FZCComboRuntime::SetCurrentSegmentDuration(float InDuration)
{
	// 非法值忽略，保持原有回退逻辑，避免出现零长度段导致瞬间跳过
	if (InDuration > KINDA_SMALL_NUMBER)
	{
		CurrentDurationOverride = InDuration;
	}
}

const FZCComboSegment* FZCComboRuntime::GetCurrentSegment() const
{
	return Segments.IsValidIndex(CurrentIndex) ? &Segments[CurrentIndex] : nullptr;
}

bool FZCComboRuntime::NotifyAttackInput()
{
	if (!bActive)
	{
		return false;
	}

	const FZCComboSegment* Segment = GetCurrentSegment();
	if (!Segment)
	{
		return false;
	}

	const float Duration = GetCurrentSegmentDuration();
	const float WindowStart = Segment->GetEffectiveWindowStartRatio() * Duration;
	const float WindowEnd = Segment->GetEffectiveWindowEndRatio() * Duration;

	// 排队模式：整段都接受预输入，统一在本段结束时消费
	// （不需要区分"窗口前/窗口内"，节奏完全由段时长决定）
	if (ChainMode == EZCComboChainMode::QueueAtEnd)
	{
		if (Elapsed <= Duration)
		{
			bBufferedInput = true;
			return true;
		}
		return false;
	}

	// 窗口之前：缓存输入，等窗口打开自动衔接
	if (Elapsed < WindowStart)
	{
		bBufferedInput = true;
		return true;
	}

	// 窗口内：标记为本次输入请求，下一帧统一处理（避免一帧内连跳多段）
	if (Elapsed <= WindowEnd)
	{
		bWindowInputRequested = true;
		return true;
	}

	// 已过窗口：连招实际已结束，输入应当用于重新起手，这里不接受
	return false;
}

FZCComboTickEvents FZCComboRuntime::Tick(float DeltaTime)
{
	FZCComboTickEvents Events;

	if (!bActive)
	{
		return Events;
	}

	const FZCComboSegment* Segment = GetCurrentSegment();
	if (!Segment)
	{
		Stop();
		Events.bComboEnded = true;
		return Events;
	}

	Elapsed += FMath::Max(DeltaTime, 0.0f);

	const float Duration = GetCurrentSegmentDuration();
	const float HitTime = Segment->HitRatio * Duration;
	const float WindowStart = Segment->GetEffectiveWindowStartRatio() * Duration;
	const float WindowEnd = Segment->GetEffectiveWindowEndRatio() * Duration;
	const float TraceEnd = Segment->GetEffectiveTraceEndRatio() * Duration;

	// 1) 判定生效：起手走到 HitRatio 位置，进入后摇，发出一次命中请求
	//    注意顺序：先判定、再处理衔接输入，保证"先打中，再被下一段取消"
	if (Phase == EZCComboPhase::Windup && Elapsed >= HitTime)
	{
		Phase = EZCComboPhase::Recovery;
		Events.bHitTriggered = true;
		Events.HitSegmentIndex = CurrentIndex;
		Events.HitDamageMultiplier = Segment->DamageMultiplier;
	}

	// 刷新判定窗口：从命中时刻起持续到 TraceEnd，期间由调用方逐帧扫掠
	bTraceWindowOpen = (Elapsed >= HitTime) && (Elapsed <= TraceEnd);

	// 2) 刷新"是否还能接输入"的状态
	if (ChainMode == EZCComboChainMode::CancelWindow)
	{
		bWindowOpen = (Elapsed >= WindowStart) && (Elapsed <= WindowEnd);
	}
	else
	{
		// 排队模式下，判定生效之后到本段结束前都算可接
		bWindowOpen = (Elapsed >= WindowStart) && (Elapsed <= Duration);
	}

	// 3) 推进 / 收招
	if (ChainMode == EZCComboChainMode::CancelWindow)
	{
		// 窗口内按下的输入：立即衔接，本段剩余后摇被取消
		if (bWindowOpen && (bBufferedInput || bWindowInputRequested))
		{
			AdvanceOrEnd(Events);
			return Events;
		}

		// 窗口走完仍没有输入 → 连招结束
		if (Elapsed >= WindowEnd)
		{
			Stop();
			Events.bComboEnded = true;
		}
	}
	else
	{
		// 排队模式：本段完整播完才结算，有缓存就接下一段，否则收招
		if (Elapsed >= Duration)
		{
			if (bBufferedInput || bWindowInputRequested)
			{
				AdvanceOrEnd(Events);
			}
			else
			{
				Stop();
				Events.bComboEnded = true;
			}
		}
	}

	return Events;
}

void FZCComboRuntime::AdvanceOrEnd(FZCComboTickEvents& OutEvents)
{
	bBufferedInput = false;
	bWindowInputRequested = false;

	// 还有下一段：推进并把本段计时清零
	if (Segments.IsValidIndex(CurrentIndex + 1))
	{
		++CurrentIndex;
		Elapsed = 0.0f;
		// 清空上一段的动画时长，等组件为新的段重新设定
		CurrentDurationOverride = 0.0f;
		Phase = EZCComboPhase::Windup;
		bWindowOpen = false;
		bTraceWindowOpen = false;

		OutEvents.bSegmentStarted = true;
		OutEvents.StartedSegmentIndex = CurrentIndex;
		return;
	}

	// 已是最后一段：不再循环，直接收招
	Stop();
	OutEvents.bComboEnded = true;
}
