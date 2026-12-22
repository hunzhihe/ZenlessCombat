// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_L3.h"

#include "Animation/AnimMontage.h"
#include "GA_Anbi_L4.h"

UGA_Anbi_L3::UGA_Anbi_L3()
{
	AttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_End_3.AMT_NormalAttack_End_3")));
	NextComboAbility = UGA_Anbi_L4::StaticClass();
}
