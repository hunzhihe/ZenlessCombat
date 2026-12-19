// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCChainAttackAbility.generated.h"

class UAnimSequenceBase;
class UAnimMontage;
class UZCCharacterDataAsset;
struct FZCChainAttackConfig;

/**
 * 连携技（阶段四：重击失衡敌人 → QTE 窗口 → 按攻击键释放）。
 *
 * 参考 ZZZ / 知乎《绝区零》拆解：
 *   - 触发：重击命中"失衡中"的敌人 → 攻击方打开 State.ChainAttackWindow（QTE 窗口）；
 *     窗口内按攻击键（输入槽位 ChainAttack 最高优先）激活本技能
 *   - 表现：Slot 动态蒙太奇播放 SK_Anbi03_Anbi_ChainAttack_00_SwitchIn_Attack（1.60s，
 *     根运动前冲 +336cm，由 RootMotionFromEverything 自动提取到胶囊）
 *   - 规则：伤害高（重击 ×2.5）、失衡效率一般（×1.0）；整段无敌（State.Invincible）；
 *     对触发窗口的失衡目标结算一次锁定重击（不依赖几何扫掠）
 *   - 奖励：喧响值 +300（大幅积攒），支援点数 +1（上限 6）
 *   - 限制：每次失衡可触发次数由目标 MaxChainAttacksPerStagger 控制（普通 1 / 精英 2 / 首领 3）；
 *     连携释放期间持有 State.ChainAttacking：闪避、弹刀、连招均被阻挡（锁定动作，不可取消）
 *
 * 阶段五换人时：只需把"对锁定目标结算"换成"切换队友入场 + 交给新角色释放"，
 * 窗口/次数/资源规则全部复用本套逻辑。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCChainAttackAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCChainAttackAbility();

	/** 应用角色数据资产中的连携技配置段（动画、数值、时序、混合） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

protected:
	/** 把一份连携技配置写入技能字段（构造时用默认配置，运行时用数据资产） */
	void ApplyConfig(const FZCChainAttackConfig& Config);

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

	/** 命中时刻：对锁定的失衡目标结算一次重击（跳过几何扫掠） */
	void ApplyChainHit();

	/** 连携动画播完：正常结束技能恢复操作 */
	void FinishChainAttack();

	/** 清理无敌标签（幂等） */
	void ClearInvincible();

	/** 停掉连携动画（技能被取消/结束时） */
	void StopChainMontage();

	// ---------------- 配置 ----------------
	/** 连携技动画（默认 SK_Anbi03_Anbi_ChainAttack_00_SwitchIn_Attack：入场前冲攻击 1.60s） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|ChainAttack")
	TSoftObjectPtr<UAnimSequenceBase> ChainAttackAnimation;

	/** 连携伤害倍率（重击：威力强，默认 2.5） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0.0"))
	float ChainDamageMultiplier = 2.5f;

	/** 连携失衡倍率（威力强但失衡效率一般，默认 1.0） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0.0"))
	float ChainDazeMultiplier = 1.0f;

	/** 命中延迟（秒）：动画中段对锁定目标结算一次重击 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0.0"))
	float HitDelay = 0.38f;

	/** 无敌持续时间（秒；默认覆盖整段动画 1.6s） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0.0"))
	float IFrameDuration = 1.6f;

	/** 缺少动画时的兜底时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0.1"))
	float FallbackDuration = 1.0f;

	/** 连携奖励：喧响值（大幅积攒，参考文章核心循环） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0.0"))
	float ChainDecibelGain = 300.0f;

	/** 连携奖励：支援点数（+1；上限由属性集 MaxSupportPoints 裁剪） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0.0"))
	float ChainSupportPointGain = 1.0f;

	/** 动画混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.08f;

	/** 动画混出时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|ChainAttack", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.2f;

private:
	/** 当前正在播的连携动态蒙太奇 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveChainMontage;

	/** 本次连携锁定的目标（触发 QTE 窗口的失衡敌人） */
	TWeakObjectPtr<AActor> ChainTarget;

	FTimerHandle ChainEndTimerHandle;
	FTimerHandle ChainHitTimerHandle;
	FTimerHandle InvincibleTimerHandle;

	/** 是否已挂上无敌标签（避免重复加/重复删） */
	bool bInvincibleApplied = false;
};
