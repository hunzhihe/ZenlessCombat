// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZCCombatCameraTypes.h"
#include "ZCCameraSubsystem.generated.h"

class AZCCombatCameraDirector;
class UZCCombatComponent;
class UZCCameraDataAsset;

/**
 * 战斗相机子系统（ZC_Presentation，Game/PIE 世界创建）。
 *
 * 职责：
 *   1. 生成独立相机导演 AZCCombatCameraDirector 并设为本地玩家 PlayerController 的 ViewTarget；
 *      同时关闭 PlayerController 的 bAutoManageActiveCameraTarget（换人 Possess 不会再把镜头切回角色 SpringArm）。
 *   2. 监听小队换人（UZCTeamSubsystem::OnTeamSwitched → 相机导演 BeginTeamSwitch 时间轴）。
 *   3. 观察模式 bObserveSwitchAnimations：开启后换人不改变相机（继续跟随原观察目标），方便在编辑器里观察入场/退场动画；
 *      关闭时按参考设计平滑跟随新角色并做 FOV 过渡。
 *   4. 订阅当前上场角色的战斗事件：弹刀/完美闪避 → 镜头震动（表现层只读事件，不改战斗数据）。
 *   5. 向技能/表现层提供 PlayCameraShake 等镜头表现入口。
 */
UCLASS()
class ZC_PRESENTATION_API UZCCameraSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UZCCameraSubsystem();

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** 当前相机导演（未创建时返回 nullptr） */
	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	AZCCombatCameraDirector* GetCameraDirector() const { return CameraDirector; }

	/**
	 * 观察模式（默认 false）：
	 *   false = 换人时相机按时间轴平滑跟随新角色（参考设计的换人镜头）
	 *   true  = 换人时相机保持原观察目标与视角不动，方便观察换人入场/退场动画
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Camera")
	bool bObserveSwitchAnimations = false;

	/**
	 * 相机配置数据资产（默认路径 /Game/zzz/Data/DA_Camera；资产不存在时使用导演内置默认值）。
	 * 在数据资产里统一调整主机位 / 换人 / 轻击弹刀镜头参数，无需改代码。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Camera")
	TSoftObjectPtr<UZCCameraDataAsset> CameraDataAsset;

	/** 弹刀/招架成功镜头震动（默认短促冲击） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Camera|Shake")
	FZCCameraShakeParams ParryShake = FZCCameraShakeParams(5.0f, 1.0f, 0.22f, 24.0f);

	/** 完美闪避镜头震动（默认更轻更短） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Camera|Shake")
	FZCCameraShakeParams PerfectDodgeShake = FZCCameraShakeParams(2.0f, 0.35f, 0.14f, 18.0f);

	/** 添加一次镜头震动（技能 / 表现层调用；可叠加） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Camera")
	void PlayCameraShake(const FZCCameraShakeParams& ShakeParams);

	/** 打印当前相机状态（调试） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Camera")
	void LogCameraState() const;

protected:
	/** 换人成功（UZCTeamSubsystem::OnTeamSwitched）：启动换人镜头时间轴（观察模式时保持不动） */
	UFUNCTION()
	void HandleTeamSwitched(int32 FromIndex, int32 ToIndex);

	/** 弹刀成功 → 镜头冲击 */
	UFUNCTION()
	void HandleParrySuccess(AActor* Attacker);

	/** 完美闪避 → 轻微镜头震动 */
	UFUNCTION()
	void HandlePerfectDodge(AActor* Attacker);

	/** 确保相机导演已生成且为本地玩家 ViewTarget（幂等） */
	void EnsureCameraDirector();

	/** 给当前上场角色的战斗组件绑定/解绑弹刀、完美闪避回调 */
	void BindActiveMemberCombatEvents();

	/** 独立相机导演（生成后由子系统持有） */
	UPROPERTY(Transient)
	TObjectPtr<AZCCombatCameraDirector> CameraDirector;

	/** 当前已绑定战斗事件的角色战斗组件 */
	UPROPERTY(Transient)
	TWeakObjectPtr<UZCCombatComponent> BoundCombatComponent;
};
