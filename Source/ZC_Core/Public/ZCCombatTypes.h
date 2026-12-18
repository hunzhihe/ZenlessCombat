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

/** 一次近战接触点确认的结果（敌人接触帧结算 / 自动化测试用） */
UENUM(BlueprintType)
enum class EZCMeleeContactResult : uint8
{
	Miss		UMETA(DisplayName = "落空（目标不在判定内）"),
	IgnoredDead	UMETA(DisplayName = "目标已死亡：忽略"),
	Hit			UMETA(DisplayName = "命中（已结算伤害与受击）"),
	Parried		UMETA(DisplayName = "被招架（弹刀成功）"),
	Dodged		UMETA(DisplayName = "被无敌帧挡下（闪避）")
};

/**
 * 单攻击键对应的技能槽位；枚举顺序即优先级（越靠前越优先）。
 * 参考 CodeZ / 知乎《绝区零》拆解：连携技 QTE > 支援追击 > 闪避反击 > 角色专属派生 > 冲刺攻击 > 普通攻击。
 */
UENUM(BlueprintType)
enum class EZCAttackInputSlot : uint8
{
	/** 连携技 QTE：重击失衡敌人后窗口内按攻击键（阶段四） */
	ChainAttack			UMETA(DisplayName = "连携技"),
	AssistFollowUp		UMETA(DisplayName = "支援追击"),
	DodgeCounter		UMETA(DisplayName = "闪避反击"),
	CharacterSpecific	UMETA(DisplayName = "角色专属派生"),
	DashAttack			UMETA(DisplayName = "冲刺攻击"),
	NormalAttack		UMETA(DisplayName = "普通攻击")
};

/**
 * 纯逻辑：按优先级选本次左键对应的槽位（第一个可用项生效）。
 * 尚未实现的槽位传 false；后续接入特殊技/支援追击时只改输入处理里的可用性判断。
 */
inline EZCAttackInputSlot ZCResolveAttackInputSlot(
	bool bChainAttackAvailable,
	bool bAssistFollowUpAvailable,
	bool bDodgeCounterAvailable,
	bool bCharacterSpecificAvailable,
	bool bDashAttackAvailable)
{
	if (bChainAttackAvailable)
	{
		return EZCAttackInputSlot::ChainAttack;
	}
	if (bAssistFollowUpAvailable)
	{
		return EZCAttackInputSlot::AssistFollowUp;
	}
	if (bDodgeCounterAvailable)
	{
		return EZCAttackInputSlot::DodgeCounter;
	}
	if (bCharacterSpecificAvailable)
	{
		return EZCAttackInputSlot::CharacterSpecific;
	}
	if (bDashAttackAvailable)
	{
		return EZCAttackInputSlot::DashAttack;
	}
	return EZCAttackInputSlot::NormalAttack;
}

/** 槽位名（日志用） */
inline const TCHAR* ZCAttackInputSlotToString(EZCAttackInputSlot Slot)
{
	switch (Slot)
	{
	case EZCAttackInputSlot::ChainAttack:		return TEXT("ChainAttack");
	case EZCAttackInputSlot::AssistFollowUp:	return TEXT("AssistFollowUp");
	case EZCAttackInputSlot::DodgeCounter:		return TEXT("DodgeCounter");
	case EZCAttackInputSlot::CharacterSpecific:	return TEXT("CharacterSpecific");
	case EZCAttackInputSlot::DashAttack:		return TEXT("DashAttack");
	default:									return TEXT("NormalAttack");
	}
}

/** 纯逻辑：资源增量裁剪（能量 / 喧响值 / 支援点共用）：Current + Delta 夹在 [0, MaxValue] */
inline float ZCApplyResourceGain(float Current, float Delta, float MaxValue)
{
	return FMath::Clamp(Current + Delta, 0.0f, FMath::Max(MaxValue, 0.0f));
}

/**
 * 纯逻辑：本次按 E 是否升级为强化特殊技（消耗必须 > 0 且能量 ≥ 消耗）。
 * 能量不足时退化为普通特殊技（不消耗能量）；消耗配置为 0/负视为禁用强化。
 */
inline bool ZCCanUseEnhancedSpecial(float CurrentEnergy, float EnergyCost)
{
	return EnergyCost > 0.0f && CurrentEnergy + KINDA_SMALL_NUMBER >= EnergyCost;
}

/** 纯逻辑：喧响值是否已满（满值才可释放终结技；上限 <= 0 视为不可释放） */
inline bool ZCIsUltimateReady(float CurrentDecibel, float MaxDecibel)
{
	return MaxDecibel > 0.0f && CurrentDecibel + KINDA_SMALL_NUMBER >= MaxDecibel;
}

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

	/** 本次命中累积的失衡值（= 攻方 Impact × DazeMultiplier；0 表示不结算失衡链路） */
	UPROPERTY(BlueprintReadWrite, Category = "ZC|Combat")
	float DazeDamage = 0.0f;

	/** 是否重击（阶段四）：重击命中失衡中的敌人会触发连携技 QTE 窗口 */
	UPROPERTY(BlueprintReadWrite, Category = "ZC|Combat")
	bool bHeavyAttack = false;
};
