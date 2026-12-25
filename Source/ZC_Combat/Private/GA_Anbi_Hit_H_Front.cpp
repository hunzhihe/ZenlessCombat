// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_Hit_H_Front.h"

#include "Animation/AnimMontage.h"

UGA_Anbi_Hit_H_Front::UGA_Anbi_Hit_H_Front()
{
	// 默认受击蒙太奇：AMT_Hit_H_Front（重击正面受击（AMT_Hit_H_Front，自带根位移 -203cm））
	HitMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_Hit_H_Front.AMT_Hit_H_Front")));
}
