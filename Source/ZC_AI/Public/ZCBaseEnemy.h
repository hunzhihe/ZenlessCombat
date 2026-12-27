// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCBaseCharacter.h"
#include "ZCCombatTypes.h"
#include "ZCBaseEnemy.generated.h"

class UZCCombatComponent;
class UTextRenderComponent;

/** 敌人攻击状态机（T5 最简版：无失衡值、无多招式） */
UENUM(BlueprintType)
enum class EZCEnemyAttackState : uint8
{
	Idle		UMETA(DisplayName = "待机/接近"),
	Windup		UMETA(DisplayName = "前摇预警"),
	Recover		UMETA(DisplayName = "收招")
};

/** 敌人攻击轻重：轻攻击 → 换人弹刀 GA_Parry_L / 轻受击；重攻击 → GA_Parry_H / 重受击 */
UENUM(BlueprintType)
enum class EZCEnemyAttackWeight : uint8
{
	Light		UMETA(DisplayName = "轻攻击"),
	Heavy		UMETA(DisplayName = "重攻击"),
};

/** 敌人攻击前摇开始（UI / 表现层订阅：显示预警） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FZCEnemyWindupStartedSignature, float, Duration);

/** 敌人前摇结束（出手 / 被打断 / 取消，UI 关闭预警） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FZCEnemyWindupEndedSignature);

/** 敌人攻击在接触点确认出结果（命中/被招架/被闪避/落空/目标已死） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FZCEnemyAttackResolvedSignature, EZCMeleeContactResult, Result, AActor*, Target);

/**
 * 敌人基类（阶段三 T5：最简攻击模式）。
 *
 * 职责：
 *   1. 独立 ASC/属性（血量更高、带防御）
 *   2. 拥有自己的 CombatComponent：出手用 PerformMeleeAttack 走统一伤害管线
 *      （玩家被打会走正常受击：扣血、硬直、击退）
 *   3. 最简攻击状态机：
 *        Idle --距离<=AttackTriggerRange--> Windup(挂 State.EnemyWindup，X 秒预警)
 *          --> 出手判定（PerformMeleeAttack）--> Recover(X 秒) --> Idle
 *      前摇可被受击硬直（State.Hit）打断；死亡后不再攻击。
 *
 * 后续阶段：失衡值/霸体、多招式数据驱动、预警 UI。
 */
UCLASS(BlueprintType)
class ZC_AI_API AZCBaseEnemy : public AZCBaseCharacter
{
	GENERATED_BODY()

public:
	AZCBaseEnemy();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 当前血量的百分比，UI 与调试用 */
	UFUNCTION(BlueprintPure, Category = "ZC|Enemy")
	float GetHealthPercent() const;

	/** 当前攻击状态（供测试/调试查询） */
	UFUNCTION(BlueprintPure, Category = "ZC|Enemy")
	EZCEnemyAttackState GetAttackState() const { return AttackState; }

	/** 是否处于前摇预警（Stage3 完美闪避/弹刀测试用） */
	UFUNCTION(BlueprintPure, Category = "ZC|Enemy")
	bool IsWindingUp() const { return AttackState == EZCEnemyAttackState::Windup; }

	/** 当前前摇是否为重攻击（换人弹刀选 GA_Parry_H / 轻攻击选 GA_Parry_L） */
	UFUNCTION(BlueprintPure, Category = "ZC|Enemy")
	bool IsCurrentAttackHeavy() const { return CurrentAttackWeight == EZCEnemyAttackWeight::Heavy; }

	/** 敌人近战组件（与玩家共用 UZCCombatComponent 的判定/伤害管线） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Enemy")
	TObjectPtr<UZCCombatComponent> CombatComponent;

	// ---------------- 攻击预警（T1B 最简版） ----------------
	/** 前摇期间在头顶显示的"!"警示标（无美术资产依赖：TextRender，面向相机） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Enemy|Warning")
	TObjectPtr<UTextRenderComponent> WindupIndicator;

	/** 攻击前摇开始（BlueprintAssignable，后续 CommonUI HUD 可直接订阅） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|Enemy|Warning")
	FZCEnemyWindupStartedSignature OnAttackWindupStarted;

	/** 攻击前摇结束（出手 / 受击打断 / 取消都会广播） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|Enemy|Warning")
	FZCEnemyWindupEndedSignature OnAttackWindupEnded;

	/** 接触点确认结果（阶段四失衡/连携与表现层订阅） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|Enemy|Attack")
	FZCEnemyAttackResolvedSignature OnAttackResolved;

protected:
	/** 每帧推进攻击状态机 */
	void TickAttackStateMachine(float DeltaSeconds);

	/** 找玩家 Pawn（单机：第一个本地玩家） */
	AActor* FindPlayerPawn() const;

	void EnterWindup(AActor* Target, float DistanceToPlayer);
	void ExecuteAttack();
	void CancelWindup(const TCHAR* Reason);
	void EnterRecover();

	// ---------------- 属性 ----------------
	/** 初始生命上限 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy", meta = (ClampMin = "1.0"))
	float EnemyMaxHealth = 200.0f;

	/** 初始防御力：受击时按"攻击 - 防御"结算 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy", meta = (ClampMin = "0.0"))
	float EnemyDefense = 4.0f;

	/** 初始攻击力（写入攻击属性，出手按攻防公式结算） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy", meta = (ClampMin = "0.0"))
	float EnemyAttack = 12.0f;

	/** 初始失衡阈值 MaxDaze：失衡值累积到此进入失衡（默认 40，4 段普攻刚好打满） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy", meta = (ClampMin = "1.0"))
	float EnemyMaxDaze = 40.0f;

	/** 敌人攻击的失衡倍率：命中玩家累积 Daze = 攻方 Impact × 本值 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy|Attack", meta = (ClampMin = "0.0"))
	float AttackDazeMultiplier = 1.0f;

	// ---------------- 攻击模式 ----------------
	/** 看到玩家并开始接近的最大距离（cm）；超出则原地待机 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy|Attack", meta = (ClampMin = "0.0"))
	float ChaseRange = 1500.0f;

	/** 进入前摇的距离（cm），应 ≤ 攻击判定范围 + 余量 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy|Attack", meta = (ClampMin = "0.0"))
	float AttackTriggerRange = 190.0f;

	/**
	 * 前摇时长（秒）：预警窗口，玩家应能据此闪避/弹刀。
	 * 默认 1.0s：这 1.0s 预警期间按下闪避键即算闪避成功（见 UZCDodgeAbility 前摇闪避规则）。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy|Attack", meta = (ClampMin = "0.05"))
	float WindupTime = 1.0f;

	/** 收招时长（秒）：出手后的硬直窗口，玩家可惩罚 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy|Attack", meta = (ClampMin = "0.0"))
	float RecoverTime = 1.2f;

	/**
	 * 下一次前摇的攻击轻重（前摇开始时锁定到 CurrentAttackWeight）。
	 * 轻攻击：前摇只挂 State.EnemyWindup，换人弹刀触发 GA_Parry_L，命中为轻受击；
	 * 重攻击：前摇额外挂 State.EnemyWindup.Heavy，换人弹刀触发 GA_Parry_H，命中为重受击。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Enemy|Attack")
	EZCEnemyAttackWeight NextAttackWeight = EZCEnemyAttackWeight::Light;

	/** 是否每次前摇在轻/重攻击之间交替（测试用默认开启：第 1 次轻、第 2 次重…）；关闭时始终用 NextAttackWeight */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Enemy|Attack")
	bool bAlternateAttackWeight = true;

	/** 转向玩家的插值速度（前摇/接近时持续面向玩家） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy|Attack", meta = (ClampMin = "0.0"))
	float TurnInterpSpeed = 12.0f;

	// ---------------- 预警表现参数 ----------------
	/** 是否显示头顶预警标（关掉则只剩事件/日志） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Enemy|Warning")
	bool bShowWindupIndicator = true;

	/** 预警标高度（相对胶囊体中心，cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Enemy|Warning")
	float WindupIndicatorHeight = 115.0f;

	/** 预警标基础字号（世界尺寸，cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Enemy|Warning", meta = (ClampMin = "1.0"))
	float WindupIndicatorSize = 55.0f;

	/** 预警文本（默认引擎字体只支持 ASCII，用 ! 即可） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Enemy|Warning")
	FString WindupWarningText = TEXT("!");

	/** 显示/刷新/隐藏头顶预警标 */
	void ShowWindupIndicator();
	void UpdateWindupIndicator();
	void HideWindupIndicator();

	/** 当前攻击状态 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "ZC|Enemy|Attack")
	EZCEnemyAttackState AttackState = EZCEnemyAttackState::Idle;

	/** 当前状态剩余时间 */
	float StateTimer = 0.0f;

	/** 当前前摇锁定的攻击轻重（EnterWindup 时从 NextAttackWeight 取值） */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "ZC|Enemy|Attack")
	EZCEnemyAttackWeight CurrentAttackWeight = EZCEnemyAttackWeight::Light;

	/**
	 * 前摇起手时锁定的攻击目标：前摇期间持续面向它，接触点只对它做确认结算。
	 * 玩家在前摇期间仍可用闪避/招架/走位改变接触点的结果。
	 */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> LockedTarget;
};
