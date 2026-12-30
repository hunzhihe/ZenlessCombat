// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#include "ZCAssistAttackAbility.h"
#include "ZCChainAttackAbility.h"
#include "ZCCharacterDataAsset.h"
#include "ZCDodgeAbility.h"
#include "ZCParryAbility.h"
#include "ZCPlayerCharacter.h"
#include "ZCUltimateAbility.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool GetDataFloatProp(const UObject* Object, const TCHAR* PropertyName, float& OutValue)
	{
		const FFloatProperty* Property = Object ? FindFProperty<FFloatProperty>(Object->GetClass(), PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Object);
		return true;
	}

	bool GetDataBoolProp(const UObject* Object, const TCHAR* PropertyName, bool& OutValue)
	{
		const FBoolProperty* Property = Object ? FindFProperty<FBoolProperty>(Object->GetClass(), PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Object);
		return true;
	}

	bool GetDataSoftPathProp(const UObject* Object, const TCHAR* PropertyName, FString& OutPath)
	{
		const FSoftObjectProperty* Property = Object ? FindFProperty<FSoftObjectProperty>(Object->GetClass(), PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutPath = Property->GetPropertyValue_InContainer(Object).ToString();
		return true;
	}

	bool GetDataNameProp(const UObject* Object, const TCHAR* PropertyName, FName& OutValue)
	{
		const FNameProperty* Property = Object ? FindFProperty<FNameProperty>(Object->GetClass(), PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		OutValue = Property->GetPropertyValue_InContainer(Object);
		return true;
	}
}

/**
 * 阶段五后重构回归：角色数据资产默认值 = 旧硬编码默认值（未指定资产时行为不变）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCCharacterDataDefaultsTest,
	"ZC.CharacterData.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCCharacterDataDefaultsTest::RunTest(const FString& Parameters)
{
	const UZCCharacterDataAsset* Data = GetDefault<UZCCharacterDataAsset>();
	TestNotNull(TEXT("角色数据资产 CDO 存在"), Data);
	if (!Data)
	{
		return false;
	}

	// ---------- 基础属性 ----------
	TestEqual(TEXT("默认最大生命 100"), Data->Attributes.MaxHealth, 100.0f);
	TestEqual(TEXT("默认攻击 10"), Data->Attributes.Attack, 10.0f);
	TestEqual(TEXT("默认防御 2"), Data->Attributes.Defense, 2.0f);
	TestEqual(TEXT("默认失衡强度 10"), Data->Attributes.Impact, 10.0f);
	TestEqual(TEXT("默认最大能量 100"), Data->Attributes.MaxEnergy, 100.0f);
	TestEqual(TEXT("默认最大喧响 3000"), Data->Attributes.MaxDecibel, 3000.0f);
	TestEqual(TEXT("默认最大支援点 6"), Data->Attributes.MaxSupportPoints, 6.0f);
	TestEqual(TEXT("默认最大失衡值 100"), Data->Attributes.MaxDaze, 100.0f);

	// ---------- 战斗参数 ----------
	TestEqual(TEXT("默认防御因子 50"), Data->Combat.DefenseFactor, 50.0f);
	TestEqual(TEXT("默认攻击前偏 40"), Data->Combat.ForwardOffset, 40.0f);
	TestEqual(TEXT("默认攻击距离 200"), Data->Combat.AttackRange, 200.0f);
	TestEqual(TEXT("默认攻击半径 25"), Data->Combat.AttackRadius, 25.0f);
	TestEqual(TEXT("默认武器插槽前缀 Anbi_Weapon_02"), Data->Combat.WeaponSocketPrefix, FName(TEXT("Anbi_Weapon_02")));
	TestTrue(TEXT("默认绘制武器轨迹"), Data->Combat.bDrawWeaponTrail);
	TestEqual(TEXT("默认失衡持续 3s"), Data->Combat.StaggerDuration, 3.0f);
	TestEqual(TEXT("默认失衡易伤 1.5"), Data->Combat.StaggeredDamageMultiplier, 1.5f);
	TestFalse(TEXT("玩家默认不进入失衡"), Data->Combat.bCanBeStaggered);
	TestTrue(TEXT("玩家默认命中积攒资源"), Data->Combat.bGainResourcesOnHit);
	TestEqual(TEXT("默认每次命中能量 +3"), Data->Combat.EnergyGainPerHit, 3.0f);
	TestEqual(TEXT("默认每次命中喧响 +20"), Data->Combat.DecibelGainPerHit, 20.0f);
	TestEqual(TEXT("默认闪避反击窗口 1.2s"), Data->Combat.DodgeCounterWindowDuration, 1.2f);
	TestEqual(TEXT("默认弹刀硬直 0.6s"), Data->Combat.ParryStaggerDuration, 0.6f);
	TestEqual(TEXT("默认连携窗口 2s"), Data->Combat.ChainAttackWindowDuration, 2.0f);
	TestTrue(TEXT("默认允许触发连携窗口"), Data->Combat.bCanTriggerChainAttack);
	TestEqual(TEXT("默认单次失衡连携 1 次"), Data->Combat.MaxChainAttacksPerStagger, 1);
	TestEqual(TEXT("默认支援追击窗口 1.5s"), Data->Combat.AssistFollowUpWindowDuration, 1.5f);
	TestTrue(TEXT("默认允许换人弹刀开支援追击窗口"), Data->Combat.bCanTriggerAssistFollowUp);

	// ---------- 受击 ----------
	TestEqual(TEXT("默认受击硬直 0.25s"), Data->HitReaction.HitStunDuration, 0.25f);
	TestEqual(TEXT("默认击退强度 260"), Data->HitReaction.KnockbackStrength, 260.0f);
	TestTrue(TEXT("默认不配受击蒙太奇"), Data->HitReaction.HitReactMontage.IsNull());

	// ---------- 连招 / 收招 ----------
	TestTrue(TEXT("ComboData 默认指向 DA_Combo_Anbi"), Data->Combo.ComboData.ToString().Contains(TEXT("DA_Combo_Anbi")));
	TestTrue(TEXT("ComboMontage 默认指向 AMT_NormalAttack"), Data->Combo.ComboMontage.ToString().Contains(TEXT("AMT_NormalAttack")));
	TestEqual(TEXT("默认 4 段收招动画"), Data->Combo.RecoveryAnimations.Num(), 4);
	if (Data->Combo.RecoveryAnimations.Num() == 4)
	{
		TestTrue(TEXT("第 4 段收招指向 Attack_Normal_04_End"),
			Data->Combo.RecoveryAnimations[3].ToString().Contains(TEXT("SK_Anbi03_Anbi_Attack_Normal_04_End")));
	}
	TestEqual(TEXT("默认收招混入 0.18s"), Data->Combo.RecoveryBlendInTime, 0.18f);
	TestEqual(TEXT("默认收招混出 0.2s"), Data->Combo.RecoveryBlendOutTime, 0.2f);
	TestEqual(TEXT("默认蒙太奇混出 0.15s"), Data->Combo.MontageBlendOutTime, 0.15f);
	TestFalse(TEXT("默认不强制播完整攻击动画再收招"), Data->Combo.bPlayFullAttackBeforeRecovery);
	TestTrue(TEXT("默认由动画长度反推段时长"), Data->Combo.bDeriveSegmentDurationFromAnimation);
	TestTrue(TEXT("默认按段时长同步蒙太奇速率"), Data->Combo.bSyncMontageRateToSegment);
	TestTrue(TEXT("默认排队衔接"), Data->Combo.ChainMode == EZCComboChainMode::QueueAtEnd);

	// ---------- 换人动画 ----------
	TestTrue(TEXT("默认入场蒙太奇指向 AMT_SwitchIn_Normal"), Data->Switch.SwitchInNormalMontage.ToString().Contains(TEXT("AMT_SwitchIn_Normal")));
	TestTrue(TEXT("默认退场蒙太奇指向 AMT_SwitchOut_Normal"), Data->Switch.SwitchOutNormalMontage.ToString().Contains(TEXT("AMT_SwitchOut_Normal")));
	TestTrue(TEXT("默认换人弹刀动画指向 Parry_H_00_SwitchIn_Attack_Ex"), Data->Switch.AssistParryAnimation.ToString().Contains(TEXT("Parry_H_00_SwitchIn_Attack_Ex")));
	TestEqual(TEXT("入场蒙太奇倍率 1.0"), Data->Switch.SwitchInPlayRate, 1.0f);
	TestEqual(TEXT("入场蒙太奇混入 0.06"), Data->Switch.SwitchInBlendInTime, 0.06f);
	TestEqual(TEXT("入场蒙太奇混出 0.2"), Data->Switch.SwitchInBlendOutTime, 0.2f);
	TestEqual(TEXT("入场被移动打断的快速混出 0.08"), Data->Switch.SwitchInMoveCancelBlendTime, 0.08f);
	TestEqual(TEXT("退场蒙太奇倍率 1.0"), Data->Switch.SwitchOutPlayRate, 1.0f);
	TestEqual(TEXT("退场蒙太奇混入 0.06"), Data->Switch.SwitchOutBlendInTime, 0.06f);
	TestEqual(TEXT("退场蒙太奇混出 0.2"), Data->Switch.SwitchOutBlendOutTime, 0.2f);
	TestTrue(TEXT("退场兜底时长 > 0"), Data->Switch.SwitchOutFallbackDuration > 0.0f);

	// ---------- 各技能配置段 ----------
	TestEqual(TEXT("闪避无敌帧 0.35"), Data->Dodge.IFrameDuration, 0.35f);
	TestEqual(TEXT("闪避完美窗口 0.30"), Data->Dodge.PerfectDodgeWindow, 0.30f);
	TestEqual(TEXT("闪避反击输入缓存窗口默认 0.55（按下闪避即开，不依赖完美闪避）"), Data->Dodge.DodgeCounterInputWindow, 0.55f);
	TestTrue(TEXT("敌人前摇期间按下闪避键默认算闪避成功"), Data->Dodge.bGuaranteeDodgeDuringEnemyWindup);
	TestTrue(TEXT("闪避后撤动画指向 Evade_Back"), Data->Dodge.BackEvadeAnimation.ToString().Contains(TEXT("Evade_Back")));
	TestTrue(TEXT("闪避前冲动画指向 Evade_Front"), Data->Dodge.FrontEvadeAnimation.ToString().Contains(TEXT("Evade_Front")));

	TestEqual(TEXT("招架窗口 0.30"), Data->Parry.ParryWindow, 0.30f);
	TestTrue(TEXT("招架姿态指向 ParryStart_01"), Data->Parry.ParryWindowAnimation.ToString().Contains(TEXT("ParryStart_01")));
	TestTrue(TEXT("弹刀成功指向 Parry_L_00"), Data->Parry.ParrySuccessAnimation.ToString().Contains(TEXT("Parry_L_00")));

	// 换人弹刀（GA_Parry_L / GA_Parry_H）
	TestTrue(TEXT("轻攻击弹刀蒙太奇指向 AMT_Parry_L"), Data->AssistParry.LightParryMontage.ToString().Contains(TEXT("AMT_Parry_L")));
	TestTrue(TEXT("重攻击弹刀蒙太奇指向 AMT_Parry_H"), Data->AssistParry.HeavyParryMontage.ToString().Contains(TEXT("AMT_Parry_H")));
	TestEqual(TEXT("换人弹刀招架窗口 0.6（覆盖完整 0.4s 前摇）"), Data->AssistParry.ParryWindow, 0.6f);
	TestEqual(TEXT("换人弹刀播放倍率 1.0"), Data->AssistParry.PlayRate, 1.0f);
	TestEqual(TEXT("换人弹刀混入 0.06"), Data->AssistParry.BlendInTime, 0.06f);
	TestEqual(TEXT("换人弹刀混出 0.2"), Data->AssistParry.BlendOutTime, 0.2f);
	TestTrue(TEXT("换人弹刀兜底时长 > 0"), Data->AssistParry.FallbackDuration > 0.0f);
	TestTrue(TEXT("重击弹刀等待姿势指向 AMT_Parry_Start"), Data->AssistParry.HeavyStartMontage.ToString().Contains(TEXT("AMT_Parry_Start")));
	TestEqual(TEXT("重击弹刀恢复播放时间点 1.0"), Data->AssistParry.HeavyResumeTime, 1.0f);
	TestEqual(TEXT("重击弹刀定格/击退时长 1.0"), Data->AssistParry.HeavyFreezeDuration, 1.0f);
	TestEqual(TEXT("重击弹刀击退距离 200"), Data->AssistParry.HeavyKnockbackDistance, 200.0f);
	TestEqual(TEXT("重击弹刀等待超时 2.0"), Data->AssistParry.HeavyWaitTimeout, 2.0f);
	TestEqual(TEXT("轻击弹刀出发距离默认 0（自动按 AMT_Parry_L 根位移算）"), Data->AssistParry.LightParryApproachDistanceOverride, 0.0f);
	TestEqual(TEXT("轻击弹刀兜底出发距离 220"), Data->AssistParry.FallbackApproachDistance, 220.0f);

	TestEqual(TEXT("连携伤害倍率 2.5"), Data->ChainAttack.ChainDamageMultiplier, 2.5f);
	TestEqual(TEXT("连携失衡倍率 1.0"), Data->ChainAttack.ChainDazeMultiplier, 1.0f);
	TestEqual(TEXT("连携喧响奖励 300"), Data->ChainAttack.ChainDecibelGain, 300.0f);
	TestEqual(TEXT("连携支援点奖励 1"), Data->ChainAttack.ChainSupportPointGain, 1.0f);
	TestTrue(TEXT("连携动画指向 ChainAttack_00"), Data->ChainAttack.ChainAttackAnimation.ToString().Contains(TEXT("ChainAttack_00_SwitchIn_Attack")));

	TestEqual(TEXT("终结技伤害 6.0"), Data->Ultimate.UltimateDamageMultiplier, 6.0f);
	TestEqual(TEXT("终结技失衡 3.0"), Data->Ultimate.UltimateDazeMultiplier, 3.0f);
	TestTrue(TEXT("终结技整段无敌"), Data->Ultimate.bInvincibleDuringUltimate);
	TestTrue(TEXT("终结技动画指向 Ultimate_00"), Data->Ultimate.UltimateAnimation.ToString().Contains(TEXT("Ultimate_00_SwitchIn_Attack_Ex")));

	TestEqual(TEXT("支援突击伤害 2.4"), Data->AssistAttack.DamageMultiplier, 2.4f);
	TestEqual(TEXT("支援突击失衡 2.8"), Data->AssistAttack.DazeMultiplier, 2.8f);
	TestEqual(TEXT("支援突击有效时长 1.8"), Data->AssistAttack.ActiveDuration, 1.8f);
	TestTrue(TEXT("支援突击动画指向 SwitchIn_Attack_Ex"), Data->AssistAttack.AssistAttackAnimation.ToString().Contains(TEXT("SwitchIn_Attack_Ex")));

	// ---------- 玩家角色：默认未指定数据资产（走内置默认），CDO 旧字段保持 ----------
	const AZCPlayerCharacter* PlayerCDO = GetDefault<AZCPlayerCharacter>();
	TestNotNull(TEXT("玩家角色 CDO 存在"), PlayerCDO);
	if (PlayerCDO)
	{
		TestNull(TEXT("玩家默认不指定 CharacterData（回退内置默认数据）"), PlayerCDO->CharacterData);
	}

	return true;
}

/**
 * 阶段五后重构回归：数据资产 → 技能实例的配置下发链路。
 * 每个技能重写 ApplyCharacterData 读取自己的配置段，只改实例不改类 CDO。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCCharacterDataApplyToAbilitiesTest,
	"ZC.CharacterData.ApplyToAbilities",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCCharacterDataApplyToAbilitiesTest::RunTest(const FString& Parameters)
{
	// 构造一份改动过的数据资产（不落盘，仅测试用）
	UZCCharacterDataAsset* Custom = NewObject<UZCCharacterDataAsset>();
	Custom->Dodge.FrontDodgeDuration = 0.77f;
	Custom->Dodge.DodgeCounterInputWindow = 0.85f;
	Custom->Dodge.BackEvadeAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Test/Evade_Custom.Evade_Custom")));
	Custom->Parry.ParryWindow = 0.55f;
	Custom->ChainAttack.ChainDecibelGain = 450.0f;
	Custom->Ultimate.UltimateDamageMultiplier = 9.5f;
	Custom->AssistAttack.ActiveDuration = 2.2f;

	// ---------- 闪避 ----------
	UZCDodgeAbility* Dodge = NewObject<UZCDodgeAbility>(GetTransientPackage());
	TestNotNull(TEXT("创建闪避技能实例"), Dodge);
	if (Dodge)
	{
		Dodge->ApplyCharacterData(*Custom);

		float FrontDodge = 0.0f;
		TestTrue(TEXT("闪避 FrontDodgeDuration 可读"), GetDataFloatProp(Dodge, TEXT("FrontDodgeDuration"), FrontDodge));
		TestEqual(TEXT("闪避配置已从数据资产下发（0.77）"), FrontDodge, 0.77f);

		FString BackPath;
		TestTrue(TEXT("闪避 BackEvadeAnimation 可读"), GetDataSoftPathProp(Dodge, TEXT("BackEvadeAnimation"), BackPath));
		TestTrue(TEXT("闪避动画已从数据资产下发（Evade_Custom）"), BackPath.Contains(TEXT("Evade_Custom")));

		float CounterInputWindow = 0.0f;
		TestTrue(TEXT("闪避 DodgeCounterInputWindow 可读"), GetDataFloatProp(Dodge, TEXT("DodgeCounterInputWindow"), CounterInputWindow));
		TestEqual(TEXT("闪避反击输入缓存窗口已从数据资产下发（0.85）"), CounterInputWindow, 0.85f);

		// 用默认数据再覆盖一次：应恢复内置默认值
		Dodge->ApplyCharacterData(*GetDefault<UZCCharacterDataAsset>());
		GetDataFloatProp(Dodge, TEXT("FrontDodgeDuration"), FrontDodge);
		TestEqual(TEXT("默认数据恢复闪避前闪时长 0.4"), FrontDodge, 0.4f);
		GetDataFloatProp(Dodge, TEXT("DodgeCounterInputWindow"), CounterInputWindow);
		TestEqual(TEXT("默认数据恢复闪避反击输入缓存窗口 0.55"), CounterInputWindow, 0.55f);
	}

	// ---------- 弹刀 ----------
	UZCParryAbility* Parry = NewObject<UZCParryAbility>(GetTransientPackage());
	if (Parry)
	{
		Parry->ApplyCharacterData(*Custom);
		float ParryWindow = 0.0f;
		GetDataFloatProp(Parry, TEXT("ParryWindow"), ParryWindow);
		TestEqual(TEXT("招架窗口已从数据资产下发（0.55）"), ParryWindow, 0.55f);
	}
	else
	{
		AddError(TEXT("创建弹刀技能实例失败"));
	}

	// ---------- 连携 ----------
	UZCChainAttackAbility* Chain = NewObject<UZCChainAttackAbility>(GetTransientPackage());
	if (Chain)
	{
		Chain->ApplyCharacterData(*Custom);
		float Gain = 0.0f;
		GetDataFloatProp(Chain, TEXT("ChainDecibelGain"), Gain);
		TestEqual(TEXT("连携喧响奖励已从数据资产下发（450）"), Gain, 450.0f);
	}
	else
	{
		AddError(TEXT("创建连携技能实例失败"));
	}

	// ---------- 终结技 ----------
	UZCUltimateAbility* Ultimate = NewObject<UZCUltimateAbility>(GetTransientPackage());
	if (Ultimate)
	{
		Ultimate->ApplyCharacterData(*Custom);
		float Mult = 0.0f;
		GetDataFloatProp(Ultimate, TEXT("UltimateDamageMultiplier"), Mult);
		TestEqual(TEXT("终结技伤害倍率已从数据资产下发（9.5）"), Mult, 9.5f);
	}
	else
	{
		AddError(TEXT("创建终结技技能实例失败"));
	}

	// ---------- 支援突击 ----------
	UZCAssistAttackAbility* Assist = NewObject<UZCAssistAttackAbility>(GetTransientPackage());
	if (Assist)
	{
		Assist->ApplyCharacterData(*Custom);
		float Active = 0.0f;
		GetDataFloatProp(Assist, TEXT("ActiveDuration"), Active);
		TestEqual(TEXT("支援突击有效时长已从数据资产下发（2.2）"), Active, 2.2f);
	}
	else
	{
		AddError(TEXT("创建支援突击技能实例失败"));
	}

	// ---------- 类 CDO 不被污染 ----------
	float CDOFront = 0.0f;
	TestTrue(TEXT("闪避类 CDO FrontDodgeDuration 可读"), GetDataFloatProp(GetDefault<UZCDodgeAbility>(), TEXT("FrontDodgeDuration"), CDOFront));
	TestEqual(TEXT("修改实例后闪避类 CDO 仍为 0.4"), CDOFront, 0.4f);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
