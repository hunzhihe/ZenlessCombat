// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Parry_L.h"

#include "ZCAbilityConfigs.h"

UGA_Parry_L::UGA_Parry_L()
{
	// 默认使用轻攻击弹刀蒙太奇 AMT_Parry_L（FZCAssistParryConfig 默认 LightParryMontage）
	ApplyConfig(FZCAssistParryConfig());
}
