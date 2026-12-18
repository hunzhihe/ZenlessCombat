// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCDazeGameplayEffect.h"

#include "GameplayEffectTypes.h"
#include "ZCAttributeSet.h"
#include "ZCGameplayTags.h"

UZCDazeGameplayEffect::UZCDazeGameplayEffect()
{
	// 瞬时效果：结算一次立即结束，不产生持续状态
	DurationPolicy = EGameplayEffectDurationType::Instant;

	// 对失衡值做加法：SetByCaller 传入正值
	FGameplayModifierInfo DazeModifier;
	DazeModifier.Attribute = UZCAttributeSet::GetDazeAttribute();
	DazeModifier.ModifierOp = EGameplayModOp::Additive;

	FSetByCallerFloat DazeMagnitude;
	DazeMagnitude.DataTag = ZCGameplayTags::Data_Daze;
	DazeModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(DazeMagnitude);

	Modifiers.Add(DazeModifier);
}
