// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCComboTypes.generated.h"

class UAnimMontage;

/**
 * 连招中单段的配置。
 *
 * 时间采用「归一化比例」而不是绝对秒数——这是为了让命中点跟着动画走：
 * 动画多长，这一段的判定/窗口就按同样的百分比落在对应位置，
 * 换动作、改动画长度都不用重新调表。
 *
 * 一帧内的相对位置（都取 0~1，相对于本段总时长）：
 *
 *   0 ──── HitRatio ──── WindowStartRatio ──────── WindowEndRatio ── 1
 *   | 起手   | 判定生效     | 可衔接窗口开始          | 窗口结束（段末）
 *
 * 约束（由访问器自动兜底）：
 *   - 窗口开始不早于命中时刻，避免"还没打出去就被取消"
 *   - 窗口结束不早于窗口开始
 */
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCComboSegment
{
	GENERATED_BODY()

	/**
	 * 本段只播放动画的前 N%（0.1~1，1 表示整段播完）。
	 * 配合"按动画长度定段时长"使用：动画里的多余收招会在到点时被下一段切掉，
	 * 用来把整套连招的总时长压回可接受范围。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float PlayRatio = 0.75f;

	/** 判定生效时刻占段时长的比例 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HitRatio = 0.30f;

	/** 连招窗口开始时刻占比 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WindowStartRatio = 0.35f;

	/** 连招窗口结束时刻占比；到点仍无输入则本段结束、连招中断 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WindowEndRatio = 0.95f;

	/**
	 * 判定窗口结束占比：判定从 HitRatio 开始，持续到这里。
	 * 期间逐帧扫掠武器轨迹，因此快速挥刀也不会漏判；
	 * 填成与 HitRatio 相同则退化为单帧判定。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TraceEndRatio = 0.45f;

	/**
	 * 兜底段时长（秒）：没有可用动画时使用（纯逻辑调试、资产缺失、自动化测试）。
	 * 有动画时这个值被忽略，段时长由「动画长度 × PlayRatio」决定。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.05"))
	float FallbackDuration = 0.60f;

	/** 本段伤害倍率，乘在攻防公式结果上 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0"))
	float DamageMultiplier = 1.0f;

	/** 本段失衡倍率（阶段四）：命中累积失衡值 = 攻方 Impact × 本值 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo", meta = (ClampMin = "0.0"))
	float DazeMultiplier = 1.0f;

	/**
	 * 本段是否重击（阶段四连携）：重击命中"失衡中"的敌人会打开连携技 QTE 窗口。
	 * 除显式标记外，连段最后一段（尾刀）默认视为重击（见 UZCComboComponent::IsCurrentSegmentHeavy）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo")
	bool bHeavyAttack = false;

	/** 本段对应的蒙太奇（每段独立蒙太奇模式下使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo")
	TSoftObjectPtr<UAnimMontage> Montage;

	/** 窗口开始占比的安全取值：不早于判定占比 */
	float GetEffectiveWindowStartRatio() const
	{
		return FMath::Max(WindowStartRatio, HitRatio);
	}

	/** 窗口结束占比的安全取值：不早于窗口开始占比 */
	float GetEffectiveWindowEndRatio() const
	{
		return FMath::Max(WindowEndRatio, GetEffectiveWindowStartRatio());
	}

	/** 判定窗口结束占比的安全取值：不早于判定开始占比 */
	float GetEffectiveTraceEndRatio() const
	{
		return FMath::Max(TraceEndRatio, HitRatio);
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
