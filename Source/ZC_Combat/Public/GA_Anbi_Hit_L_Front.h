// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCHitReactionAbility.h"
#include "GA_Anbi_Hit_L_Front.generated.h"

/**
 * GA_Anbi_Hit_L_Front：Anbi 受击 GA · 轻受击·正面。
 *
 * 默认蒙太奇：AMT_Hit_L_Front（轻击正面受击（AMT_Hit_L_Front，自带根位移 -104cm））。
 * 触发：受击时由 UZCHitReactionAbility::SelectHitReactionAbilityClass 按「重/轻 + 背后/正面」选中；
 * 配置由 UZCCharacterDataAsset::HitReaction 对应字段下发，参数与规则见 UZCHitReactionAbility。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_Hit_L_Front : public UZCHitReactionAbility
{
	GENERATED_BODY()

public:
	UGA_Anbi_Hit_L_Front();

	/** 受击类型：LightFront */
	virtual EZCHitReactionKind GetHitReactionKind() const override { return EZCHitReactionKind::LightFront; }
};
