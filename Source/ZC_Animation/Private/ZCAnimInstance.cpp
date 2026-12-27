// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCAnimInstance.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "ZCComboComponent.h"
#include "ZCGameplayTags.h"

void UZCAnimInstance::QueueInheritedLocomotionState(bool bWasRunning)
{
	bHasPendingInheritedLocomotion = true;
	bPendingInheritedRunning = bWasRunning;
	PendingInheritedExpireTimer = FMath::Max(InheritedLocomotionWindow, 0.0f);

	// 清掉上一轮残留的动作状态（起步/刹车/折返/输入宽限），等真正开始移动时再按继承档位应用
	bIsMoving = false;
	bIsRunning = false;
	bShouldRun = false;
	bPlayWalkStart = false;
	WalkStartTimer = 0.0f;
	bPlayRunEnd = false;
	RunEndTimer = 0.0f;
	bPlayTurnBack = false;
	TurnBackTimer = 0.0f;
	TurnBackCooldownTimer = 0.0f;
	InputReleaseTimer = InputReleaseGrace;
	LastInputDirection = FVector::ZeroVector;
	bWasMovingLastFrame = false;
	MoveHoldTime = 0.0f;
}

void UZCAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	CachedCharacter = Cast<ACharacter>(TryGetPawnOwner());
}

void UZCAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	if (!CachedCharacter.IsValid())
	{
		CachedCharacter = Cast<ACharacter>(TryGetPawnOwner());
		if (!CachedCharacter.IsValid())
		{
			return;
		}
	}

	ACharacter* Character = CachedCharacter.Get();
	const FVector Velocity = Character->GetVelocity();
	Speed = Velocity.Size2D();

	const UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement();
	bIsInAir = MoveComp ? MoveComp->IsFalling() : false;

	UAbilitySystemComponent* ASC = nullptr;
	if (const IAbilitySystemInterface* ASI = Cast<IAbilitySystemInterface>(Character))
	{
		ASC = ASI->GetAbilitySystemComponent();
	}

	// 冲刺攻击/闪避反击攻击片段期间（State.RushAttacking 由 GA_Anbi_RushAttack 挂载与移除）
	// 与受击硬直期间（State.Hit 由受击 GA ActivationOwnedTags 持有）：
	// 完全忽略移动输入——不跟随输入转向、不推进走/跑、不触发 TurnBack/刹车；
	// 位移与动作交给蒙太奇自身根运动（AMT_RushAttack / AMT_Hit_*），标签移除后才重新响应移动输入
	if (ASC && (ASC->HasMatchingGameplayTag(ZCGameplayTags::State_RushAttacking)
		|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Hit)))
	{
		bIsMoving = false;
		bIsRunning = false;
		bShouldRun = false;
		bPlayWalkStart = false;
		bPlayRunEnd = false;
		bPlayTurnBack = false;
		MoveHoldTime = 0.0f;
		// 关键：受击/冲刺攻击结束瞬间不能把宽限计时器清 0 —— 否则即使没有移动输入，
		// 下一帧也会满足 InputReleaseTimer(0) < InputReleaseGrace(0.12) 被判为“刚松手仍在宽限”，
		// bIsMoving 假真 0.12s 并触发 Walk_Start 起步动画（表现为受击结束又弹一小段动作才回 Idle）。
		// 直接置为宽限值：移除标签后无输入立即 bIsMoving=false；有输入则 bHasInputNow 会把它清零并正常起步。
		InputReleaseTimer = InputReleaseGrace;
		LastInputDirection = FVector::ZeroVector;
		bWasMovingLastFrame = false;
		bHasPendingInheritedLocomotion = false;
		if (ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Running))
		{
			ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Running);
		}
		return;
	}

	// 闪避中 / 连携技 / 特殊技 / 终结技释放中（State.Dodging / ChainAttacking / SpecialAttacking / Ultimating
	// 由对应技能 ActivationOwnedTags 持有）：位移/朝向交给动作自身的根运动，
	// 这里不再跟随输入转朝向，也不触发 TurnBack
	bool bIsActionLocked = false;
	if (ASC)
	{
		bIsActionLocked = ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dodging)
			|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_ChainAttacking)
			|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_SpecialAttacking)
			|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Ultimating)
			|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_AssistAttacking)
			|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_AssistParrying)
			|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Hit);
	}

	// 移动判定 = 移动意图（输入方向）。
	// RootMotionFromEverything 下 Idle 的根运动（位移 0）也会接管 CMC，输入推不动角色，
	// 看速度永远起不了步；松手后动画仍会推进，看速度也停不下来。
	const FVector MoveInput = Character->GetLastMovementInputVector();
	const bool bHasInputNow = !MoveInput.IsNearlyZero(0.1f);

	// 换键空档（松开 D 到按下 A 之间可能有一两帧输入为 0，或 D+A 同时按瞬间向量抵消）
	// 不立刻判停：给 InputReleaseGrace 秒宽限，避免把 MoveHoldTime/bShouldRun/
	// LastInputDirection 清空，导致反方向按不出 TurnBack
	if (bHasInputNow)
	{
		InputReleaseTimer = 0.0f;
	}
	else
	{
		InputReleaseTimer += DeltaSeconds;
	}
	bIsMoving = InputReleaseTimer < InputReleaseGrace;

	// 换人继承移动档位：新角色在窗口内真正开始移动的那一刻应用旧角色的 walk/run 档位
	if (bHasPendingInheritedLocomotion)
	{
		PendingInheritedExpireTimer -= DeltaSeconds;
		if (bIsMoving)
		{
			bShouldRun = bPendingInheritedRunning;
			MoveHoldTime = bPendingInheritedRunning ? FMath::Max(WalkToRunDelay, 0.0f) : 0.0f;
			bHasPendingInheritedLocomotion = false;
			UE_LOG(LogTemp, Log, TEXT("[Locomotion] 换人继承移动档位：%s"),
				bPendingInheritedRunning ? TEXT("奔跑档（直接起跑）") : TEXT("行走档（正常 Walk 起步）"));
		}
		else if (PendingInheritedExpireTimer <= 0.0f)
		{
			bHasPendingInheritedLocomotion = false;
		}
	}

	// 记下本轮移动了多久：下面停下时 MoveHoldTime 会被清零
	const float MoveTimeThisRound = MoveHoldTime;

	// 走 → 跑节奏：连续移动满 WalkToRunDelay 秒才切奔跑；停下立即清零
	if (bIsMoving)
	{
		MoveHoldTime += DeltaSeconds;
		if (!bShouldRun && MoveHoldTime >= WalkToRunDelay)
		{
			bShouldRun = true;
			UE_LOG(LogTemp, Log, TEXT("[Locomotion] 持续移动 %.2fs，切换为奔跑"), MoveHoldTime);
		}
	}
	else
	{
		MoveHoldTime = 0.0f;
		bShouldRun = false;
	}
	bIsRunning = bShouldRun;

	// State.Running：把"奔跑档"写到 ASC 的泛用状态标签，供输入层判定冲刺攻击（Run 状态下第一次攻击）
	if (ASC)
	{
		const bool bHasRunningTag = ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Running);
		if (bShouldRun && !bHasRunningTag)
		{
			ASC->AddLooseGameplayTag(ZCGameplayTags::State_Running);
		}
		else if (!bShouldRun && bHasRunningTag)
		{
			ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Running);
		}
	}

	// 速度方向相对朝向的夹角（表现层用）
	if (Speed > 1.0f)
	{
		const FVector LocalVelocity = Character->GetActorTransform().InverseTransformVectorNoScale(Velocity);
		Direction = FMath::RadiansToDegrees(FMath::Atan2(LocalVelocity.Y, LocalVelocity.X));
	}
	else
	{
		Direction = 0.0f;
	}

	// 起步段：静止 -> 移动的上升沿
	if (bIsMoving && !bWasMovingLastFrame)
	{
		if (bShouldRun)
		{
			// 换人继承奔跑档：跳过 Walk_Start 起步段，直接进入奔跑状态（否则会先播 1.17s 起步像走路再转跑）
			bPlayWalkStart = false;
			WalkStartTimer = 0.0f;
			UE_LOG(LogTemp, Log, TEXT("[Locomotion] 继承奔跑档直接起跑，跳过 Walk_Start"));
		}
		else
		{
			bPlayWalkStart = true;
			WalkStartTimer = WalkStartDuration;
			UE_LOG(LogTemp, Log, TEXT("[Locomotion] 起步，播放 Walk_Start（%.2fs）"), WalkStartDuration);
		}
	}

	if (WalkStartTimer > 0.0f)
	{
		WalkStartTimer -= DeltaSeconds;
		if (WalkStartTimer <= 0.0f)
		{
			bPlayWalkStart = false;
		}
	}

	// 中途停下：起步段作废，避免原地播完起步再回待机
	if (!bIsMoving && bPlayWalkStart)
	{
		bPlayWalkStart = false;
		WalkStartTimer = 0.0f;
	}

	// 刹车计时（状态机 RunEnd 状态由 bPlayRunEnd 驱动）
	if (RunEndTimer > 0.0f)
	{
		RunEndTimer -= DeltaSeconds;
		if (RunEndTimer <= 0.0f)
		{
			bPlayRunEnd = false;
		}
	}

	// 停下下降沿：移动时间够长才播刹车（轻点方向键直接回 Idle）
	if (!bIsMoving && bWasMovingLastFrame)
	{
		if (MoveTimeThisRound >= RunEndMinMoveTime && RunEndDuration > 0.0f)
		{
			bPlayRunEnd = true;
			RunEndTimer = RunEndDuration;

			// RootMotionFromEverything：状态机播 Run_End 序列，根运动（+43.5cm 减速）由引擎提取到胶囊
			UE_LOG(LogTemp, Log, TEXT("[Locomotion] 移动结束（移动 %.2fs），播放 Run_End（%.2fs）"),
				MoveTimeThisRound, RunEndDuration);
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("[Locomotion] 移动仅 %.2fs（低于 %.2fs），跳过 Run_End 直接回 Idle"),
				MoveTimeThisRound, RunEndMinMoveTime);
		}
	}

	// ---------------- 折返（TurnBack） ----------------
	// 只有"奔跑中 + 输入方向反转 >= TurnBackAngle"才触发 TurnBack；
	// 走路/起步阶段反向不触发，交给上面的朝向平滑插值走出小弧线。
	TurnBackCooldownTimer = FMath::Max(TurnBackCooldownTimer - DeltaSeconds, 0.0f);

	if (TurnBackTimer > 0.0f)
	{
		TurnBackTimer -= DeltaSeconds;
		if (TurnBackTimer <= 0.0f)
		{
			bPlayTurnBack = false;
		}
	}

	if (bIsMoving)
	{
		// 只有拿到有效输入才更新"上一帧方向"；宽限期内的零输入帧保持旧方向不变
		if (bHasInputNow)
		{
			const FVector InputDirection = MoveInput.GetSafeNormal2D();

			if (!LastInputDirection.IsNearlyZero())
			{
				const float Dot = FVector::DotProduct(LastInputDirection, InputDirection);
				const float AngleDegrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Dot, -1.0f, 1.0f)));

				if (AngleDegrees >= TurnBackAngle)
				{
					if (bIsActionLocked)
					{
						// 闪避中 / 连携技释放中不触发 TurnBack
					}
					else if (bPlayTurnBack)
					{
						// 正在播 TurnBack，忽略本次反向
					}
					else if (TurnBackCooldownTimer > 0.0f)
					{
						UE_LOG(LogTemp, Log, TEXT("[Locomotion] 反向 %.0f 度但冷却中（剩余 %.2fs），不触发"),
							AngleDegrees, TurnBackCooldownTimer);
					}
					else if (!bShouldRun)
					{
						UE_LOG(LogTemp, Log, TEXT("[Locomotion] 反向 %.0f 度但尚未进入奔跑档（已移动 %.2fs / 需 %.2fs），只走小弧线"),
							AngleDegrees, MoveHoldTime, WalkToRunDelay);
					}
					else
					{
						bPlayTurnBack = true;
						TurnBackTimer = TurnBackDuration;
						TurnBackCooldownTimer = TurnBackCooldown;

						UE_LOG(LogTemp, Log, TEXT("[Locomotion] 奔跑中反向 %.0f 度，播放 TurnBack（%.2fs）"),
							AngleDegrees, TurnBackDuration);
					}
				}
			}

			LastInputDirection = InputDirection;
		}
	}
	else
	{
		// 停下即清空方向与未播完的转身
		LastInputDirection = FVector::ZeroVector;
		if (bPlayTurnBack)
		{
			bPlayTurnBack = false;
			TurnBackTimer = 0.0f;
		}
	}

	// 朝向跟随输入方向：根运动只沿角色正前方走，不转朝向按哪个方向键都朝原方向跑；
	// 走路/起步阶段反向不播 TurnBack，正是靠这里的平滑插值走出"小弧线"。
	//
	// TurnBack 播放期间必须停用：SK_Anbi02_Anbi_TurnBack 自带 180° 根旋转
	//（前 0.4s 从 0° 转到 180°）和整条掉头弧线位移（+149cm 前冲 -> -340cm 反向跑出），
	// 若同时再手动转向输入方向会双重旋转，导致动画朝向错乱。
	if (bHasInputNow && !bIsInAir && !bPlayTurnBack && !bIsActionLocked)
	{
		const FRotator CurrentRotation = Character->GetActorRotation();
		const FRotator TargetRotation(0.0f, MoveInput.Rotation().Yaw, 0.0f);
		const FRotator NewRotation = FMath::RInterpTo(CurrentRotation, TargetRotation, DeltaSeconds, FacingInterpSpeed);
		Character->SetActorRotation(NewRotation);
	}

	// 调试日志：每 0.5 秒一行，核对移动状态
	SpeedLogTimer += DeltaSeconds;
	if (SpeedLogTimer >= 0.5f)
	{
		SpeedLogTimer = 0.0f;
		if (bIsMoving)
		{
			UE_LOG(LogTemp, Log, TEXT("[Locomotion] Speed=%.0f 起步=%d 奔跑=%d 反向=%d 输入=%.2f 空档=%.2fs"),
				Speed, bPlayWalkStart ? 1 : 0, bShouldRun ? 1 : 0, bPlayTurnBack ? 1 : 0, MoveInput.Size(), InputReleaseTimer);
		}
	}

	bWasMovingLastFrame = bIsMoving;
}

UZCComboComponent* UZCAnimInstance::GetComboComponent() const
{
	const APawn* OwnerPawn = TryGetPawnOwner();
	return OwnerPawn ? OwnerPawn->FindComponentByClass<UZCComboComponent>() : nullptr;
}

bool UZCAnimInstance::IsComboActive() const
{
	const UZCComboComponent* ComboComponent = GetComboComponent();
	return ComboComponent && ComboComponent->IsComboActive();
}

int32 UZCAnimInstance::GetComboSegmentIndex() const
{
	const UZCComboComponent* ComboComponent = GetComboComponent();
	return ComboComponent ? ComboComponent->GetCurrentSegmentIndex() : INDEX_NONE;
}

bool UZCAnimInstance::IsComboWindowOpen() const
{
	const UZCComboComponent* ComboComponent = GetComboComponent();
	return ComboComponent && ComboComponent->IsComboWindowOpen();
}
