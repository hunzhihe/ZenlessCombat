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
	// 旧兜底蒙太奇留空（兼容敌人/未授予受击 GA 的角色）
	// 四个受击 GA 对应蒙太奇：AMT_Hit_H_Back / H_Front / L_Back / L_Front（Anbi Animations 目录）
	const auto MakeHitMontagePath = [](const TCHAR* AssetName)
	{
		return FSoftObjectPath(FString::Printf(
			TEXT("/Game/zzz/Character/Anbi/Animations/%s.%s"), AssetName, AssetName));
	};
	HitHeavyBackMontage = TSoftObjectPtr<UAnimMontage>(MakeHitMontagePath(TEXT("AMT_Hit_H_Back")));
	HitHeavyFrontMontage = TSoftObjectPtr<UAnimMontage>(MakeHitMontagePath(TEXT("AMT_Hit_H_Front")));
	HitLightBackMontage = TSoftObjectPtr<UAnimMontage>(MakeHitMontagePath(TEXT("AMT_Hit_L_Back")));
	HitLightFrontMontage = TSoftObjectPtr<UAnimMontage>(MakeHitMontagePath(TEXT("AMT_Hit_L_Front")));

	HitReactionPlayRate = 1.0f;
	HitReactionBlendInTime = 0.0f;
	HitReactionBlendOutTime = 0.10f;

	// 旧兜底硬直 0.25s / 击退 260cm/s 保持原有默认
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

FZCNormalAttackComboData::FZCNormalAttackComboData()
{
	// 默认 4 段普攻：AMT_NormalAttack_End_1 ~ End_4（每段蒙太奇内含攻击序列 + 收招序列）
	Segments.Reset();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FString AssetName = FString::Printf(TEXT("AMT_NormalAttack_End_%d"), Index + 1);
		FZCNormalAttackSegmentData Segment;
		Segment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
			FString::Printf(TEXT("/Game/zzz/Character/Anbi/Animations/%s.%s"), *AssetName, *AssetName)));
		Segment.AttackPhaseStartTime = 0.0f;
		Segment.AttackPhaseEndTime = 0.0f;
		Segment.BufferWindowStartRatio = 0.0f;
		Segment.BufferWindowEndRatio = 1.0f;
		Segment.AttackPhasePlayRate = 1.2f;
		Segments.Add(Segment);
	}

	// 完美变招普攻默认 2 段：[0]=L3_Perfect（复用普攻 L3 蒙太奇），[1]=L4_Perfect（AMT_NormalAttack_End_Perfect_4）
	PerfectSegments.Reset();
	{
		FZCPerfectAttackSegmentData L3Perfect;
		L3Perfect.PerfectAttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
			TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_End_3.AMT_NormalAttack_End_3")));
		L3Perfect.AttackStartTime = 0.0f;
		L3Perfect.AttackEndTime = 0.0f;
		L3Perfect.BufferWindowStartRatio = 0.0f;
		L3Perfect.BufferWindowEndRatio = 1.0f;
		L3Perfect.AttackPhasePlayRate = 1.2f;
		PerfectSegments.Add(L3Perfect);

		FZCPerfectAttackSegmentData L4Perfect;
		L4Perfect.PerfectAttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
			TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_End_Perfect_4.AMT_NormalAttack_End_Perfect_4")));
		L4Perfect.AttackStartTime = 0.0f;
		L4Perfect.AttackEndTime = 0.0f;
		L4Perfect.BufferWindowStartRatio = 0.0f;
		L4Perfect.BufferWindowEndRatio = 1.0f;
		L4Perfect.AttackPhasePlayRate = 1.2f;
		PerfectSegments.Add(L4Perfect);
	}
	PerfectInputWindow = 0.5f;
}

FZCSkillBranchData::FZCSkillBranchData()
{
	EnergyCost = 40.0f;

	// 普通分支：AMT_Skill_Normal 把攻击与收招合并在一条动画序列里（0~1.0s 为攻击片段，之后就属于收招）
	BranchNormalSegment = FZCNormalAttackSegmentData();
	BranchNormalSegment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_Skill_Normal.AMT_Skill_Normal")));
	BranchNormalSegment.AttackPhaseStartTime = 0.0f;
	BranchNormalSegment.AttackPhaseEndTime = 1.0f;
	BranchNormalSegment.BufferWindowStartRatio = 0.0f;
	BranchNormalSegment.BufferWindowEndRatio = 1.0f;
	BranchNormalSegment.AttackPhasePlayRate = 1.2f;

	// 完美技能：AMT_Skill_Perfect 含独立攻击序列 + 收招序列（终止 0 = 自动取第一段动画序列结束）
	PerfectSkillSegment = FZCNormalAttackSegmentData();
	PerfectSkillSegment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_Skill_Perfect.AMT_Skill_Perfect")));
	PerfectSkillSegment.AttackPhaseStartTime = 0.0f;
	PerfectSkillSegment.AttackPhaseEndTime = 0.0f;
	PerfectSkillSegment.BufferWindowStartRatio = 0.0f;
	PerfectSkillSegment.BufferWindowEndRatio = 1.0f;
	PerfectSkillSegment.AttackPhasePlayRate = 1.2f;

	// L3 变招技能 · 普通形态：AMT_NormalAttack_3toNormalSkill 把攻击与收招合并在一条动画序列里
	// （0~0.5s 为攻击片段，之后为收招）
	L4SkillNormalSegment = FZCNormalAttackSegmentData();
	L4SkillNormalSegment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_3toNormalSkill.AMT_NormalAttack_3toNormalSkill")));
	L4SkillNormalSegment.AttackPhaseStartTime = 0.0f;
	L4SkillNormalSegment.AttackPhaseEndTime = 0.5f;
	L4SkillNormalSegment.BufferWindowStartRatio = 0.0f;
	L4SkillNormalSegment.BufferWindowEndRatio = 1.0f;
	L4SkillNormalSegment.AttackPhasePlayRate = 1.2f;

	// L3 变招技能 · 完美形态：AMT_NormalAttack_3toPerfectSkill 含独立攻击序列（1.333s）+ 收招序列（终止 0 = 自动取第一段动画结束）
	L4SkillPerfectSegment = FZCNormalAttackSegmentData();
	L4SkillPerfectSegment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_3toPerfectSkill.AMT_NormalAttack_3toPerfectSkill")));
	L4SkillPerfectSegment.AttackPhaseStartTime = 0.0f;
	L4SkillPerfectSegment.AttackPhaseEndTime = 0.0f;
	L4SkillPerfectSegment.BufferWindowStartRatio = 0.0f;
	L4SkillPerfectSegment.BufferWindowEndRatio = 1.0f;
	L4SkillPerfectSegment.AttackPhasePlayRate = 1.2f;

	TransitionBlendTime = 0.10f;
	CancelBlendOutTime = 0.10f;
	bInvincibleDuringPerfectSkill = true;
}

FZCRushAttackData::FZCRushAttackData()
{
	// 冲刺攻击 / 闪避反击：AMT_RushAttack（单条动画序列 3.367s：前 1.0s 为攻击片段，之后为收招）
	RushSegment = FZCNormalAttackSegmentData();
	RushSegment.Montage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_RushAttack.AMT_RushAttack")));
	RushSegment.AttackPhaseStartTime = 0.0f;
	RushSegment.AttackPhaseEndTime = 1.0f;
	RushSegment.BufferWindowStartRatio = 0.0f;
	RushSegment.BufferWindowEndRatio = 1.0f;
	RushSegment.AttackPhasePlayRate = 1.2f;

	// 默认不混入：避免根运动在混入权重从 0→1 期间被衰减（前 0.35s 集中了绝大部分前冲位移）
	BlendInTime = 0.0f;
}

FZCCharacterSwitchData::FZCCharacterSwitchData()
{
	// 换人入场/退场蒙太奇（Anbi Animations 目录，Slot 为 DefaultSlot）
	const auto MakeAnbiMontagePath = [](const TCHAR* AssetName)
	{
		return FSoftObjectPath(FString::Printf(
			TEXT("/Game/zzz/Character/Anbi/Animations/%s.%s"), AssetName, AssetName));
	};
	SwitchInNormalMontage = TSoftObjectPtr<UAnimMontage>(MakeAnbiMontagePath(TEXT("AMT_SwitchIn_Normal")));
	SwitchOutNormalMontage = TSoftObjectPtr<UAnimMontage>(MakeAnbiMontagePath(TEXT("AMT_SwitchOut_Normal")));
	AssistParryAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(
		MakeAnbiMeshAssetPath(TEXT("SK_Anbi05_Anbi_Parry_H_00_SwitchIn_Attack_Ex"))));

	SwitchInPlayRate = 1.0f;
	SwitchInBlendInTime = 0.06f;
	SwitchInBlendOutTime = 0.2f;
	SwitchOutPlayRate = 1.0f;
	SwitchOutBlendInTime = 0.06f;
	SwitchOutBlendOutTime = 0.2f;
	SwitchOutFallbackDuration = 0.9333f;
}
