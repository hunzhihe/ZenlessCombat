// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "ZCBaseCharacter.generated.h"

class UZCAbilitySystemComponent;
class UZCAttributeSet;
class UGameplayAbility;

/**
 * 所有可战斗角色（玩家角色、敌人、Boss）的共同基类。
 *
 * 持有自己的 ASC 与 AttributeSet —— 文档要求每个角色拥有独立 ASC，
 * 这样三人小队切换时 HP、技能冷却、Buff 天然互不干扰。
 *
 * 初始化时机：PostInitializeComponents。
 * 单机场景下 OwnerActor 与 AvatarActor 都是角色自身，不需要等 PlayerState。
 */
UCLASS()
class ZC_CHARACTERS_API AZCBaseCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AZCBaseCharacter();

	// ---------------- IAbilitySystemInterface ----------------
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	// ---------------- 生命周期 ----------------
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

	/** 尝试把兜底的 UAnimInstance 升级为项目动画蓝图（失败保持兜底，不阻塞逻辑） */
	void TryUpgradeAnimBlueprint();

	/** 取强类型的 ASC */
	UFUNCTION(BlueprintCallable, Category = "ZC|Ability")
	UZCAbilitySystemComponent* GetZCAbilitySystemComponent() const { return AbilitySystemComponent; }

	/** 取属性集 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Ability")
	UZCAttributeSet* GetZCAttributeSet() const { return AttributeSet; }

	/** 当前生命值（无属性集时返回 0） */
	UFUNCTION(BlueprintPure, Category = "ZC|Attributes")
	float GetHealth() const;

	/** 生命上限 */
	UFUNCTION(BlueprintPure, Category = "ZC|Attributes")
	float GetMaxHealth() const;

	/** 攻击力 */
	UFUNCTION(BlueprintPure, Category = "ZC|Attributes")
	float GetAttack() const;

	/** 防御力 */
	UFUNCTION(BlueprintPure, Category = "ZC|Attributes")
	float GetDefense() const;

	/** 是否已死亡 */
	UFUNCTION(BlueprintPure, Category = "ZC|Combat")
	bool IsDead() const;

protected:
	/** 初始化 ASC 的 ActorInfo 并授予默认技能（幂等） */
	void InitializeAbilitySystem();

	/** GAS 组件，子对象形式创建，生命周期随角色 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Ability")
	TObjectPtr<UZCAbilitySystemComponent> AbilitySystemComponent;

	/** 属性集，必须与 ASC 配对存在 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Ability")
	TObjectPtr<UZCAttributeSet> AttributeSet;

	/** 角色出生时授予的技能列表 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Ability")
	TArray<TSubclassOf<UGameplayAbility>> DefaultAbilities;

	/** 是否已完成 GAS 初始化，避免重复 InitAbilityActorInfo / 重复授予技能 */
	UPROPERTY(Transient)
	bool bAbilitySystemInitialized = false;
};
