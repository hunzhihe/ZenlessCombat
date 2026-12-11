// Copyright (c) ZenlessCombat. All Rights Reserved.

/**
 * 近战命中判定实现。
 *
 * 当前是"一次攻击一次球形扫掠"的简化版：
 *   起点 = 角色前方偏移点，终点 = 起点 + 攻击距离，用球体扫过这段体积，
 *   这样比单点射线更不容易漏掉体型较小的目标。
 *
 * 阶段二会改为按武器 Socket 逐帧扫掠（上一帧位置 → 当前帧位置），
 * 以解决快速挥刀时的穿透漏判；接口 SweepOnce 保持不变，调用方无感。
 */
#include "ZCMeleeTraceComponent.h"

#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "ZCLogChannels.h"

UZCMeleeTraceComponent::UZCMeleeTraceComponent()
{
	// 纯逻辑组件，不需要 Tick
	PrimaryComponentTick.bCanEverTick = false;
}

void UZCMeleeTraceComponent::ResetHitCache()
{
	HitActorsThisWindow.Reset();
}

TArray<AActor*> UZCMeleeTraceComponent::SweepOnce(const FVector& Start, const FVector& End, float Radius, const AActor* IgnoreActor)
{
	TArray<AActor*> NewHitActors;

	UWorld* World = GetWorld();
	if (!World)
	{
		return NewHitActors;
	}

	// 忽略自身；不追踪复杂碰撞，命中判定只看查询通道
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ZCMeleeTrace), false, IgnoreActor);
	QueryParams.bReturnPhysicalMaterial = false;

	TArray<FHitResult> HitResults;
	World->SweepMultiByChannel(
		HitResults,
		Start,
		End,
		FQuat::Identity,
		TraceChannel,
		FCollisionShape::MakeSphere(FMath::Max(Radius, 1.0f)),
		QueryParams);

	for (const FHitResult& Hit : HitResults)
	{
		AActor* HitActor = Hit.GetActor();
		if (!IsValid(HitActor))
		{
			continue;
		}

		// 同一攻击窗口内同一目标只结算一次
		if (HitActorsThisWindow.Contains(HitActor))
		{
			continue;
		}

		HitActorsThisWindow.Add(HitActor);
		NewHitActors.Add(HitActor);
	}

#if !UE_BUILD_SHIPPING
	if (bDrawDebug)
	{
		DrawDebugLine(World, Start, End, FColor::Red, false, 1.0f, 0, 1.5f);
		DrawDebugSphere(World, End, Radius, 12, NewHitActors.Num() > 0 ? FColor::Green : FColor::Silver, false, 1.0f);
	}
#endif

	UE_LOG(LogZCCombat, Verbose, TEXT("[Trace] 扫描 %d 个碰撞结果，新增命中 %d 个目标"),
		HitResults.Num(), NewHitActors.Num());

	return NewHitActors;
}
