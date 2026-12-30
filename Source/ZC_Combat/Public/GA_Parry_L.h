// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCAssistParryAbility.h"
#include "GA_Parry_L.generated.h"

/**
 * GA_Parry_L：换人弹刀 · 敌人轻攻击。
 *
 * 表现时序（与 GA_Parry_H 类似的等待姿势 → 接触后播放）：
 *   1. 触发（敌人轻攻击前摇期间按换人键）：
 *        A 播放退场蒙太奇（带根运动位移）；
 *        B 被摆到 A 正后方、沿敌人前向的轻攻击判定最远处（ForwardOffset + 当前攻击范围）；
 *        B 播放 AMT_Parry_Start 但只取开头姿势（定格在 0 秒，蒙太奇不走时），挂 State.Parrying + State.AssistParry 招架窗口
 *   2. 敌人的攻击判定到达（前摇结束命中 B → 归类为招架 → OnParrySuccess 回调）：
 *        切到 AMT_Parry_L，从蒙太奇中的动画通知"招架支援弹刀瞬间"（PlayMontageNotify）时刻作为起播点正常播放，
 *        轻击无击退/定格，从该时刻一路播完；
 *        相机同样以 OnParrySuccess（HasParrySucceeded）为触发时机：0.12s 自然过渡到瞬间视角并开始规律震动
 *   3. 之后的追击窗口设置不变（NotifyAttackParried 开 1.5s 窗口；窗口内左键 → GA_Anbi_RushAttack）
 *   4. 等待超时（敌人前摇被取消等异常）：警告并从 0 秒正常播放 AMT_Parry_L（不触发瞬间视角/震动）
 *
 * 默认蒙太奇：AMT_Parry_L（约 2.97s）；等待姿势 AMT_Parry_Start。
 * 规则与配置见 UZCAssistParryAbility / UZCCharacterDataAsset::AssistParry。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Parry_L : public UZCAssistParryAbility
{
	GENERATED_BODY()

public:
	UGA_Parry_L();

	virtual bool IsHeavyParry() const override { return false; }

protected:
	/** 起手：AMT_Parry_Start 开头姿势定格等待敌人攻击判定到达，并启动等待超时兜底 */
	virtual void BeginParrySequence() override;

	/** 弹刀成功（敌人攻击判定到达）：从 AMT_Parry_L 的"招架支援弹刀瞬间"通知时刻开始正常播放 */
	virtual void OnParrySuccess(AActor* Attacker) override;

	/** 等待敌人攻击判定到达超时兜底：从 0 秒正常播放 AMT_Parry_L */
	void HandleWaitTimeout();

private:
	/** 是否已开始播放 AMT_Parry_L（防止重复触发） */
	bool bLightParryStarted = false;
};
