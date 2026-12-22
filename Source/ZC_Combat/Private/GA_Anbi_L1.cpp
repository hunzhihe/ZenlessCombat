// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_L1.h"

#include "Animation/AnimMontage.h"
#include "GA_Anbi_L2.h"

UGA_Anbi_L1::UGA_Anbi_L1()
{
	AttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_End_1.AMT_NormalAttack_End_1")));
	NextComboAbility = UGA_Anbi_L2::StaticClass();
}
