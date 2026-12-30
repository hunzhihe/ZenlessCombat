// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ZCCombatCameraTypes.h"
#include "ZCCombatCameraDirector.generated.h"

class UCameraComponent;
class UZCCameraDataAsset;

/**
 * 独立战斗相机导演（ZC_Presentation）。
 *
 * 由 UZCCameraSubsystem 生成并设为玩家 PlayerController 的 ViewTarget。
 * 每帧统一计算一个 POV（不依赖角色身上的 SpringArm）：
 *   1. 跟随目标：小队当前上场角色（UZCTeamSubsystem::GetActiveMember），换人时按时间轴交接
 *   2. 观察目标：角色支点 + 敌人焦点（最近/前摇中优先），权重 α 随距离平滑
 *   3. 战斗偏移：后置 BackDistance / 侧置 SideOffset / 高度 HeightOffset（鼠标控制环绕角）
 *   4. 旋转：位置与旋转分别平滑（位置指数平滑，旋转 RInterpTo）
 *   5. FOV：FInterpTo，换人过渡期间按 SwitchFOV 再回 BaseFOV
 *   6. 碰撞：从支点向期望位置做球扫掠（忽略小队成员），必要时把镜头拉回
 *   7. 特殊动作：换人时间轴（BeginTeamSwitch）与可叠加镜头震动（AddShake）
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_PRESENTATION_API AZCCombatCameraDirector : public AActor
{
	GENERATED_BODY()

public:
	AZCCombatCameraDirector();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 相机组件（ViewTarget 输出；作为根组件） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Camera")
	TObjectPtr<UCameraComponent> CameraComponent;

	/** 常规跟随参数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Camera")
	FZCCameraFollowConfig FollowConfig;

	/** 换人镜头时间轴参数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Camera")
	FZCCameraSwitchConfig SwitchConfig;

	/** 轻击弹刀（GA_Parry_L）镜头过渡参数（默认值同数据资产） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Camera")
	FZCLightParryCameraConfig LightParryCameraConfig;

	/**
	 * 额外镜头效果开关（测试期默认关闭）：
	 *   false = 仅保留主机位 + 视角继承：相机严格停在角色 600cm 环绕点、始终正对角色支点、FOV 恒为 BaseFOV，
	 *           不做位置/旋转缓动、不做镜头碰撞缩进（球扫掠拉回）、不做敌人焦点偏移、不播放镜头震动；
	 *   true  = 启用 FOV 过渡、位置/旋转平滑、镜头碰撞、敌人焦点构图、受击/弹刀/完美闪避镜头震动。
	 * 调试换人动画 / 主机位时可先保持关闭，确认基础表现后再逐步打开。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Camera|测试")
	bool bEnableExtraCameraEffects = false;

	/** 用指定 POV 初始化当前相机状态（生成导演时从原相机接管，避免第一帧跳变） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Camera")
	void InitializeCameraPOV(const FVector& Location, const FRotator& Rotation, float FOV);

	/** 立即设置跟随目标（无换人时间轴） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Camera")
	void SetFollowTarget(AActor* InTarget);

	/**
	 * 开始一次换人镜头交接：
	 *   HoldOldTargetDelay 内继续跟旧角色 → 随后按 SwitchFollowSpeed/SwitchRotationSpeed 缓动到新角色并切到 SwitchFOV
	 *   → TransitionDuration 后落到新角色常规跟随与 BaseFOV。
	 * 关闭 SwitchConfig.bEnableSwitchTransition 时直接切到新角色（仍用常规平滑跟随）。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Camera")
	void BeginTeamSwitch(AActor* FromActor, AActor* ToActor);

	/** 当前实际用于构图的跟随目标（换人过渡阶段可能仍是旧角色） */
	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	AActor* GetEffectiveFollowTarget() const;

	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	FVector GetCurrentCameraLocation() const { return CurrentCameraLocation; }

	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	FRotator GetCurrentCameraRotation() const { return CurrentCameraRotation; }

	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	float GetCurrentFOV() const { return CurrentFOV; }

	/** 当前是否处于换人镜头时间轴中 */
	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	bool IsSwitchTransitionActive() const { return bSwitchTransitionActive; }

	/** 应用相机数据资产（主系统在生成导演后调用；覆盖主机位/换人/轻击弹刀镜头配置） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Camera")
	void ApplyCameraData(const UZCCameraDataAsset* Data);

	/** 当前是否处于轻击弹刀镜头序列 */
	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	bool IsLightParryCameraActive() const { return bLightParryCameraActive; }

	/** 当前轻击弹刀镜头阶段（无序列时 Inactive） */
	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	EZCLightParryCameraPhase GetLightParryCameraPhase() const { return LightParryCameraPhase; }

	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	EZCCameraSwitchPhase GetCurrentSwitchPhase() const;

	/** 添加一次镜头震动（可叠加；到点自动移除） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Camera")
	void AddShake(const FZCCameraShakeParams& ShakeParams);

	/** 当前正在播放的震动数量（调试/测试用） */
	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	int32 GetActiveShakeCount() const { return ActiveShakes.Num(); }

	/** 打印当前相机状态（跟随目标 / 有效目标 / 平滑状态 / 换人阶段 / FOV / 焦点） */
	void LogCameraState() const;

protected:
	/** 解析当前应跟随的角色：无换人过渡时用 FollowTarget（失效则回退小队当前上场角色 / 玩家 Pawn） */
	AActor* ResolveFollowTarget();

	/** 按跟随目标刷新敌人焦点（定时调用，减少每帧遍历） */
	void RefreshFocusEnemy(const FVector& TargetLocation);

	/** 从 Pivot 向期望位置做球扫掠，返回不穿墙的相机位置（忽略小队成员） */
	FVector ResolveCameraCollision(const FVector& Pivot, const FVector& DesiredLocation) const;

	/** 当前跟随目标（换人过渡结束后更新为新角色） */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> FollowTarget;

	/** 换人过渡：旧角色（保持旧目标阶段使用） */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> SwitchFromActor;

	/** 换人过渡：新角色 */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> SwitchToActor;

	/** 当前构图聚焦的敌人 */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> FocusEnemy;

	/** 是否处于换人镜头过渡 */
	bool bSwitchTransitionActive = false;

	/** 换人过渡开始时间（世界时间秒） */
	float SwitchStartTime = 0.0f;

	/** 简化模式换人视角过渡起点：BeginTeamSwitch 时捕获的旧相机 POV（位置/旋转/FOV） */
	FVector SwitchBlendStartLocation = FVector::ZeroVector;
	FRotator SwitchBlendStartRotation = FRotator::ZeroRotator;
	float SwitchBlendStartFOV = 75.0f;

	/** 切换/清理轻击弹刀镜头状态 */
	void ResetLightParryCameraState();

	/**
	 * 每帧更新换人弹刀镜头（检测当前跟随目标是否激活 GA_Parry_L / GA_Parry_H，两者共用同一套机位与时序）：
	 *   - 激活：开始视角（自然过渡 + 等待缩进）→ OnParrySuccess 判定到达 → 瞬间视角（自然过渡 + 衰减震动）
	 *     → 攻击序列结束 → 收招回归主视角；
	 *   - 重击弹刀额外：定格/击退阶段（State.AssistParryKnockback）相机从瞬间视角向角色逐渐缩进
	 *     HeavyKnockbackPushInDistance（随击退进度 smootherstep，击退结束后保持缩进）；
	 *   - 结束/被打断：立刻切回主视角（MainTargetLocation / MainTargetRotation）。
	 * 返回 true 表示本帧已接管相机输出（OutLocation / OutRotation 为最终 POV）。
	 */
	bool UpdateLightParryCamera(
		UWorld* World,
		AActor* Target,
		const FVector& PrevFrameCameraLocation,
		const FRotator& PrevFrameCameraRotation,
		const FVector& MainTargetLocation,
		const FRotator& MainTargetRotation,
		float Now,
		FVector& OutLocation,
		FRotator& OutRotation);

	/** 轻击弹刀镜头：是否激活中 */
	bool bLightParryCameraActive = false;

	/** 轻击弹刀镜头：当前阶段 */
	EZCLightParryCameraPhase LightParryCameraPhase = EZCLightParryCameraPhase::Inactive;

	/** 轻击弹刀镜头：当前主视角位于角色左侧（决定左/右机位） */
	bool bLightParryCameraOnLeft = false;

	/** 轻击弹刀镜头：序列起手世界时间（秒） */
	float LightParryCameraStartTime = 0.0f;

	/** 轻击弹刀镜头：起手瞬间捕获的相机 POV（主视角） */
	FVector LightParryStartPOVLocation = FVector::ZeroVector;
	FRotator LightParryStartPOVRotation = FRotator::ZeroRotator;

	/** 轻击弹刀镜头：正在跟随的弹刀角色 */
	TWeakObjectPtr<AActor> LightParryActor;

	/** 轻击弹刀镜头：上一帧已日志过的阶段（防刷屏） */
	EZCLightParryCameraPhase LightParryLoggedPhase = EZCLightParryCameraPhase::Inactive;

	/** 轻击弹刀镜头：进入收招回归时记录的蒙太奇起始位置（秒；保证回归 Alpha 从 0 平滑起步） */
	float LightParryReturnStartMontagePosition = 0.0f;

	/** 轻击弹刀镜头：触发"招架支援弹刀瞬间"通知时的世界时间 / 蒙太奇位置（震动用时/进度基准） */
	float LightParryMomentStartWorldTime = 0.0f;
	float LightParryMomentStartMontagePosition = 0.0f;

	/** 轻击弹刀镜头：切到瞬间视角时的自然过渡起点（通知触发瞬间的上一帧相机 POV）与起始时间 */
	FVector LightParryMomentBlendStartLocation = FVector::ZeroVector;
	FRotator LightParryMomentBlendStartRotation = FRotator::ZeroRotator;
	float LightParryMomentBlendStartTime = 0.0f;

	/** 重击弹刀：击退阶段向角色缩进的单调进度（0→1，击退结束后保持，避免回弹跳变） */
	float LightParryKnockbackPushAlpha = 0.0f;

	/** 重击弹刀：击退期间抑制震动，击退结束后才从 0 振幅重新开始震动（待重置震动计时基准） */
	bool bLightParryKnockbackShakePending = false;

	/** 敌人焦点刷新计时 */
	float EnemyRefreshTimer = 0.0f;

	// ---------------- 运行时平滑状态 ----------------
	FVector CurrentCameraLocation = FVector::ZeroVector;
	FRotator CurrentCameraRotation = FRotator::ZeroRotator;
	float CurrentFOV = 75.0f;
	float CurrentLookAtWeight = 0.0f;

	/** 首帧是否已用期望值初始化平滑状态 */
	bool bStateInitialized = false;

	/** 活跃镜头震动实例 */
	struct FActiveShake
	{
		FZCCameraShakeParams Params;
		float Elapsed = 0.0f;
		int32 Seed = 0;
	};
	TArray<FActiveShake> ActiveShakes;
	int32 ShakeSeedCounter = 0;
};
