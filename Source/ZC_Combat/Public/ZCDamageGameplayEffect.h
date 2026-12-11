// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "ZCDamageGameplayEffect.generated.h"

/**
 * 近战伤害 GameplayEffect（原生 C++ 定义，不依赖蓝图资产）。
 *
 * 设计：Instant 效果，对 Health 做 Additive 修改，
 *       修改量通过 SetByCaller("Data.Damage") 传入，由攻击方按攻防公式算好后写入。
 *
 * 为什么不用 ExecutionCalculation：
 *   阶段一只有一条"攻击 - 防御"公式，用 SetByCaller 更直观、可调试；
 *   等加入暴击、抗性、失衡倍率后，再切换为 Execution 统一处理。
 */
UCLASS()
class ZC_COMBAT_API UZCDamageGameplayEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UZCDamageGameplayEffect();
};
