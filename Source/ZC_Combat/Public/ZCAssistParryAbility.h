// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCAssistParryAbility.generated.h"

class UAnimMontage;
class UZCAbilitySystemComponent;
class UZCCharacterDataAsset;
struct FZCAssistParryConfig;

/**
 * 换人弹刀（极限支援）GA 基类：GA_Parry_L（敌轻攻击）/ GA_Parry_H（敌重攻击）。
 *
 * 触发：敌人攻击前摇期间（State.EnemyWindup）按下换人键（Q/E），被替换角色 A 播放退场蒙太奇，
 *       新上场角色 B 激活对应弹刀 GA（重攻击前摇含 State.EnemyWindup.Heavy → GA_Parry_H，否则 GA_Parry_L）。
 *
 * 表现与规则：
 *   - 播放对应弹刀蒙太奇（默认 AMT_Parry_L / AMT_Parry_H，独占槽位 bStopAllMontages=true），
 *     整个蒙太奇时长内 GA 持有 State.Attacking + State.AssistParrying（动作锁定，动画实例忽略移动转向/TurnBack）
 *   - 起手到 ParryWindow（默认 0.6s）内挂 loose 标签 State.Parrying + State.AssistParry：
 *       窗口内敌人攻击命中 → 伤害层归类为招架 → CombatComponent::NotifyAttackParried 清窗口、硬直敌人、
 *       打开支援追击窗口（1.5s 内左键释放支援突击）；GA 本体继续播完弹刀蒙太奇
 *       窗口结束未命中 → 仅移除两个窗口标签，蒙太奇继续播完
 *   - 受击/闪避/连携/支援突击/终结技/再次换人等通过 CancelAttackingAbilities 或 CancelAllAbilities
 *     取消 GA：EndAbility 停掉蒙太奇并清理窗口标签
 *
 * 配置来源：UZCCharacterDataAsset::AssistParry（FZCAssistParryConfig）。
 */
UCLASS(Abstract, BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCAssistParryAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCAssistParryAbility();

	/** 应用角色数据资产的换人弹刀配置（按 IsHeavyParry 选择对应蒙太奇） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/** 是否为重攻击弹刀（GA_Parry_H 返回 true；子类重写） */
	virtual bool IsHeavyParry() const PURE_VIRTUAL(UZCAssistParryAbility::IsHeavyParry, return false;);

	/** 当前弹刀 GA 的蒙太奇参数字段（供测试/调试读取） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry")
	TSoftObjectPtr<UAnimMontage> ParryMontage;

	/** 招架判定窗口（秒，从 GA 起手开始计） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.05"))
	float ParryWindow = 0.6f;

	/** 弹刀蒙太奇播放倍率 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float PlayRate = 1.0f;

	/** 蒙太奇混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.06f;

	/** 蒙太奇混出时间（秒；被取消/中断时停止蒙太奇用） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.2f;

	/** 蒙太奇缺失时的兜底时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.1"))
	float FallbackDuration = 3.0f;

protected:
	/** 把配置写入技能字段（构造时用默认配置，运行时用数据资产） */
	void ApplyConfig(const FZCAssistParryConfig& Config);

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

	/** 招架窗口到点：移除 State.Parrying + State.AssistParry（弹刀失败，GA 继续播完蒙太奇） */
	void ClearParryWindow();

	/** 弹刀蒙太奇播完：正常结束 GA */
	void FinishParryMontage();

	/** 停掉正在播的弹刀蒙太奇（OutBlendTime 秒混出） */
	void StopParryMontage(float OutBlendTime);

	/** 取所属角色的项目 ASC */
	UZCAbilitySystemComponent* GetOwnerZCASC() const;

private:
	/** 当前正在播的弹刀蒙太奇 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveParryMontage;

	/** 招架窗口计时 */
	FTimerHandle ParryWindowTimerHandle;

	/** 蒙太奇结束计时 */
	FTimerHandle ParryEndTimerHandle;
};
