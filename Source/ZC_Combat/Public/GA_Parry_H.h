// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCAssistParryAbility.h"
#include "GA_Parry_H.generated.h"

/**
 * GA_Parry_H：换人弹刀 · 敌人重攻击。
 *
 * 触发：敌人重攻击前摇期间按换人键（State.EnemyWindup + State.EnemyWindup.Heavy）。
 * 默认蒙太奇：AMT_Parry_H（约 4.90s，自带招架/反击动作）。
 * 规则与配置见 UZCAssistParryAbility / UZCCharacterDataAsset::AssistParry（HeavyParryMontage）。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Parry_H : public UZCAssistParryAbility
{
	GENERATED_BODY()

public:
	UGA_Parry_H();

	virtual bool IsHeavyParry() const override { return true; }
};
