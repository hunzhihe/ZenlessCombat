// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ZCComboRuntime.h"
#include "ZCComboTypes.h"
#include "ZCComboComponent.generated.h"

class UZCCombatComponent;
class UZCComboDataAsset;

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
UCLASS(ClassGroup = (ZC), meta = (BlueprintSpawnableComponent))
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

	// ---------------- 事件 ----------------
	UPROPERTY(BlueprintAssignable, Category = "ZC|Combo")
	FZCComboSegmentStartedSignature OnSegmentStarted;

	UPROPERTY(BlueprintAssignable, Category = "ZC|Combo")
	FZCComboHitSignature OnSegmentHit;

	UPROPERTY(BlueprintAssignable, Category = "ZC|Combo")
	FZCComboEndedSignature OnComboEnded;

	// ---------------- 配置 ----------------
	/** 连招配置；为空时回退到内置五段默认配置 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Combo")
	TObjectPtr<UZCComboDataAsset> ComboData;

	/** 是否打印连招推进日志（调试用） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Combo")
	bool bLogComboState = false;

protected:
	/** 取同 Actor 上的战斗组件（缓存） */
	UZCCombatComponent* GetCombatComponent();

	/** 解析最终使用的段配置：优先资产，其次内置默认 */
	TArray<FZCComboSegment> ResolveSegments() const;

	/** 结束收尾：关 Tick、清委托广播 */
	void FinishCombo(bool bBroadcast);

	/** 纯逻辑状态机 */
	FZCComboRuntime Runtime;

	/** 战斗组件缓存 */
	UPROPERTY(Transient)
	TObjectPtr<UZCCombatComponent> CachedCombatComponent;
};
