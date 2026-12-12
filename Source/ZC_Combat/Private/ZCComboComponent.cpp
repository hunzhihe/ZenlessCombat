// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCComboComponent.h"

#include "Engine/Engine.h"
#include "ZCComboDataAsset.h"
#include "ZCCombatComponent.h"
#include "ZCLogChannels.h"

UZCComboComponent::UZCComboComponent()
{
	// 连招靠 Tick 推进时间轴：只有连招进行中才需要 Tick，平时保持关闭
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UZCComboComponent::BeginPlay()
{
	Super::BeginPlay();

	// 提前缓存，避免第一次攻击时再找组件
	GetCombatComponent();
}

TArray<FZCComboSegment> UZCComboComponent::ResolveSegments() const
{
	// 有资产用资产，没有资产用内置五段：保证没有美术/策划资产时逻辑也能跑
	if (ComboData && ComboData->Segments.Num() > 0)
	{
		return ComboData->Segments;
	}

	return UZCComboDataAsset::MakeDefaultCombo();
}

UZCCombatComponent* UZCComboComponent::GetCombatComponent()
{
	if (!CachedCombatComponent)
	{
		CachedCombatComponent = GetOwner() ? GetOwner()->FindComponentByClass<UZCCombatComponent>() : nullptr;
	}
	return CachedCombatComponent;
}

bool UZCComboComponent::StartCombo()
{
	if (Runtime.IsActive())
	{
		// 已在连招中：起手请求应当走 RequestNextAttack，这里直接拒绝，避免重置进度
		return false;
	}

	const TArray<FZCComboSegment> Segments = ResolveSegments();
	if (!Runtime.Start(Segments))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连招] 段配置为空，无法起手"));
		return false;
	}

	SetComponentTickEnabled(true);
	OnSegmentStarted.Broadcast(Runtime.GetCurrentSegmentIndex());

	if (bLogComboState)
	{
		UE_LOG(LogZCCombat, Log, TEXT("[连招] 起手，第 %d 段（共 %d 段）"),
			Runtime.GetCurrentSegmentIndex() + 1, Runtime.GetSegmentCount());
	}

	return true;
}

bool UZCComboComponent::RequestNextAttack()
{
	if (!Runtime.IsActive())
	{
		return false;
	}

	const bool bAccepted = Runtime.NotifyAttackInput();
	if (!bAccepted)
	{
		return false;
	}

	if (bLogComboState)
	{
		UE_LOG(LogZCCombat, Verbose, TEXT("[连招] 收到攻击输入（当前第 %d 段，窗口%s，已缓存%s）"),
			Runtime.GetCurrentSegmentIndex() + 1,
			Runtime.IsWindowOpen() ? TEXT("已开") : TEXT("未开"),
			Runtime.HasBufferedInput() ? TEXT("是") : TEXT("否"));
	}

	return true;
}

void UZCComboComponent::CancelCombo()
{
	if (!Runtime.IsActive())
	{
		return;
	}

	UE_LOG(LogZCCombat, Log, TEXT("[连招] 被取消（第 %d 段）"), Runtime.GetCurrentSegmentIndex() + 1);
	FinishCombo(true);
}

void UZCComboComponent::FinishCombo(bool bBroadcast)
{
	Runtime.Stop();
	SetComponentTickEnabled(false);

	if (bBroadcast)
	{
		// 先停状态再广播：监听方在回调里查询时看到的已经是"结束"状态，避免重入问题
		OnComboEnded.Broadcast();
	}
}

void UZCComboComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!Runtime.IsActive())
	{
		SetComponentTickEnabled(false);
		return;
	}

	// 段总数先存下来：连招结束后 Runtime 会被清空，日志里仍要用到
	const int32 SegmentCount = Runtime.GetSegmentCount();
	const FZCComboTickEvents Events = Runtime.Tick(DeltaTime);

	// 1) 判定生效：交给战斗组件做扫描与伤害结算
	if (Events.bHitTriggered)
	{
		const int32 SegmentIndex = Events.HitSegmentIndex;
		OnSegmentHit.Broadcast(SegmentIndex, Events.HitDamageMultiplier);

		if (UZCCombatComponent* CombatComponent = GetCombatComponent())
		{
			const int32 HitCount = CombatComponent->PerformMeleeAttack(Events.HitDamageMultiplier);

			if (bLogComboState)
			{
				UE_LOG(LogZCCombat, Log, TEXT("[连招] 第 %d 段判定生效（倍率 %.2f），命中 %d 个目标"),
					SegmentIndex + 1, Events.HitDamageMultiplier, HitCount);
			}
		}
		else
		{
			UE_LOG(LogZCCombat, Warning, TEXT("[连招] 角色上没有 CombatComponent，第 %d 段判定被跳过"), SegmentIndex + 1);
		}
	}

	// 2) 进入新的一段
	if (Events.bSegmentStarted)
	{
		OnSegmentStarted.Broadcast(Events.StartedSegmentIndex);

		if (bLogComboState)
		{
			UE_LOG(LogZCCombat, Log, TEXT("[连招] 衔接至第 %d 段（共 %d 段）"),
				Events.StartedSegmentIndex + 1, SegmentCount);
		}
	}

	// 3) 连招结束（这里不再调用 FinishCombo 的广播分支，避免重复广播）
	if (Events.bComboEnded)
	{
		FinishCombo(true);

		if (bLogComboState)
		{
			UE_LOG(LogZCCombat, Log, TEXT("[连招] 结束"));
		}
	}
}

float UZCComboComponent::GetCurrentDamageMultiplier() const
{
	const FZCComboSegment* Segment = Runtime.GetCurrentSegment();
	return Segment ? Segment->DamageMultiplier : 1.0f;
}
