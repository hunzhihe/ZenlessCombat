// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCStaggerBarWidgetComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "ZCCombatComponent.h"
#include "ZCStaggerBarWidget.h"
#include "ZCLogChannels.h"

UZCStaggerBarWidgetComponent::UZCStaggerBarWidgetComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	// 默认就是"无资源可用"的兜底形态：世界空间圆角条，后续可在项目设置里整体换成 WBP
	SetWidgetSpace(EWidgetSpace::World);
	SetWidgetClass(UZCStaggerBarWidget::StaticClass());
	SetDrawSize(FVector2D(90.0, 9.0));
	SetPivot(FVector2D(0.5f, 0.5f));
	SetGeometryMode(EWidgetGeometryMode::Plane);
	SetTwoSided(true);
	SetBlendMode(EWidgetBlendMode::Transparent);
	SetBackgroundColor(FLinearColor::Transparent);
	SetDrawAtDesiredSize(false);
	SetManuallyRedraw(false);
	SetTickWhenOffscreen(true);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCastShadow(false);
	SetVisibility(false);

	// 必须保持 TickMode=Enabled：Automatic 模式下基类会在 Widget 不可见时把组件 Tick 关掉，
	// 那样本条就再也没机会轮询到"重新可见"的数据了（可见性由我们自己按视图数据切换）
	SetTickMode(ETickMode::Enabled);
}

void UZCStaggerBarWidgetComponent::ConfigureBar(
	TSubclassOf<UZCStaggerBarWidget> InWidgetClass,
	const FVector2D& InDrawSize,
	const FVector& InOffset,
	bool bInBillboardToCamera)
{
	// 只接受 UZCStaggerBarWidget 及其子类（含未来 WBP）；不合法则保留构造函数里的 C++ 兜底类
	if (InWidgetClass && InWidgetClass->IsChildOf(UZCStaggerBarWidget::StaticClass()))
	{
		SetWidgetClass(InWidgetClass);
	}

	if (InDrawSize.X >= 1.0f && InDrawSize.Y >= 1.0f)
	{
		SetDrawSize(InDrawSize);
	}

	BarOffset = InOffset;
	bBillboardToCamera = bInBillboardToCamera;
}

void UZCStaggerBarWidgetComponent::BeginPlay()
{
	Super::BeginPlay();

	RefreshFromOwner();
}

void UZCStaggerBarWidgetComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	// 先刷新朝向与数据，再交给基类（WidgetComponent）把最新数据画进 RenderTarget，避免晚一帧显示
	UpdateFacing();
	RefreshFromOwner();
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

void UZCStaggerBarWidgetComponent::UpdateFacing()
{
	if (!bBillboardToCamera)
	{
		return;
	}

	const APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!CameraManager)
	{
		return;
	}

	// 与头顶"!"预警标同一约定：组件 +X 指向相机（Widget 平面法线为 +X）
	const FVector ToCamera = CameraManager->GetCameraLocation() - GetComponentLocation();
	if (!ToCamera.IsNearlyZero(0.01f))
	{
		SetWorldRotation(ToCamera.Rotation());
	}
}

void UZCStaggerBarWidgetComponent::RefreshFromOwner()
{
	if (!SourceCombat.IsValid())
	{
		AActor* Owner = GetOwner();
		SourceCombat = Owner ? Owner->FindComponentByClass<UZCCombatComponent>() : nullptr;
		if (!SourceCombat.IsValid())
		{
			ApplyVisibility(false);
			return;
		}
	}

	const FZCStaggerBarViewData Data = SourceCombat->GetStaggerBarViewData();
	if (!bHasCachedViewData || !CachedViewData.IsNearlyEqual(Data) || !bWidgetSynced)
	{
		CachedViewData = Data;
		bHasCachedViewData = true;
		bWidgetSynced = PushViewDataToWidget(Data);
	}

	ApplyVisibility(Data.bVisible);
}

void UZCStaggerBarWidgetComponent::ApplyVisibility(bool bWantVisible)
{
	if (bWantVisible != IsVisible())
	{
		SetVisibility(bWantVisible);

		// 只在可见性切换时打日志（首次累积 / 失衡结束清零 / 死亡），避免每帧刷屏
		UE_LOG(LogZCUI, Log, TEXT("[失衡条] %s 头顶失衡条%s"),
			GetOwner() ? *GetOwner()->GetName() : TEXT("未知"), bWantVisible ? TEXT("显示") : TEXT("隐藏"));
	}
}

bool UZCStaggerBarWidgetComponent::PushViewDataToWidget(const FZCStaggerBarViewData& Data)
{
	UZCStaggerBarWidget* BarWidget = Cast<UZCStaggerBarWidget>(GetWidget());
	if (!BarWidget)
	{
		return false;
	}

	BarWidget->SetViewData(Data);
	return true;
}
