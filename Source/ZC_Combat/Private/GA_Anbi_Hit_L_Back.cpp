// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_Hit_L_Back.h"

#include "Animation/AnimMontage.h"

UGA_Anbi_Hit_L_Back::UGA_Anbi_Hit_L_Back()
{
	// 默认受击蒙太奇：AMT_Hit_L_Back（轻击背后受击（AMT_Hit_L_Back，自带根位移 +104cm））
	HitMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_Hit_L_Back.AMT_Hit_L_Back")));
}
