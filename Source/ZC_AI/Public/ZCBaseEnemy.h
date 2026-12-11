// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCBaseCharacter.h"
#include "ZCBaseEnemy.generated.h"

/**
 * 敌人基类（阶段一版）。
 *
 * 目前只承担"可被攻击的目标"职责：独立的 ASC/属性集已经由基类提供，
 * 这里主要做两件事：
 *   1. 覆写初始属性（血量更高、带一点防御，便于观察伤害数值变化）
 *   2. 关掉"朝移动方向旋转"，为阶段六的 AI 转向预留控制权
 *
 * 阶段六会在此基础上加入：意志/失衡值、霸体、AI 控制器、攻击模式数据。
 */
UCLASS()
class ZC_AI_API AZCBaseEnemy : public AZCBaseCharacter
{
	GENERATED_BODY()

public:
	AZCBaseEnemy();

	virtual void BeginPlay() override;

	/** 当前血量的百分比，UI 与调试用 */
	UFUNCTION(BlueprintPure, Category = "ZC|Enemy")
	float GetHealthPercent() const;

protected:
	/** 初始生命上限 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy", meta = (ClampMin = "1.0"))
	float EnemyMaxHealth = 200.0f;

	/** 初始防御力：受击时按"攻击 - 防御"结算，防御越高单次伤害越小 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Enemy", meta = (ClampMin = "0.0"))
	float EnemyDefense = 4.0f;
};
