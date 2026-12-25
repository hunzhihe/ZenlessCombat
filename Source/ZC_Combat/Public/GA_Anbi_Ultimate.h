// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "GA_Anbi_Ultimate.generated.h"

class UAnimMontage;
class UZCCharacterDataAsset;
struct FZCUltimateConfig;

/**
 * GA_Anbi_Ultimate：Anbi 终结技（R 键触发，队伍共享喧嚣值结算）。
 *
 * 规则：
 *   - 资源门槛：队伍共享喧嚣值（当前上场角色 ASC 属性 Decibel，换人时由 TeamSubsystem 搬运）达到上限
 *     （CombatComponent::IsUltimateReady，默认 3000）才可释放；释放即清空全部喧嚣值
 *   - 可随时触发、可打断其他所有状态：ActivationBlockedTags 只拦截 死亡 / 已在终结技中；
 *     受击硬直（State.Hit）、闪避、招架、连招、连携、特殊技、分支技、L3/L4 变招、支援突击等状态均可直接释放：
 *     起手 `CancelAllAbilities(this)` 取消所有其他技能 + 清理受击硬直/连携与支援窗口/旧连招状态，
 *     并 `StopAllMontages` 打断受击反应等残留动作
 *   - 整段无敌：取消完其他技能后再挂 State.Invincible（避免被取消的闪避技能在 EndAbility 时误清），技能结束移除
 *   - 锁定动作：OwnedTag State.Ultimating（其他技能的 BlockedTags 含它；动画实例据此暂停朝向跟随/TurnBack）
 *   - 表现：播放蒙太奇 AMT_UltimateAttack（默认含攻击序列 2.9s + 收招序列 2.0s，总 4.9s）
 *   - 数值：命中时刻（HitDelay，默认 1.4s）在身前做一次近战扫掠，重击结算（命中失衡敌人可开连携窗口）
 *
 * 不把 State.Attacking 写入 AssetTags：起手时不会因 CancelAttackingAbilities 误取消自身；
 * 打断其余动作改由 CancelAllAbilities + State.Ultimating 实现。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_Ultimate : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_Anbi_Ultimate();

	/** 喧嚣值未满 / 已死亡 / 已在终结技中 时不允许激活 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** 应用角色数据资产中的终结技配置段（蒙太奇、倍率、时序、无敌/重击开关） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/** 纯逻辑：终结技释放条件（未死亡、未在终结技中即允许触发，不受其他动作/受击状态限制） */
	static bool CanTriggerIgnoreOtherStates(bool bIsDead, bool bAlreadyUltimating);

protected:
	/** 把一份终结技配置写入技能字段（构造时用默认配置，运行时用数据资产） */
	void ApplyConfig(const FZCUltimateConfig& Config);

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

	/** 命中时刻：身前近战扫掠（高倍率、高失衡、重击） */
	void ApplyUltimateHit();

	/** 整段动画播完：正常结束技能恢复操作 */
	void FinishUltimate();

	/** 清理无敌标签（幂等） */
	void ClearInvincible();

	/** 停掉终结技蒙太奇（技能被取消/结束时） */
	void StopUltimateMontage();

	// ---------------- 配置 ----------------
public:
	/** 终结技蒙太奇（默认 AMT_UltimateAttack：攻击序列 2.9s + 收招序列 2.0s） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Ultimate")
	TSoftObjectPtr<UAnimMontage> UltimateMontage;

	/** 伤害倍率 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Ultimate", meta = (ClampMin = "0.0"))
	float UltimateDamageMultiplier = 6.0f;

	/** 失衡倍率（Impact × 本值） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Ultimate", meta = (ClampMin = "0.0"))
	float UltimateDazeMultiplier = 3.0f;

	/** 命中延迟（秒）：动画中段做一次近战判定 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Ultimate", meta = (ClampMin = "0.0"))
	float HitDelay = 1.4f;

	/** 缺少蒙太奇时的兜底持续时长（秒；AMT_UltimateAttack 实际总长 4.9s） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Ultimate", meta = (ClampMin = "0.1"))
	float FallbackDuration = 4.9f;

	/** 蒙太奇混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Ultimate", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.1f;

	/** 蒙太奇混出时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Ultimate", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.25f;

	/** 整段无敌：取消完其他技能后挂 State.Invincible，结束移除 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Ultimate")
	bool bInvincibleDuringUltimate = true;

	/** 是否按重击结算（命中失衡敌人可开连携窗口） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Ultimate")
	bool bHeavyAttack = true;

private:
	/** 本次播放的终结技蒙太奇（用于结束/取消时停掉） */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveUltimateMontage;

	/** 是否已挂上无敌标签（避免重复加/重复删） */
	bool bInvincibleApplied = false;

	FTimerHandle HitTimerHandle;
	FTimerHandle EndTimerHandle;
};
