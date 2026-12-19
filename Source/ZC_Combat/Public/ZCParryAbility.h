// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCParryAbility.generated.h"

class UAnimSequenceBase;
class UAnimMontage;
class UZCCharacterDataAsset;
struct FZCParryAbilityConfig;

/**
 * 弹刀/招架技能（阶段三 T4-lite：单角色原地招架，不含换人）。
 *
 * 流程：
 *   1. CommitAbility（死亡 / 受击硬直 / 闪避中不可招架）
 *   2. 取消当前攻击技能（ASC->CancelAttackingAbilities，连招蒙太奇/收招一并收掉）
 *   3. 进入招架窗口 ParryWindow 秒：
 *        - 持 State.Parrying（ActivationOwnedTags）
 *        - Slot 播 ParryWindowAnimation（默认 SK_Anbi05_Anbi_ParryStart_01，举刀戒备并保持）
 *   4. 敌人攻击命中（ApplyDamageToActor）发现目标带 State.Parrying：
 *        伤害直接丢弃 → 受击方 CombatComponent::NotifyAttackParried
 *        → 先调本技能 PlayParrySuccessAnimation() 播弹刀成功动作（默认 Parry_L_00，前冲反击斩）
 *        → 再 CancelAbilitiesByTag(Ability.Parry) 消耗窗口（EndAbility 只停窗口姿态，不停成功动作）
 *        → 攻击者硬直 → 广播 OnParrySuccess
 *   5. 窗口到点无人打中：EndAbility 停掉窗口姿态（混出回 Idle），日志"未命中"
 *
 * 后续换人弹刀：把"打开窗口"的时机从 Q/E 按键改到换人切入瞬间即可，判定逻辑复用。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCParryAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCParryAbility();

	/** 应用角色数据资产中的弹刀配置段（动画、时序、混合） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/**
	 * 弹刀成功时由受击方 CombatComponent 在取消本技能前调用：
	 * 在 Slot 播一次弹刀成功动作（带根运动，RootMotionFromEverything 自动提取）。
	 */
	void PlayParrySuccessAnimation();

protected:
	/** 把一份弹刀配置写入技能字段（构造时用默认配置，运行时用数据资产） */
	void ApplyConfig(const FZCParryAbilityConfig& Config);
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

	/** 招架窗口计时到点：失败（窗口内未弹到）正常结束 */
	void FinishParryWindow();

	/** 停掉招架窗口姿态（只停窗口蒙太奇，不动弹刀成功动作） */
	void StopWindowMontage();

	/** 在 DefaultSlot 播一次序列（动态蒙太奇），返回创建的蒙太奇用于后续停止 */
	UAnimMontage* PlaySlotSequence(UAnimSequenceBase* Sequence, float InBlendIn, float InBlendOut) const;

	// ---------------- 配置 ----------------
	/** 招架窗口时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Parry", meta = (ClampMin = "0.05"))
	float ParryWindow = 0.30f;

	/** 招架姿态动画（默认 SK_Anbi05_Anbi_ParryStart_01：举刀戒备并保持） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Parry")
	TSoftObjectPtr<UAnimSequenceBase> ParryWindowAnimation;

	/** 弹刀成功动作（默认 SK_Anbi05_Anbi_Parry_L_00_Attack_Normal_01：前冲弹刀反击斩） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Parry")
	TSoftObjectPtr<UAnimSequenceBase> ParrySuccessAnimation;

	/** 动画混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Parry", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.05f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Parry", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.15f;

private:
	FTimerHandle ParryEndTimerHandle;

	/** 当前招架窗口姿态蒙太奇（EndAbility 时停它） */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveWindowMontage;
};
