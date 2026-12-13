// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "ZCCombatTypes.h"
#include "ZCHitReactionInterface.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class UZCHitReactionInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * 受击反馈接口。
 *
 * 为什么用接口而不是直接 Cast 到 AZCBaseCharacter：
 * ZC_Combat 不能依赖 ZC_Characters（依赖方向是 Characters → Combat），
 * 所以由角色去实现这个接口，战斗组件只认接口。
 *
 * 调用时机：伤害 GE 已经结算完成之后（HP 已扣），
 * 实现方可以据此做受击动画、硬直、击退、打断技能等表现。
 */
class ZC_COMBAT_API IZCHitReactionInterface
{
	GENERATED_BODY()

public:
	/**
	 * 受到一次伤害后的反馈入口。
	 * @param DamageInfo   伤害信息（数值、来源 Actor、类型）
	 * @param HitDirection 受击方向（从攻击者指向被击者的水平单位向量），用于击退
	 */
	virtual void HandleHitReceived(const FZCDamageInfo& DamageInfo, const FVector& HitDirection) = 0;
};
