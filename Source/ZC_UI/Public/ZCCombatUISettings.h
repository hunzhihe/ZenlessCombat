// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ZCCombatUISettings.generated.h"

class UZCStaggerBarWidget;

/**
 * 战斗 UI 项目设置（项目设置 → 游戏 → Combat UI，写入 DefaultGame.ini）。
 *
 * 这里是"以后准备好的 UI 资源"的统一接入点：
 *   - 世界空间失衡条默认用 C++ 兜底样式（UZCStaggerBarWidget，无美术依赖，PIE 直接可见）；
 *   - 等 WBP_StaggerBar / 贴图等资源就绪后，把 StaggerBarWidgetClass 指到该 WBP 子类即可全局替换，
 *     不用改敌人或 C++ 代码；
 *   - 若只是换贴图：在 UZCStaggerBarWidget 的蓝图子类类默认值里填
 *     BackgroundTexture / FillTexture / FrameTexture，同样不必自建控件树。
 */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "ZC Combat UI"))
class ZC_UI_API UZCCombatUISettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UZCCombatUISettings();

	/** 世界空间敌人头顶失衡条总开关（关闭后只保留战斗事件，不创建头顶条组件） */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "StaggerBar")
	bool bEnableWorldStaggerBar = true;

	/**
	 * 失衡条 Widget 类，必须继承 UZCStaggerBarWidget。
	 * 留空 = C++ 兜底 UZCStaggerBarWidget（纯色圆角条）。
	 */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "StaggerBar")
	TSoftClassPtr<UZCStaggerBarWidget> StaggerBarWidgetClass;

	/** 世界空间失衡条尺寸（宽 × 高，cm） */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "StaggerBar", meta = (ClampMin = "1.0"))
	FVector2D StaggerBarDrawSize = FVector2D(90.0, 9.0);

	/** 相对 Actor 根组件（胶囊中心）的偏移（cm）；Z=140 约在头顶上方 */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "StaggerBar")
	FVector StaggerBarOffset = FVector(0.0, 0.0, 140.0);

	/** 是否让失衡条每帧面向玩家相机（世界空间公告板） */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "StaggerBar")
	bool bBillboardToCamera = true;
};
