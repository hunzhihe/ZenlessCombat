// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCCameraSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "ZCCameraDataAsset.h"
#include "ZCCombatCameraDirector.h"
#include "ZCCombatComponent.h"
#include "ZCLogChannels.h"
#include "ZCPlayerCharacter.h"
#include "ZCTeamSubsystem.h"

UZCCameraSubsystem::UZCCameraSubsystem()
{
	// 默认从固定路径软加载相机数据资产；找不到时导演使用内置默认参数
	CameraDataAsset = TSoftObjectPtr<UZCCameraDataAsset>(
		FSoftObjectPath(TEXT("/Game/zzz/Data/DA_Camera.DA_Camera")));
}

bool UZCCameraSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	// 只在游戏 / PIE 世界创建；编辑器预览、关卡编辑器等世界不生成相机导演
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		return World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE;
	}
	return false;
}

void UZCCameraSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (UZCTeamSubsystem* TeamSubsystem = InWorld.GetSubsystem<UZCTeamSubsystem>())
	{
		TeamSubsystem->OnTeamSwitched.AddDynamic(this, &UZCCameraSubsystem::HandleTeamSwitched);
	}

	EnsureCameraDirector();

	// 下一帧再兜底一次：确保 GameMode 初始化小队的顺序不影响 ViewTarget 接管与首个角色的事件绑定
	InWorld.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &UZCCameraSubsystem::EnsureCameraDirector));
	InWorld.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &UZCCameraSubsystem::BindActiveMemberCombatEvents));

	UE_LOG(LogZCPresentation, Log, TEXT("[相机] 相机子系统已启动（观察模式=%d：0=换人跟随新角色，1=换人不移动相机）"),
		bObserveSwitchAnimations ? 1 : 0);
}

void UZCCameraSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (UZCTeamSubsystem* TeamSubsystem = World->GetSubsystem<UZCTeamSubsystem>())
		{
			TeamSubsystem->OnTeamSwitched.RemoveDynamic(this, &UZCCameraSubsystem::HandleTeamSwitched);
		}
	}

	if (UZCCombatComponent* BoundCombat = BoundCombatComponent.Get())
	{
		BoundCombat->OnParrySuccess.RemoveDynamic(this, &UZCCameraSubsystem::HandleParrySuccess);
		BoundCombat->OnPerfectDodge.RemoveDynamic(this, &UZCCameraSubsystem::HandlePerfectDodge);
	}
	BoundCombatComponent = nullptr;
	CameraDirector = nullptr;

	Super::Deinitialize();
}

void UZCCameraSubsystem::EnsureCameraDirector()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* PlayerController = World->GetFirstPlayerController();
	if (!PlayerController)
	{
		return;
	}

	if (!IsValid(CameraDirector))
	{
		// 从当前镜头 POV 起步接管，避免切 ViewTarget 第一帧跳变
		FVector StartLocation = PlayerController->GetFocalLocation();
		FRotator StartRotation = PlayerController->GetControlRotation();
		float StartFOV = 90.0f;
		if (PlayerController->PlayerCameraManager)
		{
			StartLocation = PlayerController->PlayerCameraManager->GetCameraLocation();
			StartRotation = PlayerController->PlayerCameraManager->GetCameraRotation();
			StartFOV = PlayerController->PlayerCameraManager->GetFOVAngle();
		}

		FActorSpawnParameters SpawnParameters;
		SpawnParameters.Owner = nullptr;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		CameraDirector = World->SpawnActor<AZCCombatCameraDirector>(
			AZCCombatCameraDirector::StaticClass(), StartLocation, StartRotation, SpawnParameters);
		if (!CameraDirector)
		{
			UE_LOG(LogZCPresentation, Warning, TEXT("[相机] 生成独立相机导演失败（%s）"), *GetName());
			return;
		}

		// 相机数据资产（存在则覆盖导演默认参数：主机位 / 换人 / 轻击弹刀镜头）
		if (UZCCameraDataAsset* LoadedData = CameraDataAsset.LoadSynchronous())
		{
			CameraDirector->ApplyCameraData(LoadedData);
		}
		else
		{
			UE_LOG(LogZCPresentation, Log, TEXT("[相机] 未找到相机数据资产 %s，使用导演内置默认相机参数"),
				*CameraDataAsset.ToString());
		}

		CameraDirector->InitializeCameraPOV(StartLocation, StartRotation, StartFOV);
		UE_LOG(LogZCPresentation, Log, TEXT("[相机] 已生成独立相机导演 %s（起始 POV：%s，FOV %.0f）"),
			*CameraDirector->GetName(), *StartLocation.ToCompactString(), StartFOV);
	}

	// 关闭控制器自动切镜头（否则 Possess/换人时会把 ViewTarget 切回角色的 SpringArm 相机）
	PlayerController->bAutoManageActiveCameraTarget = false;
	if (PlayerController->GetViewTarget() != CameraDirector)
	{
		PlayerController->SetViewTarget(CameraDirector);
		UE_LOG(LogZCPresentation, Log, TEXT("[相机] ViewTarget 已切到相机导演 %s（已关闭 PlayerController 自动切镜头）"),
			*CameraDirector->GetName());
	}
}

void UZCCameraSubsystem::HandleTeamSwitched(int32 FromIndex, int32 ToIndex)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	EnsureCameraDirector();

	UZCTeamSubsystem* TeamSubsystem = World->GetSubsystem<UZCTeamSubsystem>();
	if (!TeamSubsystem || !CameraDirector)
	{
		return;
	}

	AActor* FromActor = TeamSubsystem->GetMember(FromIndex);
	AActor* ToActor = TeamSubsystem->GetMember(ToIndex);

	if (bObserveSwitchAnimations)
	{
		// 观察模式：不切换跟随目标、不推动换人镜头时间轴 —— 相机原地不动，方便看入场/退场动画
		UE_LOG(LogZCPresentation, Log, TEXT("[相机] 观察模式：换人 %d → %d 时保持相机不动（当前跟随 %s）"),
			FromIndex + 1, ToIndex + 1,
			CameraDirector->GetEffectiveFollowTarget() ? *CameraDirector->GetEffectiveFollowTarget()->GetName() : TEXT("无"));
	}
	else if (ToActor)
	{
		CameraDirector->BeginTeamSwitch(FromActor, ToActor);
	}

	// 新上场角色的战斗事件（弹刀 / 完美闪避）接到镜头震动
	BindActiveMemberCombatEvents();
}

void UZCCameraSubsystem::BindActiveMemberCombatEvents()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	AZCPlayerCharacter* ActiveMember = nullptr;
	if (UZCTeamSubsystem* TeamSubsystem = World->GetSubsystem<UZCTeamSubsystem>())
	{
		ActiveMember = TeamSubsystem->GetActiveMember();
	}
	if (!ActiveMember)
	{
		ActiveMember = Cast<AZCPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	}

	UZCCombatComponent* CombatComponent = ActiveMember ? ActiveMember->FindComponentByClass<UZCCombatComponent>() : nullptr;
	if (BoundCombatComponent.Get() == CombatComponent)
	{
		return;
	}

	if (UZCCombatComponent* OldCombat = BoundCombatComponent.Get())
	{
		OldCombat->OnParrySuccess.RemoveDynamic(this, &UZCCameraSubsystem::HandleParrySuccess);
		OldCombat->OnPerfectDodge.RemoveDynamic(this, &UZCCameraSubsystem::HandlePerfectDodge);
	}

	BoundCombatComponent = CombatComponent;
	if (CombatComponent)
	{
		CombatComponent->OnParrySuccess.AddDynamic(this, &UZCCameraSubsystem::HandleParrySuccess);
		CombatComponent->OnPerfectDodge.AddDynamic(this, &UZCCameraSubsystem::HandlePerfectDodge);
		UE_LOG(LogZCPresentation, Log, TEXT("[相机] 已绑定 %s 的战斗反馈（弹刀 / 完美闪避 → 镜头震动）"), *CombatComponent->GetOwner()->GetName());
	}
}

void UZCCameraSubsystem::HandleParrySuccess(AActor* Attacker)
{
	PlayCameraShake(ParryShake);
	UE_LOG(LogZCPresentation, Log, TEXT("[相机] 弹刀成功（%s）→ 镜头冲击（位置 %.1fcm / 旋转 %.2f° / %.2fs）"),
		Attacker ? *Attacker->GetName() : TEXT("未知"), ParryShake.LocationAmplitude, ParryShake.RotationAmplitude, ParryShake.Duration);
}

void UZCCameraSubsystem::HandlePerfectDodge(AActor* Attacker)
{
	PlayCameraShake(PerfectDodgeShake);
	UE_LOG(LogZCPresentation, Log, TEXT("[相机] 完美闪避（%s）→ 轻微镜头震动（位置 %.1fcm / 旋转 %.2f° / %.2fs）"),
		Attacker ? *Attacker->GetName() : TEXT("未知"), PerfectDodgeShake.LocationAmplitude, PerfectDodgeShake.RotationAmplitude, PerfectDodgeShake.Duration);
}

void UZCCameraSubsystem::PlayCameraShake(const FZCCameraShakeParams& ShakeParams)
{
	if (!IsValid(CameraDirector))
	{
		EnsureCameraDirector();
	}
	if (CameraDirector)
	{
		CameraDirector->AddShake(ShakeParams);
	}
}

void UZCCameraSubsystem::LogCameraState() const
{
	UE_LOG(LogZCPresentation, Log, TEXT("[相机] 子系统状态：导演=%s 观察模式=%d 已绑定战斗组件=%s"),
		CameraDirector ? *CameraDirector->GetName() : TEXT("无"),
		bObserveSwitchAnimations ? 1 : 0,
		BoundCombatComponent.IsValid() ? *BoundCombatComponent->GetOwner()->GetName() : TEXT("无"));
	if (CameraDirector)
	{
		CameraDirector->LogCameraState();
	}
}
