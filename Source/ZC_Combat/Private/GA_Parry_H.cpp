// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Parry_H.h"

#include "ZCAbilityConfigs.h"

UGA_Parry_H::UGA_Parry_H()
{
	// 默认使用重攻击弹刀蒙太奇 AMT_Parry_H（FZCAssistParryConfig 默认 HeavyParryMontage）
	const FZCAssistParryConfig Defaults;
	ApplyConfig(Defaults);
	ParryMontage = Defaults.HeavyParryMontage;
}
