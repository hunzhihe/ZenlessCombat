// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "ZCCombatComponent.h"
#include "ZCCombatTypes.h"
#include "ZCComboAttackAbility.h"
#include "ZCDodgeAbility.h"
#include "ZCGameplayTags.h"
#include "ZCParryAbility.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	/** 从类 CDO 上按反射读取 float 属性（能力参数多为 protected，测试不直接访问成员） */
	bool GetFloatDefault(const UClass* Class, const TCHAR* PropertyName, float& OutValue)
	{
		const FFloatProperty* Property = Class ? FindFProperty<FFloatProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	/** 从类 CDO 上按反射读取 FGameplayTagContainer 属性（ActivationOwnedTags 等为 protected） */
	bool GetTagContainerDefault(const UClass* Class, const TCHAR* PropertyName, FGameplayTagContainer& OutValue)
	{
		const FStructProperty* Property = Class ? FindFProperty<FStructProperty>(Class, PropertyName) : nullptr;
		if (!Property || !Property->Struct || Property->Struct->GetFName() != FName(TEXT("GameplayTagContainer")))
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

	/** 从类 CDO 上按反射读取 bool 属性（能力参数多为 protected，测试不直接访问成员） */
	bool GetBoolDefault(const UClass* Class, const TCHAR* PropertyName, bool& OutValue)
	{
		const FBoolProperty* Property = Class ? FindFProperty<FBoolProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		return true;
	}

	/** 从类 CDO 上读取 TSoftObjectPtr 属性路径字符串 */
	bool GetSoftPathDefault(const UClass* Class, const TCHAR* PropertyName, FString& OutPath)
	{
		const FSoftObjectProperty* Property = Class ? FindFProperty<FSoftObjectProperty>(Class, PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		const FSoftObjectPtr Value = Property->GetPropertyValue_InContainer(Class->GetDefaultObject());
		OutPath = Value.ToString();
		return true;
	}
}

/**
 * 阶段三回归测试：防御判定优先级（纯逻辑）。
 *
 * 锁住 ApplyDamageToActor 的唯一分流函数：
 *   死亡 > 招架窗口 > 无敌帧 > 正常命中
 * 顺序错了会出现"招架窗口被无敌帧分支吃走，丢不到弹刀"或"鞭尸"等隐蔽问题。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCDefenseClassificationTest,
	"ZC.Defense.Classification",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCDefenseClassificationTest::RunTest(const FString& Parameters)
{
	using EOutcome = EZCDefenseOutcome;

	// 正常命中
	TestEqual(TEXT("无任何防御标签 -> 正常命中"),
		UZCCombatComponent::ClassifyDefenseOutcome(false, false, false), EOutcome::Hit);

	// 无敌帧
	TestEqual(TEXT("仅无敌帧 -> 闪避挡下"),
		UZCCombatComponent::ClassifyDefenseOutcome(false, false, true), EOutcome::DodgedByIFrame);

	// 招架
	TestEqual(TEXT("仅招架窗口 -> 弹刀判定"),
		UZCCombatComponent::ClassifyDefenseOutcome(false, true, false), EOutcome::Parried);

	// 招架优先于无敌帧
	TestEqual(TEXT("招架 + 无敌帧共存 -> 招架优先（弹刀判定）"),
		UZCCombatComponent::ClassifyDefenseOutcome(false, true, true), EOutcome::Parried);

	// 死亡最高优先级
	TestEqual(TEXT("已死亡 -> 忽略（即使处于无敌帧）"),
		UZCCombatComponent::ClassifyDefenseOutcome(true, false, true), EOutcome::IgnoredByDead);
	TestEqual(TEXT("已死亡 + 招架 -> 忽略（不触发弹刀）"),
		UZCCombatComponent::ClassifyDefenseOutcome(true, true, false), EOutcome::IgnoredByDead);
	TestEqual(TEXT("已死亡 + 全部防御状态 -> 忽略"),
		UZCCombatComponent::ClassifyDefenseOutcome(true, true, true), EOutcome::IgnoredByDead);

	// 无敌挡下的细分：完美闪避 vs 普通挡下
	TestEqual(TEXT("完美闪避窗口内 -> 完美闪避"),
		UZCCombatComponent::ClassifyDodgeOutcome(true), EZCDodgeOutcome::PerfectDodge);
	TestEqual(TEXT("不在完美窗口 -> 普通无敌挡下"),
		UZCCombatComponent::ClassifyDodgeOutcome(false), EZCDodgeOutcome::NormalBlock);

	// 前摇闪避成功（敌人 0.4s 预警期间按下闪避键）：即使无敌帧已结束也按闪避成功处理
	TestEqual(TEXT("前摇闪避成功（无无敌帧）-> 挡下（按闪避成功）"),
		UZCCombatComponent::ClassifyDefenseOutcome(false, false, false, true), EOutcome::DodgedByIFrame);
	TestEqual(TEXT("前摇闪避成功 + 无敌帧 -> 挡下"),
		UZCCombatComponent::ClassifyDefenseOutcome(false, false, true, true), EOutcome::DodgedByIFrame);
	TestEqual(TEXT("招架优先于前摇闪避成功 -> 弹刀"),
		UZCCombatComponent::ClassifyDefenseOutcome(false, true, false, true), EOutcome::Parried);
	TestEqual(TEXT("死亡优先于前摇闪避成功 -> 忽略"),
		UZCCombatComponent::ClassifyDefenseOutcome(true, false, false, true), EOutcome::IgnoredByDead);

	return true;
}

/**
 * 阶段三回归测试：防御相关 GameplayTag 注册与路径。
 * 标签注册失败时无敌/招架/完美闪避会静默失效，必须用测试守住。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCDefenseTagRegistryTest,
	"ZC.Defense.Tags",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCDefenseTagRegistryTest::RunTest(const FString& Parameters)
{
	struct FEntry
	{
		FGameplayTag Tag;
		const TCHAR* Expected;
	};

	const FEntry Entries[] = {
		{ ZCGameplayTags::State_Dodging, TEXT("State.Dodging") },
		{ ZCGameplayTags::State_Invincible, TEXT("State.Invincible") },
		{ ZCGameplayTags::State_Parrying, TEXT("State.Parrying") },
		{ ZCGameplayTags::State_PerfectDodgeWindow, TEXT("State.PerfectDodgeWindow") },
		{ ZCGameplayTags::State_DodgeCounterWindow, TEXT("State.DodgeCounterWindow") },
		{ ZCGameplayTags::State_EnemyWindup, TEXT("State.EnemyWindup") },
		{ ZCGameplayTags::Ability_Dodge, TEXT("Ability.Dodge") },
		{ ZCGameplayTags::Ability_Parry, TEXT("Ability.Parry") },
	};

	for (const FEntry& Entry : Entries)
	{
		TestTrue(FString::Printf(TEXT("%s 已注册"), Entry.Expected), Entry.Tag.IsValid());
		TestEqual(FString::Printf(TEXT("%s 路径正确"), Entry.Expected), Entry.Tag.ToString(), FString(Entry.Expected));
	}

	// 名字相近但语义不同的标签不能互相匹配（避免弹刀窗口误判到完美闪避窗口）
	const FGameplayTag ParryingTag = ZCGameplayTags::State_Parrying;
	const FGameplayTag PerfectDodgeTag = ZCGameplayTags::State_PerfectDodgeWindow;
	TestFalse(TEXT("State.Parrying 不与 State.PerfectDodgeWindow 匹配"),
		ParryingTag.MatchesTag(PerfectDodgeTag));

	return true;
}

/**
 * 阶段三回归测试：三个防御相关技能的标签配置。
 *
 * 重点回归（曾踩过的坑）：GAS 的 CancelAbilities 只匹配 AssetTags，不匹配 ActivationOwnedTags。
 * 因此"可被取消链打断"的技能必须把状态标签写进 AssetTags：
 *   - 连招：AssetTags 含 State.Attacking（受击/闪避能取消它，否则闪避后连招会续播）
 *   - 弹刀：AssetTags 含 Ability.Parry（弹刀成功/闪避可取消窗口）
 *
 * ActivationOwnedTags / ActivationBlockedTags 是 UGameplayAbility 的 protected 成员，用反射读取。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCDefenseAbilityTagConfigTest,
	"ZC.Defense.AbilityTags",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCDefenseAbilityTagConfigTest::RunTest(const FString& Parameters)
{
	// ---------- 连招技能 ----------
	const UZCComboAttackAbility* ComboCDO = GetDefault<UZCComboAttackAbility>();
	TestNotNull(TEXT("连招技能 CDO 存在"), ComboCDO);
	if (ComboCDO)
	{
		TestTrue(TEXT("连招 AssetTags 含 Ability.Combo.Attack"),
			ComboCDO->GetAssetTags().HasTag(ZCGameplayTags::Ability_Combo_Attack));
		TestTrue(TEXT("连招 AssetTags 含 State.Attacking（CancelAbilities 才能取消它）"),
			ComboCDO->GetAssetTags().HasTag(ZCGameplayTags::State_Attacking));

		FGameplayTagContainer OwnedTags;
		TestTrue(TEXT("连招 ActivationOwnedTags 可读"),
			GetTagContainerDefault(UZCComboAttackAbility::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
		TestTrue(TEXT("连招 ActivationOwnedTags 含 State.Attacking"),
			OwnedTags.HasTag(ZCGameplayTags::State_Attacking));
	}

	// ---------- 闪避技能 ----------
	const UZCDodgeAbility* DodgeCDO = GetDefault<UZCDodgeAbility>();
	TestNotNull(TEXT("闪避技能 CDO 存在"), DodgeCDO);
	if (DodgeCDO)
	{
		TestTrue(TEXT("闪避 AssetTags 含 Ability.Dodge"),
			DodgeCDO->GetAssetTags().HasTag(ZCGameplayTags::Ability_Dodge));

		FGameplayTagContainer OwnedTags;
		TestTrue(TEXT("闪避 ActivationOwnedTags 可读"),
			GetTagContainerDefault(UZCDodgeAbility::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
		TestTrue(TEXT("闪避 ActivationOwnedTags 含 State.Dodging（动画实例据此暂停朝向/TurnBack）"),
			OwnedTags.HasTag(ZCGameplayTags::State_Dodging));
		TestFalse(TEXT("闪避不应带 State.Invincible 常驻（无敌由窗口计时控制）"),
			OwnedTags.HasTag(ZCGameplayTags::State_Invincible));

		FGameplayTagContainer BlockedTags;
		TestTrue(TEXT("闪避 ActivationBlockedTags 可读"),
			GetTagContainerDefault(UZCDodgeAbility::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(TEXT("闪避被 State.Dead 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
		TestTrue(TEXT("闪避被 State.Hit 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Hit));
	}

	// ---------- 弹刀技能 ----------
	const UZCParryAbility* ParryCDO = GetDefault<UZCParryAbility>();
	TestNotNull(TEXT("弹刀技能 CDO 存在"), ParryCDO);
	if (ParryCDO)
	{
		TestTrue(TEXT("弹刀 AssetTags 含 Ability.Parry"),
			ParryCDO->GetAssetTags().HasTag(ZCGameplayTags::Ability_Parry));

		FGameplayTagContainer OwnedTags;
		TestTrue(TEXT("弹刀 ActivationOwnedTags 可读"),
			GetTagContainerDefault(UZCParryAbility::StaticClass(), TEXT("ActivationOwnedTags"), OwnedTags));
		TestTrue(TEXT("弹刀 ActivationOwnedTags 含 State.Parrying"),
			OwnedTags.HasTag(ZCGameplayTags::State_Parrying));

		FGameplayTagContainer BlockedTags;
		TestTrue(TEXT("弹刀 ActivationBlockedTags 可读"),
			GetTagContainerDefault(UZCParryAbility::StaticClass(), TEXT("ActivationBlockedTags"), BlockedTags));
		TestTrue(TEXT("弹刀被 State.Dead 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dead));
		TestTrue(TEXT("弹刀被 State.Hit 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Hit));
		TestTrue(TEXT("弹刀被 State.Dodging 阻挡"), BlockedTags.HasTag(ZCGameplayTags::State_Dodging));
	}

	return true;
}

/**
 * 阶段三回归测试：闪避/弹刀窗口参数与动画默认路径。
 * 只验证数值关系与软路径非空（不加载具体序列，避免受 gitignore 的动画资产缺失影响 CI）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCDefenseAbilityConfigTest,
	"ZC.Defense.AbilityConfig",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCDefenseAbilityConfigTest::RunTest(const FString& Parameters)
{
	float IFrame = 0.0f;
	float PerfectWindow = 0.0f;
	float FrontDuration = 0.0f;
	float BackDuration = 0.0f;

	TestTrue(TEXT("闪避 IFrameDuration 可读"),
		GetFloatDefault(UZCDodgeAbility::StaticClass(), TEXT("IFrameDuration"), IFrame));
	TestTrue(TEXT("闪避 PerfectDodgeWindow 可读"),
		GetFloatDefault(UZCDodgeAbility::StaticClass(), TEXT("PerfectDodgeWindow"), PerfectWindow));
	TestTrue(TEXT("闪避 FrontDodgeDuration 可读"),
		GetFloatDefault(UZCDodgeAbility::StaticClass(), TEXT("FrontDodgeDuration"), FrontDuration));
	TestTrue(TEXT("闪避 BackDodgeDuration 可读"),
		GetFloatDefault(UZCDodgeAbility::StaticClass(), TEXT("BackDodgeDuration"), BackDuration));

	TestTrue(TEXT("无敌帧 > 0"), IFrame > 0.0f);
	TestTrue(TEXT("完美闪避窗口 > 0"), PerfectWindow > 0.0f);
	TestTrue(TEXT("完美闪避窗口不超过无敌帧（否则窗口后段不会被无敌挡下）"),
		PerfectWindow <= IFrame + KINDA_SMALL_NUMBER);
	TestTrue(TEXT("前闪时长 > 0"), FrontDuration > 0.0f);
	TestTrue(TEXT("后闪时长 > 0"), BackDuration > 0.0f);

	// 前摇闪避规则：敌人前摇（0.4s 预警）期间按下闪避键即算闪避成功
	bool bGuaranteeWindupDodge = false;
	TestTrue(TEXT("闪避 bGuaranteeDodgeDuringEnemyWindup 可读"),
		GetBoolDefault(UZCDodgeAbility::StaticClass(), TEXT("bGuaranteeDodgeDuringEnemyWindup"), bGuaranteeWindupDodge));
	TestTrue(TEXT("闪避默认开启：敌人前摇期间按下闪避键即算闪避成功"), bGuaranteeWindupDodge);

	FString Path;
	TestTrue(TEXT("前闪动画软引用可读"),
		GetSoftPathDefault(UZCDodgeAbility::StaticClass(), TEXT("FrontEvadeAnimation"), Path));
	TestTrue(TEXT("前闪动画指向 Evade_Front"), Path.Contains(TEXT("Evade_Front")));
	TestTrue(TEXT("后闪动画软引用可读"),
		GetSoftPathDefault(UZCDodgeAbility::StaticClass(), TEXT("BackEvadeAnimation"), Path));
	TestTrue(TEXT("后闪动画指向 Evade_Back"), Path.Contains(TEXT("Evade_Back")));

	float ParryWindow = 0.0f;
	TestTrue(TEXT("弹刀 ParryWindow 可读"),
		GetFloatDefault(UZCParryAbility::StaticClass(), TEXT("ParryWindow"), ParryWindow));
	TestTrue(TEXT("招架窗口 > 0"), ParryWindow > 0.0f);

	TestTrue(TEXT("招架姿态动画软引用可读"),
		GetSoftPathDefault(UZCParryAbility::StaticClass(), TEXT("ParryWindowAnimation"), Path));
	TestTrue(TEXT("招架姿态指向 ParryStart_01"), Path.Contains(TEXT("ParryStart_01")));
	TestTrue(TEXT("弹刀成功动作软引用可读"),
		GetSoftPathDefault(UZCParryAbility::StaticClass(), TEXT("ParrySuccessAnimation"), Path));
	TestTrue(TEXT("弹刀成功动作指向 Parry_L_00"), Path.Contains(TEXT("Parry_L_00")));

	return true;
}

/**
 * 阶段三回归测试：战斗组件的防御侧默认参数。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCDefenseComponentDefaultsTest,
	"ZC.Defense.CombatComponentDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCDefenseComponentDefaultsTest::RunTest(const FString& Parameters)
{
	const UZCCombatComponent* CombatCDO = GetDefault<UZCCombatComponent>();
	TestNotNull(TEXT("战斗组件 CDO 存在"), CombatCDO);
	if (!CombatCDO)
	{
		return false;
	}

	TestTrue(TEXT("闪避反击窗口时长 > 0（完美闪避后可接反击）"), CombatCDO->DodgeCounterWindowDuration > 0.0f);
	// 重击判定放大（换人弹刀重击站位与命中用）
	TestTrue(TEXT("重击判定范围默认放大（HeavyAttackRange=560 > 轻击 200）"),
		FMath::IsNearlyEqual(CombatCDO->HeavyAttackRange, 560.0f, 0.1f) && CombatCDO->HeavyAttackRange > CombatCDO->AttackRange);
	TestTrue(TEXT("重击判定半径默认放大（HeavyAttackRadius=60 > 轻击 25）"),
		FMath::IsNearlyEqual(CombatCDO->HeavyAttackRadius, 60.0f, 0.1f) && CombatCDO->HeavyAttackRadius > CombatCDO->AttackRadius);
	TestFalse(TEXT("默认不使用重击判定范围（由敌人 EnterWindup 按轻重切换）"), CombatCDO->bUseHeavyAttackRange);
	TestTrue(TEXT("默认当前判定最远 = ForwardOffset + AttackRange"),
		FMath::IsNearlyEqual(CombatCDO->GetCurrentAttackMaxReach(), CombatCDO->ForwardOffset + CombatCDO->AttackRange, 0.01f));
	TestTrue(TEXT("弹刀硬直时长 > 0（弹刀成功可打断敌人）"), CombatCDO->ParryStaggerDuration > 0.0f);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
