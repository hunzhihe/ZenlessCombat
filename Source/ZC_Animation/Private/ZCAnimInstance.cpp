// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCAnimInstance.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "ZCComboComponent.h"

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
			UE_LOG(LogTemp, Verbose, TEXT("[Locomotion] 持续移动 %.2fs，切换为奔跑"), MoveHoldTime);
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

	// 记录"上一帧在移动"：走停 / 跑停都要补一个 Run_End 过渡段
	if (bIsMoving)
	{
		bWasMoving = true;
	}

	if (bIsMoving)
	{
		const FVector CurrentDirection = Velocity.GetSafeNormal2D();

		// 反向检测：与上一帧移动方向夹角超过阈值 → 急转身
		if (!LastMoveDirection.IsNearlyZero() && TurnBackCooldownTimer <= 0.0f)
		{
			const float Dot = FVector::DotProduct(LastMoveDirection, CurrentDirection);
			const float AngleDegrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Dot, -1.0f, 1.0f)));

			if (AngleDegrees >= TurnBackAngle)
			{
				bPlayTurnBack = true;
				TurnBackTimer = TurnBackDuration;
				TurnBackCooldownTimer = TurnBackCooldown;

				UE_LOG(LogTemp, Verbose, TEXT("[Locomotion] 移动方向反转 %.0f 度，播放 TurnBack"), AngleDegrees);
			}
		}

		LastMoveDirection = CurrentDirection;
	}
	else
	{
		LastMoveDirection = FVector::ZeroVector;
	}

	// 从移动状态停下（走停或跑停）：都补一段 Run_End 收招，播完再回待机
	if (!bIsMoving && bWasMoving)
	{
		bWasMoving = false;

		if (RunEndDuration > 0.0f)
		{
			bPlayRunEnd = true;
			RunEndTimer = RunEndDuration;

			UE_LOG(LogTemp, Verbose, TEXT("[Locomotion] 移动结束（停下前档位：%s），播放 Run_End（%.2fs）"),
				bHadRunSpeed ? TEXT("奔跑") : TEXT("走路"), RunEndDuration);
		}
	}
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
