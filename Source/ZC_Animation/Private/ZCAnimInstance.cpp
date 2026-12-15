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

	// 默认刹车蒙太奇；资产不存在时退回状态机里的 RunEnd 表现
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

	// 移动判定 = 移动意图（输入方向）。
	// RootMotionFromEverything 下 Idle 的根运动（位移 0）也会接管 CMC，输入推不动角色，
	// 看速度永远起不了步；松手后动画仍会推进，看速度也停不下来。
	const FVector MoveInput = Character->GetLastMovementInputVector();
	bIsMoving = !MoveInput.IsNearlyZero(0.01f);

	// 朝向跟随输入方向：根运动只沿角色正前方走，不转朝向按哪个方向键都朝原方向跑
	if (bIsMoving && !bIsInAir)
	{
		const FRotator CurrentRotation = Character->GetActorRotation();
		const FRotator TargetRotation(0.0f, MoveInput.Rotation().Yaw, 0.0f);
		const FRotator NewRotation = FMath::RInterpTo(CurrentRotation, TargetRotation, DeltaSeconds, FacingInterpSpeed);
		Character->SetActorRotation(NewRotation);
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
		bPlayWalkStart = true;
		WalkStartTimer = WalkStartDuration;
		UE_LOG(LogTemp, Log, TEXT("[Locomotion] 起步，播放 Walk_Start（%.2fs）"), WalkStartDuration);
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

	// 刹车计时（状态机侧的表现窗口）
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

			// 刹车用蒙太奇：根运动由蒙太奇通道提取到胶囊（+43.5cm），到 Idle 不回撤
			if (UAnimMontage* Montage = RunEndMontage.LoadSynchronous())
			{
				Montage_Play(Montage, 1.0f);
				bRunEndMontageActive = true;
			}

			UE_LOG(LogTemp, Log, TEXT("[Locomotion] 移动结束（移动 %.2fs），播放 Run_End（%.2fs，蒙太奇=%s）"),
				MoveTimeThisRound, RunEndDuration, bRunEndMontageActive ? TEXT("是") : TEXT("否"));
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("[Locomotion] 移动仅 %.2fs（低于 %.2fs），跳过 Run_End 直接回 Idle"),
				MoveTimeThisRound, RunEndMinMoveTime);
		}
	}

	// 刹车蒙太奇收尾：中途重新起步或刹车计时结束都要停掉
	if (bRunEndMontageActive && (bIsMoving || !bPlayRunEnd))
	{
		if (UAnimMontage* Montage = RunEndMontage.Get())
		{
			Montage_Stop(0.1f, Montage);
		}
		bRunEndMontageActive = false;
	}

	// 调试日志：每 0.5 秒一行，核对移动状态
	SpeedLogTimer += DeltaSeconds;
	if (SpeedLogTimer >= 0.5f)
	{
		SpeedLogTimer = 0.0f;
		if (bIsMoving)
		{
			UE_LOG(LogTemp, Log, TEXT("[Locomotion] Speed=%.0f 起步=%d 奔跑=%d 输入=%.2f"),
				Speed, bPlayWalkStart ? 1 : 0, bShouldRun ? 1 : 0, MoveInput.Size());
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
