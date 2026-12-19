// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "ZCAbilitySystemComponent.generated.h"

class UZCCharacterDataAsset;

/**
 * 项目专用 ASC。
 *
 * 目前只做两件事，后续阶段按需扩展：
 *   1. 统一授予技能的入口（避免各角色自己写重复逻辑）
 *   2. 修正单机场景下的网络复制设置
 *
 * 未来会加入：技能与输入 Tag 的绑定表、技能冷却/资源查询缓存、
 * 以及连携技的排队激活接口。
 */
UCLASS()
class ZC_COMBAT_API UZCAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UZCAbilitySystemComponent();

	/** 授予单个技能，已授予则忽略 */
	void GrantAbility(TSubclassOf<UGameplayAbility> AbilityClass);

	/** 批量授予技能（角色初始化时调用） */
	void GrantAbilities(const TArray<TSubclassOf<UGameplayAbility>>& AbilityClasses);

	/** 按技能类激活，返回是否成功激活（阶段一无输入资产时由代码直接调用） */
	bool TryActivateAbilityByClassSafe(TSubclassOf<UGameplayAbility> AbilityClass);

	/**
	 * 取消所有拥有指定标签的技能。
	 * 取消会走各技能的 EndAbility（例如连招技能的 EndAbility 会 CancelCombo 并停蒙太奇/收招）。
	 */
	void CancelAbilitiesByTag(const FGameplayTag& Tag);

	/**
	 * 取消当前所有"攻击中"的技能（匹配 AssetTags 里的 State.Attacking）。
	 * 受击打断、闪避取消攻击、弹刀起手等统一走这里，避免各处重复拼 TagContainer。
	 * 注意：GAS 的 CancelAbilities 只认 AssetTags，技能若想被这里取消，
	 * 必须把 State.Attacking 也加入自己的 AssetTags（不能只挂 ActivationOwnedTags）。
	 * @param IgnoreAbility 排除某个技能（特殊技自身 AssetTags 也含 State.Attacking，起手取消连招时传自己避免自取消）
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Ability")
	void CancelAttackingAbilities(UGameplayAbility* IgnoreAbility = nullptr);

	/**
	 * 把角色数据资产下发给所有已授予的技能实例：
	 * 逐个调用 UZCGameplayAbility::ApplyCharacterData，由各技能读取自己的动画/时序/数值配置段。
	 * 只改 InstancedPerActor 实例，不动技能类 CDO（避免污染其他角色）。
	 */
	void ApplyCharacterDataToAbilities(const UZCCharacterDataAsset& Data);
};
