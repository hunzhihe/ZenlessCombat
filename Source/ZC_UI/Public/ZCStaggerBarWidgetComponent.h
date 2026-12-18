// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "ZCStaggerViewTypes.h"
#include "ZCStaggerBarWidgetComponent.generated.h"

class UZCCombatComponent;
class UZCStaggerBarWidget;

/**
 * 世界空间失衡条组件：挂在角色（目前为敌人）头顶，把 UZCCombatComponent 的失衡数据
 * 推给 UZCStaggerBarWidget（或未来 WBP 子类）显示。
 *
 * 数据流（单向，不改战斗数据）：
 *   UZCCombatComponent::GetStaggerBarViewData()（数据源）
 *     → 本组件每帧/事件比对 FZCStaggerBarViewData 快照
 *     → UZCStaggerBarWidget::SetViewData（绘制 / 蓝图钩子）
 *
 * 说明：
 *   - 世界空间平面 + 每帧朝相机旋转（公告板），尺寸单位 cm，随距离自然透视缩放；
 *   - 可见性完全由视图数据 bVisible 决定（未挨打 / 已死亡不显示）；
 *   - 由 UZCStaggerBarSubsystem 自动挂到可失衡角色上，不需要在蓝图/角色类里手动添加。
 */
UCLASS(BlueprintType, ClassGroup = (ZC), meta = (BlueprintSpawnableComponent))
class ZC_UI_API UZCStaggerBarWidgetComponent : public UWidgetComponent
{
	GENERATED_BODY()

public:
	UZCStaggerBarWidgetComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/**
	 * 注册前配置（由 UZCStaggerBarSubsystem 按项目设置 UZCCombatUISettings 调用）：
	 * 指定 Widget 类（WBP 或 C++ 兜底）、世界尺寸、相对偏移、是否公告板面向相机。
	 */
	void ConfigureBar(
		TSubclassOf<UZCStaggerBarWidget> InWidgetClass,
		const FVector2D& InDrawSize,
		const FVector& InOffset,
		bool bInBillboardToCamera);

	/** 立即从宿主战斗组件拉取一次失衡数据并刷新（Tick 每帧也会调用） */
	UFUNCTION(BlueprintCallable, Category = "ZC|UI|StaggerBar")
	void RefreshFromOwner();

	/** 当前缓存的视图数据（最近一次推给 Widget 的快照） */
	UFUNCTION(BlueprintPure, Category = "ZC|UI|StaggerBar")
	FZCStaggerBarViewData GetCachedViewData() const { return CachedViewData; }

	/** 相对 Actor 根组件（胶囊中心）的偏移（cm），默认头顶上方 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|UI|StaggerBar")
	FVector BarOffset = FVector(0.0, 0.0, 140.0);

	/** 是否每帧面向玩家相机（世界空间公告板） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|UI|StaggerBar")
	bool bBillboardToCamera = true;

protected:
	/** 每帧把条的平面转向玩家相机（+X 为条的正面朝向） */
	void UpdateFacing();

	/** 应用可见性（仅在变化时调用 SetVisibility） */
	void ApplyVisibility(bool bVisible);

	/** 把视图数据推给当前 Widget；返回是否成功（Widget 尚未创建时返回 false，后续 Tick 会重试） */
	bool PushViewDataToWidget(const FZCStaggerBarViewData& Data);

private:
	/** 宿主的战斗组件（缓存；宿主销毁后失效） */
	TWeakObjectPtr<UZCCombatComponent> SourceCombat;

	/** 最近一次推送给 Widget 的视图数据 */
	FZCStaggerBarViewData CachedViewData;

	/** 是否已有缓存数据（避免首次 0 值与"不可见"混淆） */
	bool bHasCachedViewData = false;

	/** Widget 是否已成功同步到最新数据（Widget 晚于组件创建时靠它触发补推） */
	bool bWidgetSynced = false;
};
