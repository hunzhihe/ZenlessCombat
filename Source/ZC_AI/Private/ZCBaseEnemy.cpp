// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCBaseEnemy.h"

#include "AbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "ZCAttributeSet.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCombatComponent.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

AZCBaseEnemy::AZCBaseEnemy()
{
	PrimaryActorTick.bCanEverTick = true;

	// 敌人朝向由状态机控制，不跟随移动方向自动转身
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->MaxWalkSpeed = 300.0f;

	// 近战组件：与玩家共用同一套判定/伤害管线（命中玩家走正常受击流程）
	CombatComponent = CreateDefaultSubobject<UZCCombatComponent>(TEXT("CombatComponent"));
	CombatComponent->ForwardOffset = 20.0f;
	CombatComponent->AttackRange = 190.0f;
	CombatComponent->AttackRadius = 30.0f;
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
	ASC->SetNumericAttributeBase(UZCAttributeSet::GetAttackAttribute(), EnemyAttack);

	UE_LOG(LogZCAI, Log, TEXT("[敌人] %s 初始化完成：HP %.0f，攻击 %.0f，防御 %.0f"),
		*GetName(), EnemyMaxHealth, EnemyAttack, EnemyDefense);
}

void AZCBaseEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickAttackStateMachine(DeltaSeconds);
}

float AZCBaseEnemy::GetHealthPercent() const
{
	const float MaxHealth = GetMaxHealth();
	return MaxHealth > 0.0f ? GetHealth() / MaxHealth : 0.0f;
}

AActor* AZCBaseEnemy::FindPlayerPawn() const
{
	return UGameplayStatics::GetPlayerPawn(this, 0);
}

void AZCBaseEnemy::TickAttackStateMachine(float DeltaSeconds)
{
	UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent();

	// 已死亡：不再行动（如果还在前摇里要清掉预警标签）
	if (ASC && ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead))
	{
		if (AttackState != EZCEnemyAttackState::Idle)
		{
			CancelWindup(TEXT("已死亡"));
		}
		return;
	}

	// 受击硬直：打断前摇，硬直期间不推进任何阶段（弹刀/反击要能打断敌人出招）
	if (ASC && ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Hit))
	{
		if (AttackState == EZCEnemyAttackState::Windup)
		{
			CancelWindup(TEXT("受击硬直"));
		}
		return;
	}

	AActor* Player = FindPlayerPawn();
	if (!Player)
	{
		if (AttackState == EZCEnemyAttackState::Windup)
		{
			CancelWindup(TEXT("玩家不存在"));
		}
		return;
	}

	const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
	const float Distance2D = ToPlayer.Size2D();
	const FRotator DesiredRotation(0.0f, ToPlayer.Rotation().Yaw, 0.0f);

	switch (AttackState)
	{
	case EZCEnemyAttackState::Idle:
	{
		if (Distance2D <= AttackTriggerRange)
		{
			EnterWindup(Distance2D);
			break;
		}

		// 最简追击：直接加移动输入（走/跑由动画实例的根运动驱动），持续面向玩家
		if (Distance2D <= ChaseRange)
		{
			AddMovementInput(ToPlayer.GetSafeNormal2D(), 1.0f);
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), DesiredRotation, DeltaSeconds, TurnInterpSpeed));
		}
		break;
	}
	case EZCEnemyAttackState::Windup:
	{
		// 前摇期间持续转向玩家：预警方向可读，也保证判定朝向你
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), DesiredRotation, DeltaSeconds, TurnInterpSpeed));

		StateTimer -= DeltaSeconds;
		if (StateTimer <= 0.0f)
		{
			ExecuteAttack();
		}
		break;
	}
	case EZCEnemyAttackState::Recover:
	{
		StateTimer -= DeltaSeconds;
		if (StateTimer <= 0.0f)
		{
			AttackState = EZCEnemyAttackState::Idle;
			UE_LOG(LogZCAI, Log, TEXT("[敌人攻击] %s 收招结束，回到待机"), *GetName());
		}
		break;
	}
	}
}

void AZCBaseEnemy::EnterWindup(float DistanceToPlayer)
{
	AttackState = EZCEnemyAttackState::Windup;
	StateTimer = WindupTime;

	// 前摇标签：闪避/弹刀判定与后续 UI 预警都读它
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_EnemyWindup);
	}

	UE_LOG(LogZCAI, Log, TEXT("[敌人攻击] %s 前摇开始（预警 %.2fs，距离 %.0f cm）"),
		*GetName(), WindupTime, DistanceToPlayer);
}

void AZCBaseEnemy::ExecuteAttack()
{
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_EnemyWindup);
	}

	int32 HitCount = 0;
	if (CombatComponent)
	{
		// 单次扫掠：命中玩家后走 ApplyDamageToActor -> 玩家受击（扣血/硬直/击退）
		HitCount = CombatComponent->PerformMeleeAttack(1.0f);
	}

	UE_LOG(LogZCAI, Log, TEXT("[敌人攻击] %s 出手（前摇 %.2fs），命中 %d 个目标"),
		*GetName(), WindupTime, HitCount);

	EnterRecover();
}

void AZCBaseEnemy::CancelWindup(const TCHAR* Reason)
{
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_EnemyWindup);
	}

	AttackState = EZCEnemyAttackState::Idle;
	StateTimer = 0.0f;

	UE_LOG(LogZCAI, Log, TEXT("[敌人攻击] %s 前摇取消（%s）"), *GetName(), Reason);
}

void AZCBaseEnemy::EnterRecover()
{
	AttackState = EZCEnemyAttackState::Recover;
	StateTimer = RecoverTime;
}
