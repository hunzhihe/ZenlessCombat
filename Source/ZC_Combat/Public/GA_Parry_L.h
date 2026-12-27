// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCAssistParryAbility.h"
#include "GA_Parry_L.generated.h"

/**
 * GA_Parry_L：换人弹刀 · 敌人轻攻击。
 *
 * 触发：敌人轻攻击前摇期间按换人键（State.EnemyWindup 且无 State.EnemyWindup.Heavy）。
 * 默认蒙太奇：AMT_Parry_L（约 2.97s，自带招架/反击动作）。
 * 规则与配置见 UZCAssistParryAbility / UZCCharacterDataAsset::AssistParry（LightParryMontage）。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Parry_L : public UZCAssistParryAbility
{
	GENERATED_BODY()

public:
	UGA_Parry_L();

	virtual bool IsHeavyParry() const override { return false; }
};
