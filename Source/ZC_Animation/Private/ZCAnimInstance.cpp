// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCAnimInstance.h"

#include "Animation/AnimMontage.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "ZCComboComponent.h"

void UZCAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	CachedCharacter = Cast<ACharacter>(TryGetPawnOwner());

	// 默认刹车蒙太奇；没有资产时保持为空，退化为状态机里的 RunEnd 状态
	if (RunEndMontage.IsNull())
	{
		RunEndMontage = TSoftObjectPtr<UAnimMontage>(
			FSoftObjectPath(TEXT("/Game/zzz/Character/Anbi/Animations/AMT_RunEnd.AMT_RunEnd")));
	}
}

void UZCAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	if (!CachedCharacter.IsValid())
	{
		// 首次更新时 Pawn 可能还没设置（例如延迟生成的 Mesh），再取一次
		CachedCharacter = Cast<ACharacter>(TryGetPawnOwner());
		if (!CachedCharacter.IsValid())
		{
			return;
		}
	}

	const ACharacter* Character = CachedCharacter.Get();
	const FVector Velocity = Character->GetVelocity();
	Speed = Velocity.Size2D();

	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	bIsInAir = Movement ? Movement->IsFalling() : false;
	bIsMoving = Speed > IdleSpeedThreshold;
	bIsRunning = Speed > RunSpeedThreshold;

	// 记录本帧之前的档位：下面停下时会先清 bShouldRun，日志/区分要用旧值
	const bool bHadRunSpeed = bShouldRun;

	// 停下时 MoveHoldTime 会被清零，这里先留住"这一轮移动了多久"
	const float MoveTimeThisRound = MoveHoldTime;

	// 速度方向相对角色朝向的夹角：0 = 正前，±180 = 正后。
	// 之后要做侧移/反向奔跑的混合，直接拿这个值当 BlendSpace 轴。
	if (bIsMoving)
	{
		const FVector LocalVelocity = Character->GetActorTransform().InverseTransformVectorNoScale(Velocity);
		Direction = FMath::RadiansToDegrees(FMath::Atan2(LocalVelocity.Y, LocalVelocity.X));
	}
	else
	{
		Direction = 0.0f;
	}

	// 走 → 跑的节奏控制：
	//   一直按住移动键后，速度在"走路"档保持 WalkToRunDelay 秒，然后才进入奔跑。
	//   松开（速度低于阈值）立刻回到走路档，重新计时。
	// 这里只维护状态，AnimBP 用 bShouldRun 做 Walk → Run 的过渡条件即可。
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

	// ---------------- 过渡段：Run_End（刹车）/ TurnBack（转身） ----------------

	TurnBackCooldownTimer = FMath::Max(TurnBackCooldownTimer - DeltaSeconds, 0.0f);

	if (RunEndTimer > 0.0f)
	{
		RunEndTimer -= DeltaSeconds;
		if (RunEndTimer <= 0.0f)
		{
			bPlayRunEnd = false;
		}
	}

	if (TurnBackTimer > 0.0f)
	{
		TurnBackTimer -= DeltaSeconds;
		if (TurnBackTimer <= 0.0f)
		{
			bPlayTurnBack = false;
		}
	}


	// 折返检测用"移动意图方向"（输入加速度方向），不用速度方向：
	//   速度会被根运动、转身朝向、碰撞推挤拉扯，起手或转弯的头几帧方向剧烈变化，
	//   按速度判断会在"刚按 D 起步"时误触发 TurnBack。
	//   输入意图在按下期间稳定，只有玩家真的改按相反方向才会出现大角度。
	const FVector InputDirection = Character->GetLastMovementInputVector().GetSafeNormal2D();

	if (bIsMoving && !InputDirection.IsNearlyZero())
	{
		if (!LastInputDirection.IsNearlyZero() && TurnBackCooldownTimer <= 0.0f)
		{
			const float Dot = FVector::DotProduct(LastInputDirection, InputDirection);
			const float AngleDegrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Dot, -1.0f, 1.0f)));

			if (AngleDegrees >= TurnBackAngle)
			{
				bPlayTurnBack = true;
				TurnBackTimer = TurnBackDuration;
				TurnBackCooldownTimer = TurnBackCooldown;

				UE_LOG(LogTemp, Log, TEXT("[Locomotion] 移动意图反转 %.0f 度，播放 TurnBack"), AngleDegrees);
			}
		}

		LastInputDirection = InputDirection;
	}
	else if (!bIsMoving)
	{
		// 停下即清空：下一次起步不会被当成折返
		LastInputDirection = FVector::ZeroVector;
	}

	// 起步段：从静止进入移动的那一帧开始播 Walk_Start
	if (bIsMoving && !bWasMovingLastFrame)
	{
		if (WalkStartDuration > 0.0f)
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

	// 中途停下：起步段立刻作废，否则会出现"原地播完起步再回待机"
	if (!bIsMoving && bPlayWalkStart)
	{
		bPlayWalkStart = false;
		WalkStartTimer = 0.0f;
	}

	// 从移动状态停下（走停或跑停）：都补一段 Run_End 收招，播完再回待机。
	// 但"轻点一下就松手"这种移动不足 RunEndMinMoveTime 的情况直接回 Idle，
	// 否则会播完整 1.67 秒刹车，观感夸张。
	if (!bIsMoving && bWasMovingLastFrame && MoveTimeThisRound >= RunEndMinMoveTime)
	{
		if (RunEndDuration > 0.0f)
		{
			bPlayRunEnd = true;
			RunEndTimer = RunEndDuration;

			// 路径 B：用蒙太奇播刹车，根运动由蒙太奇通道提取到胶囊（+43.5cm）
			if (UAnimMontage* Montage = RunEndMontage.LoadSynchronous())
			{
				Montage_Play(Montage, 1.0f);
				bRunEndMontageActive = true;
			}

			UE_LOG(LogTemp, Log, TEXT("[Locomotion] 移动结束（停下前档位：%s，移动 %.2fs），播放 Run_End（%.2fs，蒙太奇=%s）"),
				bHadRunSpeed ? TEXT("奔跑") : TEXT("走路"), MoveTimeThisRound, RunEndDuration,
				bRunEndMontageActive ? TEXT("是") : TEXT("否"));
		}
	}
	else if (!bIsMoving && bWasMovingLastFrame)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[Locomotion] 移动仅 %.2fs（低于 %.2fs），跳过 Run_End 直接回 Idle"),
			MoveTimeThisRound, RunEndMinMoveTime);
	}

	// ---------------- 按档位驱动 MaxWalkSpeed ----------------
	// 只在"CMC 驱动位移"时改写：
	//   起步档 bPlayWalkStart -> WalkStartSpeed(639)
	//   走路档                -> WalkSpeed(731)
	//   奔跑档 bShouldRun     -> RunSpeed(883)
	// 三个值分别对齐 Walk_Start / Walk / Run 的根运动速度，身体位移才会与脚步一致。
	//
	// 若 Root Motion Mode = Root Motion from Everything，位移直接来自动画，
	// 这里不再改写（改小反而钳制动画峰值速度导致滑步）。
	if (bApplyLocomotionSpeed && RootMotionMode != ERootMotionMode::RootMotionFromEverything)
	{
		UCharacterMovementComponent* MoveComp = CachedCharacter.IsValid() ? CachedCharacter->GetCharacterMovement() : nullptr;
		if (MoveComp)
		{
			float TargetMaxSpeed = WalkSpeed;
			if (bPlayWalkStart)
			{
				// 起步段是加速曲线：按已过时间从初速 354 线性爬到 WalkSpeed 731，
				// 爬到后保持 731，和后面的 Walk 循环无缝衔接（动画自己末尾就是 731）
				const float Elapsed = FMath::Max(WalkStartDuration - WalkStartTimer, 0.0f);
				const float Alpha = WalkStartRampTime > KINDA_SMALL_NUMBER
					? FMath::Clamp(Elapsed / WalkStartRampTime, 0.0f, 1.0f)
					: 1.0f;
				TargetMaxSpeed = FMath::Lerp(WalkStartInitialSpeed, WalkSpeed, Alpha);
			}
			else if (bShouldRun)
			{
				TargetMaxSpeed = RunSpeed;
			}

			if (!FMath::IsNearlyEqual(MoveComp->MaxWalkSpeed, TargetMaxSpeed, 0.5f))
			{
				MoveComp->MaxWalkSpeed = TargetMaxSpeed;
			}
		}
	}

	// 调试用：每 0.5 秒打一行移动状态，核对"实际速度 vs MaxWalkSpeed vs 档位"，
	// 用 -LogCmds="LogTemp Verbose" 打开；正常游玩无开销影响
	SpeedLogTimer += DeltaSeconds;
	if (SpeedLogTimer >= 0.5f)
	{
		SpeedLogTimer = 0.0f;
		if (bIsMoving)
		{
			const UCharacterMovementComponent* MoveCompDbg = CachedCharacter.IsValid() ? CachedCharacter->GetCharacterMovement() : nullptr;
			UE_LOG(LogTemp, Log,
				TEXT("[Locomotion] Speed=%.0f MaxWalkSpeed=%.0f 起步=%d 奔跑=%d 空中=%d 移动意图=%.2f 冷却=%.2f"),
				Speed,
				MoveCompDbg ? MoveCompDbg->MaxWalkSpeed : 0.0f,
				bPlayWalkStart ? 1 : 0,
				bShouldRun ? 1 : 0,
				bIsInAir ? 1 : 0,
				InputDirection.Size(),
				TurnBackCooldownTimer);
		}
	}

	// 刹车蒙太奇收尾：中途重新开始移动、或刹车段计时结束，都要主动停掉，
	// 否则蒙太奇会继续盖着移动动画直到播完
	if (bRunEndMontageActive && (bIsMoving || !bPlayRunEnd))
	{
		if (UAnimMontage* Montage = RunEndMontage.Get())
		{
			Montage_Stop(0.1f, Montage);
		}
		bRunEndMontageActive = false;
	}

	// 供下一帧判断"起步上升沿 / 停下下降沿"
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
