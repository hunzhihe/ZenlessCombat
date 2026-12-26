// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCCombatCameraTypes.generated.h"

/**
 * 独立战斗相机系统 · 配置与纯数学（ZC_Presentation）。
 *
 * 设计参考（ZZZ 风格动作战斗镜头）：
 *   把镜头拆成 7 个子项，由独立相机导演统一计算最终 POV：
 *     1) 跟随目标 FollowTarget（当前上场角色）
 *     2) 观察目标 LookAt（角色与敌人焦点的混合）
 *     3) 战斗偏移（后置 / 侧置 / 高度）
 *     4) 旋转（跟随鼠标视角环绕，位置/旋转分别平滑）
 *     5) FOV（按状态平滑过渡）
 *     6) 碰撞遮挡（从支点向期望位置扫掠，避免穿墙 / 被角色挤到脸上）
 *     7) 特殊动作镜头控制（换人时间轴、镜头震动等）
 *   位置用指数平滑：P(t+Δt) = P(t) + (P_Target - P(t)) * (1 - e^(-k·Δt))；
 *   旋转用 RInterpTo（最短路径）；FOV 用 FInterpTo。
 *
 * 本文件只放数据与纯逻辑函数（可自动化测试），实际采样/扫掠在 AZCCombatCameraDirector。
 */

/** 常规战斗镜头配置（正常跟随） */
USTRUCT(BlueprintType)
struct ZC_PRESENTATION_API FZCCameraFollowConfig
{
	GENERATED_BODY()

	/** 角色后方距离（cm）：沿视角前向的反方向后退 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "偏移", meta = (ClampMin = "0.0"))
	float BackDistance = 400.0f;

	/** 横向偏移（cm，正数偏向角色右侧，类似越肩/构图偏移） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "偏移", meta = (ClampMin = "0.0"))
	float SideOffset = 65.0f;

	/** 高度偏移（cm，世界向上） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "偏移")
	float HeightOffset = 150.0f;

	/** 观察支点高度偏移（相对角色胶囊中心，cm）：角色胶囊中心已在半身处，默认 0 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "偏移")
	float PivotHeightOffset = 0.0f;

	/** 正常跟随位置平滑速度（指数平滑 k，建议 8~12） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "平滑", meta = (ClampMin = "0.0"))
	float FollowSpeed = 10.0f;

	/** 正常旋转平滑速度（RInterpTo speed，建议 8~15） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "平滑", meta = (ClampMin = "0.0"))
	float RotationSpeed = 12.0f;

	/** 常规战斗 FOV（度） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FOV", meta = (ClampMin = "10.0", ClampMax = "140.0"))
	float BaseFOV = 75.0f;

	/** FOV 平滑速度（FInterpTo speed） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FOV", meta = (ClampMin = "0.0"))
	float FOVInterpSpeed = 6.0f;

	/** 鼠标视角俯仰限制（度）：只限制相机环绕角，不改控制器输入 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "旋转", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float MinPitch = -80.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "旋转", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float MaxPitch = 30.0f;

	/** 观察敌人焦点的基础权重 α（建议 0.15~0.35；无敌人 / 超出范围时为 0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "敌人焦点", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EnemyLookBaseWeight = 0.25f;

	/** 敌人焦点最大距离（cm）：超出后不参与构图 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "敌人焦点", meta = (ClampMin = "0.0"))
	float EnemyLookMaxDistance = 900.0f;

	/** 敌人焦点点的高度偏移（cm，从敌人胶囊中心向上，对准躯干） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "敌人焦点")
	float EnemyFocusHeightOffset = 20.0f;

	/** 焦点权重平滑速度（随敌人靠近/远离、目标切换渐变） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "敌人焦点", meta = (ClampMin = "0.0"))
	float LookAtWeightInterpSpeed = 4.0f;

	/** 前摇中的敌人优先级加分（cm，等效缩短距离，优先构图正在攻击的敌人） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "敌人焦点", meta = (ClampMin = "0.0"))
	float EnemyWindupPriorityBonus = 250.0f;

	/** 是否开启镜头碰撞遮挡 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "碰撞")
	bool bEnableCameraCollision = true;

	/** 镜头碰撞球半径（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "碰撞", meta = (ClampMin = "1.0"))
	float CameraCollisionRadius = 16.0f;
};

/**
 * 换人镜头时间轴配置（参考 ZZZ 换人镜头建议，不是官方实测值）：
 *   T=0 ~ HoldOldTargetDelay              ：镜头仍跟随旧角色（A 退场开始），位置不动
 *   HoldOldTargetDelay ~ TransitionDuration：跟随目标缓动到新角色（B 入场），速度用 SwitchFollowSpeed（较慢避免跳动），
 *                                            FOV 过渡到 SwitchFOV
 *   TransitionDuration 之后                ：进入 B 的常规跟随模式，FOV 回到 BaseFOV
 * 时间单位：秒。
 */
USTRUCT(BlueprintType)
struct ZC_PRESENTATION_API FZCCameraSwitchConfig
{
	GENERATED_BODY()

	/** 是否开启换人镜头时间轴（false = 立刻把跟随目标换成新角色并按常规速度跟随） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头")
	bool bEnableSwitchTransition = true;

	/** 先保持跟随旧角色的时长（秒，建议 0.08~0.12） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头", meta = (ClampMin = "0.0"))
	float HoldOldTargetDelay = 0.10f;

	/** 换人镜头过渡总时长（秒，建议 0.35~0.55） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头", meta = (ClampMin = "0.0"))
	float TransitionDuration = 0.45f;

	/** 换人过渡期间的位置跟随速度（指数平滑 k，建议 5~8，比常规慢） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头", meta = (ClampMin = "0.0"))
	float SwitchFollowSpeed = 6.5f;

	/** 换人过渡期间的旋转平滑速度（RInterpTo speed，建议 6~10） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头", meta = (ClampMin = "0.0"))
	float SwitchRotationSpeed = 8.0f;

	/** 换人过渡期间的 FOV（度，建议 76~80） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头", meta = (ClampMin = "10.0", ClampMax = "140.0"))
	float SwitchFOV = 77.0f;
};

/** 镜头震动参数（可叠加，按时间衰减到 0） */
USTRUCT(BlueprintType)
struct ZC_PRESENTATION_API FZCCameraShakeParams
{
	GENERATED_BODY()

	FZCCameraShakeParams() = default;

	FZCCameraShakeParams(float InLocationAmplitude, float InRotationAmplitude, float InDuration, float InFrequency)
		: LocationAmplitude(InLocationAmplitude)
		, RotationAmplitude(InRotationAmplitude)
		, Duration(InDuration)
		, Frequency(InFrequency)
	{
	}

	/** 位置振幅（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "震动", meta = (ClampMin = "0.0"))
	float LocationAmplitude = 4.0f;

	/** 旋转振幅（度） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "震动", meta = (ClampMin = "0.0"))
	float RotationAmplitude = 0.8f;

	/** 持续时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "震动", meta = (ClampMin = "0.0"))
	float Duration = 0.20f;

	/** 抖动频率（Hz） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "震动", meta = (ClampMin = "0.0"))
	float Frequency = 22.0f;
};

/** 换人镜头时间轴阶段 */
UENUM(BlueprintType)
enum class EZCCameraSwitchPhase : uint8
{
	/** 未处于换人过渡 */
	Inactive		UMETA(DisplayName = "无换人过渡"),
	/** 保持跟随旧角色（A 退场开始） */
	HoldOldTarget	UMETA(DisplayName = "保持旧目标"),
	/** 跟随目标缓动到新角色（B 入场） */
	BlendingToNewTarget	UMETA(DisplayName = "过渡到新目标"),
	/** 过渡完成，进入新角色常规跟随 */
	Finished		UMETA(DisplayName = "过渡完成")
};

/**
 * 相机纯逻辑（无世界/无状态依赖，自动化测试锁定公式与边界）。
 */
namespace ZCCameraMath
{
	/** 指数平滑系数：1 - e^(-Speed·Δt)；Speed 或 Δt <= 0 返回 0 */
	inline float ComputeSmoothAlpha(float Speed, float DeltaTime)
	{
		if (Speed <= 0.0f || DeltaTime <= 0.0f)
		{
			return 0.0f;
		}
		return 1.0f - FMath::Exp(-Speed * DeltaTime);
	}

	/** 位置指数平滑：Current → Target 按 1 - e^(-Speed·Δt) 比例靠近 */
	inline FVector SmoothLocation(const FVector& Current, const FVector& Target, float Speed, float DeltaTime)
	{
		return FMath::Lerp(Current, Target, ComputeSmoothAlpha(Speed, DeltaTime));
	}

	/** 旋转平滑（RInterpTo，最短路径）；位置与旋转分别处理 */
	inline FRotator SmoothRotation(const FRotator& Current, const FRotator& Target, float Speed, float DeltaTime)
	{
		if (Speed <= 0.0f || DeltaTime <= 0.0f)
		{
			return Current;
		}
		return FMath::RInterpTo(Current, Target, DeltaTime, Speed);
	}

	/** 限制相机环绕使用的控制旋转：Roll 归零，Pitch 夹到 [MinPitch, MaxPitch]，Yaw 归一化 */
	inline FRotator ClampOrbitRotation(const FRotator& ControlRotation, float MinPitch, float MaxPitch)
	{
		const float SafeMin = FMath::Clamp(FMath::Min(MinPitch, MaxPitch), -89.0f, 89.0f);
		const float SafeMax = FMath::Clamp(FMath::Max(MinPitch, MaxPitch), -89.0f, 89.0f);
		FRotator Result = ControlRotation;
		Result.Roll = 0.0f;
		Result.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Result.Pitch), SafeMin, SafeMax);
		Result.Yaw = FRotator::NormalizeAxis(Result.Yaw);
		return Result;
	}

	/** 水平右向量（只取 Yaw，俯仰不影响横向偏移方向） */
	inline FVector ComputeHorizontalRight(const FRotator& Rotation)
	{
		const FRotator YawRotation(0.0f, Rotation.Yaw, 0.0f);
		return FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	}

	/**
	 * 环绕相机位置：Pivot − 前向·BackDistance + 水平右向·SideOffset + 世界Up·HeightOffset
	 * （前向 = 控制旋转前向，鼠标俯仰决定相机在球面上的高度/角度；
	 *   俯视时 -Forward 指向上方，相机自然移到角色上方）
	 */
	inline FVector ComputeOrbitCameraLocation(const FVector& Pivot, const FRotator& ControlRotation, float BackDistance, float SideOffset, float HeightOffset)
	{
		const FVector Forward = ControlRotation.Vector();
		const FVector Right = ComputeHorizontalRight(ControlRotation);
		return Pivot - Forward * BackDistance + Right * SideOffset + FVector(0.0f, 0.0f, HeightOffset);
	}

	/** 从相机位置看向目标点的旋转（零向量返回零旋转） */
	inline FRotator ComputeLookAtRotation(const FVector& CameraLocation, const FVector& LookAtLocation)
	{
		const FVector Direction = LookAtLocation - CameraLocation;
		return Direction.IsNearlyZero() ? FRotator::ZeroRotator : Direction.Rotation();
	}

	/**
	 * 敌人焦点权重：无敌人 / 权重<=0 / 超出最大距离 → 0；
	 * 范围内按距离衰减：最远保留 50% 基础权重，越近越高（避免远处敌人把构图拉偏，也避免突然丢失目标）。
	 */
	inline float ComputeLookAtWeight(bool bHasEnemy, float EnemyDistance, float MaxDistance, float BaseWeight)
	{
		if (!bHasEnemy || BaseWeight <= 0.0f || MaxDistance <= 0.0f)
		{
			return 0.0f;
		}
		if (EnemyDistance < 0.0f || EnemyDistance > MaxDistance)
		{
			return 0.0f;
		}
		const float Ratio = FMath::Clamp(EnemyDistance / MaxDistance, 0.0f, 1.0f);
		return BaseWeight * FMath::Lerp(1.0f, 0.5f, Ratio);
	}

	/** 混合注视点：LookAt = (1-α)·Pivot + α·EnemyFocus */
	inline FVector ComputeBlendedLookAt(const FVector& Pivot, const FVector& EnemyFocus, float Weight)
	{
		return FMath::Lerp(Pivot, EnemyFocus, FMath::Clamp(Weight, 0.0f, 1.0f));
	}

	/** 换人镜头阶段判定（Elapsed < 0 视为未在换人过渡） */
	inline EZCCameraSwitchPhase EvaluateSwitchPhase(float Elapsed, float HoldOldDelay, float TransitionDuration)
	{
		if (Elapsed < 0.0f)
		{
			return EZCCameraSwitchPhase::Inactive;
		}
		const float Hold = FMath::Max(HoldOldDelay, 0.0f);
		const float Total = FMath::Max(TransitionDuration, Hold);
		if (Elapsed < Hold)
		{
			return EZCCameraSwitchPhase::HoldOldTarget;
		}
		if (Elapsed < Total)
		{
			return EZCCameraSwitchPhase::BlendingToNewTarget;
		}
		return EZCCameraSwitchPhase::Finished;
	}

	/**
	 * 换人过程中的目标 FOV：
	 *   关闭过渡 / 未开始 → BaseFOV；保持旧目标阶段 → BaseFOV；
	 *   过渡到新目标阶段 → SwitchFOV；过渡结束 → BaseFOV。
	 */
	inline float ComputeSwitchFOV(float Elapsed, bool bTransitionEnabled, float HoldOldDelay, float TransitionDuration, float BaseFOV, float SwitchFOV)
	{
		if (!bTransitionEnabled)
		{
			return BaseFOV;
		}
		const EZCCameraSwitchPhase Phase = EvaluateSwitchPhase(Elapsed, HoldOldDelay, TransitionDuration);
		return Phase == EZCCameraSwitchPhase::BlendingToNewTarget ? SwitchFOV : BaseFOV;
	}

	/** 镜头震动位置偏移（确定性多正弦噪声 × 二次包络衰减；到点/振幅为 0 返回零向量） */
	inline FVector ComputeShakeLocationOffset(float Elapsed, float Duration, float Amplitude, float Frequency, int32 Seed)
	{
		if (Duration <= 0.0f || Elapsed < 0.0f || Elapsed >= Duration || Amplitude == 0.0f)
		{
			return FVector::ZeroVector;
		}
		const float Envelope = FMath::Square(1.0f - FMath::Clamp(Elapsed / Duration, 0.0f, 1.0f));
		const float Phase = Elapsed * FMath::Max(Frequency, 0.0f);
		const float S = static_cast<float>(Seed) * 1.37f;
		const float X = FMath::Sin(Phase + S) * 0.6f + FMath::Sin(Phase * 2.13f + S * 1.7f) * 0.4f;
		const float Y = FMath::Sin(Phase * 1.31f + S * 2.3f) * 0.6f + FMath::Sin(Phase * 2.71f + S * 0.9f) * 0.4f;
		const float Z = FMath::Sin(Phase * 1.67f + S * 3.1f) * 0.6f + FMath::Sin(Phase * 3.11f + S * 1.3f) * 0.4f;
		return FVector(X, Y, Z) * (Amplitude * Envelope);
	}

	/** 镜头震动旋转偏移（度；与位置用不同相位，避免同向移动显得机械） */
	inline FRotator ComputeShakeRotationOffset(float Elapsed, float Duration, float RotationAmplitude, float Frequency, int32 Seed)
	{
		if (Duration <= 0.0f || Elapsed < 0.0f || Elapsed >= Duration || RotationAmplitude == 0.0f)
		{
			return FRotator::ZeroRotator;
		}
		const float Envelope = FMath::Square(1.0f - FMath::Clamp(Elapsed / Duration, 0.0f, 1.0f));
		const float Phase = Elapsed * FMath::Max(Frequency, 0.0f);
		const float S = static_cast<float>(Seed) * 2.11f + 0.7f;
		const float Pitch = FMath::Sin(Phase * 1.13f + S) * 0.65f + FMath::Sin(Phase * 2.47f + S * 1.9f) * 0.35f;
		const float Yaw = FMath::Sin(Phase * 0.93f + S * 2.7f) * 0.65f + FMath::Sin(Phase * 2.23f + S * 1.1f) * 0.35f;
		const float Roll = FMath::Sin(Phase * 1.41f + S * 3.3f) * 0.7f + FMath::Sin(Phase * 2.89f + S * 0.5f) * 0.3f;
		const float Scale = RotationAmplitude * Envelope;
		return FRotator(Pitch * Scale, Yaw * Scale, Roll * Scale);
	}
}
