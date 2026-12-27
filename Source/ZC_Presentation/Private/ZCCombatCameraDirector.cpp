// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCCombatCameraDirector.h"

#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCBaseCharacter.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"
#include "ZCPlayerCharacter.h"
#include "ZCTeamSubsystem.h"

namespace
{
	/** 敌人焦点重新扫描间隔（秒）：避免每帧遍历全部角色 */
	constexpr float ZCEnemyRefreshInterval = 0.12f;

	/** 叠加震动数量上限（防止连续受击/格挡时无限累积） */
	constexpr int32 ZCMaxActiveShakes = 8;
}

AZCCombatCameraDirector::AZCCombatCameraDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	// 作为 ViewTarget 时使用自身相机组件计算 POV
	bFindCameraComponentWhenViewTarget = true;

	CameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("CameraComponent"));
	RootComponent = CameraComponent;
	CameraComponent->bAutoActivate = true;
	CameraComponent->bUsePawnControlRotation = false;
	CameraComponent->SetFieldOfView(FollowConfig.BaseFOV);
}

void AZCCombatCameraDirector::BeginPlay()
{
	Super::BeginPlay();

	if (CameraComponent)
	{
		CameraComponent->SetActive(true);
		CameraComponent->SetFieldOfView(CurrentFOV);
	}

	UE_LOG(LogZCPresentation, Log,
		TEXT("[相机] 导演就绪：主机位环绕 %.0fcm / 默认俯仰 %.0f°（正后方 45° 俯视），跟随速度 %.1f，FOV %.0f，换人过渡 %.2fs（先保持旧目标 %.2fs，速度 %.1f，FOV %.0f）"),
		FollowConfig.OrbitDistance, FollowConfig.DefaultPitch,
		FollowConfig.FollowSpeed, FollowConfig.BaseFOV,
		SwitchConfig.TransitionDuration, SwitchConfig.HoldOldTargetDelay,
		SwitchConfig.SwitchFollowSpeed, SwitchConfig.SwitchFOV);
}

void AZCCombatCameraDirector::InitializeCameraPOV(const FVector& Location, const FRotator& Rotation, float FOV)
{
	CurrentCameraLocation = Location;
	CurrentCameraRotation = Rotation;
	CurrentFOV = FMath::Clamp(FOV, 10.0f, 140.0f);
	bStateInitialized = true;

	if (CameraComponent)
	{
		CameraComponent->SetWorldLocationAndRotation(Location, Rotation);
		CameraComponent->SetFieldOfView(CurrentFOV);
	}
}

void AZCCombatCameraDirector::SetFollowTarget(AActor* InTarget)
{
	FollowTarget = InTarget;
	bSwitchTransitionActive = false;
	SwitchFromActor = nullptr;
	SwitchToActor = nullptr;
	EnemyRefreshTimer = 0.0f;

	UE_LOG(LogZCPresentation, Log, TEXT("[相机] 跟随目标设为 %s"), InTarget ? *InTarget->GetName() : TEXT("无"));
}

void AZCCombatCameraDirector::BeginTeamSwitch(AActor* FromActor, AActor* ToActor)
{
	if (!IsValid(ToActor))
	{
		return;
	}

	if (!SwitchConfig.bEnableSwitchTransition)
	{
		// 不启用换人时间轴：跟随目标立刻切换为新角色（仍走常规平滑）
		bSwitchTransitionActive = false;
		SwitchFromActor = nullptr;
		SwitchToActor = nullptr;
		FollowTarget = ToActor;
		EnemyRefreshTimer = 0.0f;
		UE_LOG(LogZCPresentation, Log, TEXT("[相机] 换人（无过渡时间轴）：跟随目标切到 %s"), *ToActor->GetName());
		return;
	}

	AActor* ResolvedFrom = IsValid(FromActor) ? FromActor : FollowTarget.Get();
	SwitchFromActor = ResolvedFrom;
	SwitchToActor = ToActor;
	bSwitchTransitionActive = true;
	SwitchStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	EnemyRefreshTimer = 0.0f;

	// 捕获当前相机 POV 作为视角过渡起点（简化模式下从这一刻的画面平滑摆动/推到新角色主机位，而不是硬切）
	if (bStateInitialized)
	{
		SwitchBlendStartLocation = CurrentCameraLocation;
		SwitchBlendStartRotation = CurrentCameraRotation;
		SwitchBlendStartFOV = CurrentFOV;
	}
	else if (CameraComponent)
	{
		SwitchBlendStartLocation = CameraComponent->GetComponentLocation();
		SwitchBlendStartRotation = CameraComponent->GetComponentRotation();
		SwitchBlendStartFOV = CurrentFOV;
	}

	UE_LOG(LogZCPresentation, Log,
		TEXT("[相机] 换人镜头时间轴开始：%s → %s（先保持旧目标 %.2fs，过渡总时长 %.2fs，跟随速度 %.1f，旋转速度 %.1f，FOV %.0f%s）"),
		ResolvedFrom ? *ResolvedFrom->GetName() : TEXT("无"), *ToActor->GetName(),
		SwitchConfig.HoldOldTargetDelay, SwitchConfig.TransitionDuration,
		SwitchConfig.SwitchFollowSpeed, SwitchConfig.SwitchRotationSpeed, SwitchConfig.SwitchFOV,
		bEnableExtraCameraEffects ? TEXT("") : TEXT("；简化模式：旧 POV → 新主机位 smootherstep 视角过渡"));
}

EZCCameraSwitchPhase AZCCombatCameraDirector::GetCurrentSwitchPhase() const
{
	if (!bSwitchTransitionActive || !GetWorld())
	{
		return EZCCameraSwitchPhase::Inactive;
	}
	const float Elapsed = GetWorld()->GetTimeSeconds() - SwitchStartTime;
	return ZCCameraMath::EvaluateSwitchPhase(Elapsed, SwitchConfig.HoldOldTargetDelay, SwitchConfig.TransitionDuration);
}

AActor* AZCCombatCameraDirector::GetEffectiveFollowTarget() const
{
	if (bSwitchTransitionActive && GetWorld())
	{
		const float Elapsed = GetWorld()->GetTimeSeconds() - SwitchStartTime;
		const EZCCameraSwitchPhase Phase = ZCCameraMath::EvaluateSwitchPhase(Elapsed, SwitchConfig.HoldOldTargetDelay, SwitchConfig.TransitionDuration);
		if (Phase == EZCCameraSwitchPhase::HoldOldTarget && SwitchFromActor.IsValid())
		{
			return SwitchFromActor.Get();
		}
		if ((Phase == EZCCameraSwitchPhase::HoldOldTarget || Phase == EZCCameraSwitchPhase::BlendingToNewTarget) && SwitchToActor.IsValid())
		{
			return SwitchToActor.Get();
		}
	}
	return FollowTarget.IsValid() ? FollowTarget.Get() : nullptr;
}

AActor* AZCCombatCameraDirector::ResolveFollowTarget()
{
	if (IsValid(FollowTarget.Get()))
	{
		return FollowTarget.Get();
	}

	// 优先取小队当前上场角色（三人小队换人后 ActiveIndex 已更新）
	if (UWorld* World = GetWorld())
	{
		if (UZCTeamSubsystem* TeamSubsystem = World->GetSubsystem<UZCTeamSubsystem>())
		{
			if (AZCPlayerCharacter* ActiveMember = TeamSubsystem->GetActiveMember())
			{
				if (IsValid(ActiveMember))
				{
					FollowTarget = ActiveMember;
					return ActiveMember;
				}
			}
		}
	}

	// 回退：本地玩家 Pawn
	if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		FollowTarget = PlayerPawn;
		return PlayerPawn;
	}
	return nullptr;
}

void AZCCombatCameraDirector::RefreshFocusEnemy(const FVector& TargetLocation)
{
	FocusEnemy = nullptr;

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const UZCTeamSubsystem* TeamSubsystem = World->GetSubsystem<UZCTeamSubsystem>();
	float BestScore = TNumericLimits<float>::Max();

	for (TActorIterator<AZCBaseCharacter> It(World); It; ++It)
	{
		AZCBaseCharacter* Candidate = *It;
		if (!IsValid(Candidate) || Candidate->IsDead())
		{
			continue;
		}

		// 排除玩家与小队成员（敌人 = 非玩家的可战斗角色）
		if (Cast<AZCPlayerCharacter>(Candidate))
		{
			continue;
		}
		if (TeamSubsystem)
		{
			bool bIsTeamMember = false;
			for (int32 Index = 0; Index < TeamSubsystem->GetTeamSize(); ++Index)
			{
				if (TeamSubsystem->GetMember(Index) == Candidate)
				{
					bIsTeamMember = true;
					break;
				}
			}
			if (bIsTeamMember)
			{
				continue;
			}
		}

		const float Distance = FVector::Dist2D(Candidate->GetActorLocation(), TargetLocation);
		if (Distance > FollowConfig.EnemyLookMaxDistance)
		{
			continue;
		}

		// 优先级：正在前摇（预警中）的敌人 > 失衡中的敌人 > 更近的敌人
		const UZCAbilitySystemComponent* CandidateASC = Candidate->GetZCAbilitySystemComponent();
		float Score = Distance;
		if (CandidateASC && CandidateASC->HasMatchingGameplayTag(ZCGameplayTags::State_EnemyWindup))
		{
			Score -= FollowConfig.EnemyWindupPriorityBonus;
		}
		if (CandidateASC && CandidateASC->HasMatchingGameplayTag(ZCGameplayTags::State_Staggered))
		{
			Score -= 60.0f;
		}

		if (Score < BestScore)
		{
			BestScore = Score;
			FocusEnemy = Candidate;
		}
	}
}

FVector AZCCombatCameraDirector::ResolveCameraCollision(const FVector& Pivot, const FVector& DesiredLocation) const
{
	if (!FollowConfig.bEnableCameraCollision)
	{
		return DesiredLocation;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return DesiredLocation;
	}

	const float Radius = FMath::Max(FollowConfig.CameraCollisionRadius, 1.0f);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ZCCameraCollision), false);
	QueryParams.AddIgnoredActor(this);
	if (FollowTarget.IsValid())
	{
		QueryParams.AddIgnoredActor(FollowTarget.Get());
	}
	if (SwitchFromActor.IsValid())
	{
		QueryParams.AddIgnoredActor(SwitchFromActor.Get());
	}
	if (SwitchToActor.IsValid())
	{
		QueryParams.AddIgnoredActor(SwitchToActor.Get());
	}
	if (FocusEnemy.IsValid())
	{
		QueryParams.AddIgnoredActor(FocusEnemy.Get());
	}
	if (const UZCTeamSubsystem* TeamSubsystem = World->GetSubsystem<UZCTeamSubsystem>())
	{
		for (int32 Index = 0; Index < TeamSubsystem->GetTeamSize(); ++Index)
		{
			if (const AActor* Member = TeamSubsystem->GetMember(Index))
			{
				QueryParams.AddIgnoredActor(Member);
			}
		}
	}

	FHitResult Hit;
	const bool bHit = World->SweepSingleByChannel(
		Hit, Pivot, DesiredLocation, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(Radius), QueryParams);
	if (bHit && Hit.bBlockingHit)
	{
		// Hit.Location 为球心接触位置：相机不穿入墙体；沿法线往支点方向留 1cm 避免近裁剪面穿帮
		return Hit.Location + Hit.Normal * 1.0f;
	}
	return DesiredLocation;
}

void AZCCombatCameraDirector::AddShake(const FZCCameraShakeParams& ShakeParams)
{
	// 额外镜头效果关闭时不累积震动（避免后续打开开关时把测试期间攒下的震动一次性播出来）
	if (!bEnableExtraCameraEffects)
	{
		return;
	}

	if (ShakeParams.Duration <= 0.0f
		|| (ShakeParams.LocationAmplitude <= 0.0f && ShakeParams.RotationAmplitude <= 0.0f))
	{
		return;
	}

	if (ActiveShakes.Num() >= ZCMaxActiveShakes)
	{
		ActiveShakes.RemoveAt(0, 1, EAllowShrinking::No);
	}

	FActiveShake NewShake;
	NewShake.Params = ShakeParams;
	NewShake.Elapsed = 0.0f;
	NewShake.Seed = ++ShakeSeedCounter;
	ActiveShakes.Add(NewShake);

	UE_LOG(LogZCPresentation, Verbose, TEXT("[相机] 添加镜头震动（位置 %.1fcm / 旋转 %.2f° / %.2fs / %.0fHz，当前叠加 %d 个）"),
		ShakeParams.LocationAmplitude, ShakeParams.RotationAmplitude, ShakeParams.Duration, ShakeParams.Frequency, ActiveShakes.Num());
}

void AZCCombatCameraDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World || !CameraComponent)
	{
		return;
	}

	APlayerController* PlayerController = World->GetFirstPlayerController();
	if (!PlayerController)
	{
		return;
	}

	// ---------- 1) 换人镜头时间轴推进 ----------
	if (bSwitchTransitionActive)
	{
		const float Elapsed = World->GetTimeSeconds() - SwitchStartTime;
		const EZCCameraSwitchPhase Phase = ZCCameraMath::EvaluateSwitchPhase(Elapsed, SwitchConfig.HoldOldTargetDelay, SwitchConfig.TransitionDuration);
		if (Phase == EZCCameraSwitchPhase::Finished)
		{
			bSwitchTransitionActive = false;
			FollowTarget = SwitchToActor;
			SwitchFromActor = nullptr;
			SwitchToActor = nullptr;
			EnemyRefreshTimer = 0.0f;

			UE_LOG(LogZCPresentation, Log, TEXT("[相机] 换人镜头过渡结束：进入 %s 常规跟随（FOV 回到 %.0f）"),
				FollowTarget.IsValid() ? *FollowTarget->GetName() : TEXT("无"), FollowConfig.BaseFOV);
		}
	}

	EZCCameraSwitchPhase SwitchPhase = EZCCameraSwitchPhase::Inactive;
	float SwitchElapsed = -1.0f;
	AActor* Target = nullptr;
	if (bSwitchTransitionActive)
	{
		SwitchElapsed = World->GetTimeSeconds() - SwitchStartTime;
		SwitchPhase = ZCCameraMath::EvaluateSwitchPhase(SwitchElapsed, SwitchConfig.HoldOldTargetDelay, SwitchConfig.TransitionDuration);
		if (SwitchPhase == EZCCameraSwitchPhase::HoldOldTarget && SwitchFromActor.IsValid())
		{
			Target = SwitchFromActor.Get();
		}
		else if (SwitchToActor.IsValid())
		{
			Target = SwitchToActor.Get();
		}
	}
	if (!Target)
	{
		Target = ResolveFollowTarget();
	}
	if (!Target)
	{
		return;
	}

	// ---------- 2) 支点、视角环绕、敌人焦点 ----------
	const FVector TargetLocation = Target->GetActorLocation();
	// 鼠标控制旋转 + 主机位默认俯仰（-45°）= 当前环绕角；换人后控制旋转保持不变 → 视角自动继承
	const FRotator OrbitRotation = ZCCameraMath::ComputeOrbitRotation(
		PlayerController->GetControlRotation(), FollowConfig.DefaultPitch, FollowConfig.MinPitch, FollowConfig.MaxPitch);
	const FVector Pivot = TargetLocation + FVector(0.0f, 0.0f, FollowConfig.PivotHeightOffset);

	EnemyRefreshTimer -= DeltaSeconds;
	if (!bEnableExtraCameraEffects)
	{
		// 简化模式（测试期默认）：不做敌人焦点构图，观察点就是角色支点；场上有敌人也不会把镜头拉偏
		FocusEnemy = nullptr;
		CurrentLookAtWeight = 0.0f;
	}
	else
	{
		if (EnemyRefreshTimer <= 0.0f || !FocusEnemy.IsValid())
		{
			EnemyRefreshTimer = ZCEnemyRefreshInterval;
			RefreshFocusEnemy(TargetLocation);
		}
	}

	float TargetLookAtWeight = 0.0f;
	FVector EnemyFocusLocation = Pivot;
	if (bEnableExtraCameraEffects)
	{
		if (const AZCBaseCharacter* EnemyCharacter = Cast<AZCBaseCharacter>(FocusEnemy.Get()))
		{
			if (!EnemyCharacter->IsDead())
			{
				const FVector EnemyLocation = EnemyCharacter->GetActorLocation();
				const float EnemyDistance = FVector::Dist2D(EnemyLocation, TargetLocation);
				TargetLookAtWeight = ZCCameraMath::ComputeLookAtWeight(
					true, EnemyDistance, FollowConfig.EnemyLookMaxDistance, FollowConfig.EnemyLookBaseWeight);
				EnemyFocusLocation = EnemyLocation + FVector(0.0f, 0.0f, FollowConfig.EnemyFocusHeightOffset);
			}
		}

		if (!bStateInitialized)
		{
			CurrentLookAtWeight = TargetLookAtWeight;
		}
		else
		{
			CurrentLookAtWeight = FMath::FInterpTo(CurrentLookAtWeight, TargetLookAtWeight, DeltaSeconds, FollowConfig.LookAtWeightInterpSpeed);
		}
	}
	const FVector LookAtLocation = ZCCameraMath::ComputeBlendedLookAt(Pivot, EnemyFocusLocation, CurrentLookAtWeight);

	// ---------- 3) 期望位置 / 位置平滑 / 碰撞 / 换人视角过渡 ----------
	const FVector DesiredLocation = ZCCameraMath::ComputeOrbitCameraLocation(
		Pivot, OrbitRotation, FollowConfig.OrbitDistance);

	const bool bInSwitchBlend = (SwitchPhase == EZCCameraSwitchPhase::BlendingToNewTarget);
	const float FollowSpeed = bInSwitchBlend ? SwitchConfig.SwitchFollowSpeed : FollowConfig.FollowSpeed;
	const float RotationSpeed = bInSwitchBlend ? SwitchConfig.SwitchRotationSpeed : FollowConfig.RotationSpeed;

	// 简化模式下的换人视角过渡：从 BeginTeamSwitch 捕获的旧相机 POV，按 TransitionDuration 以 smootherstep
	// 缓缓摆到新角色主机位（位置直线插值、旋转四元数球面插值），而不是当帧硬切；日常跟随仍保持精确硬跟随
	const bool bUseSwitchViewBlend = !bEnableExtraCameraEffects && bStateInitialized
		&& bSwitchTransitionActive && SwitchConfig.bEnableSwitchTransition;
	float SwitchViewAlpha = 0.0f;
	if (bUseSwitchViewBlend)
	{
		// 先保持旧目标阶段 alpha=0（停在旧 POV），随后在 TransitionDuration 内 0 → 1
		const float BlendElapsed = SwitchElapsed - FMath::Max(SwitchConfig.HoldOldTargetDelay, 0.0f);
		SwitchViewAlpha = ZCCameraMath::ComputeSwitchBlendAlpha(BlendElapsed, SwitchConfig.TransitionDuration);
	}

	const FRotator TargetDesiredRotation = ZCCameraMath::ComputeLookAtRotation(DesiredLocation, LookAtLocation);

	FVector FinalLocation = DesiredLocation;
	FRotator TargetRotation = TargetDesiredRotation;
	if (bEnableExtraCameraEffects)
	{
		// 完整模式：位置/旋转指数缓动 + 镜头碰撞缩进
		const FVector SmoothedLocation = bStateInitialized
			? ZCCameraMath::SmoothLocation(CurrentCameraLocation, DesiredLocation, FollowSpeed, DeltaSeconds)
			: DesiredLocation;
		FinalLocation = ResolveCameraCollision(Pivot, SmoothedLocation);
		TargetRotation = ZCCameraMath::ComputeLookAtRotation(FinalLocation, LookAtLocation);
	}
	else if (bUseSwitchViewBlend)
	{
		FinalLocation = ZCCameraMath::ComputeSwitchBlendLocation(SwitchBlendStartLocation, DesiredLocation, SwitchViewAlpha);
	}
	CurrentCameraLocation = FinalLocation;

	// ---------- 4) 旋转（完整模式：RInterpTo；简化模式换人：球面插值过渡；其余：硬跟随） ----------
	if (bEnableExtraCameraEffects)
	{
		CurrentCameraRotation = bStateInitialized
			? ZCCameraMath::SmoothRotation(CurrentCameraRotation, TargetRotation, RotationSpeed, DeltaSeconds)
			: TargetRotation;
	}
	else if (bUseSwitchViewBlend)
	{
		CurrentCameraRotation = ZCCameraMath::ComputeSwitchBlendRotation(
			SwitchBlendStartRotation, TargetDesiredRotation, SwitchViewAlpha);
	}
	else
	{
		CurrentCameraRotation = TargetDesiredRotation;
	}

	// ---------- 5) FOV 过渡 ----------
	if (bEnableExtraCameraEffects)
	{
		const float TargetFOV = ZCCameraMath::ComputeSwitchFOV(
			bSwitchTransitionActive ? SwitchElapsed : -1.0f,
			SwitchConfig.bEnableSwitchTransition,
			SwitchConfig.HoldOldTargetDelay,
			SwitchConfig.TransitionDuration,
			FollowConfig.BaseFOV,
			SwitchConfig.SwitchFOV);
		CurrentFOV = bStateInitialized
			? FMath::FInterpTo(CurrentFOV, TargetFOV, DeltaSeconds, FollowConfig.FOVInterpSpeed)
			: TargetFOV;
	}
	else
	{
		// 简化模式：FOV 恒定，没有推拉/缩放
		CurrentFOV = FollowConfig.BaseFOV;
	}

	bStateInitialized = true;

	// ---------- 6) 镜头震动（可叠加，到点移除） ----------
	FVector ShakeLocationOffset = FVector::ZeroVector;
	FRotator ShakeRotationOffset = FRotator::ZeroRotator;
	if (bEnableExtraCameraEffects)
	{
		for (int32 Index = ActiveShakes.Num() - 1; Index >= 0; --Index)
		{
			FActiveShake& Shake = ActiveShakes[Index];
			Shake.Elapsed += DeltaSeconds;
			if (Shake.Elapsed >= Shake.Params.Duration)
			{
				ActiveShakes.RemoveAtSwap(Index, 1, EAllowShrinking::No);
				continue;
			}
			ShakeLocationOffset += ZCCameraMath::ComputeShakeLocationOffset(
				Shake.Elapsed, Shake.Params.Duration, Shake.Params.LocationAmplitude, Shake.Params.Frequency, Shake.Seed);
			ShakeRotationOffset += ZCCameraMath::ComputeShakeRotationOffset(
				Shake.Elapsed, Shake.Params.Duration, Shake.Params.RotationAmplitude, Shake.Params.Frequency, Shake.Seed);
		}
	}
	else if (ActiveShakes.Num() > 0)
	{
		ActiveShakes.Reset();
	}

	// ---------- 7) 应用最终 POV ----------
	CameraComponent->SetWorldLocationAndRotation(
		FinalLocation + ShakeLocationOffset, (CurrentCameraRotation + ShakeRotationOffset).GetNormalized());
	CameraComponent->SetFieldOfView(CurrentFOV);
}

void AZCCombatCameraDirector::LogCameraState() const
{
	const AActor* EffectiveTarget = GetEffectiveFollowTarget();
	const FVector EnemyLocation = FocusEnemy.IsValid() ? FocusEnemy->GetActorLocation() : FVector::ZeroVector;
	UE_LOG(LogZCPresentation, Log,
		TEXT("[相机] 状态：跟随=%s 有效目标=%s 敌人焦点=%s 阶段=%d 位置=%s 旋转=%s FOV=%.1f 焦点权重=%.2f 震动=%d 初始化=%d"),
		FollowTarget.IsValid() ? *FollowTarget->GetName() : TEXT("无"),
		EffectiveTarget ? *EffectiveTarget->GetName() : TEXT("无"),
		FocusEnemy.IsValid() ? *FocusEnemy->GetName() : TEXT("无"),
		static_cast<int32>(GetCurrentSwitchPhase()),
		*CurrentCameraLocation.ToCompactString(),
		*CurrentCameraRotation.ToCompactString(),
		CurrentFOV, CurrentLookAtWeight, ActiveShakes.Num(), bStateInitialized ? 1 : 0);
	// 敌人坐标仅在有效时输出，方便对照构图
	if (FocusEnemy.IsValid())
	{
		UE_LOG(LogZCPresentation, Verbose, TEXT("[相机] 敌人焦点位置：%s"), *EnemyLocation.ToCompactString());
	}
}
