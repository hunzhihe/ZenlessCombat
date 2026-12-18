// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ZCComboRuntime.h"
#include "ZCComboTypes.h"
#include "ZCComboComponent.generated.h"

class UZCCombatComponent;
class UZCComboDataAsset;
class UAnimSequenceBase;

/** 进入某一段时广播（参数：段索引，从 0 开始） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FZCComboSegmentStartedSignature, int32, SegmentIndex);

/** 某一段判定生效时广播（参数：段索引、伤害倍率），表现层可据此播特效/音效 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FZCComboHitSignature, int32, SegmentIndex, float, DamageMultiplier);

/** 连招结束时广播（正常收招、超时中断、主动取消都会触发） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FZCComboEndedSignature);

/**
 * 连招组件：把纯逻辑状态机（FZCComboRuntime）接到 Actor 上。
 *
 * 职责：
 *   1. 每帧推进状态机
 *   2. 把"判定生效"事件转成真正的攻击检测与伤害结算（委托给 CombatComponent）
 *   3. 对外广播段开始 / 命中 / 结束，供表现层与技能生命周期使用
 *
 * 刻意不做的：
 *   - 不播动画（阶段二后半段由 Animation 模块订阅事件播放蒙太奇）
 *   - 不处理输入采集（由角色把输入转发进来）
 *   - 不判断能不能攻击（技能与状态 Tag 负责）
 */
UCLASS(BlueprintType, ClassGroup = (ZC), meta = (BlueprintSpawnableComponent))
class ZC_COMBAT_API UZCComboComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UZCComboComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/**
	 * 从第一段起手。
	 * @return 是否成功进入连招（已在连招中或配置为空时返回 false）
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combo")
	bool StartCombo();

	/**
	 * 玩家再次按下攻击键。
	 * 窗口内会立即衔接下一段；窗口前则会缓存，等窗口打开自动衔接。
	 * @return 输入是否被连招吸收（true 表示不需要重新起手）
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combo")
	bool RequestNextAttack();

	/** 强制中断（受击、闪避、切换角色时调用） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combo")
	void CancelCombo();

	// ---------------- 状态查询 ----------------
	UFUNCTION(BlueprintPure, Category = "ZC|Combo")
	bool IsComboActive() const { return Runtime.IsActive(); }

	UFUNCTION(BlueprintPure, Category = "ZC|Combo")
	int32 GetCurrentSegmentIndex() const { return Runtime.GetCurrentSegmentIndex(); }

	UFUNCTION(BlueprintPure, Category = "ZC|Combo")
	int32 GetSegmentCount() const { return Runtime.GetSegmentCount(); }

	UFUNCTION(BlueprintPure, Category = "ZC|Combo")
	bool IsComboWindowOpen() const { return Runtime.IsWindowOpen(); }

	/** 当前段的伤害倍率（无连招时返回 1） */
	UFUNCTION(BlueprintPure, Category = "ZC|Combo")
	float GetCurrentDamageMultiplier() const;

	/** 是否正在播放收招动画（连招自然结束后的一小段收尾动作） */
	UFUNCTION(BlueprintPure, Category = "ZC|Combo")
	bool IsPlayingRecovery() const { return bInRecovery; }

	/**
	 * 当前段是否重击（阶段四连携触发条件）：
	 *   - 本轮为闪避反击（整轮重击）
	 *   - 段配置显式 bHeavyAttack
	 *   - 连段最后一段（尾刀）默认视为重击（旧 DA_Combo_Anbi 未配 bHeavyAttack 时也成立）
	 */
	UFUNCTION(BlueprintPure, Category = "ZC|Combo")
	bool IsCurrentSegmentHeavy() const;

	/** 标记本轮连招为闪避反击（命中按重击处理；下轮起手/结束时自动清除） */
	void MarkCurrentComboAsDodgeCounter();

	// ---------------- 事件 ----------------
	UPROPERTY(BlueprintAssignable, Category = "ZC|Combo")
	FZCComboSegmentStartedSignature OnSegmentStarted;

	UPROPERTY(BlueprintAssignable, Category = "ZC|Combo")
	FZCComboHitSignature OnSegmentHit;

	UPROPERTY(BlueprintAssignable, Category = "ZC|Combo")
	FZCComboEndedSignature OnComboEnded;

	// ---------------- 配置 ----------------
	/**
	 * 连招配置资产（推荐在角色蓝图里指定）。
	 * 默认指向 /Game/zzz/Data/DA_Combo_Anbi；资产不存在或没配段时回退到内置四段。
	 * 用软引用是为了资产还没做出来时不拖累启动加载。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo")
	TSoftObjectPtr<UZCComboDataAsset> ComboData;

	// ---------------- 动画衔接（可选） ----------------
	// 两种用法二选一，都留空则纯逻辑运行（不播动画）：
	//   A. 单蒙太奇多 Section：给 ComboMontage 一个蒙太奇，再按段填 SegmentSectionNames
	//   B. 每段独立蒙太奇：直接按顺序填 SegmentMontages（第 1 段放下标 0）

	/** 单蒙太奇：整段连招共用同一个蒙太奇，靠 Section 切换段 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo|Animation")
	TSoftObjectPtr<UAnimMontage> ComboMontage;

	/** 与连招段一一对应的 Section 名（单蒙太奇模式下使用；留空则整段播放） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo|Animation")
	TArray<FName> SegmentSectionNames;

	/** 每段独立蒙太奇（优先于 ComboMontage；某一段留空则回退到单蒙太奇） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo|Animation")
	TArray<TSoftObjectPtr<UAnimMontage>> SegmentMontages;

	/** 是否按段时长缩放播放速率（仅"每段独立蒙太奇"模式生效）。
	 * 开启后蒙太奇总长会被拉伸/压缩到与该段总时长一致，动画和判定不会错位；
	 * 关闭后按原速播放，动画比逻辑短时会出现"摆完姿势还站着"。
	 * 注意：bDeriveSegmentDurationFromAnimation 开启时本项自动失效（改为按动画定段长）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo|Animation")
	bool bSyncMontageRateToSegment = true;

	/**
	 * 是否用动画长度反推段时长（默认开启）。
	 *
	 * 开启：段时长 = 该段蒙太奇/Section 的实际长度，判定时刻与连招窗口按同一比例缩放，
	 *       动画以原速播放，不会出现"被拉慢/被加速"。
	 * 关闭：段时长按数据配置走，动画可变速贴合（见 bSyncMontageRateToSegment）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo|Animation")
	bool bDeriveSegmentDurationFromAnimation = true;

	/** 停蒙太奇时的融合时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo|Animation", meta = (ClampMin = "0.0"))
	float MontageBlendOutTime = 0.15f;

	// ---------------- 收招动画 ----------------
	// 每段普攻自然结束（没有按下一段攻击键衔接）时，播一次该段对应的收招动画，
	// 播完回 Idle；期间有移动输入立刻取消，按攻击键直接起手新一轮连招。
	// 与段一一对应（下标 0 = 第 1 段）；某段留空则不做收招，保持原行为直接回 Idle。

	/** 每段的收招动画序列；默认指向 SK_Anbi03_Anbi_Attack_Normal_01_End ~ 04_End */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo|Animation")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> RecoveryAnimations;

	/**
	 * 收招动画混入时间（秒）。
	 * 攻击段按 PlayRatio 提前截断后，截断帧姿态与收招第一帧有差距，
	 * 用较长的混合时间做"惯性化"过渡（默认 0.18s，缓动曲线由混合选项控制）；
	 * 跳变明显可加到 0.22~0.25，想更干脆再调小到 0.12。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo|Animation", meta = (ClampMin = "0.0"))
	float RecoveryBlendInTime = 0.18f;

	/** 收招动画混出时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo|Animation", meta = (ClampMin = "0.0"))
	float RecoveryBlendOutTime = 0.2f;

	/**
	 * 有收招动画的段，攻击动画按整段播完（忽略 PlayRatio 截断）再接收招。
	 * 默认 false：保留 PlayRatio 压缩时长（连招衔接更快），截断与收招之间的姿态差
	 * 交给 RecoveryBlendInTime 惯性化混合；只有跳变实在无法接受时才开此项。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo|Animation")
	bool bPlayFullAttackBeforeRecovery = false;

	/** 是否打印连招推进日志（调试用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo")
	bool bLogComboState = false;

	/**
	 * 连招衔接方式。
	 * 默认"排队衔接"：按下的输入先缓存，本段完整播完才自动接下一段，
	 * 动作不会被中途切断。想做成高速取消后摇的手感，切到 CancelWindow。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combo")
	EZCComboChainMode ChainMode = EZCComboChainMode::QueueAtEnd;

	/** 当前衔接方式（只读查询） */
	UFUNCTION(BlueprintPure, Category = "ZC|Combo")
	EZCComboChainMode GetChainMode() const { return Runtime.GetChainMode(); }

protected:
	/** 取同 Actor 上的战斗组件（缓存） */
	UZCCombatComponent* GetCombatComponent();

	/** 当前段的失衡倍率（无连招时返回 1） */
	float GetCurrentDazeMultiplier() const;

	/** 本轮连招是否来自闪避反击（整轮命中视为重击） */
	bool bCurrentComboIsDodgeCounter = false;

	/** 解析最终使用的段配置：优先资产，其次内置默认 */
	TArray<FZCComboSegment> ResolveSegments() const;

	/** 结束收尾：关 Tick、清委托广播 */
	void FinishCombo(bool bBroadcast);

	// ---------------- 动画 ----------------
	/** 播放指定段的动画（单蒙太奇切 Section，或播该段独立蒙太奇） */
	void PlaySegmentAnimation(int32 SegmentIndex);

	/** 停掉连招动画（收招 / 被打断时调用） */
	void StopComboAnimation();

	// ---------------- 收招 ----------------
	/** 连招自然结束时开始收招：播该段收招序列（Slot 动态蒙太奇），没配则什么都不做 */
	void PlayRecoveryAnimation(int32 SegmentIndex);

	/** 收招期间每帧推进：有移动输入或计时结束就停止收招 */
	void TickRecovery(float DeltaSeconds);

	/** 结束收招（bStopAnimation=true 时同时停掉 Slot 上的收招动画） */
	void StopRecovery(bool bStopAnimation);

	/** 取角色网格上的 AnimInstance（没有网格或没有动画实例时返回 nullptr） */
	class UAnimInstance* GetOwnerAnimInstance() const;

	/** 解析某段应播放的蒙太奇与 Section；找不到返回 nullptr */
	class UAnimMontage* ResolveSegmentMontage(int32 SegmentIndex, FName& OutSectionName) const;

	/** 当前正在播放的蒙太奇，用于停止时精确指定 */
	UPROPERTY(Transient)
	TObjectPtr<class UAnimMontage> PlayingMontage;

	/** 是否正在收招 */
	bool bInRecovery = false;

	/** 收招剩余时间（秒） */
	float RecoveryTimer = 0.0f;

	/** 本轮收招总时长（秒），仅日志用 */
	float RecoveryDuration = 0.0f;

	/** 本轮收招对应的段索引（日志用） */
	int32 RecoverySegmentIndex = INDEX_NONE;

	/** 收招用的动态蒙太奇（PlaySlotAnimationAsDynamicMontage 返回值），用于中途停止 */
	UPROPERTY(Transient)
	TObjectPtr<class UAnimMontage> RecoveryMontage;

	/** 纯逻辑状态机 */
	FZCComboRuntime Runtime;

	/** 战斗组件缓存 */
	UPROPERTY(Transient)
	TObjectPtr<UZCCombatComponent> CachedCombatComponent;
};
