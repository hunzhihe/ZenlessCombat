// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCDamageGameplayEffect.h"

#include "GameplayEffectTypes.h"
#include "ZCAttributeSet.h"
#include "ZCGameplayTags.h"

UZCDamageGameplayEffect::UZCDamageGameplayEffect()
{
	// 瞬时效果：结算一次立即结束，不产生持续状态
	DurationPolicy = EGameplayEffectDurationType::Instant;

	// 对生命值做加法：SetByCaller 传入负值即为扣血
	FGameplayModifierInfo HealthModifier;
	HealthModifier.Attribute = UZCAttributeSet::GetHealthAttribute();
	HealthModifier.ModifierOp = EGameplayModOp::Additive;

	FSetByCallerFloat DamageMagnitude;
	DamageMagnitude.DataTag = ZCGameplayTags::Data_Damage;
	HealthModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(DamageMagnitude);

	Modifiers.Add(HealthModifier);

	// 说明：UE5.3 起 GE 的标签改由 UAssetTagsGameplayEffectComponent 承载，
	// 但 AddComponent 内部会 NewObject，在 CDO 构造函数里调用会触发
	// FObjectInitializer::AssertIfInConstructor。因此这里不再给 CDO 挂标签，
	// 阶段的实现策略：伤害效果靠类本身（UZCDamageGameplayEffect）识别，
	// 等进入表现层阶段后，再通过蓝图子类或运行时构造时添加标签组件。
}
