// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "ZCAnimInstance.generated.h"

class UZCComboComponent;

/**
 * 项目动画实例基类。
 *
 * 存在的意义有两个：
 *   1. 给动画蓝图一个"本工程的父类"。工程里现有的 ABP 父类是
 *      /Script/zzz.ZzzAnimInstance（来自另一个工程的外来模块），本工程加载不到，
 *      把它重定向到本类即可恢复。
 *   2. 让 AnimBP 能直接读到连招状态（当前段、窗口是否打开），
 *      从而在动画图里做分段混合、上半身叠加等。
 *
 * 注意：蒙太奇能否显示取决于 AnimGraph 里有没有 Slot 节点（默认槽位 DefaultSlot）。
 * 本类不生成动画图，图仍然由动画蓝图负责。
 */
UCLASS()
class ZC_ANIMATION_API UZCAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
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
};
