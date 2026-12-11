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

protected:
	/** 命中判定组件（独立出来便于阶段二替换为武器轨迹） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Combat")
	TObjectPtr<UZCMeleeTraceComponent> MeleeTrace;

	/** 自身 ASC 缓存 */
	UPROPERTY(Transient)
	TObjectPtr<UZCAbilitySystemComponent> CachedASC;

	/** 自身属性集缓存 */
	UPROPERTY(Transient)
	TObjectPtr<UZCAttributeSet> CachedAttributeSet;

	/** 从 Owner 上解析并缓存 ASC 与属性集 */
	void CacheAbilitySystem();
};
