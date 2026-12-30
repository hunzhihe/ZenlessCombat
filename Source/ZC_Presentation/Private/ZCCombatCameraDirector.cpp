// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCCombatCameraDirector.h"

#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "GA_Anbi_NormalAttack.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCAssistParryAbility.h"
#include "ZCBaseCharacter.h"
#include "ZCCameraDataAsset.h"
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

	/** 轻击弹刀镜头阶段名（日志用） */
	const TCHAR* GetLightParryPhaseName(EZCLightParryCameraPhase Phase)
	{
		switch (Phase)
		{
		case EZCLightParryCameraPhase::Inactive: return TEXT("Inactive");
		case EZCLightParryCameraPhase::WaitingMoment: return TEXT("等待弹刀瞬间（开始视角缩进）");
		case EZCLightParryCameraPhase::MomentShaking: return TEXT("瞬间视角震动");
		case EZCLightParryCameraPhase::ReturningToMain: return TEXT("收招回归主视角");
		default: return TEXT("Unknown");
		}
	}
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

void AZCCombatCameraDirector::ApplyCameraData(const UZCCameraDataAsset* Data)
{
	if (!Data)
	{
		return;
	}

	FollowConfig = Data->FollowConfig;
	SwitchConfig = Data->SwitchConfig;
	LightParryCameraConfig = Data->LightParryCamera;
	if (CameraComponent)
	{
		CameraComponent->SetFieldOfView(FollowConfig.BaseFOV);
	}

	UE_LOG(LogZCPresentation, Log,
		TEXT("[相机] 已应用相机数据资产 %s：主机位 %.0fcm / %.0f°（基准以角色 MainViewCamera 组件为准），弹刀镜头（轻/重击共用：过渡 开始 %.2fs / 瞬间 %.2fs，等待缩进 %.0fcm/%.2fs，瞬间震动 %.1fcm/%.1f°@%.0fHz 衰减至攻击序列结束，收招回归 %.2fs；重击：击退前瞬间震动 %.2fs（衰减），击退期间向角色缩进 %.0fcm 且不震动；机位取自角色相机组件）"),
		*Data->GetName(), FollowConfig.OrbitDistance, FollowConfig.DefaultPitch,
		LightParryCameraConfig.ToStartViewBlendDuration, LightParryCameraConfig.ToMomentViewBlendDuration,
		LightParryCameraConfig.WaitPushInDistance, LightParryCameraConfig.WaitPushInDuration,
		LightParryCameraConfig.ShakeLocationAmplitude, LightParryCameraConfig.ShakeRotationAmplitude,
		LightParryCameraConfig.ShakeFrequency, LightParryCameraConfig.ReturnBlendDuration,
		LightParryCameraConfig.HeavyImpactShakeDuration, LightParryCameraConfig.HeavyKnockbackPushInDistance);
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

void AZCCombatCameraDirector::ResetLightParryCameraState()
{
	bLightParryCameraActive = false;
	LightParryCameraPhase = EZCLightParryCameraPhase::Inactive;
	LightParryLoggedPhase = EZCLightParryCameraPhase::Inactive;
	bLightParryCameraOnLeft = false;
	LightParryCameraStartTime = 0.0f;
	LightParryReturnStartMontagePosition = 0.0f;
	LightParryMomentStartWorldTime = 0.0f;
	LightParryMomentStartMontagePosition = 0.0f;
	LightParryStartPOVLocation = FVector::ZeroVector;
	LightParryStartPOVRotation = FRotator::ZeroRotator;
	LightParryMomentBlendStartLocation = FVector::ZeroVector;
	LightParryMomentBlendStartRotation = FRotator::ZeroRotator;
	LightParryMomentBlendStartTime = 0.0f;
	LightParryKnockbackPushAlpha = 0.0f;
	LightParryActor = nullptr;
}

bool AZCCombatCameraDirector::UpdateLightParryCamera(
	UWorld* World,
	AActor* Target,
	const FVector& PrevFrameCameraLocation,
	const FRotator& PrevFrameCameraRotation,
	const FVector& MainTargetLocation,
	const FRotator& MainTargetRotation,
	float Now,
	FVector& OutLocation,
	FRotator& OutRotation)
{
	if (!World || !IsValid(Target))
	{
		return false;
	}

	// 检测当前跟随目标是否激活换人弹刀（轻击 GA_Parry_L / 重击 GA_Parry_H，镜头逻辑共用）；
	// 等待姿势阶段 ActiveParryMontage 为空也算激活
	UZCAssistParryAbility* ActiveParry = UZCAssistParryAbility::FindActiveAssistParry(Target);
	const bool bParryActive = ActiveParry != nullptr;
	const bool bHeavyParry = ActiveParry && ActiveParry->IsHeavyParry();
	const TCHAR* ParryKindLabel = bHeavyParry ? TEXT("重击弹刀") : TEXT("轻击弹刀");

	if (!bParryActive)
	{
		if (!bLightParryCameraActive)
		{
			return false;
		}

		// 弹刀 GA 结束 / 收招被打断（追击、受击、换人等）：立刻切回主视角，不做过渡
		UE_LOG(LogZCPresentation, Log,
			TEXT("[弹刀镜头] 结束/被打断：立刻切回主视角（阶段=%s）"),
			GetLightParryPhaseName(LightParryCameraPhase));
		ResetLightParryCameraState();

		// 若普通换人时间轴还没走完（极早被打断），一并结束，避免下一帧又被旧换人过渡拉走
		if (bSwitchTransitionActive)
		{
			bSwitchTransitionActive = false;
			SwitchFromActor = nullptr;
			SwitchToActor = nullptr;
		}
		FollowTarget = Target;
		EnemyRefreshTimer = 0.0f;

		OutLocation = MainTargetLocation;
		OutRotation = MainTargetRotation;
		return true;
	}

	// 五个相机机位定义在角色类 AZCPlayerCharacter 的相机组件上（可在角色蓝图视口中调整）
	const AZCPlayerCharacter* CameraOwner = Cast<AZCPlayerCharacter>(Target);
	if (!CameraOwner)
	{
		return false;
	}

	const FVector Pivot = Target->GetActorLocation() + FVector(0.0f, 0.0f, FollowConfig.PivotHeightOffset);
	const float CharacterYaw = Target->GetActorRotation().Yaw;
	const FZCLightParryCameraConfig& Config = LightParryCameraConfig;

	// 起手：GA 触发时从当前主视角自然过渡到开始视角（ToStartViewBlendDuration），并根据主视角位于角色左侧/右侧选定左/右机位
	if (!bLightParryCameraActive)
	{
		bLightParryCameraActive = true;
		LightParryActor = Target;
		LightParryCameraStartTime = Now;
		bLightParryCameraOnLeft = ZCCameraMath::IsMainCameraOnCharacterLeft(PrevFrameCameraLocation, Pivot, CharacterYaw);
		LightParryLoggedPhase = EZCLightParryCameraPhase::WaitingMoment;
		// 记录过渡起点：上一帧主视角 POV（之后按 smootherstep 混合到开始视角）
		LightParryStartPOVLocation = PrevFrameCameraLocation;
		LightParryStartPOVRotation = PrevFrameCameraRotation;

		// 弹刀镜头接管：取消普通换人 0.45s 平滑时间轴（否则会与专属镜头抢 POV），跟随目标切到弹刀角色
		const bool bHadSwitchTransition = bSwitchTransitionActive;
		if (bSwitchTransitionActive)
		{
			bSwitchTransitionActive = false;
			SwitchFromActor = nullptr;
			SwitchToActor = nullptr;
		}
		FollowTarget = Target;
		EnemyRefreshTimer = 0.0f;

		const FTransform StartLocalForLog = bLightParryCameraOnLeft
			? CameraOwner->GetParryStartLeftCameraTransform()
			: CameraOwner->GetParryStartRightCameraTransform();
		const FTransform MomentLocalForLog = bLightParryCameraOnLeft
			? CameraOwner->GetParryMomentLeftCameraTransform()
			: CameraOwner->GetParryMomentRightCameraTransform();
		UE_LOG(LogZCPresentation, Log,
			TEXT("[弹刀镜头] 开始（%s）：%s 主视角位于角色%s → %.2fs 自然过渡到%s机位开始视角（%.0fcm）；等待期间缩进 %.0fcm / %.2fs；瞬间视角 %.0fcm（过渡 %.2fs）；%s"),
			bHeavyParry ? TEXT("重击弹刀") : TEXT("轻击弹刀"),
			*Target->GetName(), bLightParryCameraOnLeft ? TEXT("左侧") : TEXT("右侧"),
			Config.ToStartViewBlendDuration,
			bLightParryCameraOnLeft ? TEXT("左") : TEXT("右"),
			StartLocalForLog.GetLocation().Size(),
			Config.WaitPushInDistance, Config.WaitPushInDuration,
			MomentLocalForLog.GetLocation().Size(), Config.ToMomentViewBlendDuration,
			bHadSwitchTransition ? TEXT("覆盖普通换人镜头过渡") : TEXT("无换人过渡"));
		if (bHeavyParry)
		{
			UE_LOG(LogZCPresentation, Log,
				TEXT("[弹刀镜头] 重击弹刀：定格/击退期间相机从瞬间视角沿指向角色支点方向逐渐缩进 %.0fcm（随击退进度 smootherstep，击退结束后保持缩进）"),
				Config.HeavyKnockbackPushInDistance);
		}
	}

	LightParryActor = Target;
	const float Elapsed = Now - LightParryCameraStartTime;
	const bool bLeft = bLightParryCameraOnLeft;

	// 开始 / 瞬间视角来自角色身上的相机组件（相对角色支点/胶囊中心的局部 Transform），
	// 按弹刀角色当前支点/朝向转换到世界空间；主视角回归目标直接使用常规主机位（MainTargetLocation/Rotation）
	const FTransform StartLocalTransform = bLeft
		? CameraOwner->GetParryStartLeftCameraTransform()
		: CameraOwner->GetParryStartRightCameraTransform();
	const FTransform MomentLocalTransform = bLeft
		? CameraOwner->GetParryMomentLeftCameraTransform()
		: CameraOwner->GetParryMomentRightCameraTransform();
	const FTransform StartWorldTransform = ZCCameraMath::ComputeCharacterRelativeTransform(Pivot, CharacterYaw, StartLocalTransform);
	const FTransform MomentWorldTransform = ZCCameraMath::ComputeCharacterRelativeTransform(Pivot, CharacterYaw, MomentLocalTransform);

	const FVector StartViewLocation = StartWorldTransform.GetLocation();
	const FRotator StartViewRotation = StartWorldTransform.Rotator();
	const FVector MomentViewLocation = MomentWorldTransform.GetLocation();
	const FRotator MomentViewRotation = MomentWorldTransform.Rotator();

	// 蒙太奇进度：AMT_Parry_L 的第一段动画为攻击序列；等待姿势阶段没有 ActiveParryMontage
	UAnimMontage* ActiveMontage = ActiveParry->GetActiveParryMontage();
	const float AttackEndTime = ActiveMontage ? UGA_Anbi_NormalAttack::ComputeAttackPhaseDuration(ActiveMontage) : 0.0f;
	const float MontageLength = ActiveMontage ? ActiveMontage->GetPlayLength() : 0.0f;
	const float MontagePosition = ActiveMontage ? ActiveParry->GetParryMontagePosition() : 0.0f;
	// 瞬间视角/震动的唯一触发时机：敌人攻击判定到达并弹刀成功（OnParrySuccess，bParrySucceeded 置位），
	// 不由动画通知或固定时刻驱动
	const bool bParryImpactArrived = ActiveParry->HasParrySucceeded();
	const bool bRecoveryStarted = bParryImpactArrived && ActiveMontage && AttackEndTime > KINDA_SMALL_NUMBER
		&& MontagePosition >= AttackEndTime;

	// 重击弹刀：定格/击退期间（State.AssistParryKnockback）相机向角色支点逐渐缩进，
	// 进度单调保留（击退结束后保持缩进位置，不回弹跳变）
	const bool bKnockbackActive = bHeavyParry && ActiveParry->IsParryKnockbackActive();
	if (bKnockbackActive)
	{
		const float KnockbackProgress = FMath::Clamp(ActiveParry->GetParryKnockbackProgress(), 0.0f, 1.0f);
		const float KnockbackAlpha = ZCCameraMath::ComputeSwitchBlendAlpha(KnockbackProgress, 1.0f);
		LightParryKnockbackPushAlpha = FMath::Max(LightParryKnockbackPushAlpha, KnockbackAlpha);
	}

	// 瞬间视角基准（重击弹刀叠加击退缩进）：位置沿相机→角色支点方向靠近，旋转朝角色支点
	FVector MomentBaseLocation = MomentViewLocation;
	FRotator MomentBaseRotation = MomentViewRotation;
	if (bHeavyParry && LightParryKnockbackPushAlpha > 0.0f)
	{
		const float KnockbackPushDistance = Config.HeavyKnockbackPushInDistance * LightParryKnockbackPushAlpha;
		MomentBaseLocation = ZCCameraMath::ComputePushInLocation(MomentViewLocation, Pivot, KnockbackPushDistance);
		MomentBaseRotation = ZCCameraMath::ComputeSwitchBlendRotation(
			MomentViewRotation,
			ZCCameraMath::ComputeLookAtRotation(MomentBaseLocation, Pivot),
			LightParryKnockbackPushAlpha);
	}

	if (bRecoveryStarted)
	{
		// 攻击序列结束：停止震动，进入收招序列自然过渡回主视角（重击从缩进后的位置回归，避免回弹跳变）
		if (LightParryCameraPhase != EZCLightParryCameraPhase::ReturningToMain)
		{
			LightParryReturnStartMontagePosition = FMath::Clamp(FMath::Max(AttackEndTime, MontagePosition), 0.0f, MontageLength);
		}
		LightParryCameraPhase = EZCLightParryCameraPhase::ReturningToMain;
		const float ReturnAlpha = ZCCameraMath::ComputeLightParryReturnAlpha(
			MontagePosition, LightParryReturnStartMontagePosition, MontageLength, Config.ReturnBlendDuration);
		OutLocation = ZCCameraMath::ComputeSwitchBlendLocation(MomentBaseLocation, MainTargetLocation, ReturnAlpha);
		OutRotation = ZCCameraMath::ComputeSwitchBlendRotation(MomentBaseRotation, MainTargetRotation, ReturnAlpha);
	}
	else if (bParryImpactArrived)
	{
		// 敌人攻击判定到达（OnParrySuccess）：从当前相机 POV 0.12s 自然过渡到瞬间视角，同时开始规律震动（幅度由大到小，持续到攻击序列结束）
		if (LightParryCameraPhase != EZCLightParryCameraPhase::MomentShaking)
		{
			LightParryMomentStartWorldTime = Now;
			LightParryMomentStartMontagePosition = MontagePosition;
			// 过渡起点 = 上一帧相机实际 POV（等待缩进后的开始视角），避免切换跳变
			LightParryMomentBlendStartLocation = PrevFrameCameraLocation;
			LightParryMomentBlendStartRotation = PrevFrameCameraRotation;
			LightParryMomentBlendStartTime = Now;
			UE_LOG(LogZCPresentation, Log,
				TEXT("[弹刀镜头] %s 敌人判定到达（OnParrySuccess）→ %.2fs 自然过渡到%s瞬间视角（当前蒙太奇位置 %.2fs / 攻击序列结束 %.2fs，初始振幅 %.1fcm / %.1f° @ %.0fHz%s）"),
				ParryKindLabel, Config.ToMomentViewBlendDuration, bLeft ? TEXT("左") : TEXT("右"), MontagePosition, AttackEndTime,
				Config.ShakeLocationAmplitude, Config.ShakeRotationAmplitude, Config.ShakeFrequency,
				bHeavyParry ? TEXT("；重击弹刀：震动前置于击退之前（瞬间震动衰减），击退期间相机向角色缩进且不震动") : TEXT("；规律震动衰减至攻击序列结束"));
		}
		LightParryCameraPhase = EZCLightParryCameraPhase::MomentShaking;

		float ShakeFactor = 0.0f;
		if (bHeavyParry)
		{
			// 重击弹刀：震动位于击退之前 —— 从判定到达起在 HeavyImpactShakeDuration 内做衰减瞬间震动（幅度由大到小到 0），
			// 之后击退期间及击退恢复播放后不再震动；击退期间仅保留相机逐渐向角色缩进
			const float SinceImpact = Now - LightParryMomentStartWorldTime;
			const float ImpactDuration = Config.HeavyImpactShakeDuration;
			if (ImpactDuration > KINDA_SMALL_NUMBER && SinceImpact < ImpactDuration)
			{
				ShakeFactor = ZCCameraMath::ComputeLightParryMomentShakeFactor(
					SinceImpact, Config.ShakeFrequency, FMath::Clamp(SinceImpact / ImpactDuration, 0.0f, 1.0f));
			}
		}
		else
		{
			float ShakeProgress = 0.0f;
			if (ActiveMontage && AttackEndTime > KINDA_SMALL_NUMBER)
			{
				const float ShakeSpan = FMath::Max(AttackEndTime - LightParryMomentStartMontagePosition, KINDA_SMALL_NUMBER);
				ShakeProgress = FMath::Clamp((MontagePosition - LightParryMomentStartMontagePosition) / ShakeSpan, 0.0f, 1.0f);
			}
			ShakeFactor = ZCCameraMath::ComputeLightParryMomentShakeFactor(
				Now - LightParryMomentStartWorldTime, Config.ShakeFrequency, ShakeProgress);
		}
		const FVector CameraRight = FRotationMatrix(MomentBaseRotation).GetScaledAxis(EAxis::Y);
		const FVector ShakeLocation = MomentBaseLocation + CameraRight * (ShakeFactor * Config.ShakeLocationAmplitude);
		const FRotator ShakeRotation = MomentBaseRotation + FRotator(
			ShakeFactor * Config.ShakeRotationAmplitude,
			ShakeFactor * Config.ShakeRotationAmplitude * 0.6f,
			0.0f);

		// 自然过渡：从判定到达瞬间的相机 POV 平滑过渡到瞬间视角目标（震动与重击击退缩进叠加在目标上；过渡期间同样生效）
		const float MomentBlendAlpha = ZCCameraMath::ComputeSwitchBlendAlpha(
			Now - LightParryMomentBlendStartTime, Config.ToMomentViewBlendDuration);
		OutLocation = ZCCameraMath::ComputeSwitchBlendLocation(
			LightParryMomentBlendStartLocation, ShakeLocation, MomentBlendAlpha);
		OutRotation = ZCCameraMath::ComputeSwitchBlendRotation(
			LightParryMomentBlendStartRotation, ShakeRotation, MomentBlendAlpha);
	}
	else
	{
		// GA 已触发、等待敌人攻击判定到达：从主视角自然过渡到开始视角，同时沿指向角色支点方向持续缩进（共 WaitPushInDistance cm）
		LightParryCameraPhase = EZCLightParryCameraPhase::WaitingMoment;
		const float PushAlpha = ZCCameraMath::ComputeLightParryWaitPushAlpha(Elapsed, Config.WaitPushInDuration);
		const FVector WaitPushedLocation = ZCCameraMath::ComputePushInLocation(
			StartViewLocation, Pivot, Config.WaitPushInDistance);
		const FVector WaitTargetLocation = ZCCameraMath::ComputeSwitchBlendLocation(
			StartViewLocation, WaitPushedLocation, PushAlpha);
		const float StartBlendAlpha = ZCCameraMath::ComputeSwitchBlendAlpha(Elapsed, Config.ToStartViewBlendDuration);
		OutLocation = ZCCameraMath::ComputeSwitchBlendLocation(
			LightParryStartPOVLocation, WaitTargetLocation, StartBlendAlpha);
		OutRotation = ZCCameraMath::ComputeSwitchBlendRotation(
			LightParryStartPOVRotation, StartViewRotation, StartBlendAlpha);
	}

	if (LightParryCameraPhase != LightParryLoggedPhase)
	{
		LightParryLoggedPhase = LightParryCameraPhase;
		UE_LOG(LogZCPresentation, Log,
			TEXT("[弹刀镜头] %s 阶段 → %s（%.2fs，%s机位，相机=%s 旋转=%s 蒙太奇 %.2fs/%.2fs 攻击段结束 %.2fs%s）"),
			ParryKindLabel, GetLightParryPhaseName(LightParryCameraPhase), Elapsed,
			bLeft ? TEXT("左") : TEXT("右"),
			*OutLocation.ToCompactString(), *OutRotation.ToCompactString(),
			MontagePosition, MontageLength, AttackEndTime,
			bHeavyParry ? *FString::Printf(TEXT("，击退缩进 %.0f%%"), LightParryKnockbackPushAlpha * 100.0f) : TEXT(""));
	}
	return true;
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

	// 轻击弹刀镜头起手需要"上一帧"的相机 POV 作为主视角过渡起点（本帧稍后会覆写 CurrentCameraLocation）
	const FVector PrevFrameCameraLocation = bStateInitialized ? CurrentCameraLocation : CameraComponent->GetComponentLocation();
	const FRotator PrevFrameCameraRotation = bStateInitialized ? CurrentCameraRotation : CameraComponent->GetComponentRotation();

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
	// 主机位基准优先取角色 Blueprint 上的 MainViewCamera 相机组件（相对胶囊中心的局部位置/旋转）：
	//   - 距离 = 局部位置长度；俯仰偏移 = 局部旋转 Pitch；偏航偏移 = 局部旋转 Yaw
	//   - 鼠标控制旋转在此基础上叠加；角色不是 AZCPlayerCharacter / 组件无效时退回 FollowConfig 默认
	float EffectiveOrbitDistance = FollowConfig.OrbitDistance;
	FRotator MainBaseRotation(FollowConfig.DefaultPitch, 0.0f, 0.0f);
	if (const AZCPlayerCharacter* PlayerTarget = Cast<AZCPlayerCharacter>(Target))
	{
		const FTransform MainLocalTransform = PlayerTarget->GetMainViewCameraTransform();
		const float MainLocalDistance = static_cast<float>(MainLocalTransform.GetLocation().Size());
		if (MainLocalDistance > KINDA_SMALL_NUMBER)
		{
			EffectiveOrbitDistance = MainLocalDistance;
			const FRotator MainLocalRotation = MainLocalTransform.Rotator();
			MainBaseRotation = FRotator(MainLocalRotation.Pitch, MainLocalRotation.Yaw, 0.0f);
		}
	}
	const FRotator OrbitRotation = ZCCameraMath::ComputeOrbitRotationWithBase(
		PlayerController->GetControlRotation(), MainBaseRotation, FollowConfig.MinPitch, FollowConfig.MaxPitch);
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
		Pivot, OrbitRotation, EffectiveOrbitDistance);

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
	// 轻击弹刀（GA_Parry_L）镜头序列优先接管 POV；结束/被打断时立刻切回主视角（DesiredLocation / TargetDesiredRotation）
	FVector ParryCameraLocation = FVector::ZeroVector;
	FRotator ParryCameraRotation = FRotator::ZeroRotator;
	if (UpdateLightParryCamera(
		World, Target, PrevFrameCameraLocation, PrevFrameCameraRotation,
		DesiredLocation, TargetDesiredRotation, World->GetTimeSeconds(),
		ParryCameraLocation, ParryCameraRotation))
	{
		FinalLocation = ParryCameraLocation;
		CurrentCameraLocation = ParryCameraLocation;
		CurrentCameraRotation = ParryCameraRotation;
		CurrentFOV = FollowConfig.BaseFOV;
		ShakeLocationOffset = FVector::ZeroVector;
		ShakeRotationOffset = FRotator::ZeroRotator;
	}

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
