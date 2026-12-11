// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ZCMeleeTraceComponent.generated.h"

/**
 * 近战命中判定组件。
 *
 * 阶段一：一次攻击做一次球形扫描（Start → End），并记录本次攻击已命中的目标，
 *         保证同一攻击窗口内同一目标只结算一次。
 * 阶段二：这里会扩展到"上一帧 Socket 位置 → 当前帧 Socket 位置"的连续扫掠，
 *         以解决快速挥刀穿透问题（文档 3.2-C 验收）。
 */
UCLASS(ClassGroup = (ZC), meta = (BlueprintSpawnableComponent))
class ZC_COMBAT_API UZCMeleeTraceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UZCMeleeTraceComponent();

	/**
	 * 执行一次球形扫掠。
	 * @param Start        扫描起点（世界坐标）
	 * @param End          扫描终点（世界坐标）
	 * @param Radius       球半径
	 * @param IgnoreActor  需要忽略的 Actor（通常是攻击者自己）
	 * @return 本次扫描新命中的 Actor（已按 Actor 去重，已在本窗口内结算过的不会重复返回）
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Trace")
	TArray<AActor*> SweepOnce(const FVector& Start, const FVector& End, float Radius, const AActor* IgnoreActor);

	/** 开始新的攻击窗口：清空命中缓存，使同一目标可以再次被结算 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Trace")
	void ResetHitCache();

	/** 当前攻击窗口内已结算的目标数量（调试用） */
	UFUNCTION(BlueprintPure, Category = "ZC|Trace")
	int32 GetHitCountThisWindow() const { return HitActorsThisWindow.Num(); }

	/** 扫描使用的碰撞通道 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|Trace")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Pawn;

	/** 是否绘制调试线（仅非 Shipping 生效） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|Trace")
	bool bDrawDebug = false;

protected:
	/** 本次攻击窗口内已结算的目标，防止一次挥刀对同一目标重复扣血 */
	TSet<TWeakObjectPtr<AActor>> HitActorsThisWindow;
};
