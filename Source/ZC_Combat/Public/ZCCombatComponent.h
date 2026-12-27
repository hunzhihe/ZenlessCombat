// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "ZCCombatTypes.h"
#include "ZCStaggerViewTypes.h"
#include "ZCCombatComponent.generated.h"

class UZCAbilitySystemComponent;
class UZCMeleeTraceComponent;
class UZCAttributeSet;
struct FOnAttributeChangeData;

/** 完美闪避成功时广播（参数：发动本次攻击的 Actor） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FZCPerfectDodgeSignature, AActor*, Attacker);

/** 弹刀成功时广播（参数：被弹开的攻击者 Actor） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FZCParrySuccessSignature, AActor*, Attacker);

/** 失衡状态切换（true=进入失衡，false=失衡结束恢复） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FZCStaggerStateChangedSignature, bool, bStaggered);

/** 失衡条视图数据更新（Daze/MaxDaze 变化、进入/退出失衡时广播；头顶条 / 未来 HUD 订阅） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FZCStaggerBarUpdatedSignature, const FZCStaggerBarViewData&, ViewData);

/** 连携技 QTE 窗口变化（true=打开提示，false=关闭/超时/已消耗；HUD 提示与表现层订阅） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FZCChainAttackWindowChangedSignature, bool, bOpen, AActor*, Target);

/** 支援追击窗口变化（true=开启：按攻击键释放支援突击；false=关闭/超时/已消耗） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FZCAssistFollowUpWindowChangedSignature, bool, bOpen);

/**
 * 战斗组件：挂在角色身上，负责"一次攻击从判定到结算"的完整流程。
 *
 * 职责边界（与文档 9.2 一致）：
 *   - 只做几何判定 + 伤害数值计算 + 把结果交给 GAS 结算
 *   - 不决定招式顺序（那是 Combo）、不播动画（那是 Animation）、
 *     不决定表现（那是 Presentation）
 *
 * 阶段一：提供一次球形扫描的近战攻击；后续替换为按 Socket 的连续轨迹检测，
 * 但 ApplyDamageToActor 这一层的接口保持不变。
 */
UCLASS(BlueprintType, ClassGroup = (ZC), meta = (BlueprintSpawnableComponent))
class ZC_COMBAT_API UZCCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UZCCombatComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * 执行一次近战攻击判定并结算伤害。
	 * @param DamageMultiplier 本次攻击的倍率（阶段一为 1，后续接连招倍率表）
	 * @return 命中并完成结算的目标数量
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	int32 PerformMeleeAttack(float DamageMultiplier = 1.0f, float DazeMultiplier = 1.0f, bool bHeavyAttack = false);

	/**
	 * 接触点确认：只对传入的锁定目标做一次近战结算（敌人攻击使用；玩家仍走 PerformMeleeAttack 扫掠）。
	 * 顺序：目标有效 → 几何判定（锁定目标必须在武器扫掠范围内，否则落空）→ 防御状态归类
	 *（死亡忽略 / 招架弹刀 / 无敌帧闪避，均丢弃伤害并触发对应回调）→ 命中按攻防公式结算并受击。
	 * 这样"起手锁目标、接触帧才定结果"：前摇期间玩家仍可用闪避/招架/走位改变结果。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	EZCMeleeContactResult ResolveMeleeContact(AActor* TargetActor, float DamageMultiplier = 1.0f, float DazeMultiplier = 1.0f, bool bHeavyAttack = false);

	/** 对单个目标结算一次伤害，返回是否成功（目标没有 ASC 时失败） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	bool ApplyDamageToActor(AActor* TargetActor, const FZCDamageInfo& DamageInfo);

	/**
	 * 对指定目标直接结算一次重击（跳过几何扫掠，锁定目标有效即可）。
	 * 供连携技等 QTE 招式使用：命中失衡目标时照常走攻防公式 × 失衡易伤并累积失衡值；
	 * 防御状态归类（死亡/招架/无敌帧）与普通命中一致。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	bool PerformLockedHeavyStrike(AActor* TargetActor, float DamageMultiplier = 1.0f, float DazeMultiplier = 1.0f);

	// ---------------- 防御侧（闪避 / 完美闪避） ----------------
	/**
	 * 自己的无敌帧挡下了一次攻击（由攻击方 ApplyDamageToActor 调用）。
	 * 若自身正处在完美闪避窗口（State.PerfectDodgeWindow）：消耗窗口（一次闪避只触发一次）、
	 * 开启闪避反击窗口（State.DodgeCounterWindow）并广播 OnPerfectDodge；
	 * 否则只记为"普通无敌挡下"。
	 * @param bGuaranteedPerfect 攻击者前摇期间自己按下过闪避键（前摇闪避成功）：
	 *        不论是否还在完美闪避窗口内，都按完美闪避结算（消耗窗口 + 延长反击窗口 + 广播）
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	void NotifyAttackDodgedByIFrame(AActor* Attacker, bool bGuaranteedPerfect = false);

	// ---------------- 前摇闪避成功（敌人 1.0s 攻击预警期间按下闪避键） ----------------
	/**
	 * 前摇闪避登记（攻击方侧调用，由闪避技能在起手时对每个处于 State.EnemyWindup 的攻击者调用）：
	 * 记住"该角色在本次前摇期间按下了闪避键"；接触点确认时若目标仍是该角色，
	 * 无论无敌帧是否已经结束，本次攻击都按闪避成功（完美闪避）处理。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	void RegisterDodgeDuringWindup(AActor* DodgingActor);

	/** 清除前摇闪避登记（新前摇开始 / 前摇被取消 / 接触点已确认后） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	void ClearWindupDodgeRegistration();

	/** 当前是否登记了该目标的前摇闪避 */
	UFUNCTION(BlueprintPure, Category = "ZC|Combat")
	bool IsWindupDodgeRegisteredFor(const AActor* TargetActor) const;

	/** 当前是否处于闪避反击窗口（闪避起手无条件开启的输入缓存窗口，或完美闪避后的延长窗口） */
	UFUNCTION(BlueprintPure, Category = "ZC|Combat")
	bool IsDodgeCounterWindowOpen() const;

	/**
	 * 开启 / 刷新闪避反击窗口（秒）：
	 *   - 闪避技能起手时无条件开启（Dodge.DodgeCounterInputWindow，默认 0.55s）；
	 *   - 完美闪避命中时按 DodgeCounterWindowDuration（默认 1.2s）重开/延长。
	 * 重复调用会重置计时；Duration <= 0 不开启。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	void OpenDodgeCounterWindow(float Duration);

	/** 立即关闭闪避反击窗口（受击等硬状态清理） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	void CloseDodgeCounterWindow();

	/**
	 * 消耗闪避反击窗口：在窗口内则移除标签、停掉计时并返回 true。
	 * 由连招技能起手时调用——窗口内按攻击键即视为闪避反击（用普攻第 1 段起手）。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	bool ConsumeDodgeCounterWindow();

	/** 完美闪避成功（Dodge Counter 技能 / UI / 表现层订阅） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|Combat")
	FZCPerfectDodgeSignature OnPerfectDodge;

	/**
	 * 自己的招架窗口（State.Parrying）挡下了一次攻击（由攻击方 ApplyDamageToActor 调用）。
	 * 弹刀成功：消耗窗口（取消招架技能）、给攻击者施加硬直、广播 OnParrySuccess。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	void NotifyAttackParried(AActor* Attacker);

	/**
	 * 被弹刀：自身被施加硬直（State.Hit，打断攻击前摇/动作）Duration 秒。
	 * 由弹刀成功方对攻击者调用。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	void ApplyParriedStagger(float Duration);

	/** 弹刀成功（表现层/UI 可订阅；后续换人弹刀的支援攻击入口也用它） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|Combat")
	FZCParrySuccessSignature OnParrySuccess;

	// ---------------- 持续判定（逐帧武器轨迹） ----------------

	/**
	 * 开启一次持续判定窗口：清空命中缓存，并把"上一采样点"设为当前武器位置。
	 * 之后每帧调用 TickMeleeTrace，即可得到连续的扫掠轨迹，
	 * 避免"一次扫掠"在快速挥刀时漏掉细长/高速目标。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	void BeginMeleeTrace(float DamageMultiplier = 1.0f, float DazeMultiplier = 1.0f, bool bHeavyAttack = false);

	/**
	 * 逐帧推进判定：从上一采样点扫到当前武器位置，对新命中的目标结算伤害。
	 * @return 本次新命中并完成结算的目标数（同一窗口内同一目标只算一次）
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	int32 TickMeleeTrace(float DeltaTime);

	/** 结束判定窗口（收招 / 连招中断时调用） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	void EndMeleeTrace();

	/** 判定窗口是否处于激活状态 */
	UFUNCTION(BlueprintPure, Category = "ZC|Combat")
	bool IsMeleeTraceActive() const { return bMeleeTraceActive; }

	/** 取自身 ASC（缓存，避免每帧 Cast） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	UZCAbilitySystemComponent* GetOwnerASC();

	/** 取自身属性集 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	UZCAttributeSet* GetOwnerAttributeSet();

	/** 防御因子（默认 50，参考 CodeZ）：减伤系数 = DefenseFactor / (DefenseFactor + Defense) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combat", meta = (ClampMin = "0.01"))
	float DefenseFactor = 50.0f;

	/**
	 * 攻防公式（平滑递减减伤，参考 CodeZ）：Attack × DefenseFactor / (DefenseFactor + Defense)。
	 * 防御 0 时吃满攻击；防御越高伤害越趋近 0 但不会为负；Attack <= 0 返回 0。
	 * 例：攻击 10、防御 4、因子 50 → 10×50/54 ≈ 9.26。
	 */
	static float ComputeDamage(float Attack, float Defense, float InDefenseFactor = 50.0f);

	/** 纯逻辑：单次命中的失衡增量 = 攻方 Impact × 本次 DazeMultiplier（均取非负） */
	static float ComputeDazeDelta(float AttackerImpact, float DazeMultiplier);

	/** 纯逻辑：失衡易伤倍率（目标未失衡原样返回；失衡 × max(InStaggeredMultiplier,1)） */
	static float ApplyStaggerDamageMultiplier(float BaseDamage, bool bTargetStaggered, float InStaggeredMultiplier);

	// ---------------- 失衡状态（阶段四） ----------------
	/** 失衡持续时长（秒，目标侧）：进失衡后多久恢复并清零失衡值 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Stagger", meta = (ClampMin = "0.0"))
	float StaggerDuration = 3.0f;

	/** 失衡易伤倍率（攻击方侧）：目标是失衡状态时伤害乘以该值（>=1） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Stagger", meta = (ClampMin = "1.0"))
	float StaggeredDamageMultiplier = 1.5f;

	/** 是否允许进入失衡状态（敌人开启；玩家暂关闭，失衡值仍会累积但不进入状态） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Stagger")
	bool bCanBeStaggered = true;

	/** 失衡状态切换广播（UI 失衡条 / 连携技 / 表现层订阅） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|Stagger")
	FZCStaggerStateChangedSignature OnStaggerStateChanged;

	/** 自身当前是否处于失衡状态（State.Staggered） */
	UFUNCTION(BlueprintPure, Category = "ZC|Stagger")
	bool IsStaggered() const;

	/** 失衡值满时由 AttributeSet 调用：进入失衡（挂 State.Staggered、开始恢复计时、打断攻击） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Stagger")
	void EnterStaggered();

	/** 失衡结束：移除 State.Staggered、失衡值清零、广播事件 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Stagger")
	void ExitStaggered();

	// ---------------- 失衡条表现数据（阶段四：表现层 / UI 订阅） ----------------
	/**
	 * 生成当前失衡条的视图数据（表现层唯一数据源；纯读取，不修改任何战斗状态）。
	 * 头顶世界空间条、未来 CommonUI HUD / WBP 都只读它或订阅 OnStaggerBarUpdated。
	 */
	UFUNCTION(BlueprintPure, Category = "ZC|Stagger")
	FZCStaggerBarViewData GetStaggerBarViewData() const;

	/** 失衡条视图数据更新广播（比每帧轮询更及时；蓝图 / 表现层可订阅） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|Stagger")
	FZCStaggerBarUpdatedSignature OnStaggerBarUpdated;

	// ---------------- 连携技（阶段四：重击失衡敌人 → QTE 窗口 → 连携技） ----------------
	/** 连携技 QTE 窗口时长（秒）：重击命中失衡敌人后，在此时间内按攻击键触发连携 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0.1"))
	float ChainAttackWindowDuration = 2.0f;

	/** 是否可由自己的重击触发连携窗口（玩家开启；敌人关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|ChainAttack")
	bool bCanTriggerChainAttack = true;

	/** 作为被连携目标时，每次失衡期间可被触发连携技的上限（参考 ZZZ：普通 1 / 精英 2 / 首领 3） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0"))
	int32 MaxChainAttacksPerStagger = 1;

	/** 连携窗口是否开启（HUD 可据此显示 QTE 提示） */
	UFUNCTION(BlueprintPure, Category = "ZC|ChainAttack")
	bool IsChainAttackWindowOpen() const { return bChainAttackWindowOpen; }

	/** 当前连携窗口指向的敌人 */
	UFUNCTION(BlueprintPure, Category = "ZC|ChainAttack")
	AActor* GetChainAttackTarget() const { return ChainAttackTarget.Get(); }

	/** 连携窗口状态变化（QTE 提示 UI / 表现层订阅） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|ChainAttack")
	FZCChainAttackWindowChangedSignature OnChainAttackWindowChanged;

	/**
	 * 被重击命中且自身处于失衡时由攻击方调用（ApplyDamageToActor 内部触发）：
	 * 若本轮连携次数未用尽 → 请求打开攻击方的连携窗口。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|ChainAttack")
	void NotifyHeavyHitWhileStaggered(AActor* Attacker);

	/** 打开连携窗口（攻击方侧）；已为同一目标开启时返回 false */
	UFUNCTION(BlueprintCallable, Category = "ZC|ChainAttack")
	bool TryOpenChainAttackWindow(AActor* Target);

	/** 消耗连携窗口并返回目标 Actor（关闭窗口/清标签/停计时；无窗口返回 nullptr） */
	UFUNCTION(BlueprintCallable, Category = "ZC|ChainAttack")
	AActor* ConsumeChainAttackWindow();

	/** 关闭连携窗口（超时/打断/放弃） */
	UFUNCTION(BlueprintCallable, Category = "ZC|ChainAttack")
	void CloseChainAttackWindow();

	/** 消耗一次本轮失衡的连携次数（连携技开始时由技能调用；未失衡/次数用尽返回 false） */
	UFUNCTION(BlueprintCallable, Category = "ZC|ChainAttack")
	bool ConsumeChainAttackCharge();

	/** 纯逻辑：能否为一次重击打开连携窗口（目标失衡中且本轮连携次数未用尽） */
	static bool CanOpenChainAttackOnStaggered(bool bTargetStaggered, int32 InChainsUsedThisStagger, int32 InMaxChainsPerStagger);

	// ---------------- 支援追击（阶段五：换人弹刀成功 → 窗口 → 左键释放支援突击） ----------------
	/** 支援追击窗口时长（秒）：换人弹刀成功后短暂开启，期间按攻击键释放支援突击 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Assist", meta = (ClampMin = "0.1"))
	float AssistFollowUpWindowDuration = 1.5f;

	/** 是否在换人弹刀成功时打开支援追击窗口（玩家开启；敌人关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Assist")
	bool bCanTriggerAssistFollowUp = true;

	/** 支援追击窗口是否开启（输入槽位 AssistFollowUp / HUD 提示用） */
	UFUNCTION(BlueprintPure, Category = "ZC|Assist")
	bool IsAssistFollowUpWindowOpen() const { return bAssistFollowUpWindowOpen; }

	/** 打开支援追击窗口（换人弹刀成功时调用；返回是否打开/续时） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Assist")
	bool OpenAssistFollowUpWindow();

	/** 关闭支援追击窗口（超时 / 被打断 / 已消耗） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Assist")
	void CloseAssistFollowUpWindow();

	/** 消耗支援追击窗口：在窗口内则移除标签、停计时并返回 true（支援突击起手调用） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Assist")
	bool ConsumeAssistFollowUpWindow();

	/** 支援追击窗口状态变化（HUD 提示 / 表现层订阅） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|Assist")
	FZCAssistFollowUpWindowChangedSignature OnAssistFollowUpWindowChanged;

	// ---------------- 命中资源获取（阶段四：能量 / 喧响值 / 支援点） ----------------
	/** 命中时是否自动获得能量/喧响值（玩家开启；敌人保持 false，避免占资源与刷日志） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combat|Resources")
	bool bGainResourcesOnHit = false;

	/** 每次近战命中获得的能量（参考 ZZZ：普攻高效积攒能量） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combat|Resources", meta = (ClampMin = "0.0"))
	float EnergyGainPerHit = 3.0f;

	/** 每次近战命中获得的喧响值（全队共享资源，终结技释放依据） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Combat|Resources", meta = (ClampMin = "0.0"))
	float DecibelGainPerHit = 20.0f;

	/** 发放资源（能量 / 喧响值 / 支援点）：按属性上限裁剪并输出 [资源] 日志 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat|Resources")
	void GrantResources(float EnergyDelta, float DecibelDelta, float SupportPointDelta);

	/** 喧响值是否已满（满值才可释放终结技；判定见 ZCIsUltimateReady） */
	UFUNCTION(BlueprintPure, Category = "ZC|Combat|Resources")
	bool IsUltimateReady() const;

	/**
	 * 消耗全部喧响值（释放终结技时调用）：未满返回 false，已满则清零并输出日志。
	 * 释放即清空量表（参考 ZZZ 核心循环）。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat|Resources")
	bool ConsumeUltimateCharge();

	/**
	 * 纯逻辑：受击方防御判定归类，优先级 死亡 > 招架窗口 > 闪避（无敌帧 / 前摇闪避成功）> 正常命中。
	 * ApplyDamageToActor 的唯一分流入口；抽成静态函数便于自动化测试锁住优先级。
	 * @param bWindupDodgeSuccess 目标在本次前摇期间按下过闪避键（前摇闪避成功），即使无敌帧已结束也按闪避成功处理
	 */
	static EZCDefenseOutcome ClassifyDefenseOutcome(bool bTargetDead, bool bParrying, bool bInvincible, bool bWindupDodgeSuccess = false);

	/** 纯逻辑：闪避挡下攻击时的细分类（是否落在完美闪避窗口 / 前摇闪避成功） */
	static EZCDodgeOutcome ClassifyDodgeOutcome(bool bInPerfectWindow);

	// ---------- 可调参数 ----------
	/** 攻击判定向前偏移，避免从角色胶囊体中心起算导致贴身目标漏判 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Attack", meta = (ClampMin = "0.0"))
	float ForwardOffset = 40.0f;

	/** 攻击距离（球形扫描的长度） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Attack", meta = (ClampMin = "0.0"))
	float AttackRange = 200.0f;

	/**
	 * 球形扫描半径。
	 * 刀身已经有 6 个插槽采样点覆盖，半径只需覆盖刀刃厚度与容差（20~30 足够）；
	 * 数值过大会让判定虚胖：明明没碰到却掉血。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Attack", meta = (ClampMin = "1.0"))
	float AttackRadius = 25.0f;

	/**
	 * 重攻击判定范围放大（敌人重攻击时使用；方便测试观察重击弹刀/大型敌人表现）：
	 * 当 bUseHeavyAttackRange=true 时，ResolveMeleeContact 改用 HeavyAttackRange / HeavyAttackRadius 做扫掠。
	 * 默认 560 / 60（轻攻击仍用 AttackRange=190 / AttackRadius=30，由敌人构造设定）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Attack", meta = (ClampMin = "0.0"))
	float HeavyAttackRange = 560.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Attack", meta = (ClampMin = "1.0"))
	float HeavyAttackRadius = 60.0f;

	/** 当前是否使用重击判定范围（AZCBaseEnemy::EnterWindup 按本次前摇轻重设置；玩家攻击保持 false） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Attack")
	bool bUseHeavyAttackRange = false;

	/** 当前生效的判定轴长度（不含 ForwardOffset） */
	UFUNCTION(BlueprintPure, Category = "ZC|Attack")
	float GetCurrentAttackRange() const { return bUseHeavyAttackRange ? HeavyAttackRange : AttackRange; }

	/** 当前生效的判定球半径 */
	UFUNCTION(BlueprintPure, Category = "ZC|Attack")
	float GetCurrentAttackRadius() const { return bUseHeavyAttackRange ? HeavyAttackRadius : AttackRadius; }

	/** 当前生效的判定最远距离（从 Owner 中心沿前向到判定轴末端）：ForwardOffset + 生效范围 */
	UFUNCTION(BlueprintPure, Category = "ZC|Attack")
	float GetCurrentAttackMaxReach() const { return ForwardOffset + GetCurrentAttackRange(); }

	/**
	 * 武器 Socket 名前缀：自动收集骨骼网格上所有以此开头的插槽作为采样点。
	 * 默认 Anbi 长刀沿刀身排了 6 个插槽（Anbi_Weapon_02插槽 / _0 ~ _4），
	 * 全部采样才能覆盖整把刀，避免只用一个点导致刀身扫过却没判定。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Attack")
	FName WeaponSocketPrefix = TEXT("Anbi_Weapon_02");

	/**
	 * 手动指定采样 Socket 列表（非空时忽略前缀自动收集）。
	 * 仅在插槽命名不统一、或想只取刀尖/刀身某几段时使用。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Attack")
	TArray<FName> WeaponSocketNames;

	/** 是否绘制逐帧扫掠轨迹（仅非 Shipping；用来确认刀真的在走轨迹） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Attack")
	bool bDrawWeaponTrail = true;

	/** 完美闪避成功后"闪避反击"窗口的持续时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Defense", meta = (ClampMin = "0.0"))
	float DodgeCounterWindowDuration = 1.2f;

	/** 弹刀成功时给攻击者施加的硬直时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Defense", meta = (ClampMin = "0.0"))
	float ParryStaggerDuration = 0.6f;

protected:
	/** 命中判定组件（独立出来便于阶段二替换为武器轨迹） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Combat")
	TObjectPtr<UZCMeleeTraceComponent> MeleeTrace;

	/** 对本帧收集到的目标批量结算，返回成功数 */
	int32 ApplyDamageToTargets(const TArray<AActor*>& Targets, float DamageMultiplier, float DazeMultiplier, bool bHeavyAttack);

	/**
	 * 防御归类 + 命中结算公共实现（不做几何扫掠）：
	 * 死亡/招架/无敌帧按归类丢弃或触发回调，否则按攻防公式 × 失衡易伤 × 倍率结算并受击。
	 * ResolveMeleeContact（先几何）与 PerformLockedHeavyStrike（锁目标）共用。
	 */
	EZCMeleeContactResult ResolveDefensedHit(AActor* TargetActor, float DamageMultiplier, float DazeMultiplier, bool bHeavyAttack);

	/** 解析本次使用的采样 Socket 名（手动列表优先，否则按前缀自动收集并按名字排序） */
	void ResolveWeaponSocketNames(TArray<FName>& OutNames) const;

	/** 解析采样点世界坐标；一个 Socket 都没有时退化为"身前偏移点"单点 */
	void ResolveWeaponPoints(TArray<FVector>& OutPoints) const;

	/** 是否找到了可用的武器 Socket（决定用增量轨迹还是全长度扫掠） */
	bool HasUsableWeaponSockets() const;

	/** 兜底采样点：角色身前偏移点（无 Socket 时使用） */
	FVector ComputeFallbackTracePoint() const;

#if !UE_BUILD_SHIPPING
	/** 诊断：打印本帧所有采样点坐标 */
	void LogWeaponPoints(const TCHAR* Stage) const;
#endif

	/** 持续判定是否激活 */
	bool bMeleeTraceActive = false;

	/** 本次持续判定的伤害倍率 */
	float CurrentTraceMultiplier = 1.0f;

	/** 本次持续判定的失衡倍率（命中时 Daze 增量 = Impact × 本值） */
	float CurrentTraceDazeMultiplier = 1.0f;

	/** 本次持续判定是否重击（命中失衡目标时触发连携判定） */
	bool bCurrentTraceHeavyAttack = false;

	/** 本次判定窗口内的采样帧数（用于日志核对轨迹是否真的在动） */
	int32 TraceSampleCount = 0;

	/** 判定窗口第一帧的各 Socket 采样点，用于计算本次挥刀走了多远 */
	TArray<FVector> FirstWeaponPoints;

	/** 上一帧的各 Socket 采样点，用于做"上一帧 → 当前帧"的连续扫掠 */
	TArray<FVector> LastWeaponPoints;

	/** 是否已就"找不到武器骨骼"告警过（避免每帧刷屏） */
	bool bWarnedMissingWeaponSocket = false;

	/** 清除闪避反击窗口标签与计时（计时到点 / 受击关闭） */
	void ClearDodgeCounterWindow();

	/** 闪避反击窗口计时 */
	FTimerHandle DodgeCounterWindowTimerHandle;

	/** 前摇闪避登记的目标角色（前摇期间按下闪避键的角色；空 = 未登记） */
	TWeakObjectPtr<AActor> WindupDodgeActor;

	/** 清除被弹刀硬直标签（计时到点） */
	void ClearParriedStagger();

	FTimerHandle ParryStaggerTimerHandle;

	/** 失衡恢复计时 */
	FTimerHandle StaggerTimerHandle;

	/** 属性变化（Daze / MaxDaze）回调：转成失衡条视图数据广播 */
	void HandleStaggerAttributeChanged(const FOnAttributeChangeData& Data);

	/** 广播当前失衡条视图数据（OnStaggerBarUpdated） */
	void BroadcastStaggerBarUpdated();

	// ---------------- 连携技内部状态 ----------------
	/** QTE 窗口是否开启（攻击方侧） */
	bool bChainAttackWindowOpen = false;

	/** 当前 QTE 窗口目标（攻击方侧） */
	TWeakObjectPtr<AActor> ChainAttackTarget;

	/** QTE 窗口超时计时 */
	FTimerHandle ChainAttackWindowTimerHandle;

	/** 本轮失衡已消耗的连携次数（受击方侧；进入失衡时清零） */
	int32 ChainAttacksUsedThisStagger = 0;

	/** QTE 窗口超时回调：关闭窗口并记日志 */
	void HandleChainAttackWindowTimeout();

	// ---------------- 支援追击内部状态 ----------------
	/** 支援追击窗口是否开启（本角色侧） */
	bool bAssistFollowUpWindowOpen = false;

	/** 支援追击窗口超时计时 */
	FTimerHandle AssistFollowUpWindowTimerHandle;

	/** 支援追击窗口超时回调：关闭窗口并记日志 */
	void HandleAssistFollowUpWindowTimeout();

	/** 本次窗口是否已就"刀身不随动画移动→降级全长度扫掠"告警过 */
	bool bWarnedStaticWeapon = false;

	/** 自身 ASC 缓存 */
	UPROPERTY(Transient)
	TObjectPtr<UZCAbilitySystemComponent> CachedASC;

	/** 自身属性集缓存 */
	UPROPERTY(Transient)
	TObjectPtr<UZCAttributeSet> CachedAttributeSet;

	/** 从 Owner 上解析并缓存 ASC 与属性集 */
	void CacheAbilitySystem();
};
