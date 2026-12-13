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
	CurrentTimeScale = 1.0f;
	Phase = EZCComboPhase::Windup;
	bActive = true;
	bWindowOpen = false;
	bBufferedInput = false;
	bWindowInputRequested = false;

	return true;
}

float FZCComboRuntime::GetRawCurrentSegmentDuration() const
{
	const FZCComboSegment* Segment = GetCurrentSegment();
	if (!Segment)
	{
		return 0.0f;
	}

	// 原始段时长取两者较大值：
	// 窗口结束可能早于"前摇+后摇"（动作还没播完就该收招），也可能更晚（留出额外缓冲）
	return FMath::Max(Segment->GetEffectiveWindowEnd(), Segment->WindupTime + Segment->RecoveryTime);
}

float FZCComboRuntime::GetCurrentSegmentDuration() const
{
	return GetRawCurrentSegmentDuration() * CurrentTimeScale;
}

void FZCComboRuntime::SetCurrentSegmentTimeScale(float InScale)
{
	// 非法值一律当作"不缩放"，避免除零或时间倒流
	CurrentTimeScale = InScale > KINDA_SMALL_NUMBER ? InScale : 1.0f;
}

void FZCComboRuntime::Stop()
{
	Segments.Reset();
	CurrentIndex = INDEX_NONE;
	Elapsed = 0.0f;
	CurrentTimeScale = 1.0f;
	Phase = EZCComboPhase::Idle;
	bActive = false;
	bWindowOpen = false;
	bBufferedInput = false;
	bWindowInputRequested = false;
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

	const float WindowStart = Segment->GetEffectiveWindowStart() * CurrentTimeScale;
	const float WindowEnd = Segment->GetEffectiveWindowEnd() * CurrentTimeScale;

	// 排队模式：整段都接受预输入，统一在本段结束时消费
	// （不需要区分"窗口前/窗口内"，节奏完全由段时长决定）
	if (ChainMode == EZCComboChainMode::QueueAtEnd)
	{
		if (Elapsed <= GetCurrentSegmentDuration())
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

	const float Windup = Segment->WindupTime * CurrentTimeScale;
	const float WindowStart = Segment->GetEffectiveWindowStart() * CurrentTimeScale;
	const float WindowEnd = Segment->GetEffectiveWindowEnd() * CurrentTimeScale;

	// 1) 判定生效：前摇走完，进入后摇，发出一次命中请求
	//    注意顺序：先判定、再处理衔接输入，保证"先打中，再被下一段取消"
	if (Phase == EZCComboPhase::Windup && Elapsed >= Windup)
	{
		Phase = EZCComboPhase::Recovery;
		Events.bHitTriggered = true;
		Events.HitSegmentIndex = CurrentIndex;
		Events.HitDamageMultiplier = Segment->DamageMultiplier;
	}

	// 2) 刷新"是否还能接输入"的状态
	if (ChainMode == EZCComboChainMode::CancelWindow)
	{
		bWindowOpen = (Elapsed >= WindowStart) && (Elapsed <= WindowEnd);
	}
	else
	{
		// 排队模式下，判定生效之后到本段结束前都算可接
		bWindowOpen = (Elapsed >= WindowStart) && (Elapsed <= GetCurrentSegmentDuration());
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
		if (Elapsed >= GetCurrentSegmentDuration())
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
		CurrentTimeScale = 1.0f;
		Phase = EZCComboPhase::Windup;
		bWindowOpen = false;

		OutEvents.bSegmentStarted = true;
		OutEvents.StartedSegmentIndex = CurrentIndex;
		return;
	}

	// 已是最后一段：不再循环，直接收招
	Stop();
	OutEvents.bComboEnded = true;
}
