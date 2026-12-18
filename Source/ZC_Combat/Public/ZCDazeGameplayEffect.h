// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "ZCDazeGameplayEffect.generated.h"

/**
 * 失衡值 GameplayEffect（阶段四，原生 C++ 定义）。
 *
 * 与伤害 GE 平行的第二条链路：Instant，对 AttributeSet.Daze 做 Additive 修改，
 * 增量通过 SetByCaller("Data.Daze") 传入（= 攻方 Impact × 本次 DazeMultiplier）。
 * 同一次命中先结算伤害 GE、再结算本 GE；Daze 满值由 UZCAttributeSet::PostGameplayEffectExecute
 * 触发进入失衡（State.Staggered）。
 */
UCLASS()
class ZC_COMBAT_API UZCDazeGameplayEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UZCDazeGameplayEffect();
};
