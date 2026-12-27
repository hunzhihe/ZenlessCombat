// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "ZCAnimInstance.generated.h"

class UZCComboComponent;
class ACharacter;

/**
 * 项目动画实例基类（ABP_Anbi_Base 的父类）。
 *
 * 移动前提：ABP 的 Root Motion Mode = Root Motion from Everything。
 * 角色位移全部来自动画根运动：
 *   - Walk / Run 根运动匀速推进（实测 731 / 883 cm/s）
 *   - Walk_Start 自带 354 -> 731 的加速曲线
 *   - Run_End 序列的根运动（+43.5cm 减速）同样被提取，播完切 Idle 不回撤
 * 因此这里不写 MaxWalkSpeed，也不依赖 CMC 的加速/刹车参数。
 *
 * 本类只负责把"什么时候切状态"算出来，AnimGraph 状态机直接引用：
 *   移动判定：bIsMoving = 本帧是否有移动输入（根运动模式下 Idle 的根运动也会接管 CMC，
 *             输入推不动角色；松手后动画仍会推进，速度也不会掉，所以不能用速度判断）
 *   起步段：  bPlayWalkStart（上升沿触发，WalkStartDuration 秒后落下）
 *   走→跑：   bShouldRun（连续移动满 WalkToRunDelay 秒）
 *   停下：    bPlayRunEnd（下降沿触发，状态机切 RunEnd 状态播序列）
 *   折返：    bPlayTurnBack 仅在奔跑中反向触发；走路/起步反向靠朝向插值走小弧线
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

	/**
	 * 换人继承移动档位：旧角色按下换人键时的 walk/run 状态交给新角色。
	 * 新角色在 InheritedLocomotionWindow 秒内真正开始移动时直接以该档位起步：
	 *   bWasRunning=true  → 奔跑档（bShouldRun=true，不再等 WalkToRunDelay，绕开 Walk 档）；
	 *   bWasRunning=false → 行走档（bShouldRun=false，MoveHoldTime 归零，按正常 Walk 起步）。
	 * 同时清掉新角色上一轮残留的起步/刹车/折返/输入宽限状态。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Animation|Locomotion")
	void QueueInheritedLocomotionState(bool bWasRunning);

	/** 当前是否处于奔跑档（bShouldRun），换人时读取 */
	UFUNCTION(BlueprintPure, Category = "ZC|Animation|Locomotion")
	bool IsInRunningState() const { return bShouldRun; }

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
	 * 是否处于刹车段。
	 * 状态机用 RunEnd 状态播 SK_Anbi02_Anbi_Run_End 序列即可：
	 * RootMotionFromEverything 会提取它的根运动（+43.5cm 减速）到胶囊，
	 * 播完切 Idle 时角色已在新位置，回撤自然消失，不需要蒙太奇。
	 * 过渡：WalkStart/Walk/Run → RunEnd 用 bPlayRunEnd；RunEnd → Idle 用 !bPlayRunEnd。
	 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bPlayRunEnd = false;

	/** 触发刹车所需的最短移动时长（秒）；移动不足这个时长就停下则直接回 Idle */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float RunEndMinMoveTime = 0.3f;

	/** 刹车段时长（秒）；与 SK_Anbi02_Anbi_Run_End 长度对齐（约 1.67） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float RunEndDuration = 1.67f;

	// ---------------- 折返（TurnBack） ----------------
	/**
	 * 是否应播放 TurnBack。
	 * 只在"奔跑中（bShouldRun）+ 输入方向反转 ≥ TurnBackAngle"时触发；
	 * 走路/起步时反向不触发，交给角色朝向平滑插值走小弧线。
	 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bPlayTurnBack = false;

	/** 转身段持续时间（秒）；与 SK_Anbi02_Anbi_TurnBack 长度对齐（约 1.17） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float TurnBackDuration = 1.17f;

	/** 判定为"反向"的夹角阈值（度） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float TurnBackAngle = 150.0f;

	/** 转身冷却（秒），避免抖动时反复播 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float TurnBackCooldown = 2.0f;

	/**
	 * 输入宽限期（秒）：换键瞬间出现的"零输入/极小输入"帧不立刻判定停下，
	 * 宽限期内重新出现输入则视为仍在移动。避免 D→A 滚动换键的 1~2 帧空档
	 * 把 MoveHoldTime / bShouldRun / LastInputDirection 全清掉、导致按不出 TurnBack。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float InputReleaseGrace = 0.12f;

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

	/** 转身段剩余时间 */
	float TurnBackTimer = 0.0f;

	/** 转身冷却剩余时间 */
	float TurnBackCooldownTimer = 0.0f;

	/** 上一帧的移动输入方向（世界空间水平单位向量），用于检测反向 */
	FVector LastInputDirection = FVector::ZeroVector;

	/** 输入消失已持续的时长（用于宽限期判断） */
	float InputReleaseTimer = 0.0f;

	/** 调试日志节流计时（每 0.5 秒一行） */
	float SpeedLogTimer = 0.0f;

	// ---------------- 换人继承移动档位（待生效） ----------------
	/** 是否有待生效的继承移动档位（等待新角色真正开始移动时应用） */
	bool bHasPendingInheritedLocomotion = false;

	/** 待继承的档位：true=奔跑，false=行走 */
	bool bPendingInheritedRunning = false;

	/** 继承窗口剩余时长（秒）：超时未开始移动则丢弃，避免很久以后才移动还被旧状态影响 */
	float PendingInheritedExpireTimer = 0.0f;

	/** 继承窗口时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float InheritedLocomotionWindow = 1.0f;
};
