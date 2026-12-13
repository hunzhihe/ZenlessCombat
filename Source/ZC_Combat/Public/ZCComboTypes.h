// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCComboTypes.generated.h"

class UAnimMontage;

/**
 * 连招中单段的配置。
 *
 * 语义约定（时间均以"本段起手"为 0 点，单位秒）：
 *   [0, WindupTime)                 前摇：动作正在起手，尚未产生判定
 *   WindupTime                      判定生效时刻（真正做攻击检测、结算伤害）
 *   [WindowStart, WindowEnd]        连招窗口：这期间按下攻击键，可以衔接下一段
 *   WindowEnd                       本段结束；没有输入则连招中断、回到待机
 *
 * 为了保证"先打中再有窗口"，运行时会把 WindowStart 钳到不小于 WindupTime，
 * 因此配置里即使写反也不会出现"还没打出去就被取消"的情况。
 */
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCComboSegment
{
	GENERATED_BODY()

	/** 前摇时长：起手到判定生效 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0"))
	float WindupTime = 0.18f;

	/** 后摇时长：判定后到本段常规结束（窗口通常落在这段时间内） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0"))
	float RecoveryTime = 0.28f;

	/** 连招窗口开始时刻（相对本段起手） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0"))
	float ComboWindowStart = 0.12f;

	/** 连招窗口结束时刻（相对本段起手）；到点仍无输入则中断 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0"))
	float ComboWindowEnd = 0.5f;

	/** 本段伤害倍率，乘在攻防公式结果上 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0"))
	float DamageMultiplier = 1.0f;

	/**
	 * 本段对应的蒙太奇（阶段二后半段接动画时使用）。
	 * 当前纯逻辑版本不读取它，留字段是为了后续"接动画只加配置不改状态机"。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo")
	TSoftObjectPtr<UAnimMontage> Montage;

	/** 窗口开始时刻的安全取值：不早于判定生效时刻 */
	float GetEffectiveWindowStart() const
	{
		return FMath::Max(ComboWindowStart, WindupTime);
	}

	/** 窗口结束时刻的安全取值：不早于窗口开始，且不早于本段前摇 */
	float GetEffectiveWindowEnd() const
	{
		return FMath::Max(ComboWindowEnd, GetEffectiveWindowStart());
	}
};

/** 连招运行时的阶段，仅用于调试与状态查询 */
UENUM(BlueprintType)
enum class EZCComboPhase : uint8
{
	Idle		UMETA(DisplayName = "空闲"),
	Windup		UMETA(DisplayName = "前摇"),
	Recovery	UMETA(DisplayName = "后摇")
};

/**
 * 连招衔接方式，决定"窗口内按下攻击键"如何生效。
 *
 * 两种都是业界常见做法，手感差别很大，按项目需要选：
 */
UENUM(BlueprintType)
enum class EZCComboChainMode : uint8
{
	/**
	 * 取消后摇：窗口内按键立即衔接下一段，本段剩余后摇被砍掉。
	 * 手感脆、跟手，绝区零/鬼泣这类高速动作游戏的做法。
	 */
	CancelWindow	UMETA(DisplayName = "窗口内立即衔接（取消后摇）"),

	/**
	 * 排队衔接：按键先缓存，等本段完整播完再自动接上下一段。
	 * 动作完整、节奏稳定，适合偏"读招/打完整套"的体验。
	 */
	QueueAtEnd		UMETA(DisplayName = "输入排队，本段播完再衔接")
};
