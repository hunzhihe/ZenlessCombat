// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "ZCBaseEnemy.h"
#include "ZCAssistAttackAbility.h"
#include "ZCAssistParryAbility.h"
#include "GA_Parry_H.h"
#include "GA_Parry_L.h"
#include "ZCChainAttackAbility.h"
#include "ZCCombatComponent.h"
#include "ZCComboAttackAbility.h"
#include "ZCDodgeAbility.h"
#include "ZCGameplayTags.h"
#include "ZCParryAbility.h"
#include "ZCPlayerCharacter.h"
#include "ZCTeamSubsystem.h"
#include "ZCUltimateAbility.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetTeamFloatDefault(const UClass* Class, const TCHAR* PropertyName, float& OutValue)
	{
		const FFloatProperty* Property = Class ? FindFProperty<FFloatProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	bool GetTeamBoolDefault(const UClass* Class, const TCHAR* PropertyName, bool& OutValue)
	{
		const FBoolProperty* Property = Class ? FindFProperty<FBoolProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	bool GetTeamSoftPathDefault(const UClass* Class, const TCHAR* PropertyName, FString& OutPath)
	{
		const FSoftObjectProperty* Property = Class ? FindFProperty<FSoftObjectProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutPath = Property->GetPropertyValue_InContainer(Class->GetDefaultObject()).ToString();
		return true;
	}

	bool GetTeamTagContainerDefault(const UClass* Class, const TCHAR* PropertyName, FGameplayTagContainer& OutValue)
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

	bool TeamDefaultAbilitiesContain(const UClass* Class, const UClass* AbilityClass)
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
 * 阶段五回归：小队换人规则 / 极限支援触发条件（纯逻辑）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCTeamSwitchRulesTest,
	"ZC.Team.SwitchRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCTeamSwitchRulesTest::RunTest(const FString& Parameters)
{
	// ---------- 默认三人小队 ----------
	TestEqual(TEXT("默认小队人数为 3"), UZCTeamSubsystem::DefaultTeamSize, 3);

	// ---------- 换人规则 ----------
	TestTrue(TEXT("0 → 1 可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 1, 3, true, true, false));
	TestTrue(TEXT("2 → 0 可切换"), UZCTeamSubsystem::CanSwitchCharacter(2, 0, 3, true, true, false));
	TestFalse(TEXT("同槽位不可切换"), UZCTeamSubsystem::CanSwitchCharacter(1, 1, 3, true, true, false));
	TestFalse(TEXT("From 越界（索引 3）不可切换"), UZCTeamSubsystem::CanSwitchCharacter(3, 0, 3, true, true, false));
	TestFalse(TEXT("To 越界（索引 3）不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 3, 3, true, true, false));
	TestFalse(TEXT("负数索引不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, -1, 3, true, true, false));
	TestFalse(TEXT("队伍为空不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 1, 0, true, true, false));
	TestFalse(TEXT("当前角色死亡不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 1, 3, false, true, false));
	TestFalse(TEXT("目标角色死亡不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 1, 3, true, false, false));
	TestFalse(TEXT("当前处于锁定动作（终结技/连携/支援突击）不可切换"),
		UZCTeamSubsystem::CanSwitchCharacter(0, 1, 3, true, true, true));
	TestFalse(TEXT("双方都死亡不可切换"), UZCTeamSubsystem::CanSwitchCharacter(0, 1, 3, false, false, false));

	// ---------- 极限支援（换人弹刀）触发条件 ----------
	TestTrue(TEXT("敌人前摇中 + 支援点 1 → 触发换人弹刀"),
		UZCTeamSubsystem::CanTriggerAssistParry(1, true));
	TestTrue(TEXT("敌人前摇中 + 支援点 6 → 触发换人弹刀"),
		UZCTeamSubsystem::CanTriggerAssistParry(6, true));
	TestFalse(TEXT("支援点 0 → 退化为普通换人"),
		UZCTeamSubsystem::CanTriggerAssistParry(0, true));
	TestFalse(TEXT("无敌人前摇 → 普通换人"),
		UZCTeamSubsystem::CanTriggerAssistParry(3, false));
	TestFalse(TEXT("无敌人前摇 + 支援点 0 → 普通换人"),
		UZCTeamSubsystem::CanTriggerAssistParry(0, false));
	TestFalse(TEXT("负支援点视为无资源"),
		UZCTeamSubsystem::CanTriggerAssistParry(-1, true));

	// ---------- 支援点为 0：敌人前摇期间 Q/E 改为触发闪避 GA ----------
	TestTrue(TEXT("支援点 0 + 敌人前摇 → 改为触发闪避 GA"),
		UZCTeamSubsystem::ShouldDodgeInsteadOfSwitch(0, true));
	TestTrue(TEXT("负支援点 + 敌人前摇 → 按 0 处理，触发闪避 GA"),
		UZCTeamSubsystem::ShouldDodgeInsteadOfSwitch(-1, true));
	TestFalse(TEXT("支援点 1 + 敌人前摇 → 换人弹刀（不闪避）"),
		UZCTeamSubsystem::ShouldDodgeInsteadOfSwitch(1, true));
	TestFalse(TEXT("支援点 6 + 敌人前摇 → 换人弹刀（不闪避）"),
		UZCTeamSubsystem::ShouldDodgeInsteadOfSwitch(6, true));
	TestFalse(TEXT("支援点 0 + 无敌人前摇 → 普通换人（不闪避）"),
		UZCTeamSubsystem::ShouldDodgeInsteadOfSwitch(0, false));

	// ---------- 换人冷却（1 秒） ----------
	const UZCTeamSubsystem* TeamCDO = GetDefault<UZCTeamSubsystem>();
	TestNotNull(TEXT("小队子系统 CDO 存在"), TeamCDO);
	if (TeamCDO)
	{
		TestTrue(TEXT("换人冷却默认 1.0 秒"), FMath::IsNearlyEqual(TeamCDO->SwitchCooldown, 1.0f, 0.001f));
	}
	TestTrue(TEXT("刚换人（间隔 0s）处于冷却"), UZCTeamSubsystem::IsSwitchCooldownActive(10.0f, 10.0f, 1.0f));
	TestTrue(TEXT("间隔 0.5s 仍处于冷却"), UZCTeamSubsystem::IsSwitchCooldownActive(10.5f, 10.0f, 1.0f));
	TestTrue(TEXT("间隔 0.99s 仍处于冷却"), UZCTeamSubsystem::IsSwitchCooldownActive(10.99f, 10.0f, 1.0f));
	TestFalse(TEXT("间隔 1.0s 冷却结束可换人"), UZCTeamSubsystem::IsSwitchCooldownActive(11.0f, 10.0f, 1.0f));
	TestFalse(TEXT("间隔 2.0s 不在冷却"), UZCTeamSubsystem::IsSwitchCooldownActive(12.0f, 10.0f, 1.0f));
	TestFalse(TEXT("上次换人时间晚于当前时间（无效）不算冷却"), UZCTeamSubsystem::IsSwitchCooldownActive(9.0f, 10.0f, 1.0f));
	TestFalse(TEXT("冷却为 0 时始终可换人"), UZCTeamSubsystem::IsSwitchCooldownActive(10.0f, 10.0f, 0.0f));

	// ---------- 换人弹刀 GA 选择（轻攻击 → GA_Parry_L / 重攻击 → GA_Parry_H） ----------
	TestTrue(TEXT("轻攻击前摇 → GA_Parry_L"),
		UZCTeamSubsystem::SelectAssistParryAbilityClass(false) == TSubclassOf<UZCGameplayAbility>(UGA_Parry_L::StaticClass()));
	TestTrue(TEXT("重攻击前摇 → GA_Parry_H"),
		UZCTeamSubsystem::SelectAssistParryAbilityClass(true) == TSubclassOf<UZCGameplayAbility>(UGA_Parry_H::StaticClass()));

	// ---------- 弹刀站位（纯逻辑） ----------
	// 场景：敌人在原点面向 +X（朝 A）；A 在 (300,0,0) 面向 -X（朝敌人），重击判定最远 580（ForwardOffset 20 + HeavyAttackRange 560）
	const FVector EnemyLoc(0.0f, 0.0f, 0.0f);
	const FVector EnemyFwd(1.0f, 0.0f, 0.0f);
	const FVector ALoc(300.0f, 0.0f, 0.0f);
	const FVector AFwd(-1.0f, 0.0f, 0.0f);

	// 重击弹刀：B 在 A 正后方且落在敌人前向判定最远处（沿 +X 到 580）
	const FVector HeavyStand = UZCTeamSubsystem::ComputeHeavyParryStandLocation(ALoc, AFwd, EnemyLoc, EnemyFwd, 580.0f);
	TestTrue(TEXT("重击弹刀：B 位于 A 正后方并落在敌人判定轴最远处 (580,0,0)"),
		HeavyStand.Equals(FVector(580.0f, 0.0f, 0.0f), 0.01f));
	TestTrue(TEXT("重击弹刀：B 距 A = 最远判定 580 − 敌人到 A 300 = 280"),
		FMath::IsNearlyEqual(static_cast<float>(FVector::Dist2D(HeavyStand, ALoc)), 280.0f, 0.1f));
	// A 超出判定最远 → d 夹到 0，B 落在 A 处
	const FVector ABehind(700.0f, 0.0f, 0.0f);
	const FVector ClampedStand = UZCTeamSubsystem::ComputeHeavyParryStandLocation(ABehind, AFwd, EnemyLoc, EnemyFwd, 580.0f);
	TestTrue(TEXT("重击弹刀：A 超出判定最远时 B 落在 A 处（距离夹到 0）"), ClampedStand.Equals(ABehind, 0.01f));
	// 方向向量未归一化也能得到一致结果
	const FVector HeavyStandLongFwd = UZCTeamSubsystem::ComputeHeavyParryStandLocation(ALoc, FVector(-5.0f, 0.0f, 0.0f), EnemyLoc, FVector(3.0f, 0.0f, 0.0f), 580.0f);
	TestTrue(TEXT("重击弹刀：方向向量自动归一化"), HeavyStandLongFwd.Equals(HeavyStand, 0.01f));

	// 轻击弹刀：B 位于 A 正后方 222cm（A 面向 -X → B 在 +X 方向）→ (522,0,0)
	const FVector LightStart = UZCTeamSubsystem::ComputeLightParryApproachLocation(ALoc, AFwd, 222.0f);
	TestTrue(TEXT("轻击弹刀：B 位于 A 正后方 222cm (522,0,0)"), LightStart.Equals(FVector(522.0f, 0.0f, 0.0f), 0.01f));
	TestTrue(TEXT("轻击弹刀：B 到 A 的距离 = 出发距离"),
		FMath::IsNearlyEqual(static_cast<float>(FVector::Dist2D(LightStart, ALoc)), 222.0f, 0.01f));

	// 换人弹刀入场朝向：B 面向被弹刀敌人（只取水平 Yaw）
	const FRotator FaceEnemyAtOrigin = UZCTeamSubsystem::ComputeParryFacingRotation(FVector(522.0f, 0.0f, 0.0f), FVector::ZeroVector, 0.0f);
	TestTrue(TEXT("弹刀朝向：B 在 +X、敌人原点 → 朝向 -X（Yaw 180°）"),
		FMath::IsNearlyEqual(FRotator::NormalizeAxis(FaceEnemyAtOrigin.Yaw), 180.0f, 0.01f)
		&& FMath::IsNearlyZero(FaceEnemyAtOrigin.Pitch) && FMath::IsNearlyZero(FaceEnemyAtOrigin.Roll));
	const FRotator FaceEnemySide = UZCTeamSubsystem::ComputeParryFacingRotation(FVector(100.0f, 0.0f, 50.0f), FVector(100.0f, 200.0f, 20.0f), 0.0f);
	TestTrue(TEXT("弹刀朝向：敌人在侧方 +Y → 朝向 +Y（Yaw 90°）"),
		FMath::IsNearlyEqual(FaceEnemySide.Yaw, 90.0f, 0.01f));
	const FRotator FaceFallback = UZCTeamSubsystem::ComputeParryFacingRotation(FVector(100.0f, 0.0f, 50.0f), FVector(100.0f, 0.0f, 10.0f), 35.0f);
	TestTrue(TEXT("弹刀朝向：与敌人水平重合时回退 FallbackYaw"),
		FMath::IsNearlyEqual(FaceFallback.Yaw, 35.0f, 0.01f));

	// ---------- 重击弹刀击退曲线（纯逻辑） ----------
	TestTrue(TEXT("击退距离：Elapsed=0 → 0"), FMath::IsNearlyZero(UZCAssistParryAbility::ComputeKnockbackDistance(0.0f, 1.0f, 200.0f)));
	TestTrue(TEXT("击退距离：Elapsed=0.5s（中点）→ 150（先快后慢 ease-out）"),
		FMath::IsNearlyEqual(UZCAssistParryAbility::ComputeKnockbackDistance(0.5f, 1.0f, 200.0f), 150.0f, 0.01f));
	TestTrue(TEXT("击退距离：Elapsed=1.0s → 200"), FMath::IsNearlyEqual(UZCAssistParryAbility::ComputeKnockbackDistance(1.0f, 1.0f, 200.0f), 200.0f, 0.01f));
	TestTrue(TEXT("击退距离：超时夹到 200"), FMath::IsNearlyEqual(UZCAssistParryAbility::ComputeKnockbackDistance(2.0f, 1.0f, 200.0f), 200.0f, 0.01f));
	TestTrue(TEXT("击退距离：负时间 → 0"), FMath::IsNearlyZero(UZCAssistParryAbility::ComputeKnockbackDistance(-0.5f, 1.0f, 200.0f)));
	TestTrue(TEXT("击退距离：距离为 0 → 0"), FMath::IsNearlyZero(UZCAssistParryAbility::ComputeKnockbackDistance(0.5f, 1.0f, 0.0f)));
	TestTrue(TEXT("击退距离：时长 0 → 立即到位"), FMath::IsNearlyEqual(UZCAssistParryAbility::ComputeKnockbackDistance(0.1f, 0.0f, 200.0f), 200.0f, 0.01f));
	TestTrue(TEXT("击退曲线单调递增（0.3s < 0.6s）"),
		UZCAssistParryAbility::ComputeKnockbackDistance(0.6f, 1.0f, 200.0f) > UZCAssistParryAbility::ComputeKnockbackDistance(0.3f, 1.0f, 200.0f));
	TestTrue(TEXT("蒙太奇根位移：空蒙太奇返回 0"), FMath::IsNearlyZero(UZCAssistParryAbility::ComputeMontageRootMotionDistance(nullptr)));

	return true;
}

/**
 * 阶段五回归：支援突击技能标签、互斥与默认配置；换人动画与默认授予。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCTeamAssistConfigTest,
	"ZC.Team.AssistConfig",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCTeamAssistConfigTest::RunTest(const FString& Parameters)
{
	// ---------- 新标签注册 ----------
	struct FEntry
	{
		FGameplayTag Tag;
		const TCHAR* Expected;
	};
	const FEntry Entries[] = {
		{ ZCGameplayTags::Ability_AssistAttack, TEXT("Ability.AssistAttack") },
		{ ZCGameplayTags::Ability_AssistParry, TEXT("Ability.AssistParry") },
		{ ZCGameplayTags::State_AssistFollowUpWindow, TEXT("State.AssistFollowUpWindow") },
		{ ZCGameplayTags::State_AssistAttacking, TEXT("State.AssistAttacking") },
		{ ZCGameplayTags::State_AssistParry, TEXT("State.AssistParry") },
		{ ZCGameplayTags::State_AssistParrying, TEXT("State.AssistParrying") },
		{ ZCGameplayTags::State_AssistParryKnockback, TEXT("State.AssistParryKnockback") },
		{ ZCGameplayTags::State_EnemyWindup_Heavy, TEXT("State.EnemyWindup.Heavy") },
	};
	for (const FEntry& Entry : Entries)
	{
		TestTrue(FString::Printf(TEXT("%s 已注册"), Entry.Expected), Entry.Tag.IsValid());
		TestEqual(FString::Printf(TEXT("%s 路径正确"), Entry.Expected), Entry.Tag.ToString(), FString(Entry.Expected));
	}

	// ---------- 支援突击技能 ----------
	const UZCAssistAttackAbility* AssistCDO = GetDefault<UZCAssistAttackAbility>();
	TestNotNull(TEXT("支援突击 CDO 存在"), AssistCDO);
	if (AssistCDO)
	{
		const FGameplayTagContainer& AssetTags = AssistCDO->GetAssetTags();
		TestTrue(TEXT("支援突击 AssetTags 含 Ability.AssistAttack"), AssetTags.HasTag(ZCGameplayTags::Ability_AssistAttack));
		TestTrue(TEXT("支援突击 AssetTags 含 Ability.Slot.AssistFollowUp"), AssetTags.HasTag(ZCGameplayTags::Ability_Slot_AssistFollowUp));
		TestTrue(TEXT("支援突击 AssetTags 含 State.Attacking（受击/终结技可打断、起手可取消连招）"),
			AssetTags.HasTag(ZCGameplayTags::State_Attacking));

		FGameplayTagContainer OwnedTags;
		TestTrue(TEXT("支援突击 ActivationOwnedTags 可读"),
			GetTeamTagContainerDefault(UZCAssistAttackAbility::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
		TestTrue(TEXT("支援突击 OwnedTags 含 State.Attacking"), OwnedTags.HasTag(ZCGameplayTags::State_Attacking));
		TestTrue(TEXT("支援突击 OwnedTags 含 State.AssistAttacking"), OwnedTags.HasTag(ZCGameplayTags::State_AssistAttacking));

		FGameplayTagContainer BlockedTags;
		TestTrue(TEXT("支援突击 ActivationBlockedTags 可读"),
			GetTeamTagContainerDefault(UZCAssistAttackAbility::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(TEXT("支援突击被 State.Dead 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
		TestTrue(TEXT("支援突击被 State.Hit 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Hit));
		TestTrue(TEXT("支援突击被 State.ChainAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_ChainAttacking));
		TestTrue(TEXT("支援突击被 State.Ultimating 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Ultimating));
		TestTrue(TEXT("支援突击被 State.AssistAttacking 阻挡（防重入）"),
			BlockedTags.HasTag(ZCGameplayTags::State_AssistAttacking));
	}

	float Damage = 0.0f;
	float Daze = 0.0f;
	float HitDelay = 0.0f;
	float ActiveDuration = 0.0f;
	float Fallback = 0.0f;
	TestTrue(TEXT("DamageMultiplier 可读"), GetTeamFloatDefault(UZCAssistAttackAbility::StaticClass(), TEXT("DamageMultiplier"), Damage));
	TestTrue(TEXT("DazeMultiplier 可读"), GetTeamFloatDefault(UZCAssistAttackAbility::StaticClass(), TEXT("DazeMultiplier"), Daze));
	TestTrue(TEXT("HitDelay 可读"), GetTeamFloatDefault(UZCAssistAttackAbility::StaticClass(), TEXT("HitDelay"), HitDelay));
	TestTrue(TEXT("ActiveDuration 可读"), GetTeamFloatDefault(UZCAssistAttackAbility::StaticClass(), TEXT("ActiveDuration"), ActiveDuration));
	TestTrue(TEXT("FallbackDuration 可读"), GetTeamFloatDefault(UZCAssistAttackAbility::StaticClass(), TEXT("FallbackDuration"), Fallback));
	TestTrue(TEXT("支援突击伤害倍率显著高于普攻（> 1.5）"), Damage > 1.5f);
	TestTrue(TEXT("支援突击失衡倍率 > 1.5（高失衡）"), Daze > 1.5f);
	TestTrue(TEXT("命中延迟 > 0"), HitDelay > 0.0f);
	TestTrue(TEXT("有效动作时长 > 命中延迟"), ActiveDuration > HitDelay);
	TestTrue(TEXT("兜底时长 > 0"), Fallback > 0.0f);

	bool bHeavy = false;
	TestTrue(TEXT("bHeavyAttack 可读"), GetTeamBoolDefault(UZCAssistAttackAbility::StaticClass(), TEXT("bHeavyAttack"), bHeavy));
	TestTrue(TEXT("支援突击默认按重击结算"), bHeavy);

	FString AssistAnimPath;
	TestTrue(TEXT("AssistAttackAnimation 可读"), GetTeamSoftPathDefault(UZCAssistAttackAbility::StaticClass(), TEXT("AssistAttackAnimation"), AssistAnimPath));
	TestTrue(TEXT("支援突击动画指向 SwitchIn_Attack_Ex"), AssistAnimPath.Contains(TEXT("SwitchIn_Attack_Ex")));

	// ---------- 战斗组件：支援追击窗口配置 ----------
	const UZCCombatComponent* CombatCDO = GetDefault<UZCCombatComponent>();
	TestNotNull(TEXT("战斗组件 CDO 存在"), CombatCDO);
	if (CombatCDO)
	{
		TestTrue(TEXT("支援追击窗口时长 > 0"), CombatCDO->AssistFollowUpWindowDuration > 0.0f);
		TestTrue(TEXT("组件默认允许换人弹刀后开支援追击窗口（敌人构造里关闭）"), CombatCDO->bCanTriggerAssistFollowUp);
	}

	const AZCBaseEnemy* EnemyCDO = GetDefault<AZCBaseEnemy>();
	TestNotNull(TEXT("敌人 CDO 存在"), EnemyCDO);
	if (EnemyCDO && EnemyCDO->CombatComponent)
	{
		TestFalse(TEXT("敌人不触发支援追击窗口"), EnemyCDO->CombatComponent->bCanTriggerAssistFollowUp);
	}

	// ---------- 换人弹刀 GA（GA_Parry_L / GA_Parry_H） ----------
	const UGA_Parry_L* ParryLCDO = GetDefault<UGA_Parry_L>();
	const UGA_Parry_H* ParryHCDO = GetDefault<UGA_Parry_H>();
	TestNotNull(TEXT("GA_Parry_L CDO 存在"), ParryLCDO);
	TestNotNull(TEXT("GA_Parry_H CDO 存在"), ParryHCDO);
	if (ParryLCDO)
	{
		TestFalse(TEXT("GA_Parry_L 为轻攻击弹刀"), ParryLCDO->IsHeavyParry());
		TestTrue(TEXT("GA_Parry_L AssetTags 含 Ability.AssistParry"), ParryLCDO->GetAssetTags().HasTag(ZCGameplayTags::Ability_AssistParry));
		TestTrue(TEXT("GA_Parry_L AssetTags 含 State.Attacking（可被闪避/支援等取消）"), ParryLCDO->GetAssetTags().HasTag(ZCGameplayTags::State_Attacking));
		FGameplayTagContainer OwnedTags;
		TestTrue(TEXT("GA_Parry_L ActivationOwnedTags 可读"),
			GetTeamTagContainerDefault(UGA_Parry_L::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
		TestTrue(TEXT("GA_Parry_L OwnedTags 含 State.Attacking"), OwnedTags.HasTag(ZCGameplayTags::State_Attacking));
		TestTrue(TEXT("GA_Parry_L OwnedTags 含 State.AssistParrying（动作锁定）"), OwnedTags.HasTag(ZCGameplayTags::State_AssistParrying));
		FGameplayTagContainer BlockedTags;
		TestTrue(TEXT("GA_Parry_L ActivationBlockedTags 可读"),
			GetTeamTagContainerDefault(UGA_Parry_L::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(TEXT("GA_Parry_L 被 State.Hit 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Hit));
		TestTrue(TEXT("GA_Parry_L 被 State.AssistAttacking 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_AssistAttacking));
		TestTrue(TEXT("GA_Parry_L 被 State.Attacking 阻挡（防重入）"), BlockedTags.HasTag(ZCGameplayTags::State_Attacking));
		TestTrue(TEXT("GA_Parry_L 默认蒙太奇指向 AMT_Parry_L"), ParryLCDO->ParryMontage.ToString().Contains(TEXT("AMT_Parry_L")));
		TestEqual(TEXT("弹刀招架窗口默认 1.2s（覆盖完整 1.0s 前摇）"), ParryLCDO->ParryWindow, 1.2f);
		TestTrue(TEXT("GA_Parry_L 默认允许追击（弹刀成功后窗口内左键 → GA_RushAttack）"), ParryLCDO->CanTriggerFollowUpAttack());
	}
	if (ParryHCDO)
	{
		TestTrue(TEXT("GA_Parry_H 为重攻击弹刀"), ParryHCDO->IsHeavyParry());
		TestTrue(TEXT("GA_Parry_H 默认蒙太奇指向 AMT_Parry_H"), ParryHCDO->ParryMontage.ToString().Contains(TEXT("AMT_Parry_H")));
		TestTrue(TEXT("GA_Parry_H 等待姿势默认指向 AMT_Parry_Start"), ParryHCDO->HeavyStartMontage.ToString().Contains(TEXT("AMT_Parry_Start")));
		TestEqual(TEXT("GA_Parry_H 恢复播放时间点默认 1.0s"), ParryHCDO->HeavyResumeTime, 1.0f);
		TestEqual(TEXT("GA_Parry_H 定格/击退时长默认 1.0s"), ParryHCDO->HeavyFreezeDuration, 1.0f);
		TestEqual(TEXT("GA_Parry_H 击退距离默认 200cm"), ParryHCDO->HeavyKnockbackDistance, 200.0f);
		TestEqual(TEXT("GA_Parry_H 等待超时默认 2.0s"), ParryHCDO->HeavyWaitTimeout, 2.0f);
		TestFalse(TEXT("GA_Parry_H 起手（等待/定格击退期间）不允许追击输入"), ParryHCDO->CanTriggerFollowUpAttack());
	}

	// ---------- 玩家：默认授予支援突击 + 换人弹刀 GA + 换人动画配置 ----------
	TestTrue(TEXT("玩家默认授予支援突击技能"),
		TeamDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UZCAssistAttackAbility::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Parry_L（轻攻击弹刀）"),
		TeamDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Parry_L::StaticClass()));
	TestTrue(TEXT("玩家默认授予 GA_Parry_H（重攻击弹刀）"),
		TeamDefaultAbilitiesContain(AZCPlayerCharacter::StaticClass(), UGA_Parry_H::StaticClass()));

	FString SwitchInPath;
	FString AssistParryPath;
	TestTrue(TEXT("SwitchInNormalMontage 可读"), GetTeamSoftPathDefault(AZCPlayerCharacter::StaticClass(), TEXT("SwitchInNormalMontage"), SwitchInPath));
	TestTrue(TEXT("AssistParryAnimation 可读"), GetTeamSoftPathDefault(AZCPlayerCharacter::StaticClass(), TEXT("AssistParryAnimation"), AssistParryPath));
	TestTrue(TEXT("常规入场蒙太奇指向 AMT_SwitchIn_Normal"), SwitchInPath.Contains(TEXT("AMT_SwitchIn_Normal")));
	TestTrue(TEXT("换人弹刀动画指向 Parry_H_00_SwitchIn_Attack_Ex"), AssistParryPath.Contains(TEXT("Parry_H_00_SwitchIn_Attack_Ex")));

	FString SwitchOutPath;
	TestTrue(TEXT("SwitchOutNormalMontage 可读"), GetTeamSoftPathDefault(AZCPlayerCharacter::StaticClass(), TEXT("SwitchOutNormalMontage"), SwitchOutPath));
	TestTrue(TEXT("常规退场蒙太奇指向 AMT_SwitchOut_Normal"), SwitchOutPath.Contains(TEXT("AMT_SwitchOut_Normal")));

	// 换人蒙太奇对应可调参数
	float SwitchInRate = 0.0f;
	float SwitchOutRate = 0.0f;
	float SwitchInBlendIn = 0.0f;
	float SwitchOutBlendIn = 0.0f;
	float SwitchOutFallback = 0.0f;
	TestTrue(TEXT("SwitchInPlayRate 可读"), GetTeamFloatDefault(AZCPlayerCharacter::StaticClass(), TEXT("SwitchInPlayRate"), SwitchInRate));
	TestTrue(TEXT("SwitchOutPlayRate 可读"), GetTeamFloatDefault(AZCPlayerCharacter::StaticClass(), TEXT("SwitchOutPlayRate"), SwitchOutRate));
	TestTrue(TEXT("SwitchInBlendInTime 可读"), GetTeamFloatDefault(AZCPlayerCharacter::StaticClass(), TEXT("SwitchInBlendInTime"), SwitchInBlendIn));
	TestTrue(TEXT("SwitchOutBlendInTime 可读"), GetTeamFloatDefault(AZCPlayerCharacter::StaticClass(), TEXT("SwitchOutBlendInTime"), SwitchOutBlendIn));
	TestTrue(TEXT("SwitchOutFallbackDuration 可读"), GetTeamFloatDefault(AZCPlayerCharacter::StaticClass(), TEXT("SwitchOutFallbackDuration"), SwitchOutFallback));
	TestTrue(TEXT("入场蒙太奇倍率 > 0"), SwitchInRate > 0.0f);
	TestTrue(TEXT("退场蒙太奇倍率 > 0"), SwitchOutRate > 0.0f);
	TestTrue(TEXT("入场混入 >= 0"), SwitchInBlendIn >= 0.0f);
	TestTrue(TEXT("退场混入 >= 0"), SwitchOutBlendIn >= 0.0f);
	TestTrue(TEXT("退场兜底时长 > 0"), SwitchOutFallback > 0.0f);

	return true;
}

/**
 * 换人表现编排回归（纯逻辑）：
 *   - Q（逆序）：新角色从被替换角色左后方（-Back, -Side）冲出，被替换角色在其右前方；
 *   - E（顺序）：新角色从被替换角色右后方（-Back, +Side）冲出，被替换角色在其左前方；
 *   - 被替换角色不位移（原地退场），两者相对位置随朝向旋转正确。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCTeamSwitchChoreographyTest,
	"ZC.Team.SwitchChoreography",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCTeamSwitchChoreographyTest::RunTest(const FString& Parameters)
{
	const float Back = 150.0f;
	const float Side = 120.0f;

	// ---------- 局部偏移：X=前，Y=右 ----------
	const FVector OrderOffset = UZCTeamSubsystem::ComputeSwitchEntryOffset(/*bReverseOrder=*/false, Back, Side);
	TestEqual(TEXT("E 顺序入场：右后方 X=-Back"), static_cast<float>(OrderOffset.X), -Back);
	TestEqual(TEXT("E 顺序入场：右后方 Y=+Side"), static_cast<float>(OrderOffset.Y), Side);

	const FVector ReverseOffset = UZCTeamSubsystem::ComputeSwitchEntryOffset(/*bReverseOrder=*/true, Back, Side);
	TestEqual(TEXT("Q 逆序入场：左后方 X=-Back"), static_cast<float>(ReverseOffset.X), -Back);
	TestEqual(TEXT("Q 逆序入场：左后方 Y=-Side"), static_cast<float>(ReverseOffset.Y), -Side);

	// 负偏移按 0 处理（不会把新角色传到前方）
	const FVector ClampedOffset = UZCTeamSubsystem::ComputeSwitchEntryOffset(false, -10.0f, -20.0f);
	TestEqual(TEXT("负偏移夹到 0（X）"), static_cast<float>(ClampedOffset.X), 0.0f);
	TestEqual(TEXT("负偏移夹到 0（Y）"), static_cast<float>(ClampedOffset.Y), 0.0f);

	// ---------- 世界位置（朝向 yaw=0：前=+X，右=+Y） ----------
	const FVector OutgoingLocation(100.0f, 200.0f, 0.0f);
	const FRotator OutgoingRotation(0.0f, 0.0f, 0.0f);
	const FVector OrderIncoming = UZCTeamSubsystem::ComputeSwitchEntryLocation(OutgoingLocation, OutgoingRotation, false, Back, Side);
	TestEqual(TEXT("E 顺序：新角色在被替换角色右后方（X）"), static_cast<float>(OrderIncoming.X), static_cast<float>(OutgoingLocation.X) - Back);
	TestEqual(TEXT("E 顺序：新角色在被替换角色右后方（Y：角色右侧 +Side）"), static_cast<float>(OrderIncoming.Y), static_cast<float>(OutgoingLocation.Y) + Side);
	// 被替换角色位于新角色左前方（新角色局部 +Forward*Back -Right*Side）
	TestTrue(TEXT("E 顺序：被替换角色位于新角色左前方"),
		(OrderIncoming + FVector(Back, -Side, 0.0f)).Equals(OutgoingLocation, 0.01f));

	const FVector ReverseIncoming = UZCTeamSubsystem::ComputeSwitchEntryLocation(OutgoingLocation, OutgoingRotation, true, Back, Side);
	TestEqual(TEXT("Q 逆序：新角色在被替换角色左后方（X）"), static_cast<float>(ReverseIncoming.X), static_cast<float>(OutgoingLocation.X) - Back);
	TestEqual(TEXT("Q 逆序：新角色在被替换角色左后方（Y：角色左侧 -Side）"), static_cast<float>(ReverseIncoming.Y), static_cast<float>(OutgoingLocation.Y) - Side);
	// 被替换角色位于新角色右前方（新角色局部 +Forward*Back +Right*Side）
	TestTrue(TEXT("Q 逆序：被替换角色位于新角色右前方"),
		(ReverseIncoming + FVector(Back, Side, 0.0f)).Equals(OutgoingLocation, 0.01f));

	// ---------- 朝向旋转（yaw=90：前=+Y，右=-X） ----------
	const FRotator Yaw90(0.0f, 90.0f, 0.0f);
	const FVector RotatedReverse = UZCTeamSubsystem::ComputeSwitchEntryLocation(FVector::ZeroVector, Yaw90, true, Back, Side);
	// 局部 (-Back, -Side) 旋转 90°：x = -(-Side) = +Side，y = -Back → 世界 (+Side, -Back)
	TestTrue(TEXT("Q 逆序按朝向旋转（yaw 90 → (+Side, -Back)）"),
		RotatedReverse.Equals(FVector(Side, -Back, 0.0f), 0.01f));

	// ---------- 换人表现默认参数（镜头由 ZC_Presentation 的独立相机系统接管，见 ZCCameraAutomationTests） ----------
	float BackOffset = 0.0f;
	float SideOffset = 0.0f;
	TestTrue(TEXT("SwitchInBackOffset 可读"), GetTeamFloatDefault(UZCTeamSubsystem::StaticClass(), TEXT("SwitchInBackOffset"), BackOffset));
	TestTrue(TEXT("SwitchInSideOffset 可读"), GetTeamFloatDefault(UZCTeamSubsystem::StaticClass(), TEXT("SwitchInSideOffset"), SideOffset));
	TestTrue(TEXT("入场后置距离 > 0"), BackOffset > 0.0f);
	TestTrue(TEXT("入场侧置距离 > 0"), SideOffset > 0.0f);

	return true;
}

/**
 * 阶段五回归：支援突击期间的动作互斥（不可闪避/弹刀/连招/特殊技/连携/换人取消）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCTeamActionLocksTest,
	"ZC.Team.ActionLocks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCTeamActionLocksTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const UClass* Class;
		const TCHAR* Name;
	};
	const FCase Cases[] = {
		{ UZCComboAttackAbility::StaticClass(), TEXT("连招技能") },
		{ UZCDodgeAbility::StaticClass(), TEXT("闪避技能") },
		{ UZCParryAbility::StaticClass(), TEXT("弹刀技能") },
		{ UZCChainAttackAbility::StaticClass(), TEXT("连携技能") },
	};
	for (const FCase& Case : Cases)
	{
		FGameplayTagContainer BlockedTags;
		TestTrue(FString::Printf(TEXT("%s ActivationBlockedTags 可读"), Case.Name),
			GetTeamTagContainerDefault(Case.Class, TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(FString::Printf(TEXT("%s 被 State.AssistAttacking 阻挡（支援突击期间不可释放）"), Case.Name),
			BlockedTags.HasTag(ZCGameplayTags::State_AssistAttacking));
	}

	// 终结技不被阻挡：起手 CancelAttackingAbilities 可以取消支援突击（终结技可打断）
	FGameplayTagContainer UltimateBlockedTags;
	TestTrue(TEXT("终结技 ActivationBlockedTags 可读"),
		GetTeamTagContainerDefault(UZCUltimateAbility::StaticClass(), TEXT("ActivationBlockedTags"), UltimateBlockedTags));
	TestFalse(TEXT("终结技不被 State.AssistAttacking 阻挡（可取消支援突击）"),
		UltimateBlockedTags.HasTag(ZCGameplayTags::State_AssistAttacking));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
