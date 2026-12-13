// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ZCCombatTypes.h"
#include "ZCCombatComponent.generated.h"

class UZCAbilitySystemComponent;
class UZCMeleeTraceComponent;
class UZCAttributeSet;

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
UCLASS(ClassGroup = (ZC), meta = (BlueprintSpawnableComponent))
class ZC_COMBAT_API UZCCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UZCCombatComponent();

	virtual void BeginPlay() override;

	/**
	 * 执行一次近战攻击判定并结算伤害。
	 * @param DamageMultiplier 本次攻击的倍率（阶段一为 1，后续接连招倍率表）
	 * @return 命中并完成结算的目标数量
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	int32 PerformMeleeAttack(float DamageMultiplier = 1.0f);

	/** 对单个目标结算一次伤害，返回是否成功（目标没有 ASC 时失败） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	bool ApplyDamageToActor(AActor* TargetActor, const FZCDamageInfo& DamageInfo);

	// ---------------- 持续判定（逐帧武器轨迹） ----------------

	/**
	 * 开启一次持续判定窗口：清空命中缓存，并把"上一采样点"设为当前武器位置。
	 * 之后每帧调用 TickMeleeTrace，即可得到连续的扫掠轨迹，
	 * 避免"一次扫掠"在快速挥刀时漏掉细长/高速目标。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Combat")
	void BeginMeleeTrace(float DamageMultiplier = 1.0f);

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

	/**
	 * 攻防公式：max(1, 攻击 - 防御)。
	 * 保底 1 点，避免高防目标完全免疫导致战斗无法推进；
	 * 后续会改为按伤害类型分表 + 抗性系数。
	 */
	static float ComputeDamage(float Attack, float Defense);

	// ---------- 可调参数 ----------
	/** 攻击判定向前偏移，避免从角色胶囊体中心起算导致贴身目标漏判 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|Attack", meta = (ClampMin = "0.0"))
	float ForwardOffset = 40.0f;

	/** 攻击距离（球形扫描的长度） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|Attack", meta = (ClampMin = "0.0"))
	float AttackRange = 200.0f;

	/** 球形扫描半径 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|Attack", meta = (ClampMin = "1.0"))
	float AttackRadius = 80.0f;

	/**
	 * 武器 Socket / 骨骼名（逐帧判定时用它取采样点）。
	 * 默认 Anbi 的武器骨骼 Anbi_Weapon_02；找不到时退回"角色位置 + 前方偏移"。
	 * 换角色时同步改成对应骨骼名即可，判定代码不用动。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|Attack")
	FName WeaponSocketName = TEXT("Anbi_Weapon_02");

	/** 是否绘制逐帧扫掠轨迹（仅非 Shipping；用来确认刀真的在走轨迹） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|Attack")
	bool bDrawWeaponTrail = true;

protected:
	/** 命中判定组件（独立出来便于阶段二替换为武器轨迹） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Combat")
	TObjectPtr<UZCMeleeTraceComponent> MeleeTrace;

	/** 对本帧收集到的目标批量结算，返回成功数 */
	int32 ApplyDamageToTargets(const TArray<AActor*>& Targets, float DamageMultiplier);

	/** 计算当前武器采样点（Socket 优先，退化到前方偏移点） */
	FVector ComputeTracePoint() const;

	/** 骨骼网格上是否存在配置的武器 Socket（决定用增量扫掠还是全长度扫掠） */
	bool HasUsableWeaponSocket() const;

#if !UE_BUILD_SHIPPING
	/** 临时诊断：打印候选骨骼的世界坐标 */
	void LogTraceBonePositions(const TCHAR* Stage) const;
#endif

	/** 持续判定是否激活 */
	bool bMeleeTraceActive = false;

	/** 上一帧的采样点 */
	FVector LastTracePoint = FVector::ZeroVector;

	/** 本次持续判定的伤害倍率 */
	float CurrentTraceMultiplier = 1.0f;

	/** 本次判定窗口内的采样帧数（用于日志核对轨迹是否真的在动） */
	int32 TraceSampleCount = 0;

	/** 判定窗口第一帧的采样点，用于计算本次挥刀走了多远 */
	FVector TraceFirstPoint = FVector::ZeroVector;

	/** 是否已就"找不到武器骨骼"告警过（避免每帧刷屏） */
	bool bWarnedMissingWeaponSocket = false;

	/** 自身 ASC 缓存 */
	UPROPERTY(Transient)
	TObjectPtr<UZCAbilitySystemComponent> CachedASC;

	/** 自身属性集缓存 */
	UPROPERTY(Transient)
	TObjectPtr<UZCAttributeSet> CachedAttributeSet;

	/** 从 Owner 上解析并缓存 ASC 与属性集 */
	void CacheAbilitySystem();
};
