// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCAnbiLightAttackAbility.h"
#include "GA_Anbi_L1.generated.h"

/**
 * GA_Anbi_L1：Anbi 普攻连段第 1 段（蒙太奇 AMT_NormalAttack_End_1）。
 * 其余配置（缓存窗口、混合时长）继承自 UZCAnbiLightAttackAbility，可在角色数据资产 NormalAttack 或蓝图子类里调整。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_L1 : public UZCAnbiLightAttackAbility
{
	GENERATED_BODY()

public:
	UGA_Anbi_L1();

	virtual int32 GetComboSegmentIndex() const override { return 0; }
};
