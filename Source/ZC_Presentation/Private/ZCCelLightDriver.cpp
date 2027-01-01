// Copyright (c) ZenlessCombat. All Rights Reserved.

/**
 * 卡通渲染光照驱动器实现（ZC_Presentation）。
 *
 * 每帧做的事很少（角色数量个位数、每个角色 4 个 MID）：
 *   1. 从 SunLight / MoonLight 读方向、颜色、强度；
 *   2. 遍历目标网格，首次访问时给"卡通材质槽位"建 MID 并缓存；
 *   3. 把参数写到 MID：Cel_SunVector / Cel_SunColor / Cel_SunIntensity /
 *      Cel_MoonVector / Cel_MoonColor / Cel_MoonIntensity / Cel_FaceForward / Cel_FaceRight。
 *
 * 为什么不走 MPC：
 *   - 本工程的参数驱动需求是"每角色脸部朝向不同"（FaceForward/FaceRight 跟角色旋转走），
 *     用每角色 MID 比全局 MPC 更直接，也避开了 Python 无法创建 MPC 参数的问题；
 *   - 以后角色数量变大、想把光照改成全局一份时，可平滑换成 MPC，材质参数名保持一致即可。
 *
 * 性能说明：
 *   - Tick 里对每个 MID 写 8 个参数，数量级 = 10 个角色 × 4 槽 × 8 = 320 次/帧，可忽略；
 *   - 如后续需要优化，可在值没变化时跳过写入（缓存上一帧的 Sun 数据做比较即可）。
 */
#include "ZCCelLightDriver.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/LightComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ZCLogChannels.h"

namespace
{
	// 参数名必须与交付包 manifest.json / M_CelShader_Character 完全一致（带空格、大小写敏感）
	const FName ParamSunVector(TEXT("Cel_SunVector"));
	const FName ParamSunColor(TEXT("Cel_SunColor"));
	const FName ParamSunIntensity(TEXT("Cel_SunIntensity"));
	const FName ParamMoonVector(TEXT("Cel_MoonVector"));
	const FName ParamMoonColor(TEXT("Cel_MoonColor"));
	const FName ParamMoonIntensity(TEXT("Cel_MoonIntensity"));
	const FName ParamFaceForward(TEXT("Cel_FaceForward"));
	const FName ParamFaceRight(TEXT("Cel_FaceRight"));

	// 与材质默认值保持一致的兜底常量（未指定 SunLight 时使用，效果=默认左上方主光）
	const FLinearColor DefaultSunVec(0.4f, 0.2f, -1.0f, 0.0f);
	const FLinearColor DefaultSunColor(1.0f, 1.0f, 1.0f, 1.0f);
	const FLinearColor DefaultMoonVec(0.0f, 0.0f, -1.0f, 0.0f);
	const FLinearColor DefaultMoonColor(0.6f, 0.7f, 1.0f, 1.0f);

	/** 判断一个材质是否是我们的卡通材质：新 MI 名以 _Cel 结尾，或资产路径在 /CelShader/ 下 */
	bool IsCelMaterial(const UMaterialInterface* Material)
	{
		if (!Material)
		{
			return false;
		}
		return Material->GetName().Contains(TEXT("_Cel")) || Material->GetPathName().Contains(TEXT("CelShader"));
	}
}

AZCCelLightDriver::AZCCelLightDriver()
{
	// 角色网格可能在 BeginPlay 后才被 GameMode/换人生成，所以全程保持 Tick
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	// 编辑器视口也要 Tick：见头文件的 ShouldTickIfViewportsOnly()（UE5.8 的 FActorTickFunction 没有 bTickInEditor）
}

void AZCCelLightDriver::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	ApplyLightingOnce();
}

void AZCCelLightDriver::ApplyLightingOnce()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// ---------- 1) 读取两台方向光的数据 ----------
	FLinearColor SunVec = DefaultSunVec;
	FLinearColor SunColor = DefaultSunColor;
	float SunIntensity = 1.0f;

	if (SunLight)
	{
		const FVector Forward = SunLight->GetActorForwardVector();
		SunVec = FLinearColor(Forward.X, Forward.Y, Forward.Z, 0.0f);
		if (const ULightComponent* LightComp = SunLight->GetLightComponent())
		{
			// GetLightColor() 返回线性空间颜色；Intensity 与原 MI 的强度标量量纲一致
			const FLinearColor Color = LightComp->GetLightColor();
			SunColor = FLinearColor(Color.R, Color.G, Color.B, 1.0f);
			// 归一化：UE 方向光默认 10 lux，对应材质侧"1.0 倍"主光；不归一化会把 10 直接乘进颜色导致角色过曝
			SunIntensity = FMath::Clamp(LightComp->Intensity / FMath::Max(LightIntensityNormalization, 0.01f), 0.0f, 4.0f);
		}
	}

	FLinearColor MoonVec = DefaultMoonVec;
	FLinearColor MoonColor = DefaultMoonColor;
	float MoonIntensity = 0.0f;

	if (MoonLight)
	{
		const FVector Forward = MoonLight->GetActorForwardVector();
		MoonVec = FLinearColor(Forward.X, Forward.Y, Forward.Z, 0.0f);
		if (const ULightComponent* LightComp = MoonLight->GetLightComponent())
		{
			const FLinearColor Color = LightComp->GetLightColor();
			MoonColor = FLinearColor(Color.R, Color.G, Color.B, 1.0f);
			MoonIntensity = FMath::Clamp(LightComp->Intensity / FMath::Max(LightIntensityNormalization, 0.01f), 0.0f, 4.0f);
		}
	}

	// ---------- 2) 收集目标网格并写入参数 ----------
	TArray<UMeshComponent*> Meshes;
	CollectTargetMeshes(Meshes);

	for (UMeshComponent* Mesh : Meshes)
	{
		PushLightingToMesh(Mesh, SunVec, SunColor, SunIntensity, MoonVec, MoonColor, MoonIntensity);
	}
}

void AZCCelLightDriver::CollectTargetMeshes(TArray<UMeshComponent*>& OutMeshes) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 自动收集：关卡里所有 ACharacter 的骨骼网格（玩家与敌人都是 ACharacter 派生）
	// 说明：不用 ZC_Characters 具体类型，避免把驱动器和角色模块绑得太死；非 ACharacter 的展示模型走 ExtraTargets。
	if (bAutoCollectCharacters)
	{
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			if (USkeletalMeshComponent* SkelMesh = It->GetMesh())
			{
				OutMeshes.AddUnique(SkelMesh);
			}
		}
	}

	// 手动扩展：任意 Actor 上挂的所有 MeshComponent（静态/骨骼都算，材质判断在 EnsureMIDs 里做）
	for (AActor* Actor : ExtraTargets)
	{
		if (!Actor)
		{
			continue;
		}
		TArray<UMeshComponent*> Comps;
		Actor->GetComponents<UMeshComponent>(Comps);
		for (UMeshComponent* Comp : Comps)
		{
			OutMeshes.AddUnique(Comp);
		}
	}
}

void AZCCelLightDriver::EnsureMIDs(UMeshComponent* Mesh)
{
	if (!Mesh)
	{
		return;
	}

	const TWeakObjectPtr<UMeshComponent> MeshKey(Mesh);
	FCelBindingList& Entry = MeshMIDCache.FindOrAdd(MeshKey);
	const int32 NumSlots = Mesh->GetNumMaterials();

	// 是否需要重建：槽位数量变了，或者缓存的 MID 失效了（比如网格资产被重新导入）
	bool bNeedRebuild = (Entry.ScannedSlots != NumSlots);
	if (!bNeedRebuild)
	{
		for (const TWeakObjectPtr<UMaterialInstanceDynamic>& WeakMID : Entry.MIDs)
		{
			if (!WeakMID.IsValid())
			{
				bNeedRebuild = true;
				break;
			}
		}
	}
	if (!bNeedRebuild)
	{
		return;
	}

	// 重建：只给命中卡通材质的槽位建 MID，其它材质（比如导入器生成的 M_GLTF）保持原样不动
	Entry.ScannedSlots = NumSlots;
	Entry.MIDs.Reset();

	for (int32 Slot = 0; Slot < NumSlots; ++Slot)
	{
		UMaterialInterface* Current = Mesh->GetMaterial(Slot);
		if (!IsCelMaterial(Current))
		{
			continue;
		}
		// 以槽位当前材质（MI_Ellen_*_Cel）为父创建 MID 并写回槽位；只在首次/结构变化时执行一次
		UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(Slot);
		if (MID)
		{
			CreatedMIDs.Add(MID);
			Entry.MIDs.Add(MID);
		}
	}

	UE_LOG(LogZCPresentation, Log, TEXT("[CelLight] %s: 扫描 %d 个材质槽，创建 %d 个卡通材质 MID"),
		*GetNameSafe(Mesh->GetOwner()), NumSlots, Entry.MIDs.Num());
}

void AZCCelLightDriver::PushLightingToMesh(
	UMeshComponent* Mesh,
	const FLinearColor& SunVec,
	const FLinearColor& SunColor,
	float SunIntensity,
	const FLinearColor& MoonVec,
	const FLinearColor& MoonColor,
	float MoonIntensity)
{
	if (!Mesh)
	{
		return;
	}

	EnsureMIDs(Mesh);
	const TWeakObjectPtr<UMeshComponent> MeshKey(Mesh);
	FCelBindingList* Entry = MeshMIDCache.Find(MeshKey);
	if (!Entry || Entry->MIDs.Num() == 0)
	{
		return;
	}

	// 脸部 SDF 阴影需要角色朝向：用所在 Actor 的前/右向量（角色正向 = 面朝方向）
	const AActor* MeshOwner = Mesh->GetOwner();
	const FVector Forward = MeshOwner ? MeshOwner->GetActorForwardVector() : FVector::ForwardVector;
	const FVector Right = MeshOwner ? MeshOwner->GetActorRightVector() : FVector::RightVector;
	const FLinearColor FaceForward(Forward.X, Forward.Y, Forward.Z, 0.0f);
	const FLinearColor FaceRight(Right.X, Right.Y, Right.Z, 0.0f);

	for (const TWeakObjectPtr<UMaterialInstanceDynamic>& WeakMID : Entry->MIDs)
	{
		UMaterialInstanceDynamic* MID = WeakMID.Get();
		if (!MID)
		{
			continue;
		}
		// 光照：太阳/月亮向量 + 颜色 + 强度
		MID->SetVectorParameterValue(ParamSunVector, SunVec);
		MID->SetVectorParameterValue(ParamSunColor, SunColor);
		MID->SetScalarParameterValue(ParamSunIntensity, SunIntensity);
		MID->SetVectorParameterValue(ParamMoonVector, MoonVec);
		MID->SetVectorParameterValue(ParamMoonColor, MoonColor);
		MID->SetScalarParameterValue(ParamMoonIntensity, MoonIntensity);
		// 朝向：脸部阴影方位角 LUT 用
		MID->SetVectorParameterValue(ParamFaceForward, FaceForward);
		MID->SetVectorParameterValue(ParamFaceRight, FaceRight);
	}
}
