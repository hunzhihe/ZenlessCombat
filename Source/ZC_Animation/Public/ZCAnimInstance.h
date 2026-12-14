// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "ZCAnimInstance.generated.h"

class UZCComboComponent;
class ACharacter;

/**
 * 项目动画实例基类。
 *
 * 存在的意义有两个：
 *   1. 给动画蓝图一个"本工程的父类"（ABP_Anbi_Base 已重定向到本类）。
 *   2. 让 AnimBP 直接读到连招与移动状态，不用在图表里反复写 Property Access：
 *      - 连招：IsComboActive / GetComboSegmentIndex / IsComboWindowOpen
 *      - 移动：Speed / bIsMoving / bIsRunning / bIsInAir / Direction
 *
 * 移动变量语义：
 *   Speed        水平速度（cm/s），BlendSpace1D 的轴参数直接用它
 *   bIsMoving    Speed > IdleSpeedThreshold
 *   bIsRunning   Speed > RunSpeedThreshold（默认 350，介于 Walk 250 / Run 600 之间）
 *   bIsInAir     离地（没有跳跃动画时可继续播 Run 或切一个简单 Fall 姿态）
 *   Direction    速度相对角色朝向的夹角（-180~180 度），侧移/转身混合用
 *
 * 注意：蒙太奇能否显示取决于 AnimGraph 里有没有 Slot 节点（默认槽位 DefaultSlot）。
 * 本类不生成动画图，图仍然由动画蓝图负责。
 */
UCLASS()
class ZC_ANIMATION_API UZCAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// ---------------- 生命周期 ----------------
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	// ---------------- 连招状态 ----------------
	/** 取 Owner 身上的连招组件（没有则返回 nullptr） */
	UFUNCTION(BlueprintPure, Category = "ZC|Animation")
	UZCComboComponent* GetComboComponent() const;

	/** 是否处于连招中 */
	UFUNCTION(BlueprintPure, Category = "ZC|Animation")
	bool IsComboActive() const;

	/** 当前连招段索引（0 起；不在连招时为 -1） */
	UFUNCTION(BlueprintPure, Category = "ZC|Animation")
	int32 GetComboSegmentIndex() const;

	/** 连招窗口是否打开（AnimBP 可据此切表情/加特效层） */
	UFUNCTION(BlueprintPure, Category = "ZC|Animation")
	bool IsComboWindowOpen() const;

	// ---------------- 移动状态（每帧刷新，AnimGraph 直接引用） ----------------
	/** 水平速度（cm/s） */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	float Speed = 0.0f;

	/** 是否在移动（超过静止阈值） */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bIsMoving = false;

	/** 是否处于奔跑速度 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bIsRunning = false;

	/** 是否离地 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bIsInAir = false;

	/** 速度相对角色朝向的夹角（度，-180~180） */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	float Direction = 0.0f;

	/**
	 * 是否应当进入奔跑状态。
	 * 规则：连续移动超过 WalkToRunDelay 秒后置 true；一旦停下立即清零。
	 * 用途：AnimBP 的 Walk → Run 过渡条件用它，实现"先走 2 秒再提速跑"。
	 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bShouldRun = false;

	/** 已连续移动的时长（秒），停下即归零 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	float MoveHoldTime = 0.0f;

	/** 从走路提升为奔跑所需的连续移动时长（默认 2 秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float WalkToRunDelay = 2.0f;

	// ---------------- 阈值（动画蓝图类默认值里可改） ----------------
	/** 低于该速度视为静止 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float IdleSpeedThreshold = 3.0f;

	/** 高于该速度视为奔跑（Walk 250 / Run 600 的中间值） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float RunSpeedThreshold = 350.0f;

protected:
	/** 缓存的角色指针（避免每帧 Cast） */
	UPROPERTY(Transient)
	TWeakObjectPtr<ACharacter> CachedCharacter;
};
