// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_L2.h"

#include "Animation/AnimMontage.h"
#include "GA_Anbi_L3.h"

UGA_Anbi_L2::UGA_Anbi_L2()
{
	AttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_End_2.AMT_NormalAttack_End_2")));
	NextComboAbility = UGA_Anbi_L3::StaticClass();
}
