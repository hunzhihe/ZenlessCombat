// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCAnbiLightAttackAbility.h"
#include "GA_Anbi_L3.generated.h"

/**
 * GA_Anbi_L3：Anbi 普攻连段第 3 段（蒙太奇 AMT_NormalAttack_End_3）。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_L3 : public UZCAnbiLightAttackAbility
{
	GENERATED_BODY()

public:
	UGA_Anbi_L3();

	virtual int32 GetComboSegmentIndex() const override { return 2; }
};
