// Copyright (c) ZenlessCombat. All Rights Reserved.

/**
 * 玩家角色实现。
 *
 * 输入链路（阶段一）：
 *   鼠标/键盘 → EnhancedInputComponent → 绑定函数 → 移动组件 / 技能激活
 *
 * 输入资产在 PostInitializeComponents 里用 C++ 构造（CreateRuntimeInputAssets），
 * 这样在没有任何 .uasset 输入资源的情况下也能立刻跑通操作；
 * 资产就绪后替换 DefaultMappingContext 即可，绑定逻辑无需改动。
 */
#include "ZCPlayerCharacter.h"

#include "Animation/AnimInstance.h"
#include "ZCAnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GA_Parry_H.h"
#include "GA_Parry_L.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "TimerManager.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "ZCAssistAttackAbility.h"
#include "ZCAssistParryAbility.h"
#include "ZCAttributeSet.h"
#include "ZCAbilityConfigs.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCChainAttackAbility.h"
#include "ZCCharacterDataAsset.h"
#include "ZCComboAttackAbility.h"
#include "GA_Anbi_NormalAttack.h"
#include "GA_Anbi_L3_Perfect.h"
#include "GA_Anbi_L4_Perfect.h"
#include "GA_Anbi_BranchSkillAbility.h"
#include "GA_Anbi_Branch_Normal.h"
#include "GA_Anbi_L4_Skill.h"
#include "GA_Anbi_RushAttack.h"
#include "GA_Anbi_Skill.h"
#include "GA_Anbi_Ultimate.h"
#include "GA_Anbi_Hit_H_Back.h"
#include "GA_Anbi_Hit_H_Front.h"
#include "GA_Anbi_Hit_L_Back.h"
#include "GA_Anbi_Hit_L_Front.h"
#include "ZCDodgeAbility.h"
#include "ZCParryAbility.h"
#include "ZCTeamSubsystem.h"
#include "ZCUltimateAbility.h"
#include "ZCComboComponent.h"
#include "ZCCombatComponent.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

FTransform AZCPlayerCharacter::GetMainViewCameraTransform() const
{
	return MainViewCamera ? MainViewCamera->GetRelativeTransform() : FTransform::Identity;
}

FTransform AZCPlayerCharacter::GetParryStartLeftCameraTransform() const
{
	return ParryStartLeftCamera ? ParryStartLeftCamera->GetRelativeTransform() : FTransform::Identity;
}

FTransform AZCPlayerCharacter::GetParryStartRightCameraTransform() const
{
	return ParryStartRightCamera ? ParryStartRightCamera->GetRelativeTransform() : FTransform::Identity;
}

FTransform AZCPlayerCharacter::GetParryMomentLeftCameraTransform() const
{
	return ParryMomentLeftCamera ? ParryMomentLeftCamera->GetRelativeTransform() : FTransform::Identity;
}

FTransform AZCPlayerCharacter::GetParryMomentRightCameraTransform() const
{
	return ParryMomentRightCamera ? ParryMomentRightCamera->GetRelativeTransform() : FTransform::Identity;
}

AZCPlayerCharacter::AZCPlayerCharacter()
{
	// 相机参考组件（挂胶囊体，相对角色支点；可在角色蓝图视口中直接调整）：
	//   MainViewCamera：常规主机位基准（默认正后方 45° 俯视 600cm）
	//   其余 4 个：轻击弹刀开始 / 瞬间视角（左 / 右）
	const float SqrtHalf = FMath::Sqrt(0.5f);
	auto CreateReferenceCamera = [this](const TCHAR* ComponentName, const FVector& RelativeLocation, const FRotator& RelativeRotation) -> UCameraComponent*
	{
		UCameraComponent* Camera = CreateDefaultSubobject<UCameraComponent>(ComponentName);
		Camera->SetupAttachment(GetCapsuleComponent());
		Camera->SetRelativeLocationAndRotation(RelativeLocation, RelativeRotation);
		Camera->bUsePawnControlRotation = false;
		Camera->bAutoActivate = false;
		Camera->SetFieldOfView(75.0f);
		return Camera;
	};
	MainViewCamera = CreateReferenceCamera(
		TEXT("MainViewCamera"),
		FVector(-600.0f * SqrtHalf, 0.0f, 600.0f * SqrtHalf),
		FRotator(-45.0f, 0.0f, 0.0f));
	ParryStartLeftCamera = CreateReferenceCamera(
		TEXT("ParryStartLeftCamera"),
		FVector(-100.0f, -100.0f, 200.0f * SqrtHalf),
		FRotator(-45.0f, 45.0f, 0.0f));
	ParryStartRightCamera = CreateReferenceCamera(
		TEXT("ParryStartRightCamera"),
		FVector(-100.0f, 100.0f, 200.0f * SqrtHalf),
		FRotator(-45.0f, -45.0f, 0.0f));
	ParryMomentLeftCamera = CreateReferenceCamera(
		TEXT("ParryMomentLeftCamera"),
		FVector(-25.0f, -25.0f, 50.0f * SqrtHalf),
		FRotator(-45.0f, 45.0f, 0.0f));
	ParryMomentRightCamera = CreateReferenceCamera(
		TEXT("ParryMomentRightCamera"),
		FVector(-25.0f, 25.0f, 50.0f * SqrtHalf),
		FRotator(-45.0f, -45.0f, 0.0f));

	// 战斗组件：攻击判定与伤害结算（保存到 UPROPERTY 成员，蓝图细节面板才认它是组件）
	CombatComponent = CreateDefaultSubobject<UZCCombatComponent>(TEXT("CombatComponent"));

	// 玩家暂不进入失衡状态（失衡值仍会累积，等玩家失衡表现/资源系统接入后再打开）
	CombatComponent->bCanBeStaggered = false;

	// 玩家命中自动积攒能量 / 喧响值（资源系统：阶段四）
	CombatComponent->bGainResourcesOnHit = true;

	// 连招组件：驱动四段普攻的时间轴（前摇 / 判定 / 连招窗口 / 输入缓存）
	ComboComponent = CreateDefaultSubobject<UZCComboComponent>(TEXT("ComboComponent"));

	// 默认授予：普攻连段 GA_Anbi_NormalAttack（L1~L4 单 GA）、完美变招 GA_Anbi_L3_Perfect / GA_Anbi_L4_Perfect、
	// 分支技 GA_Anbi_Branch_Normal / GA_Anbi_Skill（右键，按能量二选一）、
	// 闪避、弹刀、连携技、特殊技（含强化）、终结技、支援突击；
	// 旧 UZCComboAttackAbility / 阶段一测试技能保留在工程里，但不再授予
	DefaultAbilities.Add(UGA_Anbi_NormalAttack::StaticClass());
	DefaultAbilities.Add(UGA_Anbi_L3_Perfect::StaticClass());
	DefaultAbilities.Add(UGA_Anbi_L4_Perfect::StaticClass());
	DefaultAbilities.Add(UGA_Anbi_Branch_Normal::StaticClass());
	DefaultAbilities.Add(UGA_Anbi_Skill::StaticClass());
	// L3 → L4 变招技能（L3 攻击序列缓存窗口内右键触发，按能量播放 3toNormalSkill / 3toPerfectSkill）
	DefaultAbilities.Add(UGA_Anbi_L4_Skill::StaticClass());
	// 冲刺攻击 / 闪避反击（Run 状态第一次左键 / 闪避反击窗口左键 → AMT_RushAttack）
	DefaultAbilities.Add(UGA_Anbi_RushAttack::StaticClass());
	// 终结技（R 键，队伍共享喧嚣值满值释放，可随时打断其他所有状态，整段无敌 → AMT_UltimateAttack）
	DefaultAbilities.Add(UGA_Anbi_Ultimate::StaticClass());
	// 受击 GA（重/轻 × 背后/正面 → AMT_Hit_H_Back / H_Front / L_Back / L_Front）
	DefaultAbilities.Add(UGA_Anbi_Hit_H_Back::StaticClass());
	DefaultAbilities.Add(UGA_Anbi_Hit_H_Front::StaticClass());
	DefaultAbilities.Add(UGA_Anbi_Hit_L_Back::StaticClass());
	DefaultAbilities.Add(UGA_Anbi_Hit_L_Front::StaticClass());
	DefaultAbilities.Add(UZCDodgeAbility::StaticClass());
	DefaultAbilities.Add(UZCParryAbility::StaticClass());
	// 换人弹刀（极限支援）：敌轻攻击前摇 → GA_Parry_L（AMT_Parry_L），重攻击前摇 → GA_Parry_H（AMT_Parry_H）
	DefaultAbilities.Add(UGA_Parry_L::StaticClass());
	DefaultAbilities.Add(UGA_Parry_H::StaticClass());
	DefaultAbilities.Add(UZCChainAttackAbility::StaticClass());
	DefaultAbilities.Add(UZCAssistAttackAbility::StaticClass());

	// 换人动画（阶段五）：常规入场 / 退场蒙太奇 + 换人弹刀动画。
	// 这里仅是 CDO 默认值；运行时 PostInitializeComponents 会按 CharacterData（未指定则用数据资产默认值）覆盖。
	SwitchInNormalMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_SwitchIn_Normal.AMT_SwitchIn_Normal")));
	SwitchOutNormalMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_SwitchOut_Normal.AMT_SwitchOut_Normal")));
	AssistParryAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/SK_Anbi05_Anbi_Parry_H_00_SwitchIn_Attack_Ex.SK_Anbi05_Anbi_Parry_H_00_SwitchIn_Attack_Ex")));
}

void AZCPlayerCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 数据资产：属性 / 战斗组件 / 连招组件 / 受击 / 换人动画 / 技能实例配置
	// （必须在 Super 之后：GAS 初始化并授予技能后才拿得到技能实例；在 BeginPlay 之前生效）
	ApplyCharacterData();

	// 输入资产必须在绑定（SetupPlayerInputComponent）之前准备好
	CreateRuntimeInputAssets();
}

// ---------------------------------------------------------------------------
// 角色数据资产（统一配置）
// ---------------------------------------------------------------------------

const UZCCharacterDataAsset* AZCPlayerCharacter::ResolveCharacterData() const
{
	if (CharacterData)
	{
		return CharacterData;
	}
	return GetDefault<UZCCharacterDataAsset>();
}

void AZCPlayerCharacter::ApplyCharacterData()
{
	const UZCCharacterDataAsset* Data = ResolveCharacterData();
	if (!Data)
	{
		return;
	}

	const FZCCharacterAttributeData& Attributes = Data->Attributes;
	UE_LOG(LogZCCharacter, Log,
		TEXT("[角色数据] %s 应用%s：HP %.0f 攻击 %.0f 防御 %.0f 失衡强度 %.0f | 能量 %.0f 喧响 %.0f 支援点 %.0f"),
		*GetName(),
		CharacterData ? *CharacterData->GetName() : TEXT("C++ 内置默认数据（未指定 CharacterData 资产）"),
		Attributes.MaxHealth, Attributes.Attack, Attributes.Defense, Attributes.Impact,
		Attributes.MaxEnergy, Attributes.MaxDecibel, Attributes.MaxSupportPoints);

	// ---------- 1) 属性集（BaseValue，走 ASC 而非直接改字段） ----------
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetMaxHealthAttribute(), Attributes.MaxHealth);
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetHealthAttribute(), Attributes.MaxHealth);
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetAttackAttribute(), Attributes.Attack);
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetDefenseAttribute(), Attributes.Defense);
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetImpactAttribute(), Attributes.Impact);
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetMaxEnergyAttribute(), Attributes.MaxEnergy);
		// 初始能量为满值（每个队员初始化时都拉满，能量仍各自独立）
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetEnergyAttribute(), Attributes.MaxEnergy);
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetMaxDecibelAttribute(), Attributes.MaxDecibel);
		// 默认喧嚣值满值（队伍共享值，测试终结技用；换人时仍由 TeamSubsystem 搬运）
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetDecibelAttribute(), Attributes.MaxDecibel);
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetMaxSupportPointsAttribute(), Attributes.MaxSupportPoints);
		// 初始支援点满值（与能量/喧嚣一致：开局即可在敌人前摇时按 Q/E 触发换人弹刀；消耗后换人时随共享资源搬运）
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetSupportPointsAttribute(), Attributes.MaxSupportPoints);
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetMaxDazeAttribute(), Attributes.MaxDaze);
		ASC->SetNumericAttributeBase(UZCAttributeSet::GetDazeAttribute(), 0.0f);
	}

	// ---------- 2) 战斗组件（判定 / 失衡 / 资源 / 窗口） ----------
	if (CombatComponent)
	{
		const FZCCharacterCombatData& CombatData = Data->Combat;
		CombatComponent->DefenseFactor = CombatData.DefenseFactor;
		CombatComponent->ForwardOffset = CombatData.ForwardOffset;
		CombatComponent->AttackRange = CombatData.AttackRange;
		CombatComponent->AttackRadius = CombatData.AttackRadius;
		CombatComponent->WeaponSocketPrefix = CombatData.WeaponSocketPrefix;
		CombatComponent->WeaponSocketNames = CombatData.WeaponSocketNames;
		CombatComponent->bDrawWeaponTrail = CombatData.bDrawWeaponTrail;
		CombatComponent->StaggerDuration = CombatData.StaggerDuration;
		CombatComponent->StaggeredDamageMultiplier = CombatData.StaggeredDamageMultiplier;
		CombatComponent->bCanBeStaggered = CombatData.bCanBeStaggered;
		CombatComponent->bGainResourcesOnHit = CombatData.bGainResourcesOnHit;
		CombatComponent->EnergyGainPerHit = CombatData.EnergyGainPerHit;
		CombatComponent->DecibelGainPerHit = CombatData.DecibelGainPerHit;
		CombatComponent->DodgeCounterWindowDuration = CombatData.DodgeCounterWindowDuration;
		CombatComponent->ParryStaggerDuration = CombatData.ParryStaggerDuration;
		CombatComponent->ChainAttackWindowDuration = CombatData.ChainAttackWindowDuration;
		CombatComponent->bCanTriggerChainAttack = CombatData.bCanTriggerChainAttack;
		CombatComponent->MaxChainAttacksPerStagger = CombatData.MaxChainAttacksPerStagger;
		CombatComponent->AssistFollowUpWindowDuration = CombatData.AssistFollowUpWindowDuration;
		CombatComponent->bCanTriggerAssistFollowUp = CombatData.bCanTriggerAssistFollowUp;
	}

	// ---------- 3) 受击反馈（基类字段：蒙太奇 / 硬直 / 击退） ----------
	HitReactMontage = Data->HitReaction.HitReactMontage;
	HitStunDuration = Data->HitReaction.HitStunDuration;
	KnockbackStrength = Data->HitReaction.KnockbackStrength;

	// ---------- 4) 连招与收招动画（ComboComponent） ----------
	if (ComboComponent)
	{
		const FZCComboAnimationData& ComboData = Data->Combo;
		ComboComponent->ComboData = ComboData.ComboData;
		ComboComponent->ComboMontage = ComboData.ComboMontage;
		ComboComponent->RecoveryAnimations = ComboData.RecoveryAnimations;
		ComboComponent->RecoveryBlendInTime = ComboData.RecoveryBlendInTime;
		ComboComponent->RecoveryBlendOutTime = ComboData.RecoveryBlendOutTime;
		ComboComponent->bPlayFullAttackBeforeRecovery = ComboData.bPlayFullAttackBeforeRecovery;
		ComboComponent->MontageBlendOutTime = ComboData.MontageBlendOutTime;
		ComboComponent->bDeriveSegmentDurationFromAnimation = ComboData.bDeriveSegmentDurationFromAnimation;
		ComboComponent->bSyncMontageRateToSegment = ComboData.bSyncMontageRateToSegment;
		ComboComponent->ChainMode = ComboData.ChainMode;
	}

	// ---------- 5) 换人入场 / 退场蒙太奇 / 换人弹刀动画与播放参数 ----------
	SwitchInNormalMontage = Data->Switch.SwitchInNormalMontage;
	SwitchOutNormalMontage = Data->Switch.SwitchOutNormalMontage;
	AssistParryAnimation = Data->Switch.AssistParryAnimation;
	SwitchInPlayRate = Data->Switch.SwitchInPlayRate;
	SwitchInBlendInTime = Data->Switch.SwitchInBlendInTime;
	SwitchInBlendOutTime = Data->Switch.SwitchInBlendOutTime;
	SwitchInMoveCancelBlendTime = Data->Switch.SwitchInMoveCancelBlendTime;
	SwitchOutPlayRate = Data->Switch.SwitchOutPlayRate;
	SwitchOutBlendInTime = Data->Switch.SwitchOutBlendInTime;
	SwitchOutBlendOutTime = Data->Switch.SwitchOutBlendOutTime;
	SwitchOutFallbackDuration = Data->Switch.SwitchOutFallbackDuration;

	// ---------- 6) 技能实例（闪避 / 弹刀 / 连携 / 特殊技 / 终结技 / 支援突击） ----------
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		ASC->ApplyCharacterDataToAbilities(*Data);
	}
}

void AZCPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 兜底：某些启动路径下 PawnClientRestart 早于输入子系统就绪
	AddDefaultMappingContext();

	// 连携 QTE 窗口提示（临时屏幕文字；后续由 CommonUI HUD 订阅同一事件）
	if (CombatComponent)
	{
		CombatComponent->OnChainAttackWindowChanged.AddDynamic(this, &AZCPlayerCharacter::HandleChainAttackWindowChanged);
		CombatComponent->OnAssistFollowUpWindowChanged.AddDynamic(this, &AZCPlayerCharacter::HandleAssistFollowUpWindowChanged);
	}
}

void AZCPlayerCharacter::HandleChainAttackWindowChanged(bool bOpen, AActor* Target)
{
	UE_LOG(LogZCCharacter, Log, TEXT("[连携] QTE 窗口%s（目标=%s）"),
		bOpen ? TEXT("开启：按 左键 释放连携技") : TEXT("关闭"), Target ? *Target->GetName() : TEXT("无"));

#if !UE_BUILD_SHIPPING
	if (bOpen && GEngine)
	{
		const float Duration = CombatComponent ? CombatComponent->ChainAttackWindowDuration : 2.0f;
		GEngine->AddOnScreenDebugMessage(-1, Duration, FColor::Orange,
			TEXT("[连携] 失衡重击命中！按 左键 释放连携技"));
	}
#endif
}

void AZCPlayerCharacter::HandleAssistFollowUpWindowChanged(bool bOpen)
{
	UE_LOG(LogZCCharacter, Log, TEXT("[支援] 支援追击窗口%s（%s）"),
		bOpen ? TEXT("开启：按 左键 释放支援突击") : TEXT("关闭"), *GetName());

#if !UE_BUILD_SHIPPING
	if (bOpen && GEngine)
	{
		const float Duration = CombatComponent ? CombatComponent->AssistFollowUpWindowDuration : 1.5f;
		GEngine->AddOnScreenDebugMessage(-1, Duration, FColor::Cyan,
			TEXT("[支援] 弹刀成功！按 左键 释放支援突击"));
	}
#endif
}

void AZCPlayerCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

	// 标准的"客户端 Pawn 就绪"时机：这里挂映射上下文最稳
	AddDefaultMappingContext();
}

void AZCPlayerCharacter::UnPossessed()
{
	// 换人下场：先摘掉自己的输入映射上下文（此时 GetController() 仍有效），
	// 再交给基类清理 Controller / 输入组件；避免新旧角色的 IMC 同时生效导致输入冲突
	RemoveDefaultMappingContext();

	Super::UnPossessed();
}

// ---------------------------------------------------------------------------
// 三人小队（阶段五）：下场清理 / 休眠唤醒 / 入场动画
// ---------------------------------------------------------------------------

void AZCPlayerCharacter::PrepareForSwitchOut()
{
	// 取消所有"攻击中"技能（连招/特殊技/支援突击等），收招一并停掉；
	// 再取消闪避与招架姿态（其 EndAbility 会清理各自蒙太奇与无敌/招架标签）
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		ASC->CancelAttackingAbilities();
		ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Dodge);
		ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Parry);
	}

	if (ComboComponent)
	{
		ComboComponent->CancelCombo();
	}

	// 换人打断未使用的连携/支援追击窗口，避免窗口残留或被上场角色误继承
	if (CombatComponent)
	{
		CombatComponent->CloseChainAttackWindow();
		CombatComponent->CloseAssistFollowUpWindow();
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}
}

void AZCPlayerCharacter::SetTeamDormant(bool bDormant)
{
	// 上场：若之前退场动画还没播完（快速反复换人），先取消退场表现（停计时、清无敌、停退场蒙太奇）
	if (!bDormant)
	{
		CancelSwitchOutExit();
	}

	// 下场：隐藏 + 关闭碰撞 + 停用移动（不落地、不吃受击/判定，但保留 ASC 与属性）
	// 上场：恢复显示 + 开启碰撞 + 回到行走模式
	SetActorHiddenInGame(bDormant);
	SetActorEnableCollision(!bDormant);

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		if (bDormant)
		{
			Movement->StopMovementImmediately();
			Movement->DisableMovement();
		}
		else
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
	}
}

void AZCPlayerCharacter::PrepareSwitchOutStandby()
{
	// P1 普通换人：B 入场与 A 退场同步开始；本函数先把 A 置为待退场（保持显示站定、关闭碰撞、无敌、停用移动，
	// 避免被 B 的入场根运动撞开、被敌人攻击命中，或被玩家输入再次操控），随后由 SwitchTo 立即调用 BeginSwitchOutExit。
	bSwitchOutPendingExit = true;
	SetActorEnableCollision(false);

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}

	// 待退场/退场期间统一无敌（State.Invincible：伤害结算层直接丢弃伤害 / 受击 GA 被阻挡）
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		if (!bSwitchOutInvincible)
		{
			ASC->AddLooseGameplayTag(ZCGameplayTags::State_Invincible);
			bSwitchOutInvincible = true;
		}
	}

	UE_LOG(LogZCCharacter, Log, TEXT("[小队] %s 进入待退场（保持显示/无碰撞/无敌/停用移动，即将与入场同步退场）"),
		*GetName());
}

void AZCPlayerCharacter::ScheduleSwitchOutExit(float Delay)
{
	if (!GetWorld())
	{
		BeginSwitchOutExit();
		return;
	}

	GetWorldTimerManager().ClearTimer(SwitchOutTimerHandle);
	if (Delay <= KINDA_SMALL_NUMBER)
	{
		BeginSwitchOutExit();
		return;
	}

	GetWorldTimerManager().SetTimer(
		SwitchOutTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			BeginSwitchOutExit();
		}),
		Delay,
		false);

	UE_LOG(LogZCCharacter, Log, TEXT("[小队] %s 将在 %.2fs 后开始退场（等新角色入场动画播完）"), *GetName(), Delay);
}

float AZCPlayerCharacter::BeginSwitchOutExit(bool bApplyRootMotion)
{
	// 退场表现：保持显示、关闭碰撞、无敌，播放退场动画（SwitchOut_Normal），由动画根运动带走角色。
	// 两个会让退场“原地播动画、没有位移”的引擎坑（均已实测定位）：
	//   1) 待退场阶段调过 DisableMovement()（MOVE_None）—— PerformMovement 开头遇到 MOVE_None 直接
	//      RootMotionParams.Clear() 吞掉根运动，所以这里必须切出 MOVE_None；
	//   2) 退场期间无碰撞（SetActorEnableCollision(false) → 胶囊 IsQueryCollisionEnabled()=false），
	//      而 PhysWalking 开头遇到“碰撞未启用”会直接 return（并保持 Walking），同样不产生位移。
	// 因此改用 MOVE_Flying 承载根运动：不做地面查询、不受重力、不依赖碰撞启用，
	// 只由 ApplyRootMotionToVelocity 按退场动画根位移移动（实测 0.93s 位移约 454cm）。
	// A 已被 UnPossess 没有控制器，CMC 只在“无控制器且正在播放根运动”时调用 ControlledCharacterMove，
	// 不会响应任何移动输入；退场结束 SetTeamDormant(true) 再停用移动并隐藏。
	bSwitchOutPendingExit = false;
	SetActorEnableCollision(false);

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		// 普通换人 / 轻击、重击弹刀（bApplyRootMotion=true）：MOVE_Flying 承载退场蒙太奇根运动真实位移；
		// bApplyRootMotion=false（特殊表现预留）：保持 MOVE_None —— CMC 在 MOVE_None 下直接清空根运动，
		// 退场蒙太奇原地播放不产生位移
		Movement->SetMovementMode(bApplyRootMotion ? MOVE_Flying : MOVE_None);
	}

	// 待退场阶段已挂过则复用；换人弹刀等直接调用本函数的路径在这里补挂
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		if (!bSwitchOutInvincible)
		{
			ASC->AddLooseGameplayTag(ZCGameplayTags::State_Invincible);
			bSwitchOutInvincible = true;
		}
	}

	// 默认按退场蒙太奇长度 / 播放倍率；缺蒙太奇时用 SwitchOutFallbackDuration（默认 0.9333s）兜底
	float ExitDuration = FMath::Max(SwitchOutFallbackDuration, 0.05f);
	const float Rate = FMath::Clamp(SwitchOutPlayRate, 0.05f, 4.0f);
	UAnimMontage* Montage = SwitchOutNormalMontage.LoadSynchronous();
	if (Montage)
	{
		ExitDuration = FMath::Max(Montage->GetPlayLength() / Rate, 0.05f);
		if (USkeletalMeshComponent* MeshComponent = GetMesh())
		{
			if (UAnimInstance* AnimInstance = MeshComponent->GetAnimInstance())
			{
				ActiveSwitchOutMontage = Montage;
				// 退场蒙太奇独占槽位播放（bStopAllMontages=true：清掉残留攻击/收招蒙太奇）；
				// 混入/倍率可调，退场期间无碰撞、无敌；由根运动带走角色（不响应输入）
				AnimInstance->Montage_PlayWithBlendSettings(
					Montage,
					FMontageBlendSettings(FMath::Max(SwitchOutBlendInTime, 0.0f)),
					Rate,
					EMontagePlayReturnType::MontageLength,
					0.0f,
					/*bStopAllMontages=*/true);
			}
		}
	}
	else
	{
		UE_LOG(LogZCCharacter, Warning, TEXT("[小队] %s 找不到退场蒙太奇（AMT_SwitchOut_Normal），仅按 %.2fs 兜底隐藏"),
			*GetName(), ExitDuration);
	}

	bIsSwitchingOut = true;
	GetWorldTimerManager().SetTimer(
		SwitchOutTimerHandle,
		this,
		&AZCPlayerCharacter::FinishSwitchOutExit,
		FMath::Max(ExitDuration, 0.05f),
		false);

	UE_LOG(LogZCCharacter, Log, TEXT("[小队] %s 进入退场表现（无碰撞/无敌，%s，%.2fs 后隐藏休眠，蒙太奇=%s，倍率 %.2f，混入 %.2fs）"),
		*GetName(), bApplyRootMotion ? TEXT("根运动位移") : TEXT("原地播放"),
		ExitDuration, Montage ? *Montage->GetName() : TEXT("无"), Rate, SwitchOutBlendInTime);

	return ExitDuration;
}

void AZCPlayerCharacter::CancelSwitchOutExit()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SwitchOutTimerHandle);
	}

	if (bSwitchOutInvincible)
	{
		if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
		{
			ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Invincible);
		}
		bSwitchOutInvincible = false;
	}

	// 停掉还没播完的退场蒙太奇，避免和新入场动画/移动姿态叠加
	if (ActiveSwitchOutMontage)
	{
		if (USkeletalMeshComponent* MeshComponent = GetMesh())
		{
			if (UAnimInstance* AnimInstance = MeshComponent->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveSwitchOutMontage))
				{
					AnimInstance->Montage_Stop(FMath::Max(SwitchOutBlendOutTime, 0.0f), ActiveSwitchOutMontage);
				}
			}
		}
		ActiveSwitchOutMontage = nullptr;
	}

	if (bIsSwitchingOut || bSwitchOutPendingExit)
	{
		const bool bWasExiting = bIsSwitchingOut;
		bIsSwitchingOut = false;
		bSwitchOutPendingExit = false;
		UE_LOG(LogZCCharacter, Log, TEXT("[小队] %s 取消未完成的%s（重新上场/被唤醒）"),
			*GetName(), bWasExiting ? TEXT("退场表现") : TEXT("待退场"));
	}
}

void AZCPlayerCharacter::FinishSwitchOutExit()
{
	bIsSwitchingOut = false;

	// 退场期间挂上的无敌在此清理；随后隐藏 + 休眠
	if (bSwitchOutInvincible)
	{
		if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
		{
			ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Invincible);
		}
		bSwitchOutInvincible = false;
	}
	ActiveSwitchOutMontage = nullptr;

	SetTeamDormant(true);

	UE_LOG(LogZCCharacter, Log, TEXT("[小队] %s 退场表现结束：隐藏并休眠"), *GetName());
}

float AZCPlayerCharacter::PlaySwitchInAnimation(bool bAssistParry)
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	UAnimInstance* AnimInstance = MeshComponent ? MeshComponent->GetAnimInstance() : nullptr;

	if (bAssistParry)
	{
		// 换人弹刀：仍用动画序列经 DefaultSlot 动态蒙太奇播放（后续新弹刀 GA 接入时再替换）
		UAnimSequenceBase* Sequence = AssistParryAnimation.LoadSynchronous();
		if (!Sequence)
		{
			UE_LOG(LogZCCharacter, Warning, TEXT("[小队] %s 找不到换人弹刀动画，跳过播放"), *GetName());
			return 0.0f;
		}

		if (AnimInstance)
		{
			ActiveSwitchMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
				Sequence, TEXT("DefaultSlot"), SwitchInBlendInTime, SwitchInBlendOutTime, 1.0f, 1);
		}

		const float Duration = Sequence->GetPlayLength();
		UE_LOG(LogZCCharacter, Log, TEXT("[小队] %s 播放换人弹刀动画：%s（%.2fs）"),
			*GetName(), *Sequence->GetName(), Duration);
		return Duration;
	}

	// 常规入场：播放入场蒙太奇 AMT_SwitchIn_Normal（独占槽位，混入/倍率可调）
	UAnimMontage* Montage = SwitchInNormalMontage.LoadSynchronous();
	if (!Montage)
	{
		UE_LOG(LogZCCharacter, Warning, TEXT("[小队] %s 找不到入场蒙太奇（AMT_SwitchIn_Normal），跳过播放"), *GetName());
		return 0.0f;
	}

	const float Rate = FMath::Clamp(SwitchInPlayRate, 0.05f, 4.0f);
	const float Duration = FMath::Max(Montage->GetPlayLength() / Rate, 0.05f);
	if (AnimInstance)
	{
		ActiveSwitchMontage = Montage;
		// bStopAllMontages=true：入场独占槽位（清掉退场残留/其他蒙太奇），保证入场动画完整可观察
		AnimInstance->Montage_PlayWithBlendSettings(
			Montage,
			FMontageBlendSettings(FMath::Max(SwitchInBlendInTime, 0.0f)),
			Rate,
			EMontagePlayReturnType::MontageLength,
			0.0f,
			/*bStopAllMontages=*/true);
	}

	UE_LOG(LogZCCharacter, Log, TEXT("[小队] %s 播放换人入场蒙太奇：%s（%.2fs，倍率 %.2f，混入 %.2fs；与旧角色退场同步）"),
		*GetName(), *Montage->GetName(), Duration, Rate, SwitchInBlendInTime);
	return Duration;
}

float AZCPlayerCharacter::GetAssistParryLightApproachDistance() const
{
	const UZCCharacterDataAsset* Data = ResolveCharacterData();
	if (!Data)
	{
		return 220.0f;
	}

	const FZCAssistParryConfig& Config = Data->AssistParry;
	if (Config.LightParryApproachDistanceOverride > 0.0f)
	{
		return Config.LightParryApproachDistanceOverride;
	}

	TSoftObjectPtr<UAnimMontage> MontagePtr = Config.LightParryMontage;
	if (const UAnimMontage* Montage = MontagePtr.LoadSynchronous())
	{
		// 整段 AMT_Parry_L 根运动总位移：B 从 A 正后方该距离出发，终点恰好落到 A 原位置
		const float Distance = UZCAssistParryAbility::ComputeMontageRootMotionDistance(Montage);
		if (Distance > 1.0f)
		{
			return Distance;
		}
	}
	return FMath::Max(Config.FallbackApproachDistance, 0.0f);
}

bool AZCPlayerCharacter::IsAssistParryKnockbackLocked() const
{
	if (const UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		return ASC->HasMatchingGameplayTag(ZCGameplayTags::State_AssistParryKnockback);
	}
	return false;
}

void AZCPlayerCharacter::StopSwitchInAnimationImmediately()
{
	if (!ActiveSwitchMontage)
	{
		return;
	}

	UAnimMontage* MontageToStop = ActiveSwitchMontage;
	ActiveSwitchMontage = nullptr;

	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		if (UAnimInstance* AnimInstance = MeshComponent->GetAnimInstance())
		{
			if (AnimInstance->Montage_IsPlaying(MontageToStop))
			{
				// 0 秒混出：入场姿势当帧从槽位移除，不与随后播放的攻击第 1 段交叉混合
				AnimInstance->Montage_Stop(0.0f, MontageToStop);
				UE_LOG(LogZCCharacter, Log, TEXT("[小队] %s 攻击输入打断入场蒙太奇 %s（0 秒硬停，不混出）"),
					*GetName(), *MontageToStop->GetName());
			}
		}
	}

	// 清掉入场蒙太奇上一帧产生的根运动速度：后续位移交给攻击蒙太奇自身根运动
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}
}

void AZCPlayerCharacter::InterruptSwitchInAnimationForMove()
{
	if (!ActiveSwitchMontage)
	{
		return;
	}

	UAnimMontage* MontageToStop = ActiveSwitchMontage;
	ActiveSwitchMontage = nullptr;

	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		if (UAnimInstance* AnimInstance = MeshComponent->GetAnimInstance())
		{
			if (AnimInstance->Montage_IsPlaying(MontageToStop))
			{
				// 短混出：入场姿势快速淡出，移动状态机（Walk/Run）的根运动接管；
				// 不清速度，让当前根运动平滑过渡到移动根运动，避免停顿感
				const float BlendOutTime = FMath::Max(SwitchInMoveCancelBlendTime, 0.0f);
				AnimInstance->Montage_Stop(BlendOutTime, MontageToStop);
				UE_LOG(LogZCCharacter, Log, TEXT("[小队] %s 移动输入打断入场蒙太奇 %s（混出 %.2fs，立即恢复移动）"),
					*GetName(), *MontageToStop->GetName(), BlendOutTime);
			}
		}
	}
}

bool AZCPlayerCharacter::IsRunningLocomotion() const
{
	if (const UZCAnimInstance* Anim = Cast<UZCAnimInstance>(GetMesh() ? GetMesh()->GetAnimInstance() : nullptr))
	{
		return Anim->IsInRunningState();
	}
	// 兜底：AnimInstance 不是项目动画实例时读 ASC 的 State.Running 标签
	if (const UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		return ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Running);
	}
	return false;
}

void AZCPlayerCharacter::InheritLocomotionState(bool bWasRunning)
{
	if (UZCAnimInstance* Anim = Cast<UZCAnimInstance>(GetMesh() ? GetMesh()->GetAnimInstance() : nullptr))
	{
		Anim->QueueInheritedLocomotionState(bWasRunning);
		UE_LOG(LogZCCharacter, Log, TEXT("[小队] %s 继承移动档位：%s"),
			*GetName(), bWasRunning ? TEXT("奔跑（下次移动直接奔跑）") : TEXT("行走（下次移动以行走起步）"));
	}
}

void AZCPlayerCharacter::CreateRuntimeInputAssets()
{
	if (MoveAction || LookAction || JumpAction || AttackAction || DodgeAction || ParryAction || UltimateAction
		|| BranchSkillAction || TeamSwitchPrevAction || TeamSwitchNextAction || TeamSwitchSlot1Action || TeamSwitchSlot2Action || TeamSwitchSlot3Action)
	{
		return;
	}

	MoveAction = NewObject<UInputAction>(this, TEXT("IA_Move"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;

	LookAction = NewObject<UInputAction>(this, TEXT("IA_Look"));
	LookAction->ValueType = EInputActionValueType::Axis2D;

	JumpAction = NewObject<UInputAction>(this, TEXT("IA_Jump"));
	JumpAction->ValueType = EInputActionValueType::Boolean;

	AttackAction = NewObject<UInputAction>(this, TEXT("IA_Attack"));
	AttackAction->ValueType = EInputActionValueType::Boolean;

	DodgeAction = NewObject<UInputAction>(this, TEXT("IA_Dodge"));
	DodgeAction->ValueType = EInputActionValueType::Boolean;

	ParryAction = NewObject<UInputAction>(this, TEXT("IA_Parry"));
	ParryAction->ValueType = EInputActionValueType::Boolean;

	UltimateAction = NewObject<UInputAction>(this, TEXT("IA_Ultimate"));
	UltimateAction->ValueType = EInputActionValueType::Boolean;

	BranchSkillAction = NewObject<UInputAction>(this, TEXT("IA_BranchSkill"));
	BranchSkillAction->ValueType = EInputActionValueType::Boolean;

	TeamSwitchPrevAction = NewObject<UInputAction>(this, TEXT("IA_TeamSwitchPrev"));
	TeamSwitchPrevAction->ValueType = EInputActionValueType::Boolean;

	TeamSwitchNextAction = NewObject<UInputAction>(this, TEXT("IA_TeamSwitchNext"));
	TeamSwitchNextAction->ValueType = EInputActionValueType::Boolean;

	TeamSwitchSlot1Action = NewObject<UInputAction>(this, TEXT("IA_TeamSwitchSlot1"));
	TeamSwitchSlot1Action->ValueType = EInputActionValueType::Boolean;

	TeamSwitchSlot2Action = NewObject<UInputAction>(this, TEXT("IA_TeamSwitchSlot2"));
	TeamSwitchSlot2Action->ValueType = EInputActionValueType::Boolean;

	TeamSwitchSlot3Action = NewObject<UInputAction>(this, TEXT("IA_TeamSwitchSlot3"));
	TeamSwitchSlot3Action->ValueType = EInputActionValueType::Boolean;

	DefaultMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Default"));

	// —— WASD 映射到 Axis2D ——
	// 说明：Axis2D 的 X 表示左右、Y 表示前后。
	// W/S 的原生输入是"X 轴 +1"，需要 Swizzle(YXZ) 把它换到 Y 轴；
	// S 还要先取反；A 直接取反即可，D 不用任何修饰。
	auto MapMoveKey = [this](const FKey& Key, bool bNegate, bool bSwizzle)
	{
		FEnhancedActionKeyMapping& Mapping = DefaultMappingContext->MapKey(MoveAction, Key);

		if (bNegate)
		{
			UInputModifierNegate* NegateModifier = NewObject<UInputModifierNegate>(this);
			Mapping.Modifiers.Add(NegateModifier);
		}

		if (bSwizzle)
		{
			UInputModifierSwizzleAxis* SwizzleModifier = NewObject<UInputModifierSwizzleAxis>(this);
			SwizzleModifier->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(SwizzleModifier);
		}
	};

	MapMoveKey(EKeys::W, /*bNegate=*/false, /*bSwizzle=*/true);
	MapMoveKey(EKeys::S, /*bNegate=*/true, /*bSwizzle=*/true);
	MapMoveKey(EKeys::A, /*bNegate=*/true, /*bSwizzle=*/false);
	MapMoveKey(EKeys::D, /*bNegate=*/false, /*bSwizzle=*/false);

	// —— 鼠标视角 ——
	// Mouse2D 本身就是二维轴，不需要修饰
	DefaultMappingContext->MapKey(LookAction, EKeys::Mouse2D);

	// —— 跳跃 / 攻击 ——
	DefaultMappingContext->MapKey(JumpAction, EKeys::SpaceBar);
	DefaultMappingContext->MapKey(AttackAction, EKeys::LeftMouseButton);
	DefaultMappingContext->MapKey(DodgeAction, EKeys::LeftShift);
	// 弹刀：旧 Q 键已改为换人键（逆序换人）；单角色招架暂不绑定按键，等换人弹刀新 GA 接入后由 Q/E 触发
	DefaultMappingContext->MapKey(UltimateAction, EKeys::R);
	// 分支技：鼠标右键
	DefaultMappingContext->MapKey(BranchSkillAction, EKeys::RightMouseButton);

	// —— 换人（Q=逆序上一名 / E=顺序下一名；Tab 保留为顺切别名；1/2/3 直接选槽位）——
	DefaultMappingContext->MapKey(TeamSwitchPrevAction, EKeys::Q);
	DefaultMappingContext->MapKey(TeamSwitchNextAction, EKeys::E);
	DefaultMappingContext->MapKey(TeamSwitchNextAction, EKeys::Tab);
	DefaultMappingContext->MapKey(TeamSwitchSlot1Action, EKeys::One);
	DefaultMappingContext->MapKey(TeamSwitchSlot2Action, EKeys::Two);
	DefaultMappingContext->MapKey(TeamSwitchSlot3Action, EKeys::Three);

	UE_LOG(LogZCCharacter, Log, TEXT("[输入] 已生成运行时输入资产（WASD / 鼠标 / 空格 / 左键 / 左Shift 闪避 / R 终结技 / 右键 分支技 / Q 逆序换人 / E 顺序换人 / Tab·1·2·3 换人）"));
}

void AZCPlayerCharacter::AddDefaultMappingContext()
{
	if (bMappingContextAdded || !DefaultMappingContext)
	{
		return;
	}

	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		return;
	}

	ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer();
	if (!LocalPlayer)
	{
		return;
	}

	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
	{
		InputSubsystem->AddMappingContext(DefaultMappingContext, 0);
		bMappingContextAdded = true;

		UE_LOG(LogZCCharacter, Log, TEXT("[输入] 已挂载默认输入映射上下文"));
	}
}

void AZCPlayerCharacter::RemoveDefaultMappingContext()
{
	if (!bMappingContextAdded || !DefaultMappingContext)
	{
		return;
	}

	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	if (LocalPlayer)
	{
		if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
		{
			InputSubsystem->RemoveMappingContext(DefaultMappingContext);
			UE_LOG(LogZCCharacter, Log, TEXT("[输入] %s 已摘除默认输入映射上下文"), *GetName());
		}
	}

	bMappingContextAdded = false;
}

void AZCPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// 输入资产若尚未创建（例如直接被放置进关卡），这里补一次
	CreateRuntimeInputAssets();

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInput)
	{
		UE_LOG(LogZCCharacter, Error, TEXT("[输入] 输入组件不是 EnhancedInputComponent，请检查 DefaultInput.ini 配置"));
		return;
	}

	if (MoveAction)
	{
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AZCPlayerCharacter::Input_Move);
	}
	if (LookAction)
	{
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &AZCPlayerCharacter::Input_Look);
	}
	if (JumpAction)
	{
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_JumpStarted);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &AZCPlayerCharacter::Input_JumpCompleted);
	}
	if (AttackAction)
	{
		EnhancedInput->BindAction(AttackAction, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_AttackStarted);
	}
	if (DodgeAction)
	{
		EnhancedInput->BindAction(DodgeAction, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_DodgeStarted);
	}
	if (ParryAction)
	{
		EnhancedInput->BindAction(ParryAction, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_ParryStarted);
	}
	if (UltimateAction)
	{
		EnhancedInput->BindAction(UltimateAction, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_UltimateStarted);
	}
	if (BranchSkillAction)
	{
		EnhancedInput->BindAction(BranchSkillAction, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_BranchSkillStarted);
	}
	if (TeamSwitchPrevAction)
	{
		EnhancedInput->BindAction(TeamSwitchPrevAction, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_TeamSwitchPrev);
	}
	if (TeamSwitchNextAction)
	{
		EnhancedInput->BindAction(TeamSwitchNextAction, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_TeamSwitchNext);
	}
	if (TeamSwitchSlot1Action)
	{
		EnhancedInput->BindAction(TeamSwitchSlot1Action, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_TeamSwitchSlot1);
	}
	if (TeamSwitchSlot2Action)
	{
		EnhancedInput->BindAction(TeamSwitchSlot2Action, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_TeamSwitchSlot2);
	}
	if (TeamSwitchSlot3Action)
	{
		EnhancedInput->BindAction(TeamSwitchSlot3Action, ETriggerEvent::Started, this, &AZCPlayerCharacter::Input_TeamSwitchSlot3);
	}
}

void AZCPlayerCharacter::Input_Move(const FInputActionValue& Value)
{
	const FVector2D MoveValue = Value.Get<FVector2D>();
	if (!Controller || MoveValue.IsNearlyZero())
	{
		return;
	}

	// 受击硬直期间（受击 GA OwnedTag State.Hit）/ 重击弹刀定格击退 1 秒期间（State.AssistParryKnockback）
	// 不接受移动输入：位移只由受击蒙太奇根运动 / 击退位移提供
	if (const UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		if (ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Hit)
			|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_AssistParryKnockback))
		{
			return;
		}
	}

	// 换人入场期间推动/按住方向键：立刻用 0.08s 短混出淡出入场蒙太奇，角色马上进入移动；
	// 不按方向键则入场动画完整播完（1.77s）
	if (ActiveSwitchMontage)
	{
		InterruptSwitchInAnimationForMove();
	}

	// 只取控制器的 Yaw：相机俯仰不应影响移动方向
	const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	AddMovementInput(ForwardDirection, MoveValue.Y);
	AddMovementInput(RightDirection, MoveValue.X);
}

void AZCPlayerCharacter::Input_Look(const FInputActionValue& Value)
{
	const FVector2D LookValue = Value.Get<FVector2D>();

	// 鼠标 Y 轴原生方向与"抬头"相反，这里取反以符合直觉
	AddControllerYawInput(LookValue.X * LookSensitivity);
	AddControllerPitchInput(-LookValue.Y * LookSensitivity);
}

void AZCPlayerCharacter::Input_JumpStarted(const FInputActionValue& Value)
{
	if (IsAssistParryKnockbackLocked())
	{
		return;
	}
	Jump();
}

void AZCPlayerCharacter::Input_JumpCompleted(const FInputActionValue& Value)
{
	StopJumping();
}

void AZCPlayerCharacter::HandleHitReceived(const FZCDamageInfo& DamageInfo, const FVector& HitDirection)
{
	UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent();

	// 无敌状态不受受击影响（完美技能 / 终结技 / 闪避无敌帧 / 强化特殊技 / 连携）：
	// 正常伤害层已在无敌时丢弃伤害不会进入受击回调，这里兜底避免异常入口误打断无敌技能
	if (ASC && ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Invincible))
	{
		UE_LOG(LogZCCharacter, Log, TEXT("[受击] %s 处于无敌状态（State.Invincible），忽略本次受击"), *GetName());
		return;
	}

	if (ASC)
	{
		// 非无敌状态的受击打断一切：普攻 / 分支 / 变招 / 冲刺反击 / 闪避 / 招架 / 连携 / 特殊技 / 支援 / 旧受击 全部取消
		// （随后由基类按方向/轻重重新激活对应的受击 GA）
		ASC->CancelAllAbilities(nullptr);
		UE_LOG(LogZCCharacter, Log, TEXT("[受击] %s 受击打断全部技能与状态"), *GetName());
	}
	if (ComboComponent)
	{
		ComboComponent->CancelCombo();
	}

	// 受击打断未使用的连携 QTE / 支援追击 / 闪避反击窗口，避免窗口残留
	if (CombatComponent)
	{
		CombatComponent->CloseChainAttackWindow();
		CombatComponent->CloseAssistFollowUpWindow();
		CombatComponent->CloseDodgeCounterWindow();
	}

	Super::HandleHitReceived(DamageInfo, HitDirection);
}

void AZCPlayerCharacter::ZCTestCombo()
{
#if UE_BUILD_SHIPPING
	// 正式包不提供调试入口（UFUNCTION 声明保留只是为了满足 UHT 的反射要求）
	return;
#else
	// 与控制台输入走同一条路径，避免调试命令和真实输入行为不一致
	Input_AttackStarted(FInputActionValue(true));

	UE_LOG(LogZCCharacter, Log, TEXT("[调试] ZCTestCombo 已模拟一次攻击输入"));
#endif
}

void AZCPlayerCharacter::ZCTestComboChain()
{
#if UE_BUILD_SHIPPING
	return;
#else
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 第一次输入起手
	Input_AttackStarted(FInputActionValue(true));

	// 每 0.2 秒补一次输入：排队模式下这些输入都会在各自段的末尾被消费，
	// 因此能把四段全部串起来，且不依赖人工点击节奏
	World->GetTimerManager().SetTimer(
		ComboChainTestTimerHandle,
		this,
		&AZCPlayerCharacter::ZCTestCombo,
		0.2f,
		/*bLoop=*/true,
		/*FirstDelay=*/0.2f);

	// 6 秒后退出进程，避免无头运行一直挂着
	FTimerHandle QuitTimerHandle;
	World->GetTimerManager().SetTimer(
		QuitTimerHandle,
		FTimerDelegate::CreateLambda([]()
		{
			FPlatformMisc::RequestExit(false);
		}),
		6.0f,
		false);

	UE_LOG(LogZCCharacter, Log, TEXT("[调试] ZCTestComboChain 已启动：每 0.2s 补一次输入，6s 后退出"));
#endif
}

void AZCPlayerCharacter::ZCToggleTrail()
{
#if UE_BUILD_SHIPPING
	return;
#else
	if (!CombatComponent)
	{
		return;
	}

	CombatComponent->bDrawWeaponTrail = !CombatComponent->bDrawWeaponTrail;
	UE_LOG(LogZCCharacter, Log, TEXT("[调试] 武器轨迹绘制：%s"),
		CombatComponent->bDrawWeaponTrail ? TEXT("开") : TEXT("关"));
#endif
}

void AZCPlayerCharacter::Input_AttackStarted(const FInputActionValue& Value)
{
	// 重击弹刀定格/击退 1 秒期间：全输入无效（攻击键直接吞掉，不缓存、不进槽位）
	if (IsAssistParryKnockbackLocked())
	{
		UE_LOG(LogZCCharacter, Log, TEXT("[输入] 左键无效：重击弹刀定格/击退中（输入锁定）"));
		return;
	}

	// 换人后立刻按攻击：先把还在播的入场蒙太奇 0 秒硬停，避免入场姿势与攻击第 1 段混合导致姿态异常
	StopSwitchInAnimationImmediately();

	// 连携技 QTE：重击失衡敌人后窗口开启，窗口内按攻击键优先触发连携（高于连招/闪避反击）
	const bool bChainAttackAvailable = CombatComponent && CombatComponent->IsChainAttackWindowOpen();
	if (bChainAttackAvailable)
	{
		LastAttackInputSlot = EZCAttackInputSlot::ChainAttack;

		AActor* ChainTarget = CombatComponent->GetChainAttackTarget();
		UE_LOG(LogZCCharacter, Log, TEXT("[输入] 左键 -> 槽位=ChainAttack（连携窗口开启，目标=%s）"),
			ChainTarget ? *ChainTarget->GetName() : TEXT("未知"));

		if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
		{
			ASC->TryActivateAbilityByClassSafe(UZCChainAttackAbility::StaticClass());
		}
		return;
	}

	// 新普攻连段（GA_Anbi_NormalAttack，单 GA 内含 L1~L4）：已有连段 GA 激活时，左键交给它做输入缓存/段数推进
	// （窗口内按键 → 缓存；到攻击序列末尾混合切下一段；收招序列中按键 → 立即切回第 1 段重新开始）
	if (UGA_Anbi_NormalAttack* ActiveAttack = UGA_Anbi_NormalAttack::FindActiveAttack(this))
	{
		LastAttackInputSlot = EZCAttackInputSlot::NormalAttack;

		const bool bAccepted = ActiveAttack->NotifyAttackInput();
		UE_LOG(LogZCCharacter, Log, TEXT("[输入] 左键 -> 连段输入（%s 第 %d 段）：%s"),
			*ActiveAttack->GetName(), ActiveAttack->GetCurrentSegmentIndex() + 1,
			bAccepted ? TEXT("已缓存/衔接下一段/收招切换到第 1 段") : TEXT("未缓存（不在缓存区间）"));
		return;
	}

	// （旧）连招组件进行中：这次按键交给连招组件（窗口内立即衔接，窗口前缓存），槽位固定为普攻
	if (ComboComponent && ComboComponent->RequestNextAttack())
	{
		LastAttackInputSlot = EZCAttackInputSlot::NormalAttack;
		return;
	}

	// 不在连招中：按优先级选槽位（参考 CodeZ / 知乎拆解：连携 QTE > 支援追击 > 闪避反击 > 专属派生 > 冲刺攻击 > 普攻）
	UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent();
	if (!ASC)
	{
		return;
	}

	const bool bAssistFollowUpAvailable = CombatComponent && CombatComponent->IsAssistFollowUpWindowOpen();
	const bool bDodgeCounterAvailable = CombatComponent && CombatComponent->IsDodgeCounterWindowOpen();
	const bool bCharacterSpecificAvailable = false; // 后续角色专属派生（如艾莲派生组件接管）
	// 冲刺攻击：角色处于 Run 状态（动画实例挂 State.Running）时，从非攻击状态按下的第一次攻击
	const bool bDashAttackAvailable = ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Running);

	LastAttackInputSlot = ZCResolveAttackInputSlot(
		bChainAttackAvailable, bAssistFollowUpAvailable, bDodgeCounterAvailable,
		bCharacterSpecificAvailable, bDashAttackAvailable);

	UE_LOG(LogZCCharacter, Log, TEXT("[输入] 左键 -> 槽位=%s（连携=%d 支援=%d 闪避反击=%d 专属=%d 冲刺=%d）"),
		ZCAttackInputSlotToString(LastAttackInputSlot),
		bChainAttackAvailable ? 1 : 0, bAssistFollowUpAvailable ? 1 : 0, bDodgeCounterAvailable ? 1 : 0,
		bCharacterSpecificAvailable ? 1 : 0, bDashAttackAvailable ? 1 : 0);

	// 支援追击：换人弹刀成功后的窗口内按左键 → GA_RushAttack（GA_Anbi_RushAttack，AMT_RushAttack）
	// 弹刀 GA 仍在播（L/H）时：先问它是否已进入可追击阶段 —— 重击弹刀在定格/击退 1 秒内返回 false（此前输入无效）；
	// 轻击弹刀（或重击已恢复播放）→ 0 秒停掉弹刀蒙太奇并结束弹刀 GA，再激活 GA_RushAttack
	if (LastAttackInputSlot == EZCAttackInputSlot::AssistFollowUp)
	{
		if (UZCAssistParryAbility* ActiveParry = UZCAssistParryAbility::FindActiveAssistParry(this))
		{
			if (!ActiveParry->CanTriggerFollowUpAttack())
			{
				UE_LOG(LogZCCharacter, Log, TEXT("[输入] 左键已忽略：%s 尚未进入可追击阶段（重击弹刀定格/击退中）"),
					*ActiveParry->GetName());
				return;
			}
			ActiveParry->CancelForFollowUpAttack();
		}

		const bool bActivated = ASC->TryActivateAbilityByClassSafe(UGA_Anbi_RushAttack::StaticClass());
		UE_LOG(LogZCCharacter, Log, TEXT("[输入] 左键 -> 支援追击：%s GA_Anbi_RushAttack（AMT_RushAttack）"),
			bActivated ? TEXT("触发") : TEXT("激活失败"));
		if (bActivated && CombatComponent)
		{
			// 追击窗口在成功释放后消耗（一次弹刀成功只换一次追击）
			CombatComponent->ConsumeAssistFollowUpWindow();
		}
		return;
	}

	// 冲刺攻击 / 闪避反击：共用 GA_Anbi_RushAttack（AMT_RushAttack，攻击片段 0~1.0s）
	if (UGA_Anbi_RushAttack::IsRushAttackSlot(LastAttackInputSlot))
	{
		const bool bActivated = ASC->TryActivateAbilityByClassSafe(UGA_Anbi_RushAttack::StaticClass());
		if (bActivated && LastAttackInputSlot == EZCAttackInputSlot::DodgeCounter && CombatComponent)
		{
			// 闪避反击窗口在成功释放后消耗；冲刺攻击不涉及该窗口
			CombatComponent->ConsumeDodgeCounterWindow();
		}
		return;
	}

	// 普攻连段：激活 GA_Anbi_NormalAttack（整个 L1~L4 连段在该 GA 内由输入缓存推进）
	ASC->TryActivateAbilityByClassSafe(UGA_Anbi_NormalAttack::StaticClass());
}

void AZCPlayerCharacter::Input_DodgeStarted(const FInputActionValue& Value)
{
	if (IsAssistParryKnockbackLocked())
	{
		return;
	}

	UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent();
	if (!ASC)
	{
		return;
	}

	// 闪避走 GAS 技能激活（受 State.Dead / State.Hit 阻挡）
	ASC->TryActivateAbilityByClassSafe(UZCDodgeAbility::StaticClass());
}

void AZCPlayerCharacter::Input_ParryStarted(const FInputActionValue& Value)
{
	if (IsAssistParryKnockbackLocked())
	{
		return;
	}

	UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent();
	if (!ASC)
	{
		return;
	}

	// 弹刀/招架（Q）：单角色原地招架（后续换人弹刀会替换这里）
	ASC->TryActivateAbilityByClassSafe(UZCParryAbility::StaticClass());
}

void AZCPlayerCharacter::Input_UltimateStarted(const FInputActionValue& Value)
{
	if (IsAssistParryKnockbackLocked())
	{
		return;
	}

	UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent();
	if (!ASC)
	{
		return;
	}

	// 终结技（R）：喧响值必须满值；未满给提示（技能内 CanActivateAbility 也会拦截）
	if (CombatComponent && !CombatComponent->IsUltimateReady())
	{
		const UZCAttributeSet* Attributes = CombatComponent->GetOwnerAttributeSet();
		UE_LOG(LogZCCharacter, Log, TEXT("[终结技] %s 喧响值未满（%.0f / %.0f），无法释放"),
			*GetName(),
			Attributes ? Attributes->GetDecibel() : 0.0f,
			Attributes ? Attributes->GetMaxDecibel() : 0.0f);
		return;
	}

	// 终结技（R）：队伍共享喧嚣值必须满值；满值时可随时打断其他所有状态释放
	ASC->TryActivateAbilityByClassSafe(UGA_Anbi_Ultimate::StaticClass());
}

void AZCPlayerCharacter::Input_BranchSkillStarted(const FInputActionValue& Value)
{
	// 重击弹刀定格/击退 1 秒期间：全输入无效（右键吞掉，也不打断入场/弹刀状态）
	if (IsAssistParryKnockbackLocked())
	{
		return;
	}

	// 换人后立刻按右键分支技：同样先硬停入场蒙太奇，避免入场姿势与分支技首段混合
	StopSwitchInAnimationImmediately();

	UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent();
	if (!ASC || !CombatComponent)
	{
		return;
	}

	// 按当前能量选择形态：不足 → GA_Anbi_Branch_Normal（AMT_Skill_Normal）；
	// 足够 → GA_Anbi_Skill（AMT_Skill_Perfect，技能内消耗能量）
	const UZCAttributeSet* Attributes = CombatComponent->GetOwnerAttributeSet();
	const float Energy = Attributes ? Attributes->GetEnergy() : 0.0f;
	const UZCCharacterDataAsset* Data = ResolveCharacterData();
	const float EnergyCost = Data ? Data->BranchSkill.EnergyCost : 40.0f;

	const bool bPerfect = UGA_Anbi_BranchSkillAbility::ShouldUsePerfectSkillForm(Energy, EnergyCost);
	TSubclassOf<UGA_Anbi_NormalAttack> SkillClass;
	if (bPerfect)
	{
		SkillClass = UGA_Anbi_Skill::StaticClass();
	}
	else
	{
		SkillClass = UGA_Anbi_Branch_Normal::StaticClass();
	}

	UE_LOG(LogZCCharacter, Log, TEXT("[输入] 右键 -> 分支技/变招（能量 %.0f / 门槛 %.0f → %s）"),
		Energy, EnergyCost,
		bPerfect ? TEXT("GA_Anbi_Skill（AMT_Skill_Perfect）") : TEXT("GA_Anbi_Branch_Normal（AMT_Skill_Normal）"));

	// L3 攻击序列缓存窗口内：由 RequestBranchSkill 转为请求 GA_Anbi_L4_Skill（L3 攻击序列播完后按能量选 3toNormalSkill / 3toPerfectSkill）；
	// 其余情况：不打断普攻攻击序列，普攻收招中立即打断并释放，空闲直接释放
	UGA_Anbi_NormalAttack::RequestBranchSkill(this, SkillClass);
}

void AZCPlayerCharacter::ZCDebugFillResources()
{
#if UE_BUILD_SHIPPING
	return;
#else
	if (CombatComponent)
	{
		// GrantResources 按属性上限裁剪：一次拉满能量、喧响值与支援点（支援点用于 PIE 验收换人弹刀）
		CombatComponent->GrantResources(99999.0f, 99999.0f, 99999.0f);
		UE_LOG(LogZCCharacter, Log, TEXT("[调试] ZCDebugFillResources 已把能量/喧响值/支援点拉满"));
	}
#endif
}

// ---------------------------------------------------------------------------
// 三人小队输入（Q=逆序上一名 / E=顺序下一名；Tab 顺切别名；1/2/3 直接切槽位）
// ---------------------------------------------------------------------------

void AZCPlayerCharacter::Input_TeamSwitchPrev(const FInputActionValue& Value)
{
	RequestTeamSwitch(INDEX_NONE, /*bReverseOrder=*/true);
}

void AZCPlayerCharacter::Input_TeamSwitchNext(const FInputActionValue& Value)
{
	RequestTeamSwitch(INDEX_NONE, /*bReverseOrder=*/false);
}

void AZCPlayerCharacter::Input_TeamSwitchSlot1(const FInputActionValue& Value)
{
	RequestTeamSwitch(0);
}

void AZCPlayerCharacter::Input_TeamSwitchSlot2(const FInputActionValue& Value)
{
	RequestTeamSwitch(1);
}

void AZCPlayerCharacter::Input_TeamSwitchSlot3(const FInputActionValue& Value)
{
	RequestTeamSwitch(2);
}

void AZCPlayerCharacter::RequestTeamSwitch(int32 TargetIndex, bool bReverseOrder)
{
	// 重击弹刀定格/击退 1 秒期间：全输入无效（换人也吞掉）
	if (IsAssistParryKnockbackLocked())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 延迟到下一帧：Possess 会 UnPossess 旧角色并销毁其 InputComponent，
	// 若在 EnhancedInput 回调栈内直接销毁正在执行回调的组件有风险
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, TargetIndex, bReverseOrder]()
	{
		UWorld* LambdaWorld = GetWorld();
		UZCTeamSubsystem* TeamSubsystem = LambdaWorld ? LambdaWorld->GetSubsystem<UZCTeamSubsystem>() : nullptr;
		if (!TeamSubsystem)
		{
			return;
		}

		if (TargetIndex == INDEX_NONE)
		{
			if (bReverseOrder)
			{
				TeamSubsystem->SwitchPrevious();
			}
			else
			{
				TeamSubsystem->SwitchNext();
			}
		}
		else
		{
			TeamSubsystem->SwitchTo(TargetIndex, bReverseOrder);
		}
	}));
}

void AZCPlayerCharacter::ZCDebugTeam()
{
#if UE_BUILD_SHIPPING
	return;
#else
	if (UWorld* World = GetWorld())
	{
		if (UZCTeamSubsystem* TeamSubsystem = World->GetSubsystem<UZCTeamSubsystem>())
		{
			TeamSubsystem->LogTeamStatus();
		}
	}
#endif
}
