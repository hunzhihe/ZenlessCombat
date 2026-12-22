// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_L4.h"

#include "Animation/AnimMontage.h"

UGA_Anbi_L4::UGA_Anbi_L4()
{
	AttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_End_4.AMT_NormalAttack_End_4")));
	// 末段：NextComboAbility 留空
}
