// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
// 属性访问器宏（GAMEPLAYATTRIBUTE_*）内部依赖 ASC 的完整类型声明
#include "AbilitySystemComponent.h"
#include "ZCAttributeSet.generated.h"

/** 属性访问器：生成 Get/Set/Init 与 FGameplayAttribute 静态函数 */
#define ZC_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

/**
 * 角色基础属性集。
 *
 * 阶段一只包含战斗闭环必需的四项：
 *   Health / MaxHealth —— 生命值，Health 被限制在 [0, MaxHealth]
 *   Attack             —— 攻击力，参与伤害计算
 *   Defense            —— 防御力，参与伤害计算
 *
 * 注意：所有属性修改都必须走 GameplayEffect，不要直接改字段，
 * 否则 PreAttributeChange / PostGameplayEffectExecute 不会触发，削减与死亡判定会漏。
 */
UCLASS()
class ZC_COMBAT_API UZCAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UZCAttributeSet();

	// ---------------- 生命 ----------------
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData Health;

	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData MaxHealth;

	// ---------------- 攻击 / 防御 / 失衡 ----------------
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData Attack;

	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData Defense;

	/** 失衡强度（Impact）：攻击命中/弹刀时换算失衡累积量的基础值（阶段四使用） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData Impact;

	// ---------------- 资源（阶段四/五使用） ----------------
	/** 能量：施放强化特殊技等消耗，命中/近距离开火恢复 */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData Energy;

	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData MaxEnergy;

	/** 喧响值：终结技能量（ZZZ 的 Decibel） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData Decibel;

	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData MaxDecibel;

	/**
	 * 支援点数（参考 ZZZ / CodeZ：队伍共享资源，上限 6，不自动回复）。
	 * 阶段四单角色：暂存在玩家属性集上；连携技回复 +1；阶段五换人/极限支援时消耗。
	 */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData SupportPoints;

	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData MaxSupportPoints;

	// ---------------- 失衡（阶段四） ----------------
	/** 当前失衡值：每次命中累积 Impact × DazeMultiplier，达到 MaxDaze 进入失衡 */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData Daze;

	/** 失衡阈值：失衡值上限，进入失衡后随失衡结束清零 */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Attributes")
	FGameplayAttributeData MaxDaze;

	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, Health)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, MaxHealth)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, Attack)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, Defense)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, Impact)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, Energy)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, MaxEnergy)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, Decibel)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, MaxDecibel)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, SupportPoints)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, MaxSupportPoints)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, Daze)
	ZC_ATTRIBUTE_ACCESSORS(UZCAttributeSet, MaxDaze)

	/**
	 * 属性即将变化时调用：在这里做范围裁剪。
	 * 这里改的是"最终值"，不会写回 BaseValue，所以每次修改都要重新裁一次。
	 */
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;

	/**
	 * GameplayEffect 结算之后调用：阶段一在这里处理死亡判定与调试输出。
	 * 注意：该函数只在"由 GE 引起"的修改后触发，直接 SetHealth 不会进来。
	 */
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

private:
	/** 把数值钳制在合法区间，避免出现负血或超上限 */
	void ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const;
};
