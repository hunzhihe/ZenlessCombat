// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCCharacterDataAsset.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "ZCComboDataAsset.h"

namespace
{
	/** 默认 Anbi 动画路径拼接：/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/<AssetName>.<AssetName> */
	FString MakeAnbiMeshAssetPath(const TCHAR* AssetName)
	{
		return FString::Printf(
			TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/%s.%s"), AssetName, AssetName);
	}
}

FZCHitReactionData::FZCHitReactionData()
{
	// 默认不配受击蒙太奇：只保留硬直与击退（与阶段三既有行为一致）
}

FZCComboAnimationData::FZCComboAnimationData()
{
	// 临时默认：指向工程里现成的连招蒙太奇（AMT_NormalAttack 内含 Attack1~Attack4 四个 Section）
	ComboMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack.AMT_NormalAttack")));

	// 连招数据资产（资产存在就用资产，不存在回退内置四段）
	ComboData = TSoftObjectPtr<UZCComboDataAsset>(FSoftObjectPath(
		TEXT("/Game/zzz/Data/DA_Combo_Anbi.DA_Combo_Anbi")));

	// 每段普攻对应的收招动画（下标 0~3 对应第 1~4 段）
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FString AssetName = FString::Printf(TEXT("SK_Anbi03_Anbi_Attack_Normal_0%d_End"), Index + 1);
		RecoveryAnimations.Add(TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(MakeAnbiMeshAssetPath(*AssetName))));
	}
}

FZCCharacterSwitchData::FZCCharacterSwitchData()
{
	SwitchInNormalAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(
		MakeAnbiMeshAssetPath(TEXT("SK_Anbi08_Anbi_SwitchIn_Normal"))));
	AssistParryAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(
		MakeAnbiMeshAssetPath(TEXT("SK_Anbi05_Anbi_Parry_H_00_SwitchIn_Attack_Ex"))));
}
