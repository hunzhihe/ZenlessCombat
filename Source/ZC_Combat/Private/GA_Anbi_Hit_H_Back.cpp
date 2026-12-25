// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_Hit_H_Back.h"

#include "Animation/AnimMontage.h"

UGA_Anbi_Hit_H_Back::UGA_Anbi_Hit_H_Back()
{
	// 默认受击蒙太奇：AMT_Hit_H_Back（重击背后受击（AMT_Hit_H_Back，自带根位移 +201cm））
	HitMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_Hit_H_Back.AMT_Hit_H_Back")));
}
