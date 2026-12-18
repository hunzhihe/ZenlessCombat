// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCStaggerBarSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "ZCCombatComponent.h"
#include "ZCCombatUISettings.h"
#include "ZCStaggerBarWidget.h"
#include "ZCStaggerBarWidgetComponent.h"
#include "ZCLogChannels.h"

bool UZCStaggerBarSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// 只在实际游玩的世界（PIE / 独立运行）创建；编辑器预览、资源编辑器世界不挂条
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UZCStaggerBarSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const UZCCombatUISettings* Settings = GetDefault<UZCCombatUISettings>();
	if (!Settings || !Settings->bEnableWorldStaggerBar)
	{
		return;
	}

	// 关卡里已有的角色先补挂
	AttachToExistingActors();

	// 之后动态生成的 Actor（GameMode 刷怪 / 后续刷怪系统）在生成完成时自动补挂
	ActorSpawnedHandle = InWorld.AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &UZCStaggerBarSubsystem::HandleActorSpawned));
}

void UZCStaggerBarSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (ActorSpawnedHandle.IsValid())
		{
			World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
		}
	}
	ActorSpawnedHandle.Reset();
	Bars.Reset();

	Super::Deinitialize();
}

void UZCStaggerBarSubsystem::AttachToExistingActors()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AttachStaggerBar(*It);
	}
}

void UZCStaggerBarSubsystem::HandleActorSpawned(AActor* SpawnedActor)
{
	AttachStaggerBar(SpawnedActor);
}

UZCStaggerBarWidgetComponent* UZCStaggerBarSubsystem::AttachStaggerBar(AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return nullptr;
	}

	if (const TWeakObjectPtr<UZCStaggerBarWidgetComponent>* Existing = Bars.Find(Actor))
	{
		if (Existing->IsValid())
		{
			return Existing->Get();
		}
	}

	// 只给"会进入失衡"的角色挂头顶条：当前敌人 bCanBeStaggered=true，玩家 false（不挂头顶条）
	const UZCCombatComponent* CombatComponent = Actor->FindComponentByClass<UZCCombatComponent>();
	if (!CombatComponent || !CombatComponent->bCanBeStaggered)
	{
		return nullptr;
	}

	USceneComponent* RootComponent = Actor->GetRootComponent();
	if (!RootComponent)
	{
		return nullptr;
	}

	const UZCCombatUISettings* Settings = GetDefault<UZCCombatUISettings>();

	UZCStaggerBarWidgetComponent* Bar = NewObject<UZCStaggerBarWidgetComponent>(Actor, NAME_None, RF_Transient);
	Bar->ConfigureBar(
		Settings ? Settings->StaggerBarWidgetClass.LoadSynchronous() : nullptr,
		Settings ? Settings->StaggerBarDrawSize : FVector2D(90.0, 9.0),
		Settings ? Settings->StaggerBarOffset : FVector(0.0, 0.0, 140.0),
		Settings ? Settings->bBillboardToCamera : true);

	Actor->AddInstanceComponent(Bar);
	Bar->RegisterComponent();
	Bar->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepRelativeTransform);
	Bar->SetRelativeLocation(Bar->BarOffset);

	Bars.Add(Actor, Bar);

	UE_LOG(LogZCUI, Log, TEXT("[失衡条] 为 %s 挂载头顶失衡条（Widget=%s，尺寸 %.0fx%.0f cm，偏移 Z=%.0f）"),
		*Actor->GetName(), *GetNameSafe(Bar->GetWidgetClass()), Bar->GetDrawSize().X, Bar->GetDrawSize().Y, Bar->BarOffset.Z);

	return Bar;
}

bool UZCStaggerBarSubsystem::HasStaggerBar(const AActor* Actor) const
{
	if (!Actor)
	{
		return false;
	}

	const TWeakObjectPtr<UZCStaggerBarWidgetComponent>* Found = Bars.Find(TWeakObjectPtr<AActor>(const_cast<AActor*>(Actor)));
	return Found && Found->IsValid();
}
