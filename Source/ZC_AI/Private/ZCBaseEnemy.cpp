// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCBaseEnemy.h"

#include "AbilitySystemComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/TextRenderComponent.h"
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
	CombatComponent->bCanBeStaggered = true;
	// 敌人不触发连携 QTE / 支援追击、命中也不积攒玩家资源（资源归属玩家侧）
	CombatComponent->bCanTriggerChainAttack = false;
	CombatComponent->bCanTriggerAssistFollowUp = false;
	CombatComponent->bGainResourcesOnHit = false;

	// 攻击预警标：默认隐藏，前摇时显示（见 ShowWindupIndicator）
	WindupIndicator = CreateDefaultSubobject<UTextRenderComponent>(TEXT("WindupIndicator"));
	WindupIndicator->SetupAttachment(RootComponent);
	WindupIndicator->SetRelativeLocation(FVector(0.0f, 0.0f, WindupIndicatorHeight));
	WindupIndicator->SetHorizontalAlignment(EHTA_Center);
	WindupIndicator->SetVerticalAlignment(EVRTA_TextCenter);
	WindupIndicator->SetTextRenderColor(FColor::Yellow);
	WindupIndicator->SetWorldSize(WindupIndicatorSize);
	WindupIndicator->SetCastShadow(false);
	WindupIndicator->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WindupIndicator->SetVisibility(false);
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
	ASC->SetNumericAttributeBase(UZCAttributeSet::GetMaxDazeAttribute(), EnemyMaxDaze);
	ASC->SetNumericAttributeBase(UZCAttributeSet::GetDazeAttribute(), 0.0f);

	UE_LOG(LogZCAI, Log, TEXT("[敌人] %s 初始化完成：HP %.0f，攻击 %.0f，防御 %.0f，失衡阈值 %.0f"),
		*GetName(), EnemyMaxHealth, EnemyAttack, EnemyDefense, EnemyMaxDaze);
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

	// 失衡：打断/暂停一切攻击行动（由自身 CombatComponent 计时恢复并清零失衡值）
	if (ASC && ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Staggered))
	{
		if (AttackState == EZCEnemyAttackState::Windup)
		{
			CancelWindup(TEXT("失衡硬直"));
		}
		else if (AttackState != EZCEnemyAttackState::Idle)
		{
			AttackState = EZCEnemyAttackState::Idle;
			StateTimer = 0.0f;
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
			EnterWindup(Player, Distance2D);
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
		// 玩家换人（阶段五）：锁定目标跟随当前上场角色，换人弹刀（极限支援）才能由新角色招架
		if (Player != LockedTarget.Get())
		{
			LockedTarget = Player;
		}

		// 前摇期间持续面向锁定目标：预警方向可读，也保证接触瞬间判定朝向你
		const FVector ToLocked = (LockedTarget.IsValid() ? LockedTarget->GetActorLocation() : Player->GetActorLocation()) - GetActorLocation();
		const FRotator LockedRotation(0.0f, ToLocked.Rotation().Yaw, 0.0f);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), LockedRotation, DeltaSeconds, TurnInterpSpeed));

		UpdateWindupIndicator();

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

void AZCBaseEnemy::EnterWindup(AActor* Target, float DistanceToPlayer)
{
	AttackState = EZCEnemyAttackState::Windup;
	StateTimer = WindupTime;

	// 起手锁目标：前摇开始就锁定攻击对象，接触点只对它确认结算
	LockedTarget = Target;

	// 攻击轻重：本次前摇锁定；按配置交替下一次（默认轻→重→轻…，便于验证 GA_Parry_L 与 GA_Parry_H）
	CurrentAttackWeight = NextAttackWeight;
	if (bAlternateAttackWeight)
	{
		NextAttackWeight = (NextAttackWeight == EZCEnemyAttackWeight::Heavy)
			? EZCEnemyAttackWeight::Light : EZCEnemyAttackWeight::Heavy;
	}
	const bool bHeavyWindup = IsCurrentAttackHeavy();

	// 重攻击判定范围放大（方便测试）：轻攻击用 CombatComponent 默认范围（190 / 30），重攻击切换到 HeavyAttackRange / HeavyAttackRadius
	if (CombatComponent)
	{
		CombatComponent->bUseHeavyAttackRange = bHeavyWindup;
	}

	// 前摇标签：闪避/弹刀判定与后续 UI 预警都读它；重攻击额外挂 State.EnemyWindup.Heavy 供换人弹刀选 GA_Parry_H
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_EnemyWindup);
		if (bHeavyWindup)
		{
			ASC->AddLooseGameplayTag(ZCGameplayTags::State_EnemyWindup_Heavy);
		}
	}

	// 新一轮前摇：清掉上一轮可能残留的"前摇闪避登记"（目标在本次前摇期间按闪避才会重新登记）
	if (CombatComponent)
	{
		CombatComponent->ClearWindupDodgeRegistration();
	}

	// 预警表现：头顶标 + 事件（供 UI / 表现层订阅）
	ShowWindupIndicator();
	OnAttackWindupStarted.Broadcast(WindupTime);

	UE_LOG(LogZCAI, Log, TEXT("[敌人攻击] %s 前摇开始（%s攻击，预警 %.2fs，距离 %.0f cm，锁定目标=%s，判定范围 %.0f/半径 %.0f）"),
		*GetName(), bHeavyWindup ? TEXT("重") : TEXT("轻"), WindupTime, DistanceToPlayer,
		Target ? *Target->GetName() : TEXT("无"),
		CombatComponent ? CombatComponent->GetCurrentAttackRange() : 0.0f,
		CombatComponent ? CombatComponent->GetCurrentAttackRadius() : 0.0f);
}

void AZCBaseEnemy::ExecuteAttack()
{
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_EnemyWindup);
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_EnemyWindup_Heavy);
	}

	HideWindupIndicator();
	OnAttackWindupEnded.Broadcast();

	// 接触点确认：只对前摇起手锁定的目标结算。
	// 顺序：目标有效 → 几何（不在扫掠范围 → 走位闪开落空）→ 防御归类（招架 / 无敌帧）→ 命中结算。
	AActor* Target = LockedTarget.Get();
	EZCMeleeContactResult Result = EZCMeleeContactResult::Miss;
	if (Target && IsValid(Target) && CombatComponent)
	{
		Result = CombatComponent->ResolveMeleeContact(Target, 1.0f, AttackDazeMultiplier, IsCurrentAttackHeavy());
		// 本次前摇的闪避登记已在接触点确认中消费，这里兜底清理（目标无效等未走确认的路径）
		CombatComponent->ClearWindupDodgeRegistration();
	}

	const TCHAR* ResultName = TEXT("落空");
	switch (Result)
	{
	case EZCMeleeContactResult::Hit:			ResultName = TEXT("命中"); break;
	case EZCMeleeContactResult::Parried:		ResultName = TEXT("被招架（弹刀）"); break;
	case EZCMeleeContactResult::Dodged:			ResultName = TEXT("闪避成功（无敌帧 / 前摇闪避）"); break;
	case EZCMeleeContactResult::IgnoredDead:	ResultName = TEXT("目标已死亡（忽略）"); break;
	default:									ResultName = TEXT("落空（目标无效/已脱离判定）"); break;
	}

	UE_LOG(LogZCAI, Log, TEXT("[敌人攻击] %s 接触点确认（%s攻击）：目标=%s 结果=%s"),
		*GetName(), IsCurrentAttackHeavy() ? TEXT("重") : TEXT("轻"),
		Target ? *Target->GetName() : TEXT("无"), ResultName);

	OnAttackResolved.Broadcast(Result, Target);

	LockedTarget = nullptr;
	EnterRecover();
}

void AZCBaseEnemy::CancelWindup(const TCHAR* Reason)
{
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_EnemyWindup);
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_EnemyWindup_Heavy);
	}
	if (CombatComponent)
	{
		CombatComponent->ClearWindupDodgeRegistration();
	}

	HideWindupIndicator();
	OnAttackWindupEnded.Broadcast();

	AttackState = EZCEnemyAttackState::Idle;
	StateTimer = 0.0f;
	LockedTarget = nullptr;

	UE_LOG(LogZCAI, Log, TEXT("[敌人攻击] %s 前摇取消（%s）"), *GetName(), Reason);
}

void AZCBaseEnemy::EnterRecover()
{
	AttackState = EZCEnemyAttackState::Recover;
	StateTimer = RecoverTime;
}

// ---------------------------------------------------------------------------
// 攻击预警表现（T1B 最简版：头顶 "!" 标，面向相机，黄 -> 红，越大越急）
// ---------------------------------------------------------------------------

void AZCBaseEnemy::ShowWindupIndicator()
{
	if (!bShowWindupIndicator || !WindupIndicator)
	{
		return;
	}

	WindupIndicator->SetText(FText::FromString(WindupWarningText));
	WindupIndicator->SetRelativeLocation(FVector(0.0f, 0.0f, WindupIndicatorHeight));
	WindupIndicator->SetVisibility(true);
	UpdateWindupIndicator();
}

void AZCBaseEnemy::UpdateWindupIndicator()
{
	if (!WindupIndicator || !WindupIndicator->IsVisible())
	{
		return;
	}

	// 前摇进度 0~1（StateTimer 从 WindupTime 递减到 0）
	const float Alpha = FMath::Clamp(1.0f - StateTimer / FMath::Max(WindupTime, 0.05f), 0.0f, 1.0f);

	// 尺寸：随前摇推进放大（0.8 -> 1.25 倍）并轻微脉动
	const float Pulse = 0.88f + 0.12f * FMath::Sin(Alpha * PI * 6.0f);
	WindupIndicator->SetWorldSize(WindupIndicatorSize * (0.8f + 0.45f * Alpha) * Pulse);

	// 颜色：黄 (255,220,0) -> 红 (255,20,0)，越接近出手越红
	const FColor Color(
		255,
		static_cast<uint8>(FMath::Clamp(220.0f - 200.0f * Alpha, 20.0f, 255.0f)),
		0);
	WindupIndicator->SetTextRenderColor(Color);

	// 面向相机：从任意方向都能读到
	if (const APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector IndicatorLocation = WindupIndicator->GetComponentLocation();
		WindupIndicator->SetWorldRotation((CameraManager->GetCameraLocation() - IndicatorLocation).Rotation());
	}
}

void AZCBaseEnemy::HideWindupIndicator()
{
	if (WindupIndicator)
	{
		WindupIndicator->SetVisibility(false);
	}
}
