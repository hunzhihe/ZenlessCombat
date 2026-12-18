// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZCStaggerBarSubsystem.generated.h"

class UZCStaggerBarWidgetComponent;

/**
 * 失衡条表现子系统（世界子系统，只在实际游玩世界 PIE / Game 创建）。
 *
 * 职责：把"数据（ZC_Combat）"和"表现（ZC_UI）"接起来，同时保持模块依赖单向：
 *   ZC_AI / 战斗模块完全不感知 UI；本子系统在战斗开始时扫描并监听后续生成的 Actor，
 *   给拥有可失衡 UZCCombatComponent（bCanBeStaggered=true，当前即敌人）的 Actor
 *   自动挂一个 UZCStaggerBarWidgetComponent（头顶世界空间失衡条）。
 *
 * 以后 UI 资源就绪时：改 UZCCombatUISettings 的 StaggerBarWidgetClass（项目设置 → Combat UI）
 * 指向 WBP 子类即可整体替换，本子系统与战斗代码都不用动。
 */
UCLASS()
class ZC_UI_API UZCStaggerBarSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/**
	 * 为指定 Actor 挂一个头顶失衡条（幂等）。
	 * 仅对拥有 UZCCombatComponent 且 bCanBeStaggered=true 的 Actor 生效，否则返回 nullptr。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|UI|StaggerBar")
	UZCStaggerBarWidgetComponent* AttachStaggerBar(AActor* Actor);

	/** 该 Actor 当前是否已挂失衡条 */
	UFUNCTION(BlueprintPure, Category = "ZC|UI|StaggerBar")
	bool HasStaggerBar(const AActor* Actor) const;

protected:
	/** 只在 PIE / 独立游戏世界创建，避免编辑器预览/资源编辑器世界出现失衡条 */
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** 给世界里已存在的可失衡 Actor 补挂 */
	void AttachToExistingActors();

	/** 世界后续生成的 Actor 回调 */
	void HandleActorSpawned(AActor* SpawnedActor);

	/** Actor → 失衡条组件（均为弱引用：组件由 Actor 的 InstanceComponents 持有生命周期） */
	TMap<TWeakObjectPtr<AActor>, TWeakObjectPtr<UZCStaggerBarWidgetComponent>> Bars;

	FDelegateHandle ActorSpawnedHandle;
};
