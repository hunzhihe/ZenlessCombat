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

/** 常规战斗镜头配置（正常跟随 / 主机位） */
USTRUCT(BlueprintType)
struct ZC_PRESENTATION_API FZCCameraFollowConfig
{
	GENERATED_BODY()

	/**
	 * 主机位环绕距离（cm）：相机固定在角色支点 600cm 处；
	 * 鼠标只改变视角（环绕角），相对角色的距离保持不变（球面环绕）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "主机位", meta = (ClampMin = "0.0"))
	float OrbitDistance = 600.0f;

	/**
	 * 主机位默认俯仰角（度）：-45 = 位于角色正后方 45° 俯视（默认主机位）；
	 * 鼠标上下移动在控制旋转 Pitch 上叠加，再夹到 [MinPitch, MaxPitch]
	 * （例如鼠标拉满到角色正上方时环绕俯仰约为 -89°）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "主机位", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float DefaultPitch = -45.0f;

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

	/** 环绕俯仰下限（度）：-89 允许鼠标把视角拉到角色正上方俯视 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "旋转", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float MinPitch = -89.0f;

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
 * 换人镜头配置（P1 普通换人）：
 *   按下换人键后立即把主机位切到 B（B 的主机位 = 同样的 600cm 环绕距离 + 继承 A 时刻的环绕视角；
 *   例如换人前鼠标把视角从正后方 45° 俯视改到正上方，换人后 B 的主机位仍是正上方俯视）。
 *   过渡由位置/旋转平滑完成（不使用 FOV 跳变；SwitchFOV 默认与 BaseFOV 相同，留给后续特殊换人使用）。
 *   时间轴保留：HoldOldTargetDelay 之后进入缓动阶段，TransitionDuration 后结束回到常规跟随速度。
 * 时间单位：秒。
 */
USTRUCT(BlueprintType)
struct ZC_PRESENTATION_API FZCCameraSwitchConfig
{
	GENERATED_BODY()

	/** 是否开启换人镜头时间轴（false = 立刻把跟随目标换成新角色并按常规速度跟随） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头")
	bool bEnableSwitchTransition = true;

	/** 按下换人键后先保持跟随旧角色的时长（秒；P1 普通换人为 0 = 立即切到 B 主机位） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头", meta = (ClampMin = "0.0"))
	float HoldOldTargetDelay = 0.0f;

	/** 换人镜头过渡总时长（秒，建议 0.35~0.55） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头", meta = (ClampMin = "0.0"))
	float TransitionDuration = 0.45f;

	/** 换人过渡期间的位置跟随速度（指数平滑 k，建议 5~8，比常规慢） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头", meta = (ClampMin = "0.0"))
	float SwitchFollowSpeed = 6.5f;

	/** 换人过渡期间的旋转平滑速度（RInterpTo speed，建议 6~10） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头", meta = (ClampMin = "0.0"))
	float SwitchRotationSpeed = 8.0f;

	/** 换人过渡期间的 FOV（度）：P1 普通换人保持主机位 FOV 不变（默认 75 = BaseFOV）；特殊换人可另调 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "换人镜头", meta = (ClampMin = "10.0", ClampMax = "140.0"))
	float SwitchFOV = 75.0f;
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

/** 轻击弹刀（GA_Parry_L）镜头阶段 */
UENUM(BlueprintType)
enum class EZCLightParryCameraPhase : uint8
{
	/** 未处于轻击弹刀镜头 */
	Inactive				UMETA(DisplayName = "无"),
	/** 等待"招架支援弹刀瞬间"通知：停在开始视角并持续缩进 WaitPushInDistance */
	WaitingMoment			UMETA(DisplayName = "等待弹刀瞬间（开始视角缩进）"),
	/** 已触发瞬间通知：切到瞬间视角 + 规律震动（幅度由大到小，持续到攻击序列结束） */
	MomentShaking			UMETA(DisplayName = "瞬间视角震动"),
	/** 收招序列期间自然过渡回主视角相机 */
	ReturningToMain			UMETA(DisplayName = "回归主视角")
};

/**
 * 轻击弹刀（GA_Parry_L）镜头配置（仅等待缩进 / 瞬间震动 / 收招回归参数）。
 *
 * 相机机位（5 个 UCameraComponent）定义在角色类 AZCPlayerCharacter 上，可在角色蓝图视口中直接
 * 拖动/旋转调节，相机导演运行时直接读取它们相对角色支点（胶囊中心）的局部 Transform：
 *   1) MainViewCamera：主视角基准（常规主机位 FollowConfig 的基准距离/俯仰/偏航偏移）；
 *   2) ParryStartLeftCamera / ParryStartRightCamera：招架支援开始视角（左 / 右）；
 *   3) ParryMomentLeftCamera / ParryMomentRightCamera：招架支援瞬间视角（左 / 右特写）。
 *
 * 时间轴（适配不定时长攻击序列）：
 *   - GA 触发：经 ToStartViewBlendDuration 自然过渡到开始视角；等待敌人攻击判定到达期间共缩进 WaitPushInDistance cm；
 *   - 触发动画通知"招架支援弹刀瞬间"：经 ToMomentViewBlendDuration 自然过渡到瞬间视角，
 *     镜头规律震动（幅度由大到小）直到攻击序列结束；
 *   - 收招序列期间自然过渡回主视角；收招被打断/GA 结束立刻切回主视角。
 */
USTRUCT(BlueprintType)
struct ZC_PRESENTATION_API FZCLightParryCameraConfig
{
	GENERATED_BODY()

	// ---------------- 视角过渡（自然过渡，避免硬切） ----------------
	/** GA 触发时 主视角 → 开始视角 的过渡时长（秒；0 = 直接切换） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "视角过渡", meta = (ClampMin = "0.0"))
	float ToStartViewBlendDuration = 0.15f;

	/** 触发弹刀瞬间通知时 开始视角（当前缩进位置）→ 瞬间视角 的过渡时长（秒；0 = 直接切换） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "视角过渡", meta = (ClampMin = "0.0"))
	float ToMomentViewBlendDuration = 0.12f;

	// ---------------- 重击弹刀：被击退期间相机逐渐向角色缩进 ----------------
	/**
	 * 重击弹刀（GA_Parry_H）被击退阶段（State.AssistParryKnockback / HeavyFreezeDuration 1s 内）
	 * 相机从瞬间视角沿指向角色支点方向逐渐缩进的总距离（cm）；随击退进度 smootherstep 推进，击退结束后保持缩进。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "重击弹刀", meta = (ClampMin = "0.0"))
	float HeavyKnockbackPushInDistance = 30.0f;

	/**
	 * 重击弹刀瞬间震动时长（秒）：从敌人判定到达（OnParrySuccess）起算、位于击退之前；
	 * 震动幅度在该时长内由大衰减到 0（规律正弦 × (1−进度)），之后击退期间及击退恢复播放后均不震动。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "重击弹刀", meta = (ClampMin = "0.0"))
	float HeavyImpactShakeDuration = 0.12f;

	// ---------------- 等待弹刀瞬间：开始视角缩进 ----------------
	/** 等待期间从开始视角沿指向角色支点方向缩进的总距离（cm，默认 50） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "等待缩进", meta = (ClampMin = "0.0"))
	float WaitPushInDistance = 50.0f;

	/** 完成上述缩进所需时长（秒；smootherstep 缓动，超过该时长保持最大缩进量；默认 0.4s 对齐敌人 0.4s 前摇，判定到达时恰好缩进到位） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "等待缩进", meta = (ClampMin = "0.0"))
	float WaitPushInDuration = 0.4f;

	// ---------------- 瞬间视角：规律震动（幅度由大到小，到攻击序列结束停止） ----------------
	/** 震动初始位置振幅（cm，沿相机右方向；随攻击序列进度线性衰减到 0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "瞬间震动", meta = (ClampMin = "0.0"))
	float ShakeLocationAmplitude = 5.0f;

	/** 震动初始旋转振幅（度；随攻击序列进度线性衰减到 0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "瞬间震动", meta = (ClampMin = "0.0"))
	float ShakeRotationAmplitude = 1.2f;

	/** 震动频率（Hz；规律正弦震动） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "瞬间震动", meta = (ClampMin = "0.0"))
	float ShakeFrequency = 20.0f;

	// ---------------- 收招回归主视角 ----------------
	/**
	 * 收招阶段回归主视角的过渡时长（秒）：
	 * 0 = 跟随整个收招序列进度（收招开始 Alpha=0，蒙太奇播完 Alpha=1 恰好回到主视角）；
	 * >0 = 固定时长内完成回归（不超过收招序列结束）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "回归主视角", meta = (ClampMin = "0.0"))
	float ReturnBlendDuration = 0.0f;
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

	/**
	 * 主机位环绕角：
	 *   Yaw   = 鼠标控制旋转 Yaw（视角朝向由鼠标决定，换人后沿用同一控制旋转 → 视角自动继承）
	 *   Pitch = 鼠标控制旋转 Pitch + 主机位默认俯仰 DefaultPitch（默认 -45° = 正后方 45° 俯视）
	 *           再夹到 [MinPitch, MaxPitch]（-89 允许鼠标把视角拉到角色正上方）
	 *   Roll  = 0
	 */
	inline FRotator ComputeOrbitRotation(const FRotator& ControlRotation, float DefaultPitch, float MinPitch, float MaxPitch)
	{
		const float SafeMin = FMath::Clamp(FMath::Min(MinPitch, MaxPitch), -89.0f, 89.0f);
		const float SafeMax = FMath::Clamp(FMath::Max(MinPitch, MaxPitch), -89.0f, 89.0f);
		FRotator Result = ControlRotation;
		Result.Roll = 0.0f;
		Result.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Result.Pitch) + DefaultPitch, SafeMin, SafeMax);
		Result.Yaw = FRotator::NormalizeAxis(Result.Yaw);
		return Result;
	}

	/**
	 * 主机位环绕位置（球面）：Pivot − 环绕朝向·OrbitDistance。
	 * 相机始终以恒定距离 OrbitDistance 绕角色支点：默认俯仰 -45° 时即在角色正后方 45°、600cm 处；
	 * 鼠标仅改变环绕角（视角），相对角色距离不变。
	 */
	inline FVector ComputeOrbitCameraLocation(const FVector& Pivot, const FRotator& OrbitRotation, float OrbitDistance)
	{
		return Pivot - OrbitRotation.Vector() * OrbitDistance;
	}

	/**
	 * 以主视角相机组件（相对角色支点的局部旋转）为基准的环绕角：
	 *   Pitch = 控制旋转 Pitch + 主视角相机局部 Pitch（夹到 [MinPitch, MaxPitch]）
	 *   Yaw   = 控制旋转 Yaw + 主视角相机局部 Yaw（默认 0 → 与原 ComputeOrbitRotation 完全一致）
	 *   Roll  = 0
	 */
	inline FRotator ComputeOrbitRotationWithBase(const FRotator& ControlRotation, const FRotator& BaseLocalRotation, float MinPitch, float MaxPitch)
	{
		const float SafeMin = FMath::Clamp(FMath::Min(MinPitch, MaxPitch), -89.0f, 89.0f);
		const float SafeMax = FMath::Clamp(FMath::Max(MinPitch, MaxPitch), -89.0f, 89.0f);
		FRotator Result;
		Result.Pitch = FMath::Clamp(FRotator::NormalizeAxis(ControlRotation.Pitch) + BaseLocalRotation.Pitch, SafeMin, SafeMax);
		Result.Yaw = FRotator::NormalizeAxis(ControlRotation.Yaw + BaseLocalRotation.Yaw);
		Result.Roll = 0.0f;
		return Result;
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
	 * 换人视角过渡缓动系数（0→1）：smootherstep（t³(6t²−15t+10)），首尾速度与加速度均为 0，起止无顿挫。
	 * Duration<=0 视为立即完成（返回 1）；Elapsed<=0 返回 0；Elapsed>=Duration 返回 1。
	 */
	inline float ComputeSwitchBlendAlpha(float Elapsed, float Duration)
	{
		if (Duration <= 0.0f)
		{
			return 1.0f;
		}
		if (Elapsed <= 0.0f)
		{
			return 0.0f;
		}
		if (Elapsed >= Duration)
		{
			return 1.0f;
		}
		const float T = Elapsed / Duration;
		return T * T * T * (T * (T * 6.0f - 15.0f) + 10.0f);
	}

	/** 换人视角过渡位置插值：起点 → 目标点 按缓动后的 Alpha 直线插值 */
	inline FVector ComputeSwitchBlendLocation(const FVector& StartLocation, const FVector& TargetLocation, float Alpha)
	{
		return FMath::Lerp(StartLocation, TargetLocation, FMath::Clamp(Alpha, 0.0f, 1.0f));
	}

	/** 换人视角过渡旋转插值：四元数球面插值（最短路径），大角度或跨越 ±180° 也不会翻转 */
	inline FRotator ComputeSwitchBlendRotation(const FRotator& StartRotation, const FRotator& TargetRotation, float Alpha)
	{
		return FQuat::Slerp(StartRotation.Quaternion(), TargetRotation.Quaternion(), FMath::Clamp(Alpha, 0.0f, 1.0f)).Rotator();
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

	// ================= 轻击弹刀镜头（GA_Parry_L）纯逻辑 =================

	/**
	 * 当前主视角是否位于角色左侧：
	 * 角色朝向 Yaw 的右方向（+Y 轴旋转）与（相机位置 − 角色支点）点积 < 0 → 相机在角色左侧。
	 * （角色朝向 +X 时：相机 Y 为负 = 角色左侧，Y 为正 = 角色右侧）
	 */
	inline bool IsMainCameraOnCharacterLeft(const FVector& CameraLocation, const FVector& CharacterPivot, float CharacterYaw)
	{
		const FVector Right = FRotator(0.0f, CharacterYaw, 0.0f).RotateVector(FVector::RightVector);
		return FVector::DotProduct(CameraLocation - CharacterPivot, Right) < 0.0f;
	}

	/**
	 * 把角色局部空间的相机 Transform 转换到世界空间：
	 *   - 位置：CharacterPivot + CharacterYaw 旋转后的局部位置（角色局部 X=前、Y=右、Z=上）；
	 *   - 旋转：角色朝向 Yaw × 局部旋转（保持相机相对角色的俯仰/偏航关系）。
	 */
	inline FTransform ComputeCharacterRelativeTransform(const FVector& CharacterPivot, float CharacterYaw, const FTransform& LocalTransform)
	{
		const FRotator CharacterRotation(0.0f, CharacterYaw, 0.0f);
		const FVector WorldLocation = CharacterPivot + CharacterRotation.RotateVector(LocalTransform.GetLocation());
		const FRotator WorldRotation = (CharacterRotation.Quaternion() * LocalTransform.GetRotation()).Rotator();
		return FTransform(WorldRotation, WorldLocation, LocalTransform.GetScale3D());
	}

	/** 缩进：从 Location 沿指向 Pivot 的方向移动 PushDistance（最多到 Pivot，不越过） */
	inline FVector ComputePushInLocation(const FVector& Location, const FVector& Pivot, float PushDistance)
	{
		if (PushDistance <= 0.0f)
		{
			return Location;
		}
		const FVector ToPivot = Pivot - Location;
		const float Length = ToPivot.Size();
		if (Length <= KINDA_SMALL_NUMBER)
		{
			return Location;
		}
		const float Move = FMath::Min(PushDistance, Length);
		return Location + ToPivot / Length * Move;
	}

	/** 等待弹刀瞬间期间缩进进度（0→1，smootherstep；Duration<=0 立即 1） */
	inline float ComputeLightParryWaitPushAlpha(float Elapsed, float Duration)
	{
		return ComputeSwitchBlendAlpha(Elapsed, Duration);
	}

	/**
	 * 瞬间视角规律震动因子：
	 *   sin(2π·Frequency·Elapsed) × (1 − Progress)
	 *   Progress ∈ [0,1] 为攻击序列进度（0=通知触发瞬间，1=攻击序列结束）；Progress 越界（>=1）返回 0，
	 *   保证震动幅度由大到小并在攻击序列结束时恰好归零。
	 */
	inline float ComputeLightParryMomentShakeFactor(float Elapsed, float Frequency, float Progress)
	{
		if (Progress < 0.0f || Progress >= 1.0f || Frequency <= 0.0f)
		{
			return 0.0f;
		}
		const float Decay = 1.0f - FMath::Clamp(Progress, 0.0f, 1.0f);
		return FMath::Sin(2.0f * PI * Frequency * Elapsed) * Decay;
	}

	/**
	 * 收招阶段回归主视角的混合系数（0 → 1，smootherstep）：
	 *   - MontagePosition <= AttackEndTime → 0（尚未进入收招）；
	 *   - ReturnBlendDuration > 0：按 (MontagePosition − AttackEndTime) / ReturnBlendDuration；
	 *   - ReturnBlendDuration <= 0：按整个收招序列进度 (MontagePosition − AttackEndTime) / (MontageLength − AttackEndTime)。
	 * 收招序列长度异常（<= 0）直接返回 1。
	 */
	inline float ComputeLightParryReturnAlpha(
		float MontagePosition,
		float AttackEndTime,
		float MontageLength,
		float ReturnBlendDuration)
	{
		const float RecoveryLength = MontageLength - AttackEndTime;
		if (RecoveryLength <= KINDA_SMALL_NUMBER)
		{
			// 没有收招序列（总长 <= 攻击结束）：到达攻击结束时直接视为已完成回归
			return MontagePosition >= AttackEndTime ? 1.0f : 0.0f;
		}
		if (MontagePosition <= AttackEndTime)
		{
			return 0.0f;
		}
		const float ElapsedInRecovery = FMath::Min(MontagePosition - AttackEndTime, RecoveryLength);
		const float Duration = ReturnBlendDuration > 0.0f ? ReturnBlendDuration : RecoveryLength;
		return ComputeSwitchBlendAlpha(ElapsedInRecovery, Duration);
	}
}
