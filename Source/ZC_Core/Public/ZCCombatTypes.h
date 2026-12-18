// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCCombatTypes.generated.h"

/**
 * 角色在战斗中的宏观状态。
 * 只描述"正在干什么"，不参与动画选择——动画由 ZC_Animation 依据状态自行决策。
 */
UENUM(BlueprintType)
enum class EZCCombatState : uint8
{
	Idle		UMETA(DisplayName = "待机"),
	Attacking	UMETA(DisplayName = "攻击中"),
	Dodging		UMETA(DisplayName = "闪避中"),
	Hit			UMETA(DisplayName = "受击中"),
	Staggered	UMETA(DisplayName = "失衡"),
	Dead		UMETA(DisplayName = "死亡")
};

/** 伤害来源类型，用于表现层选择特效/音效，也用于后续抗性计算。 */
UENUM(BlueprintType)
enum class EZCDamageType : uint8
{
	Melee		UMETA(DisplayName = "近战"),
	Skill		UMETA(DisplayName = "特殊技"),
	Ultimate	UMETA(DisplayName = "终结技"),
	Environment	UMETA(DisplayName = "环境")
};

/**
 * 受击方防御判定归类（在真正结算伤害之前）。
 * 优先级固定：死亡 > 招架窗口 > 无敌帧 > 正常命中（见 UZCCombatComponent::ClassifyDefenseOutcome）。
 */
UENUM(BlueprintType)
enum class EZCDefenseOutcome : uint8
{
	Hit				UMETA(DisplayName = "正常命中"),
	IgnoredByDead	UMETA(DisplayName = "目标已死亡：忽略"),
	Parried			UMETA(DisplayName = "招架窗口：弹刀判定"),
	DodgedByIFrame	UMETA(DisplayName = "无敌帧：闪避挡下")
};

/** 无敌帧挡下攻击时的细分类别 */
UENUM(BlueprintType)
enum class EZCDodgeOutcome : uint8
{
	NormalBlock		UMETA(DisplayName = "普通无敌挡下"),
	PerfectDodge	UMETA(DisplayName = "完美闪避")
};

/**
 * 一次伤害请求的完整描述。
 * 战斗组件先组装该结构（含攻防计算结果），再交给 GAS 结算，
 * 便于后续加入暴击、抗性、失衡倍率而不用改调用方。
 */
USTRUCT(BlueprintType)
struct ZC_CORE_API FZCDamageInfo
{
	GENERATED_BODY()

	/** 最终伤害值（已包含攻防、倍率计算） */
	UPROPERTY(BlueprintReadWrite, Category = "ZC|Combat")
	float Damage = 0.f;

	/** 伤害类型 */
	UPROPERTY(BlueprintReadWrite, Category = "ZC|Combat")
	EZCDamageType DamageType = EZCDamageType::Melee;

	/** 伤害来源 Actor（攻击者） */
	UPROPERTY(BlueprintReadWrite, Category = "ZC|Combat")
	TWeakObjectPtr<AActor> SourceActor = nullptr;

	/** 是否暴击（阶段一恒为 false，预留字段） */
	UPROPERTY(BlueprintReadWrite, Category = "ZC|Combat")
	bool bCritical = false;

	/** 是否命中造成硬直（精英/Boss 可据此忽略） */
	UPROPERTY(BlueprintReadWrite, Category = "ZC|Combat")
	bool bCauseHitReact = true;
};
