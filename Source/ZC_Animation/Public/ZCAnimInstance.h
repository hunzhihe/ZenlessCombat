// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "ZCAnimInstance.generated.h"

class UZCComboComponent;
class UAnimMontage;
class ACharacter;

/**
 * 项目动画实例基类（ABP_Anbi_Base 的父类）。
 *
 * 移动前提：ABP 的 Root Motion Mode = Root Motion from Everything。
 * 角色位移全部来自动画根运动：
 *   - Walk / Run 根运动匀速推进（实测 731 / 883 cm/s）
 *   - Walk_Start 自带 354 -> 731 的加速曲线
 *   - 停下时播 AMT_RunEnd 蒙太奇，根运动提取出 +43.5cm 减速位移
 * 因此这里不写 MaxWalkSpeed，也不依赖 CMC 的加速/刹车参数。
 *
 * 本类只负责把"什么时候切状态"算出来，AnimGraph 状态机直接引用：
 *   移动判定：bIsMoving = 本帧是否有移动输入（根运动模式下 Idle 的根运动也会接管 CMC，
 *             输入推不动角色；松手后动画仍会推进，速度也不会掉，所以不能用速度判断）
 *   起步段：  bPlayWalkStart（上升沿触发，WalkStartDuration 秒后落下）
 *   走→跑：   bShouldRun（连续移动满 WalkToRunDelay 秒）
 *   停下：    bPlayRunEnd（下降沿触发）+ 自动 Montage_Play(AMT_RunEnd) 走刹车
 *   朝向：    根运动只沿角色正前方，方向键改的是输入意图，
 *             所以每帧把角色朝向平滑转向输入方向
 *
 * 蒙太奇能否显示取决于 AnimGraph 里有没有 Slot 节点（默认槽位 DefaultSlot）。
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
	UFUNCTION(BlueprintPure, Category = "ZC|Animation")
	UZCComboComponent* GetComboComponent() const;

	UFUNCTION(BlueprintPure, Category = "ZC|Animation")
	bool IsComboActive() const;

	UFUNCTION(BlueprintPure, Category = "ZC|Animation")
	int32 GetComboSegmentIndex() const;

	UFUNCTION(BlueprintPure, Category = "ZC|Animation")
	bool IsComboWindowOpen() const;

	// ---------------- 移动状态（每帧刷新，AnimGraph 直接引用） ----------------
	/** 水平速度（cm/s），仅用于调试/其他表现；根运动模式下由动画决定 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	float Speed = 0.0f;

	/** 是否在移动（AnimBP 过渡用）；根运动模式下 = 是否有移动输入 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bIsMoving = false;

	/** 是否处于奔跑档（等于 bShouldRun） */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bIsRunning = false;

	/** 是否离地 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bIsInAir = false;

	/** 速度相对角色朝向的夹角（度，-180~180） */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	float Direction = 0.0f;

	/**
	 * 是否应当进入奔跑状态：连续移动满 WalkToRunDelay 秒后为 true，停下立即清零。
	 * 用途：AnimBP 的 Walk → Run 过渡条件。
	 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bShouldRun = false;

	/** 已连续移动时长（秒），停下归零 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	float MoveHoldTime = 0.0f;

	/** 从走路提升为奔跑所需的连续移动时长（默认 2 秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float WalkToRunDelay = 2.0f;

	/**
	 * 角色朝向跟随输入方向的插值速度（越大转得越快）。
	 * 根运动只沿角色前方，不转朝向的话按其他方向键也会一直朝原方向走。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float FacingInterpSpeed = 15.0f;

	// ---------------- 起步段（Walk_Start） ----------------
	/** 是否处于起步段：从静止开始移动的那一帧置 true，持续 WalkStartDuration 秒；中途停下立即取消 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bPlayWalkStart = false;

	/** 起步段持续时间（秒）；与 SK_Anbi02_Anbi_Walk_Start 长度对齐（约 1.17） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float WalkStartDuration = 1.17f;

	// ---------------- 刹车段（Run_End） ----------------
	/**
	 * 是否处于刹车段（供状态机/表现判断）。
	 * 实际刹车动画由 C++ 直接播蒙太奇 AMT_RunEnd（根运动提取 +43.5cm 到胶囊），
	 * 不依赖状态机里的 RunEnd 状态（该状态可以删除）。
	 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bPlayRunEnd = false;

	/** 触发刹车所需的最短移动时长（秒）；移动不足这个时长就停下则直接回 Idle */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float RunEndMinMoveTime = 0.3f;

	/** 刹车段时长（秒）；与 AMT_RunEnd 长度（约 1.667）对齐 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float RunEndDuration = 1.67f;

	/** 刹车蒙太奇（默认 AMT_RunEnd），停下时 Montage_Play */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion")
	TSoftObjectPtr<UAnimMontage> RunEndMontage;

	/**
	 * 已停用：折返现在由"朝向跟随输入"处理，不再触发 TurnBack。
	 * 保留变量只为兼容 ABP 里可能仍引用它的过渡（恒为 false）；
	 * 状态机里的 TurnBack 状态与相关过渡可以删除。
	 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bPlayTurnBack = false;

protected:
	/** 缓存的角色指针（避免每帧 Cast） */
	UPROPERTY(Transient)
	TWeakObjectPtr<ACharacter> CachedCharacter;

	/** 刹车段剩余时间 */
	float RunEndTimer = 0.0f;

	/** 起步段剩余时间 */
	float WalkStartTimer = 0.0f;

	/** 上一帧是否在移动（检测起步上升沿 / 停下下降沿） */
	bool bWasMovingLastFrame = false;

	/** 刹车蒙太奇是否正在播放（中途起步或计时结束时停掉） */
	bool bRunEndMontageActive = false;

	/** 调试日志节流计时（每 0.5 秒一行） */
	float SpeedLogTimer = 0.0f;
};
