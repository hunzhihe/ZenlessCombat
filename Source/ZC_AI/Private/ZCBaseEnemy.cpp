// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCBaseEnemy.h"

#include "AbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ZCAttributeSet.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCLogChannels.h"

AZCBaseEnemy::AZCBaseEnemy()
{
	// 敌人朝向由 AI 控制，不跟随移动方向自动转身
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->MaxWalkSpeed = 300.0f;
}

void AZCBaseEnemy::BeginPlay()
{
	Super::BeginPlay();

	// 用属性基值覆盖默认值：走 ASC 而不是直接改字段，保证后续 GE 结算基于正确的 BaseValue
	UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent();
	if (!ASC)
	{
		return;
	}

	ASC->SetNumericAttributeBase(UZCAttributeSet::GetMaxHealthAttribute(), EnemyMaxHealth);
	ASC->SetNumericAttributeBase(UZCAttributeSet::GetHealthAttribute(), EnemyMaxHealth);
	ASC->SetNumericAttributeBase(UZCAttributeSet::GetDefenseAttribute(), EnemyDefense);

	UE_LOG(LogZCAI, Log, TEXT("[敌人] %s 初始化完成：HP %.0f，防御 %.0f"),
		*GetName(), EnemyMaxHealth, EnemyDefense);
}

float AZCBaseEnemy::GetHealthPercent() const
{
	const float MaxHealth = GetMaxHealth();
	return MaxHealth > 0.0f ? GetHealth() / MaxHealth : 0.0f;
}
