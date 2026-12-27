// Copyright (c) ZenlessCombat. All Rights Reserved.

/**
 * 技能配置段的默认值（软引用动画路径）。
 * 数值默认值在 ZCAbilityConfigs.h 的成员初始化器里；这里只负责需要 FSoftObjectPath 构造的动画引用。
 */
#include "ZCAbilityConfigs.h"

#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimMontage.h"

namespace
{
	TSoftObjectPtr<UAnimSequenceBase> MakeAnimPtr(const TCHAR* AssetName)
	{
		const FString Path = FString::Printf(
			TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/%s.%s"), AssetName, AssetName);
		return TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(Path));
	}
}

FZCDodgeAbilityConfig::FZCDodgeAbilityConfig()
	: BackEvadeAnimation(MakeAnimPtr(TEXT("SK_Anbi05_Anbi_Evade_Back")))
	, FrontEvadeAnimation(MakeAnimPtr(TEXT("SK_Anbi05_Anbi_Evade_Front")))
{
}

FZCParryAbilityConfig::FZCParryAbilityConfig()
	: ParryWindowAnimation(MakeAnimPtr(TEXT("SK_Anbi05_Anbi_ParryStart_01_Attack_Normal_03_End")))
	, ParrySuccessAnimation(MakeAnimPtr(TEXT("SK_Anbi05_Anbi_Parry_L_00_Attack_Normal_01")))
{
}

FZCAssistParryConfig::FZCAssistParryConfig()
{
	const auto MakeMontagePath = [](const TCHAR* AssetName)
	{
		return FSoftObjectPath(FString::Printf(
			TEXT("/Game/zzz/Character/Anbi/Animations/%s.%s"), AssetName, AssetName));
	};
	LightParryMontage = TSoftObjectPtr<UAnimMontage>(MakeMontagePath(TEXT("AMT_Parry_L")));
	HeavyParryMontage = TSoftObjectPtr<UAnimMontage>(MakeMontagePath(TEXT("AMT_Parry_H")));
	HeavyStartMontage = TSoftObjectPtr<UAnimMontage>(MakeMontagePath(TEXT("AMT_Parry_Start")));
}

FZCChainAttackConfig::FZCChainAttackConfig()
	: ChainAttackAnimation(MakeAnimPtr(TEXT("SK_Anbi03_Anbi_ChainAttack_00_SwitchIn_Attack")))
{
}

FZCUltimateConfig::FZCUltimateConfig()
	: UltimateAnimation(MakeAnimPtr(TEXT("SK_Anbi04_Anbi_Ultimate_00_SwitchIn_Attack_Ex")))
	, UltimateMontage(TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_UltimateAttack.AMT_UltimateAttack"))))
{
}

FZCAssistAttackConfig::FZCAssistAttackConfig()
	: AssistAttackAnimation(MakeAnimPtr(TEXT("SK_Anbi08_Anbi_SwitchIn_Attack_Ex")))
{
}
