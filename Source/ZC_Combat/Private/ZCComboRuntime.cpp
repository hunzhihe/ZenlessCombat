// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCComboRuntime.h"

bool FZCComboRuntime::Start(const TArray<FZCComboSegment>& InSegments)
{
	Stop();

	// 空配置视为非法：不进入连招，避免出现"激活了但永远不结束"的僵尸状态
	if (InSegments.Num() == 0)
	{
		return false;
	}

	Segments = InSegments;
	CurrentIndex = 0;
	Elapsed = 0.0f;
	Phase = EZCComboPhase::Windup;
	bActive = true;
	bWindowOpen = false;
	bBufferedInput = false;
	bWindowInputRequested = false;

	return true;
}

void FZCComboRuntime::Stop()
{
	Segments.Reset();
	CurrentIndex = INDEX_NONE;
	Elapsed = 0.0f;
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

	const float WindowStart = Segment->GetEffectiveWindowStart();
	const float WindowEnd = Segment->GetEffectiveWindowEnd();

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

	const float WindowStart = Segment->GetEffectiveWindowStart();
	const float WindowEnd = Segment->GetEffectiveWindowEnd();

	// 1) 判定生效：前摇走完，进入后摇，发出一次命中请求
	//    注意顺序：先判定、再处理衔接输入，保证"先打中，再被下一段取消"
	if (Phase == EZCComboPhase::Windup && Elapsed >= Segment->WindupTime)
	{
		Phase = EZCComboPhase::Recovery;
		Events.bHitTriggered = true;
		Events.HitSegmentIndex = CurrentIndex;
		Events.HitDamageMultiplier = Segment->DamageMultiplier;
	}

	// 2) 刷新窗口状态
	bWindowOpen = (Elapsed >= WindowStart) && (Elapsed <= WindowEnd);

	// 3) 有输入（缓存的或窗口内按下的）且窗口已开 → 衔接下一段
	if (bWindowOpen && (bBufferedInput || bWindowInputRequested))
	{
		AdvanceOrEnd(Events);
		return Events;
	}

	// 4) 窗口走完仍没有输入 → 连招结束
	if (Elapsed >= WindowEnd)
	{
		Stop();
		Events.bComboEnded = true;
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
