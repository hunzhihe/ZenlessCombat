// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCAnbiLightAttackAbility.h"
#include "GA_Anbi_L2.generated.h"

/**
 * GA_Anbi_L2：Anbi 普攻连段第 2 段（蒙太奇 AMT_NormalAttack_End_2）。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_L2 : public UZCAnbiLightAttackAbility
{
	GENERATED_BODY()

public:
	UGA_Anbi_L2();

	virtual int32 GetComboSegmentIndex() const override { return 1; }
};
