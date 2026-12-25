// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCHitReactionAbility.generated.h"

class UAnimMontage;
class UZCCharacterDataAsset;

/** 受击动作类型：重/轻 × 背后/正面（对应四个受击 GA） */
UENUM(BlueprintType)
enum class EZCHitReactionKind : uint8
{
	/** 重击受击 · 背后挨打（角色向前扑/踉跄，蒙太奇 AMT_Hit_H_Back，根位移 +201cm） */
	HeavyBack		UMETA(DisplayName = "重受击·背后"),
	/** 重击受击 · 正面挨打（角色向后仰退，蒙太奇 AMT_Hit_H_Front，根位移 -203cm） */
	HeavyFront		UMETA(DisplayName = "重受击·正面"),
	/** 轻击受击 · 背后挨打（蒙太奇 AMT_Hit_L_Back，根位移 +104cm） */
	LightBack		UMETA(DisplayName = "轻受击·背后"),
	/** 轻击受击 · 正面挨打（蒙太奇 AMT_Hit_L_Front，根位移 -104cm） */
	LightFront		UMETA(DisplayName = "轻受击·正面"),
};

/**
 * 受击动作 GA 基类（Anbi 四个受击 GA 的共同父类）。
 *
 * 规则：
 *   - 由受击方 HandleHitReceived 按「重/轻 + 背后/正面」选择并激活对应子类：
 *       重/轻：DamageInfo.bHeavyAttack（重击 → H，否则 L）
 *       背/正：HitDirection（攻击者→受击者的击退方向）与受击者朝向点积 > 0 → 背后受击（Back），否则 Front
 *   - 激活成功：挂 OwnedTag State.Hit（受击硬直，GA 存续期间一直持有）、取消其他全部技能、
 *     以独占方式（bStopAllMontages）播放受击蒙太奇（混入默认 0，完整保留蒙太奇自带根位移），
 *     蒙太奇整段播完（时长 / PlayRate）后 EndAbility 自动移除 State.Hit
 *   - 受击期间再次被命中：外部先取消全部技能（取消旧受击 GA）再按新方向/轻重激活，刷新受击动作
 *   - 无敌（State.Invincible：完美技能 / 终结技 / 闪避无敌帧 / 强化特殊技 / 连携）与死亡（State.Dead）时
 *     受击 GA 被 BlockedTags 阻挡，不会被打断；伤害结算层也会在无敌时直接丢弃伤害
 *
 * 配置：UZCCharacterDataAsset::HitReaction 的四个蒙太奇 + 倍率 / 混合；子类只提供默认蒙太奇与类型。
 */
UCLASS(Abstract, BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCHitReactionAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCHitReactionAbility();

	/** 应用角色数据资产的受击配置（按自身 GetHitReactionKind 取对应蒙太奇 + 参数） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/** 本 GA 的受击类型（四个子类分别实现） */
	virtual EZCHitReactionKind GetHitReactionKind() const
		PURE_VIRTUAL(UZCHitReactionAbility::GetHitReactionKind, return EZCHitReactionKind::LightFront;);

	/**
	 * 纯逻辑：伤害是否来自背后。
	 * HitDirection 为攻击者 → 受击者的水平方向（击退方向），Facing 为受击者正前方：
	 * 二者同向（点积 > 0）表示力从背后推来（背后受击）；反向/垂直/零向量按正面受击处理。
	 */
	static bool IsHitFromBack(const FVector& HitDirection, const FVector& Facing);

	/** 纯逻辑：按重/轻 + 背/正 选择受击 GA 类（H/L × Back/Front 四个子类） */
	static TSubclassOf<UZCHitReactionAbility> SelectHitReactionAbilityClass(bool bHeavyHit, bool bFromBack);

	/** 受击蒙太奇（子类构造设默认 AMT_Hit_*；数据资产可覆盖） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|HitReaction")
	TSoftObjectPtr<UAnimMontage> HitMontage;

	/** 受击蒙太奇播放倍率（默认 1.0） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|HitReaction", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float PlayRate = 1.0f;

	/** 蒙太奇混入时长（秒；默认 0，避免混入权重衰减蒙太奇自带的受击位移） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|HitReaction", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.0f;

	/** 蒙太奇混出时长（秒；被取消/兜底停止时用） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|HitReaction", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.10f;

	/** 蒙太奇缺失时的兜底硬直时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|HitReaction", meta = (ClampMin = "0.05"))
	float FallbackDuration = 0.5f;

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

	/** 受击蒙太奇整段播完：结束受击 GA（自动移除 State.Hit） */
	void FinishHitReaction();

private:
	/** 停掉当前受击蒙太奇（OutBlendTime=0 立即停止） */
	void StopActiveMontage(float OutBlendTime);

	/** 当前正在播放的受击蒙太奇 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;

	FTimerHandle EndTimerHandle;

	/** 本次受击持续时长（秒，用于日志） */
	float ActiveDuration = 0.0f;
};
