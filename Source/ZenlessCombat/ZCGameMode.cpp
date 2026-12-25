// Copyright (c) ZenlessCombat. All Rights Reserved.

/**
 * 阶段一 GameMode 实现。
 *
 * StartPlay 时会在玩家前方生成一个测试敌人，目的是让"攻击 → 命中 → 扣血"
 * 这条链路无需手动摆关卡即可验证。正式关卡流程（阶段六）会替换掉这段调试逻辑：
 * 改为读取关卡配置、控制战斗开始/结束与刷怪，而不是无脑生成一个木桩。
 */
#include "ZCGameMode.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "ZCBaseEnemy.h"
#include "ZCPlayerCharacter.h"
#include "ZCTeamSubsystem.h"
#include "ZCLogChannels.h"

AZCGameMode::AZCGameMode()
{
	// 默认 Pawn 用项目角色；PlayerController 暂用引擎默认实现
	DefaultPawnClass = AZCPlayerCharacter::StaticClass();

	// 测试目标默认用敌人基类
	DebugTargetClass = AZCBaseEnemy::StaticClass();
}

void AZCGameMode::StartPlay()
{
	Super::StartPlay();

	// 阶段五：以默认玩家 Pawn 为 1 号位初始化三人小队（其余队员自动生成并休眠）
	if (AZCPlayerCharacter* Leader = Cast<AZCPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		if (UZCTeamSubsystem* TeamSubsystem = GetWorld() ? GetWorld()->GetSubsystem<UZCTeamSubsystem>() : nullptr)
		{
			TeamSubsystem->InitializeTeam(Leader);
		}
	}

	if (bSpawnDebugTarget)
	{
		SpawnDebugTarget();
	}

#if !UE_BUILD_SHIPPING
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 14.0f, FColor::Cyan,
			TEXT("[ZC 阶段五] WASD移动 / 左键 普攻·连携·支援突击 / 左Shift 闪避 / Q 弹刀 / 右键 分支技(能量够=完美技能) / R 终结技 / Tab·1·2·3 换人（敌人前摇中换人=换人弹刀，耗1支援点） | ZCDebugFillResources / ZCDebugTeam"));
	}
#endif
}

void AZCGameMode::SpawnDebugTarget()
{
	UWorld* World = GetWorld();
	if (!World || !DebugTargetClass)
	{
		return;
	}

	// 已有目标（或已失效但存在）时不再重复生成
	if (SpawnedDebugTarget.IsValid())
	{
		return;
	}

	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!PlayerPawn)
	{
		UE_LOG(LogZC, Warning, TEXT("[GameMode] 找不到玩家 Pawn，跳过测试目标生成"));
		return;
	}

	// 生成在玩家正前方；朝向面对玩家，方便观察受击表现
	const FVector SpawnLocation = PlayerPawn->GetActorLocation()
		+ PlayerPawn->GetActorForwardVector() * DebugTargetDistance;

	const FRotator SpawnRotation = FRotator(
		0.0f,
		(PlayerPawn->GetActorLocation() - SpawnLocation).Rotation().Yaw,
		0.0f);

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	AActor* SpawnedActor = World->SpawnActor<AActor>(DebugTargetClass, SpawnLocation, SpawnRotation, SpawnParameters);
	if (!SpawnedActor)
	{
		UE_LOG(LogZC, Warning, TEXT("[GameMode] 测试目标生成失败"));
		return;
	}

	SpawnedDebugTarget = SpawnedActor;

	UE_LOG(LogZC, Log, TEXT("[GameMode] 已在玩家前方 %.0f 处生成测试目标 %s"),
		DebugTargetDistance, *SpawnedActor->GetName());
}
