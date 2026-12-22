// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCAnbiLightAttackAbility.h"
#include "GA_Anbi_L4.generated.h"

/**
 * GA_Anbi_L4：Anbi 普攻连段第 4 段（蒙太奇 AMT_NormalAttack_End_4，末段：无下一段，不接受缓存输入）。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_L4 : public UZCAnbiLightAttackAbility
{
	GENERATED_BODY()

public:
	UGA_Anbi_L4();

	virtual int32 GetComboSegmentIndex() const override { return 3; }
};
