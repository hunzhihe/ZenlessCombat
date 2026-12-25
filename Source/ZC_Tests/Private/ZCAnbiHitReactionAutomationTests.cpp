// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "Animation/AnimMontage.h"
#include "GA_Anbi_Branch_Normal.h"
#include "GA_Anbi_BranchSkillAbility.h"
#include "GA_Anbi_Hit_H_Back.h"
#include "GA_Anbi_Hit_H_Front.h"
#include "GA_Anbi_Hit_L_Back.h"
#include "GA_Anbi_Hit_L_Front.h"
#include "GA_Anbi_L4_Skill.h"
#include "GA_Anbi_Skill.h"
#include "ZCCharacterDataAsset.h"
#include "ZCGameplayTags.h"
#include "ZCPlayerCharacter.h"
#include "ZCHitReactionAbility.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool ZCHitGetTagContainerDefault(const UClass* Class, const TCHAR* PropertyName, FGameplayTagContainer& OutValue)
	{
		const FStructProperty* Property = Class ? FindFProperty<FStructProperty>(Class, PropertyName) : nullptr;
		if (!Property || !Property->Struct)
		{
			return false;
		}
		const FGameplayTagContainer* Value = Property->ContainerPtrToValuePtr<FGameplayTagContainer>(Class->GetDefaultObject());
		if (!Value)
		{
			return false;
		}
		OutValue = *Value;
		return true;
	}

	bool ZCHitDefaultAbilitiesContain(const UClass* Class, const UClass* AbilityClass)
	{
		const FArrayProperty* Property = Class ? FindFProperty<FArrayProperty>(Class, TEXT("DefaultAbilities")) : nullptr;
		const FObjectPropertyBase* Inner = Property ? CastField<FObjectPropertyBase>(Property->Inner) : nullptr;
		if (!Property || !Inner)
		{
			return false;
		}

		FScriptArrayHelper Helper(Property, Property->ContainerPtrToValuePtr<void>(Class->GetDefaultObject()));
		for (int32 Index = 0; Index < Helper.Num(); ++Index)
		{
			if (Inner->GetObjectPropertyValue(Helper.GetRawPtr(Index)) == AbilityClass)
			{
				return true;
			}
		}
		return false;
	}
}

/**
 * 受击 GA 四件套（重/轻 × 背后/正面）的默认蒙太奇、标签与数据资产/玩家授予；完美技能无敌开关默认值。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiHitReactionDefaultsTest,
	"ZC.AnbiHitReaction.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiHitReactionDefaultsTest::RunTest(const FString& Parameters)
{
	const UZCCharacterDataAsset* Data = GetDefault<UZCCharacterDataAsset>();
	TestNotNull(TEXT("数据资产 CDO 存在"), Data);
	if (!Data)
	{
		return false;
	}

	auto CheckHitAbility = [this](const UClass* AbilityClass, EZCHitReactionKind ExpectedKind, const TCHAR* ExpectedMontage)
	{
		const UZCHitReactionAbility* CDO = Cast<UZCHitReactionAbility>(AbilityClass ? AbilityClass->GetDefaultObject() : nullptr);
		TestNotNull(TEXT("受击 GA CDO 存在"), CDO);
		if (!CDO)
		{
			return;
		}

		TestTrue(TEXT("受击类型正确"), CDO->GetHitReactionKind() == ExpectedKind);
		TestTrue(FString::Printf(TEXT("默认蒙太奇指向 %s"), ExpectedMontage),
			CDO->HitMontage.ToString().Contains(ExpectedMontage));
		TestTrue(TEXT("AssetTags 含 Ability.HitReaction"), CDO->GetAssetTags().HasTag(ZCGameplayTags::Ability_HitReaction));
		TestTrue(TEXT("默认倍率 1.0"), FMath::IsNearlyEqual(CDO->PlayRate, 1.0f, 1e-4f));
		TestEqual(TEXT("默认混入 0（保留蒙太奇根位移）"), CDO->BlendInTime, 0.0f);
		TestTrue(TEXT("默认混出 0.1"), FMath::IsNearlyEqual(CDO->BlendOutTime, 0.1f, 1e-4f));

		FGameplayTagContainer OwnedTags;
		TestTrue(TEXT("ActivationOwnedTags 可读"), ZCHitGetTagContainerDefault(AbilityClass, TEXT("ActivationOwnedTags"), OwnedTags));
		TestTrue(TEXT("受击期间持有 State.Hit（硬直）"), OwnedTags.HasTag(ZCGameplayTags::State_Hit));

		FGameplayTagContainer BlockedTags;
		TestTrue(TEXT("ActivationBlockedTags 可读"), ZCHitGetTagContainerDefault(AbilityClass, TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(TEXT("死亡阻挡受击"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
		TestTrue(TEXT("无敌阻挡受击（完美技能/终结技等不受受击影响）"), BlockedTags.HasTag(ZCGameplayTags::State_Invincible));
		TestFalse(TEXT("不阻挡 State.Hit（允许连续受击取消旧受击 GA 刷新动作）"), BlockedTags.HasTag(ZCGameplayTags::State_Hit));
	};

	CheckHitAbility(UGA_Anbi_Hit_H_Back::StaticClass(), EZCHitReactionKind::HeavyBack, TEXT("AMT_Hit_H_Back"));
	CheckHitAbility(UGA_Anbi_Hit_H_Front::StaticClass(), EZCHitReactionKind::HeavyFront, TEXT("AMT_Hit_H_Front"));
	CheckHitAbility(UGA_Anbi_Hit_L_Back::StaticClass(), EZCHitReactionKind::LightBack, TEXT("AMT_Hit_L_Back"));
	CheckHitAbility(UGA_Anbi_Hit_L_Front::StaticClass(), EZCHitReactionKind::LightFront, TEXT("AMT_Hit_L_Front"));

	// ---------- 数据资产默认四受击蒙太奇 + 参数 ----------
	TestTrue(TEXT("数据资产 HitHeavyBackMontage → AMT_Hit_H_Back"),
		Data->HitReaction.HitHeavyBackMontage.ToString().Contains(TEXT("AMT_Hit_H_Back")));
	TestTrue(TEXT("数据资产 HitHeavyFrontMontage → AMT_Hit_H_Front"),
		Data->HitReaction.HitHeavyFrontMontage.ToString().Contains(TEXT("AMT_Hit_H_Front")));
	TestTrue(TEXT("数据资产 HitLightBackMontage → AMT_Hit_L_Back"),
		Data->HitReaction.HitLightBackMontage.ToString().Contains(TEXT("AMT_Hit_L_Back")));
	TestTrue(TEXT("数据资产 HitLightFrontMontage → AMT_Hit_L_Front"),
		Data->HitReaction.HitLightFrontMontage.ToString().Contains(TEXT("AMT_Hit_L_Front")));
	TestEqual(TEXT("数据资产 HitReactionPlayRate 默认 1.0"), Data->HitReaction.HitReactionPlayRate, 1.0f);
	TestEqual(TEXT("数据资产 HitReactionBlendInTime 默认 0"), Data->HitReaction.HitReactionBlendInTime, 0.0f);
	TestTrue(TEXT("数据资产 HitReactionBlendOutTime 默认 0.1"),
		FMath::IsNearlyEqual(Data->HitReaction.HitReactionBlendOutTime, 0.1f, 1e-4f));

	// ---------- 完美技能无敌开关默认值 ----------
	TestTrue(TEXT("数据资产 完美技能整段无敌默认开启"), Data->BranchSkill.bInvincibleDuringPerfectSkill);
	const UGA_Anbi_BranchSkillAbility* BranchBaseCDO = Cast<UGA_Anbi_BranchSkillAbility>(UGA_Anbi_BranchSkillAbility::StaticClass()->GetDefaultObject());
	TestNotNull(TEXT("分支技基类 CDO 存在"), BranchBaseCDO);
	if (BranchBaseCDO)
	{
		TestTrue(TEXT("分支技基类 CDO 默认完美形态无敌"), BranchBaseCDO->bInvincibleDuringPerfectSkill);
	}
	TestTrue(TEXT("GA_Anbi_Skill 恒为完美技能形态"),
		Cast<UGA_Anbi_BranchSkillAbility>(UGA_Anbi_Skill::StaticClass()->GetDefaultObject())->IsPerfectSkillForm());
	TestFalse(TEXT("GA_Anbi_Branch_Normal 不是完美技能形态"),
		Cast<UGA_Anbi_BranchSkillAbility>(UGA_Anbi_Branch_Normal::StaticClass()->GetDefaultObject())->IsPerfectSkillForm());
	TestFalse(TEXT("GA_Anbi_L4_Skill 激活前默认普通形态"),
		Cast<UGA_Anbi_BranchSkillAbility>(UGA_Anbi_L4_Skill::StaticClass()->GetDefaultObject())->IsPerfectSkillForm());

	// ---------- 玩家默认授予四个受击 GA ----------
	TestTrue(TEXT("玩家默认授予 GA_Anbi_Hit_H_Back"),
		ZCHitDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_Hit_H_Back::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Anbi_Hit_H_Front"),
		ZCHitDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_Hit_H_Front::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Anbi_Hit_L_Back"),
		ZCHitDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_Hit_L_Back::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Anbi_Hit_L_Front"),
		ZCHitDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Anbi_Hit_L_Front::StaticClass()));

	return true;
}

/**
 * 受击 GA 选择规则（方向判定 + 重/轻/背/正映射）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiHitReactionRulesTest,
	"ZC.AnbiHitReaction.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiHitReactionRulesTest::RunTest(const FString& Parameters)
{
	const FVector Facing(1.0f, 0.0f, 0.0f);

	// HitDirection = 攻击者 → 受击者（击退方向），与受击者朝向同向 = 背后受击
	TestTrue(TEXT("击退方向与朝向同向（力从背后推来）→ 背后受击"),
		UZCHitReactionAbility::IsHitFromBack(FVector(1.0f, 0.0f, 0.0f), Facing));
	TestFalse(TEXT("击退方向与朝向反向（正面挨打向后推）→ 正面受击"),
		UZCHitReactionAbility::IsHitFromBack(FVector(-1.0f, 0.0f, 0.0f), Facing));
	TestFalse(TEXT("侧向垂直攻击按正面处理"),
		UZCHitReactionAbility::IsHitFromBack(FVector(0.0f, 1.0f, 0.0f), Facing));
	TestFalse(TEXT("击退方向为零向量按正面处理"),
		UZCHitReactionAbility::IsHitFromBack(FVector::ZeroVector, Facing));
	TestFalse(TEXT("朝向为零向量按正面处理"),
		UZCHitReactionAbility::IsHitFromBack(FVector(1.0f, 0.0f, 0.0f), FVector::ZeroVector));
	TestTrue(TEXT("仅水平分量参与判定（带 Z 分量不影响）"),
		UZCHitReactionAbility::IsHitFromBack(FVector(0.7f, 0.0f, 80.0f), Facing));

	// 重/轻 × 背/正 → 四个受击 GA
	TestTrue(TEXT("重击+背后 → GA_Anbi_Hit_H_Back"),
		UZCHitReactionAbility::SelectHitReactionAbilityClass(true, true).Get() == UGA_Anbi_Hit_H_Back::StaticClass());
	TestTrue(TEXT("重击+正面 → GA_Anbi_Hit_H_Front"),
		UZCHitReactionAbility::SelectHitReactionAbilityClass(true, false).Get() == UGA_Anbi_Hit_H_Front::StaticClass());
	TestTrue(TEXT("轻击+背后 → GA_Anbi_Hit_L_Back"),
		UZCHitReactionAbility::SelectHitReactionAbilityClass(false, true).Get() == UGA_Anbi_Hit_L_Back::StaticClass());
	TestTrue(TEXT("轻击+正面 → GA_Anbi_Hit_L_Front"),
		UZCHitReactionAbility::SelectHitReactionAbilityClass(false, false).Get() == UGA_Anbi_Hit_L_Front::StaticClass());

	const FGameplayTag HitReactionTag = FGameplayTag::RequestGameplayTag(FName(TEXT("Ability.HitReaction")), false);
	TestTrue(TEXT("Ability.HitReaction 标签已注册"), HitReactionTag.IsValid());
	TestEqual(TEXT("Ability.HitReaction 路径正确"), HitReactionTag.ToString(), FString(TEXT("Ability.HitReaction")));

	return true;
}

/**
 * 受击 GA 从数据资产读取四蒙太奇/参数、完美技能无敌开关下发，恢复默认且不污染 CDO。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCAnbiHitReactionDataAssetApplyTest,
	"ZC.AnbiHitReaction.DataAssetApply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCAnbiHitReactionDataAssetApplyTest::RunTest(const FString& Parameters)
{
	UGA_Anbi_Hit_H_Back* HBack = NewObject<UGA_Anbi_Hit_H_Back>(GetTransientPackage(), NAME_None, RF_Transient);
	UGA_Anbi_Hit_H_Front* HFront = NewObject<UGA_Anbi_Hit_H_Front>(GetTransientPackage(), NAME_None, RF_Transient);
	UGA_Anbi_Hit_L_Back* LBack = NewObject<UGA_Anbi_Hit_L_Back>(GetTransientPackage(), NAME_None, RF_Transient);
	UGA_Anbi_Hit_L_Front* LFront = NewObject<UGA_Anbi_Hit_L_Front>(GetTransientPackage(), NAME_None, RF_Transient);
	UGA_Anbi_Skill* Skill = NewObject<UGA_Anbi_Skill>(GetTransientPackage(), NAME_None, RF_Transient);
	UGA_Anbi_L4_Skill* L4Skill = NewObject<UGA_Anbi_L4_Skill>(GetTransientPackage(), NAME_None, RF_Transient);
	TestNotNull(TEXT("创建受击/分支技实例"), HBack);
	TestNotNull(TEXT("创建 H_Front"), HFront);
	TestNotNull(TEXT("创建 L_Back"), LBack);
	TestNotNull(TEXT("创建 L_Front"), LFront);
	TestNotNull(TEXT("创建 GA_Anbi_Skill"), Skill);
	TestNotNull(TEXT("创建 GA_Anbi_L4_Skill"), L4Skill);
	if (!HBack || !HFront || !LBack || !LFront || !Skill || !L4Skill)
	{
		return false;
	}

	UZCCharacterDataAsset* Custom = NewObject<UZCCharacterDataAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	Custom->HitReaction.HitHeavyBackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Test/Hit_Custom_HB.Hit_Custom_HB")));
	Custom->HitReaction.HitLightFrontMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Test/Hit_Custom_LF.Hit_Custom_LF")));
	Custom->HitReaction.HitReactionPlayRate = 1.25f;
	Custom->HitReaction.HitReactionBlendInTime = 0.05f;
	Custom->HitReaction.HitReactionBlendOutTime = 0.2f;
	Custom->BranchSkill.bInvincibleDuringPerfectSkill = false;

	HBack->ApplyCharacterData(*Custom);
	HFront->ApplyCharacterData(*Custom);
	LBack->ApplyCharacterData(*Custom);
	LFront->ApplyCharacterData(*Custom);
	Skill->ApplyCharacterData(*Custom);
	L4Skill->ApplyCharacterData(*Custom);

	// ---------- 按自身类型读取对应蒙太奇 ----------
	TestTrue(TEXT("H_Back 读取自定义重击背后蒙太奇"), HBack->HitMontage.ToString().Contains(TEXT("Hit_Custom_HB")));
	TestTrue(TEXT("H_Front 仍用默认重击正面蒙太奇"), HFront->HitMontage.ToString().Contains(TEXT("AMT_Hit_H_Front")));
	TestTrue(TEXT("L_Back 仍用默认轻击背后蒙太奇"), LBack->HitMontage.ToString().Contains(TEXT("AMT_Hit_L_Back")));
	TestTrue(TEXT("L_Front 读取自定义轻击正面蒙太奇"), LFront->HitMontage.ToString().Contains(TEXT("Hit_Custom_LF")));

	TestTrue(TEXT("H_Back 倍率已更新 1.25"), FMath::IsNearlyEqual(HBack->PlayRate, 1.25f, 1e-4f));
	TestTrue(TEXT("H_Back 混入已更新 0.05"), FMath::IsNearlyEqual(HBack->BlendInTime, 0.05f, 1e-4f));
	TestTrue(TEXT("H_Back 混出已更新 0.2"), FMath::IsNearlyEqual(HBack->BlendOutTime, 0.2f, 1e-4f));

	// ---------- 完美技能无敌开关下发 ----------
	TestFalse(TEXT("GA_Anbi_Skill 完美形态无敌开关已关闭"), Skill->bInvincibleDuringPerfectSkill);
	TestFalse(TEXT("GA_Anbi_L4_Skill 完美形态无敌开关已关闭"), L4Skill->bInvincibleDuringPerfectSkill);

	// ---------- 恢复默认 ----------
	const UZCCharacterDataAsset* Defaults = GetDefault<UZCCharacterDataAsset>();
	HBack->ApplyCharacterData(*Defaults);
	Skill->ApplyCharacterData(*Defaults);
	L4Skill->ApplyCharacterData(*Defaults);
	TestTrue(TEXT("恢复默认 H_Back 蒙太奇 AMT_Hit_H_Back"), HBack->HitMontage.ToString().Contains(TEXT("AMT_Hit_H_Back")));
	TestEqual(TEXT("恢复默认倍率 1.0"), HBack->PlayRate, 1.0f);
	TestEqual(TEXT("恢复默认混入 0"), HBack->BlendInTime, 0.0f);
	TestTrue(TEXT("恢复默认完美技能无敌开关 true"), Skill->bInvincibleDuringPerfectSkill && L4Skill->bInvincibleDuringPerfectSkill);

	// ---------- 类 CDO 不被污染 ----------
	const UGA_Anbi_Hit_H_Back* HBackCDO = GetDefault<UGA_Anbi_Hit_H_Back>();
	TestTrue(TEXT("H_Back CDO 蒙太奇仍为 AMT_Hit_H_Back"), HBackCDO->HitMontage.ToString().Contains(TEXT("AMT_Hit_H_Back")));
	TestTrue(TEXT("GA_Anbi_Skill CDO 完美形态无敌仍为 true"), GetDefault<UGA_Anbi_Skill>()->bInvincibleDuringPerfectSkill);
	TestTrue(TEXT("GA_Anbi_L4_Skill CDO 完美形态无敌仍为 true"), GetDefault<UGA_Anbi_L4_Skill>()->bInvincibleDuringPerfectSkill);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
