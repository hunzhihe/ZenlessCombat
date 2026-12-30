// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCAssistParryAbility.h"
#include "GA_Parry_H.generated.h"

/**
 * GA_Parry_H：换人弹刀 · 敌人重攻击（A 原地退场，B 在 A 正后方、敌人重击判定最远处弹刀）。
 *
 * 表现时序（参考需求）：
 *   1. 触发（敌人重攻击前摇期间按换人键）：
 *        A 原地播放退场蒙太奇；B 被摆到 A 正后方、沿敌人前向的攻击判定最远处（最远 = ForwardOffset + 重击判定范围）；
 *        B 播放 AMT_Parry_Start 但只取开头姿势（定格在 0 秒，蒙太奇不走时），挂 State.Parrying + State.AssistParry 招架窗口
 *   2. 敌人的攻击判定到达（前摇结束命中 B → 归类为招架 → OnParrySuccess 回调）：
 *        切到 AMT_Parry_H 并定格在攻击序列第 1 秒（HeavyResumeTime=1.0）的姿势，
 *        维持 HeavyFreezeDuration（1 秒）；这 1 秒内 B 沿远离攻击者方向被击退 HeavyKnockbackDistance（200cm），
 *        期间挂 loose State.AssistParryKnockback：移动/闪避/攻击/分支技/终结技/换人全部输入无效
 *   3. 定格 1 秒结束：
 *        移除 State.AssistParryKnockback，从第 1 秒恢复播放 AMT_Parry_H 到结束，
 *        重新打开支援追击窗口（完整时长 1.5s）；此后窗口内按左键（IsAssistFollowUp 槽位）→ 触发 GA_Anbi_RushAttack
 *        （在此之前输入攻击键无效：CanTriggerFollowUpAttack() 返回 false，输入层直接吞掉）
 *   4. 全程无输入：AMT_Parry_H 正常播完（4.9s 剩余段）后结束
 *   5. 等待超时（敌人前摇被取消等异常）：警告并从 0 秒正常播放 AMT_Parry_H（不击退、不开窗）
 *
 * 默认蒙太奇：AMT_Parry_H（4.90s，第 1 段攻击序列 0~2.9s + 收招 2.0s）；等待姿势 AMT_Parry_Start。
 * 规则与配置见 UZCAssistParryAbility / UZCCharacterDataAsset::AssistParry。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Parry_H : public UZCAssistParryAbility
{
	GENERATED_BODY()

public:
	UGA_Parry_H();

	virtual bool IsHeavyParry() const override { return true; }

	/** 仅定格/击退 1 秒结束、进入正常播放后才允许按攻击键触发追击（GA_RushAttack）；此前输入无效 */
	virtual bool CanTriggerFollowUpAttack() const override { return bFollowUpAllowed; }

	/** 是否正处于定格/击退阶段（相机据此在击退期间逐渐向角色缩进） */
	virtual bool IsParryKnockbackActive() const override { return bKnockbackActive; }

	/** 定格/击退阶段进度（0→1，按 HeavyFreezeDuration 计算；供相机缩进进度使用） */
	virtual float GetParryKnockbackProgress() const override;

protected:
	/** 起手：AMT_Parry_Start 开头姿势定格等待敌人攻击判定到达（不播走时），并布置等待超时兜底 */
	virtual void BeginParrySequence() override;

	/** 弹刀成功（敌人攻击判定到达）：切 AMT_Parry_H 定格在第 1 秒姿势 1 秒 + 击退 200cm + 全输入锁 */
	virtual void OnParrySuccess(AActor* Attacker) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	/** 等待敌人攻击判定到达超时兜底：从 0 秒正常播放 AMT_Parry_H */
	void HandleWaitTimeout();

	/** 定格/击退期间每帧推进：按 ComputeKnockbackDistance 推进 200cm，到点进入 FinishKnockback */
	void TickKnockback();

	/** 定格/击退 1 秒结束：停击退、移除输入锁、恢复播放 AMT_Parry_H、重开追击窗口、设剩余播放结束计时 */
	void FinishKnockback();

	/** 移除重击弹刀输入锁标签 State.AssistParryKnockback（幂等） */
	void RemoveKnockbackLock();

private:
	/** 是否处于定格/击退阶段（1 秒内） */
	bool bKnockbackActive = false;

	/** 是否已进入可追击阶段（定格/击退结束、恢复播放后为 true） */
	bool bFollowUpAllowed = false;

	/** 击退开始的世界时间（秒） */
	float KnockbackStartTime = 0.0f;

	/** 击退起点位置 */
	FVector KnockbackStartLocation = FVector::ZeroVector;

	/** 击退方向（水平单位向量，远离攻击者） */
	FVector KnockbackDirection = FVector::ForwardVector;

	/** 击退推进计时器（0.01s 周期） */
	FTimerHandle KnockbackTickTimerHandle;
};
