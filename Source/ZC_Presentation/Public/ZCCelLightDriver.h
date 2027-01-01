// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ZCCelLightDriver.generated.h"

class ADirectionalLight;
class UMeshComponent;
class UMaterialInstanceDynamic;

/**
 * 卡通渲染光照驱动器（ZC_Presentation）。
 *
 * 背景：角色卡通材质 M_CelShader_Character 是 Unlit 材质，不吃引擎实时光照。
 * 它需要的"太阳/月亮方向、颜色、强度，以及脸部朝向"全部由本驱动器的每帧写入：
 *   1. 读取 SunLight（DirectionalLight）的 ForwardVector / RightVector / LightColor / Intensity；
 *      约定材质侧 L = -Vector，所以这里写入的 Cel_SunVector 就是【光的传播方向】(= ForwardVector)。
 *   2. 自动收集关卡里所有 ACharacter 的骨骼网格（也可用 ExtraTargets 追加非角色网格），
 *      为其中使用卡通材质的槽位创建 MID（CreateDynamicMaterialInstance），并写入光照参数。
 *   3. 同时把每个目标 Actor 的 Forward/Right 写入 Cel_FaceForward / Cel_FaceRight，
 *      供材质里的脸部 SDF 阴影（MF_Cel_FaceShadow 等价逻辑）计算光方位角。
 *
 * 用法：直接在关卡里拖入一个本 Actor（或放进测试地图），把 SunLight 指向关卡的 DirectionalLight 即可；
 *       不写任何 MPC 资产，也不需要改角色蓝图。数值细节与参数名见交付包 manifest.json。
 *
 * 注意：本类只写材质参数（表现层数据），不反向影响战斗/角色逻辑，符合 ZC_Presentation 的依赖红线。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_PRESENTATION_API AZCCelLightDriver : public AActor
{
	GENERATED_BODY()

public:
	AZCCelLightDriver();

	virtual void Tick(float DeltaSeconds) override;

	/** 编辑器视口（非 PIE）也要驱动：否则编辑器里看到的永远是材质默认光向/默认脸部朝向 */
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

	/** 主光（太阳）：只当数据源读取，不依赖它照亮角色（角色走 Unlit 材质） */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "ZC|CelLight")
	TObjectPtr<ADirectionalLight> SunLight;

	/** 副光（月亮/夜景），留空则月亮强度按 0 写入，角色自动回退到太阳光 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "ZC|CelLight")
	TObjectPtr<ADirectionalLight> MoonLight;

	/** true：自动收集关卡里所有 ACharacter（玩家/敌人）的骨骼网格；false：只用 ExtraTargets */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|CelLight")
	bool bAutoCollectCharacters = true;

	/** 额外需要驱动的网格所属 Actor（比如非 ACharacter 的展示模型、测试用 SkeletalMeshActor） */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "ZC|CelLight")
	TArray<TObjectPtr<AActor>> ExtraTargets;

	/**
	 * 灯光强度归一化基准：DirectionalLight.Intensity（UE 默认 10 lux）除以此值后写入 Cel_SunIntensity / Cel_MoonIntensity。
	 * 材质侧把 Cel_SunIntensity 当"相对强度"直接乘颜色（期望 ≈1.0），不归一化会把 10 倍亮度乘进颜色导致过曝。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|CelLight", meta = (ClampMin = "0.01"))
	float LightIntensityNormalization = 10.0f;

	/** 立即应用一次光照（编辑器里改完灯方向/颜色后可点按钮预览，不依赖 PIE） */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "ZC|CelLight")
	void ApplyLightingOnce();

private:
	/** 每个被驱动的网格组件缓存 */
	struct FCelBindingList
	{
		/** 上次扫描时该网格的材质槽数量（变化时重建 MID） */
		int32 ScannedSlots = 0;
		/** 只记录命中卡通材质的槽位对应的 MID（按槽位顺序） */
		TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> MIDs;
	};

	/** 收集目标网格：ACharacter 的骨骼网格 + ExtraTargets 上的所有 MeshComponent */
	void CollectTargetMeshes(TArray<UMeshComponent*>& OutMeshes) const;

	/** 确保该网格上使用卡通材质的槽位都有 MID（首次/槽位变化时创建，其余帧复用） */
	void EnsureMIDs(UMeshComponent* Mesh);

	/** 把一帧的光照与朝向数据推到该网格的全部 MID 上 */
	void PushLightingToMesh(
		UMeshComponent* Mesh,
		const FLinearColor& SunVec,
		const FLinearColor& SunColor,
		float SunIntensity,
		const FLinearColor& MoonVec,
		const FLinearColor& MoonColor,
		float MoonIntensity);

	/** 强引用所有创建的 MID，防止被 GC（组件槽位自身也会引用，这里是双保险） */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CreatedMIDs;

	/** MeshComponent -> 该网格的 MID 列表 */
	TMap<TWeakObjectPtr<UMeshComponent>, FCelBindingList> MeshMIDCache;
};
