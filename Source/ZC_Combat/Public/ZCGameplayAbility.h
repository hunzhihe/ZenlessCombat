// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "ZCGameplayAbility.generated.h"

class UZCCombatComponent;

/**
 * 项目所有技能（普攻、特殊技、闪避、弹刀…）的共同基类。
 *
 * 阶段一只统一了实例化策略与常用访问器；
 * 后续阶段会在这里加入：
 *   - 技能输入 Tag（与 Enhanced Input 绑定）
 *   - 取消窗口（Cancel Window）判定
 *   - 统一的 Montage 播放入口与结束回调
 *
 * 注意（文档 9.2）：不要把连招树、攻击判定写进技能里。
 * 技能只负责"何时开始/结束"，具体规则交给 Combo / Combat 组件。
 */
UCLASS(Abstract)
class ZC_COMBAT_API UZCGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UZCGameplayAbility();

	/** 取当前技能的角色 Avatar（非角色时为 nullptr） */
	UFUNCTION(BlueprintPure, Category = "ZC|Ability")
	ACharacter* GetAvatarCharacter() const;

	/** 取 Avatar 上的战斗组件，攻击类技能统一通过它做判定与结算 */
	UFUNCTION(BlueprintPure, Category = "ZC|Ability")
	UZCCombatComponent* GetAvatarCombatComponent() const;
};
