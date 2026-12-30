// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ZCCombatCameraTypes.h"
#include "ZCCameraDataAsset.generated.h"

/**
 * 独立战斗相机系统的数据资产（ZC_Presentation）。
 *
 * 把相机参数集中到一个可在内容浏览器里新建/编辑的 UPrimaryDataAsset：
 *   - 常规主机位（环绕距离 / 默认俯仰 / FOV / 跟随速度 / 敌人焦点 / 碰撞）
 *   - 普通换人镜头时间轴
 *   - 轻击弹刀（GA_Parry_L）镜头：开始视角 / 瞬间视角 / 缩进 / 保持 / 震动 / 收招回归
 *
 * 用法：内容浏览器右键 → 杂项 → 数据资产 → ZCCameraDataAsset，保存到
 * /Game/zzz/Data/DA_Camera（相机子系统默认按该路径软加载；也可在子系统 CameraDataAsset 指定其他资产）。
 * 资产不存在时，相机导演使用自身内置默认值（与 CDO 一致）。
 */
UCLASS(BlueprintType)
class ZC_PRESENTATION_API UZCCameraDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** 常规主机位配置（600cm 环绕、-45° 默认俯仰、FOV 等） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|相机", meta = (ShowOnlyInnerProperties))
	FZCCameraFollowConfig FollowConfig;

	/** 普通换人镜头时间轴配置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|相机", meta = (ShowOnlyInnerProperties))
	FZCCameraSwitchConfig SwitchConfig;

	/** 轻击弹刀（GA_Parry_L）镜头过渡配置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|相机", meta = (ShowOnlyInnerProperties))
	FZCLightParryCameraConfig LightParryCamera;
};
