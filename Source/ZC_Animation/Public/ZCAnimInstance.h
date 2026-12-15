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

	/**
	 * 是否由本实例按移动档位自动设置角色 MaxWalkSpeed（默认开）。
	 * 走路档 = WalkSpeed，奔跑档 = RunSpeed，与动画根运动速度对齐，避免脚滑。
	 * 关闭后 MaxWalkSpeed 由角色/蓝图自己管理。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion")
	bool bApplyLocomotionSpeed = true;

	/** 走路档的 MaxWalkSpeed（cm/s）；默认与 SK_Anbi02_Anbi_Walk 的根运动速度对齐（实测 731） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float WalkSpeed = 731.0f;

	/** 奔跑档的 MaxWalkSpeed（cm/s）；默认与 SK_Anbi02_Anbi_Run 的根运动速度对齐（实测 883） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float RunSpeed = 883.0f;

	/**
	 * 起步初速（cm/s）。
	 * SK_Anbi02_Anbi_Walk_Start 实测是加速曲线：354 -> 501 -> 588 -> 733 -> 731...，
	 * 前 0.58 秒从 354 爬到 731 后稳定。所以起步段不能用一个常量，
	 * 而是从 WalkStartInitialSpeed 线性爬到 WalkSpeed（见 WalkStartRampTime）。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float WalkStartInitialSpeed = 354.0f;

	/** 起步段从初速爬到 WalkSpeed 所需时间（秒）；实测 0.58s 后已等于 Walk 速度 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float WalkStartRampTime = 0.58f;

	// ---------------- 过渡段（Run_End 刹车 / TurnBack 转身） ----------------

	/**
	 * 是否应播放 Run_End（刹车）。
	 * 触发：从"奔跑中"变为停止；持续 RunEndDuration 秒后自动落下，
	 * AnimBP 用 Run → RunEnd（条件 bPlayRunEnd）与 RunEnd → Idle（条件 !bPlayRunEnd）即可。
	 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bPlayRunEnd = false;

	/**
	 * 是否应播放 TurnBack（急转身）。
	 * 触发：移动中速度方向突然反向（夹角超过 TurnBackAngle 度）；
	 * 持续 TurnBackDuration 秒，并有 TurnBackCooldown 秒冷却避免连播。
	 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bPlayTurnBack = false;

	/**
	 * 是否应播放 Walk_Start（起步段）。
	 * 触发：从静止开始移动的那一帧（Idle → 移动的上升沿），持续 WalkStartDuration 秒。
	 * 在这段时间内 AnimBP 应当停在 WalkStart 状态，播完再切 Walk 循环；
	 * 中途停下会立即取消，避免"没走起来就播完起步"。
	 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Animation|Locomotion")
	bool bPlayWalkStart = false;

	/** 起步段持续时间（秒）；与 SK_Anbi02_Anbi_Walk_Start 长度对齐（约 1.17） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float WalkStartDuration = 1.17f;

	/**
	 * 刹车蒙太奇（路径 B）：停下时由 C++ 直接 Montage_Play，不依赖状态机的 RunEnd 状态。
	 * 原因：状态机里播 Sequence 时蒙太奇通道之外的位移不会提取，Run_End 的根位移会留在
	 * 骨骼姿态里（网格前滑 43.5cm，切 Idle 时弹回）；而蒙太奇的根运动会被
	 * Root Motion Mode（默认 Root Motion from Montages Only）提取到胶囊上，
	 * 胶囊跟着走 43.5cm，Idle 从新位置开始，无回撤、不滑步，也不用勾 Force Root Lock。
	 *
	 * 蒙太奇长度 ~1.667s，与 RunEndDuration 对齐。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion")
	TSoftObjectPtr<UAnimMontage> RunEndMontage;

	/** 刹车段持续时间（秒）；与 SK_Anbi02_Anbi_Run_End 长度对齐（约 1.67） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float RunEndDuration = 1.67f;

	/**
	 * 触发刹车段所需的最短移动时长（秒）。
	 * 低于这个时长就停下（例如轻点一下方向键）直接回 Idle，
	 * 否则会播完整 1.67 秒刹车，观感夸张。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float RunEndMinMoveTime = 0.3f;

	/** 转身段持续时间（秒）；与 SK_Anbi02_Anbi_TurnBack 长度对齐（约 1.17） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float TurnBackDuration = 1.17f;

	/** 判定为"反向"的夹角阈值（度）：默认 150，接近正后方才触发转身 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float TurnBackAngle = 150.0f;

	/** 转身冷却（秒），避免抖动时反复播 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Animation|Locomotion", meta = (ClampMin = "0.0"))
	float TurnBackCooldown = 2.0f;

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

	/** 刹车段剩余时间 */
	float RunEndTimer = 0.0f;

	/** 起步段剩余时间 */
	float WalkStartTimer = 0.0f;

	/** 上一帧是否在移动（用于检测"起步"上升沿） */
	bool bWasMovingLastFrame = false;

	/** 刹车蒙太奇是否正在播放（用于中途起步时停掉它） */
	bool bRunEndMontageActive = false;

	/** 调试日志节流计时（每 0.5 秒打一次移动状态） */
	float SpeedLogTimer = 0.0f;

	/** 转身段剩余时间 */
	float TurnBackTimer = 0.0f;

	/** 转身冷却剩余时间 */
	float TurnBackCooldownTimer = 0.0f;

	/** 上一帧的移动意图方向（输入加速度方向，世界空间水平单位向量），用于检测折返 */
	FVector LastInputDirection = FVector::ZeroVector;
};
