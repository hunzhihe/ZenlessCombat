// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GA_Anbi_NormalAttack.h"
#include "ZCCombatTypes.h"
#include "GA_Anbi_RushAttack.generated.h"

class UAnimMontage;

/**
 * GA_Anbi_RushAttack：Anbi 冲刺攻击 / 闪避反击（单段普攻类 GA）。
 *
 * 触发（左键由输入槽位决定）：
 *   - 闪避反击（槽位 DodgeCounter）：按下闪避键起手即无条件开启反击输入缓存窗口
 *     （Dodge.DodgeCounterInputWindow，默认 0.55s；无论是否挡下攻击 / 是否完美闪避都开窗）；
 *     窗口内按左键即可触发本 GA（成功激活后消耗窗口）；完美闪避命中时窗口按 1.2s 重开/延长。
 *     起手会立即无混出地停止仍在播放的闪避技能（清无敌/完美窗口/闪避蒙太奇），
 *     前冲位移完全由 AMT_RushAttack 根运动提供（混入时长 0，不被混合权重衰减）
 *   - 冲刺攻击（槽位 DashAttack）：角色处于奔跑状态（ASC 持有 State.Running，由动画实例在连续移动满阈值后挂上）
 *     时从非攻击状态按下的第一次攻击
 *
 * 默认蒙太奇：AMT_RushAttack（单条动画序列 3.367s；前 1.0s 为攻击片段，之后为收招，AttackPhaseEndTime=1.0 可调）。
 * 复用 UGA_Anbi_NormalAttack 的单段规则（攻击片段起止、缓存窗口比例、攻击倍率、移动输入忽略/取消收招、取消链）；
 * 区别仅在于段推进：
 *   - 攻击片段内缓存左键输入 → 攻击序列播完忽略收招，接普通普攻第 2 段（GA_Anbi_NormalAttack，索引 1 = L2）
 *   - 收招序列中按左键 → 同样忽略剩余收招，切回普通普攻第 2 段（L2）
 *   - 无后续输入 → 完整播完整个蒙太奇（攻击 + 收招）后结束
 *   - 移动输入：攻击片段期间完全忽略（不转向、不刹车、不提前结束）；收招阶段检测到移动输入才立即取消收招并结束
 * 配置来源：UZCCharacterDataAsset::RushAttack.RushSegment（以及 NormalAttack 的混合时长）。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_RushAttack : public UGA_Anbi_NormalAttack
{
	GENERATED_BODY()

public:
	UGA_Anbi_RushAttack();

	/** 应用角色数据资产的冲刺攻击配置（RushAttack.RushSegment + NormalAttack 混合时长） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/** 纯逻辑：解析出的输入槽位是否应进入冲刺攻击 / 闪避反击 GA */
	static bool IsRushAttackSlot(EZCAttackInputSlot Slot);

	/** 衔接后续普攻输入的起始段索引（1 = 普通普攻第 2 段 L2；攻击片段末尾与收招中按左键均切到此段） */
	static int32 GetFollowUpStartSegmentIndex() { return 1; }

	/**
	 * 冲刺攻击蒙太奇混入时长（秒）：默认 0（立即可完整提取根运动前冲），由 UZCCharacterDataAsset::RushAttack.BlendInTime 下发。
	 * 原因：RootMotionFromEverything 下蒙太奇混入期间根运动按混合权重（0→1）缩放，
	 * 而 AMT_RushAttack 约 90% 前冲位移集中在前 0.35s；若沿用普攻 0.3s 的段间混合，前冲距离会被削减一大截
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|RushAttack", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RushBlendInTime = 0.0f;

	/** 蒙太奇混入时长改用冲刺攻击独立配置（不吞掉前冲根运动） */
	virtual float GetMontageBlendInTime() const override { return RushBlendInTime; }

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	/** 攻击片段结束：移除 State.RushAttacking（之后收招阶段恢复响应移动输入），不因移动输入跳过收招 */
	virtual void HandleAttackPhaseEnded() override;

	/** 移动输入轮询：攻击片段内完全忽略；仅收招阶段检测到移动输入才立即取消收招并结束 */
	virtual void HandleMoveInputPoll() override;

	/** 攻击片段末尾有后续普攻输入 → 忽略收招，切回普通普攻第 2 段（L2） */
	virtual void AdvanceToNextSegment() override;

	/** 收招序列中按左键 → 忽略剩余收招，切回普通普攻第 2 段（L2） */
	virtual void RestartFromFirstSegment(float CurrentPosition) override;

private:
	/** 挂上/移除攻击期间“忽略移动输入”的松标签（State.RushAttacking） */
	void ApplyRushAttackTag(bool bEnable);

	/**
	 * 若闪避技能仍在激活（普通闪避起手窗口内 / 完美闪避后反击），立即以 0 混出停止它：
	 * 停闪避蒙太奇、清无敌与完美窗口、清计时器，避免闪避残余根运动叠加并污染 AMT_RushAttack 前冲
	 */
	void StopActiveDodgeAbility();

	/** 本次冲刺起点（仅用于日志输出实际根位移） */
	FVector RushStartLocation = FVector::ZeroVector;

	/** 是否已成功记录起点 */
	bool bHasRushStartLocation = false;

	/** 是否已挂上 State.RushAttacking */
	bool bRushTagApplied = false;
};
