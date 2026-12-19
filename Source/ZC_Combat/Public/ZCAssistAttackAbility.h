// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCAssistAttackAbility.generated.h"

class UAnimSequenceBase;
class UAnimMontage;
class UZCCharacterDataAsset;
struct FZCAssistAttackConfig;

/**
 * 支援突击（阶段五：换人弹刀成功 → 支援追击窗口 → 左键释放）。
 *
 * 参考 ZZZ「极限支援 → 支援突击」：
 *   - 触发：换人弹刀成功时 CombatComponent 打开 State.AssistFollowUpWindow（默认 1.5s）；
 *     窗口内按左键由槽位 AssistFollowUp 激活本技能（优先级仅次于连携 QTE）
 *   - 表现：SK_Anbi08_Anbi_SwitchIn_Attack_Ex（2.90s；整段偏长，默认只锁 ActiveDuration=1.8s 后混出）
 *   - 数值：高威力、高失衡、重击（Damage ×2.4、Daze ×2.8、bHeavyAttack=true）
 *   - 限制：长前后摇锁定动作 —— OwnedTag State.AssistAttacking；
 *     闪避 / 弹刀 / 连招 / 特殊技 / 连携 / 换人均被它阻挡（不可闪避/换人取消）；
 *     受击仍可被打断（AssetTags 含 State.Attacking，受击的 CancelAttackingAbilities 能取消它）；
 *     终结技可取消它（终极技起手 CancelAttackingAbilities 会收掉本技能）
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCAssistAttackAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCAssistAttackAbility();

	/** 应用角色数据资产中的支援突击配置段（动画、倍率、时序、混合） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

protected:
	/** 把一份支援突击配置写入技能字段（构造时用默认配置，运行时用数据资产） */
	void ApplyConfig(const FZCAssistAttackConfig& Config);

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

	/** 命中时刻：身前近战判定（高倍率、高失衡、重击） */
	void ApplyAssistHit();

	/** 有效时长到点：正常结束技能恢复操作 */
	void FinishAssistAttack();

	/** 停掉支援突击动画（技能被取消/结束时） */
	void StopAssistMontage();

	// ---------------- 配置 ----------------
	/** 支援突击动画（默认 SK_Anbi08_Anbi_SwitchIn_Attack_Ex，2.90s） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|AssistAttack")
	TSoftObjectPtr<UAnimSequenceBase> AssistAttackAnimation;

	/** 伤害倍率（高威力） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|AssistAttack", meta = (ClampMin = "0.0"))
	float DamageMultiplier = 2.4f;

	/** 失衡倍率（高失衡） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|AssistAttack", meta = (ClampMin = "0.0"))
	float DazeMultiplier = 2.8f;

	/** 命中延迟（秒）：动画中段做一次近战判定 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|AssistAttack", meta = (ClampMin = "0.0"))
	float HitDelay = 0.6f;

	/**
	 * 有效动作时长（秒）：大于 0 时取 min(动画长度, 本值)，到点混出恢复操作；
	 * ≤ 0 表示按动画完整长度结算（较长前后摇）。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|AssistAttack", meta = (ClampMin = "0.0"))
	float ActiveDuration = 1.8f;

	/** 缺少动画时的兜底持续时长（秒；与 SwitchIn_Attack_Ex 实际长度 2.90s 对齐） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|AssistAttack", meta = (ClampMin = "0.1"))
	float FallbackDuration = 2.9f;

	/** 动画混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|AssistAttack", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.08f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|AssistAttack", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.2f;

	/** 是否按重击结算（命中失衡敌人可开连携窗口） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|AssistAttack")
	bool bHeavyAttack = true;

private:
	/** 当前正在播的支援突击动态蒙太奇 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveAssistMontage;

	/** 本次实际使用的伤害/失衡倍率与重击标记（起手固化） */
	float ActiveDamageMultiplier = 2.4f;
	float ActiveDazeMultiplier = 2.8f;
	bool bActiveHeavyAttack = true;

	FTimerHandle HitTimerHandle;
	FTimerHandle EndTimerHandle;
};
