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
 *   - 闪避反击（槽位 DodgeCounter）：完美闪避后闪避反击窗口内按左键（消耗窗口）
 *   - 冲刺攻击（槽位 DashAttack）：角色处于奔跑状态（ASC 持有 State.Running，由动画实例在连续移动满阈值后挂上）
 *     时从非攻击状态按下的第一次攻击
 *
 * 默认蒙太奇：AMT_RushAttack（单条动画序列 3.367s；前 1.0s 为攻击片段，之后为收招，AttackPhaseEndTime=1.0 可调）。
 * 复用 UGA_Anbi_NormalAttack 的单段规则（攻击片段起止、缓存窗口比例、攻击倍率、移动输入忽略/取消收招、取消链）；
 * 区别仅在于段推进：
 *   - 攻击片段内缓存左键输入 → 攻击序列播完忽略收招，接普通普攻第 2 段（GA_Anbi_NormalAttack，索引 1 = L2）
 *   - 收招序列中按左键 → 同样忽略剩余收招，切回普通普攻第 2 段（L2）
 *   - 无后续输入 → 完整播完整个蒙太奇（攻击 + 收招）后结束
 *   - 移动输入 → 攻击片段末尾跳过收招结束；收招中检测到则立即取消收招结束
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
	 * 冲刺期间是否忽略其他 Pawn 的胶囊碰撞（默认开启）：
	 * 蒙太奇自身带根运动前冲（AMT_RushAttack 约 535cm），但敌人会贴身追击；
	 * 两个胶囊在约 84cm 处相互阻挡时根运动位移会被完全挡住、看起来像原地攻击。
	 * 开启后仅对"移动碰撞"忽略其他 Pawn（不影响攻击扫掠判定），结束技能时恢复
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|RushAttack")
	bool bIgnorePawnCollisionDuringRush = true;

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

	/** 攻击片段末尾有后续普攻输入 → 忽略收招，切回普通普攻第 2 段（L2） */
	virtual void AdvanceToNextSegment() override;

	/** 收招序列中按左键 → 忽略剩余收招，切回普通普攻第 2 段（L2） */
	virtual void RestartFromFirstSegment(float CurrentPosition) override;

private:
	/** 开启/恢复：忽略其他 Pawn 的移动碰撞 */
	void ApplyPawnCollisionIgnore(bool bIgnore);

	/** 已忽略移动碰撞的 Pawn 列表（结束技能时逐个恢复） */
	TArray<TWeakObjectPtr<AActor>> IgnoredPawnActors;

	/** 是否已开启忽略 Pawn 碰撞 */
	bool bPawnIgnoreApplied = false;
};
