// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCDodgeAbility.generated.h"

class UAnimSequenceBase;
class UAnimMontage;
class UZCCharacterDataAsset;
struct FZCDodgeAbilityConfig;

/**
 * 闪避技能（阶段三 T2）。
 *
 * 流程：
 *   1. CommitAbility（受 State.Dead / State.Hit 阻挡）
 *   2. 取消当前攻击技能（ASC->CancelAttackingAbilities，连招蒙太奇/收招一并收掉）
 *   3. 选动画：
 *        - 有移动输入 → Evade_Front：角色先转向输入方向，根运动前冲（+594cm）
 *        - 无移动输入 → Evade_Back：保持朝向，根运动后撤（-378cm）
 *      通过 Slot 动态蒙太奇播在 DefaultSlot；RootMotionFromEverything 把根运动提取到胶囊
 *   4. 无敌帧：起手立刻挂 State.Invincible（伤害结算层直接丢弃伤害），IFrameDuration 后移除；
 *      技能结束/被取消时兜底清理，保证不会残留无敌
 *   5. 有效位移段结束后（FrontDodgeDuration / BackDodgeDuration）主动停蒙太奇并 EndAbility，
 *      动画后面的长收招尾不占用操作
 *
 * 授予期间自带 State.Dodging（ActivationOwnedTags），动画实例据此暂停朝向跟随与 TurnBack 判定。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCDodgeAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCDodgeAbility();

	/** 应用角色数据资产中的闪避配置段（动画、时序、混合） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/**
	 * 闪避反击起手时由 UGA_Anbi_RushAttack 调用：立即无混出地停止闪避（停闪避蒙太奇、清无敌/完美窗口/计时），
	 * 避免闪避的残余根运动与闪避动画和冲刺攻击蒙太奇叠加（闪避反击的前冲位移由 AMT_RushAttack 根运动完整提供）。
	 */
	void StopForDodgeCounter();

protected:
	/** 把一份闪避配置写入技能字段（构造时用默认配置，运行时用数据资产） */
	void ApplyConfig(const FZCDodgeAbilityConfig& Config);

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

	/** 闪避时长到点：结束技能（停蒙太奇 + 清理标签） */
	void FinishDodge();

	/** 移除无敌标签（幂等） */
	void ClearInvincible();

	/** 移除完美闪避窗口标签（幂等） */
	void ClearPerfectWindow();

	// ---------------- 配置 ----------------
	/** 无移动输入时播放的后闪动画（默认 SK_Anbi05_Anbi_Evade_Back） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Dodge")
	TSoftObjectPtr<UAnimSequenceBase> BackEvadeAnimation;

	/** 有移动输入时播放的前冲闪避动画（默认 SK_Anbi05_Anbi_Evade_Front） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Dodge")
	TSoftObjectPtr<UAnimSequenceBase> FrontEvadeAnimation;

	/** 前闪持续时长（秒）：位移集中在前 0.9s，之后是长收招尾 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Dodge", meta = (ClampMin = "0.05"))
	float FrontDodgeDuration = 0.4f;

	/** 后闪持续时长（秒）：位移集中在 0.6s 内 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Dodge", meta = (ClampMin = "0.05"))
	float BackDodgeDuration = 0.55f;

	/** 无敌帧时长（秒）：起手开始计时，覆盖位移前半段 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Dodge", meta = (ClampMin = "0.0"))
	float IFrameDuration = 0.35f;

	/**
	 * 完美闪避窗口（秒）：从起手开始计。窗口内被敌人攻击命中（伤害被无敌帧挡下）
	 * 判定为完美闪避：OnPerfectDodge 广播 + 开启闪避反击窗口（State.DodgeCounterWindow）。
	 * 应 <= IFrameDuration；默认 0.30，比无敌帧略短一点留出误差空间。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Dodge", meta = (ClampMin = "0.0"))
	float PerfectDodgeWindow = 0.30f;

	/**
	 * 闪避反击输入缓存窗口（秒，从按下闪避起手开始计）：
	 * 按下闪避键即无条件开启（无论是否挡下攻击 / 是否完美闪避），窗口内按左键打出 GA_Anbi_RushAttack；
	 * 完美闪避命中时按 Combat.DodgeCounterWindowDuration（默认 1.2s）重开/延长
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Dodge", meta = (ClampMin = "0.0"))
	float DodgeCounterInputWindow = 0.55f;

	/**
	 * 敌人攻击前摇（预警，State.EnemyWindup）期间按下闪避键是否直接算闪避成功（默认开启）：
	 * 起手时给所有处于前摇的攻击者登记本次闪避，接触点确认时按完美闪避结算（即使无敌帧已过）
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Dodge")
	bool bGuaranteeDodgeDuringEnemyWindup = true;

	/** 闪避动画混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Dodge", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.05f;

	/** 闪避动画混出时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Dodge", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.18f;

private:
	/** 技能结束/取消时把闪避蒙太奇停掉（OutBlendTime=0 立即停，用于闪避反击接管） */
	void StopDodgeMontage(float OutBlendTime);

	/** 当前正在播的闪避动态蒙太奇（结束时要精确停它） */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveDodgeMontage;

	FTimerHandle DodgeEndTimerHandle;
	FTimerHandle InvincibleTimerHandle;
	FTimerHandle PerfectWindowTimerHandle;

	/** 是否已挂上无敌标签（避免重复加/重复删） */
	bool bInvincibleApplied = false;

	/** 是否已挂上完美闪避窗口标签 */
	bool bPerfectWindowApplied = false;

	/** 下次 EndAbility 停闪避蒙太奇时不混出（StopForDodgeCounter 接管时置位） */
	bool bZeroBlendOutOnEnd = false;
};
