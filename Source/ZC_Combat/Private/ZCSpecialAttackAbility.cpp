// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCSpecialAttackAbility.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCAbilityConfigs.h"
#include "ZCAttributeSet.h"
#include "ZCCharacterDataAsset.h"
#include "ZCCombatComponent.h"
#include "ZCComboComponent.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCSpecialAttackAbility::UZCSpecialAttackAbility()
{
	// AssetTags：供闪避/弹刀/受击的 CancelAttackingAbilities() 取消（只认 AssetTags，不认 ActivationOwnedTags）
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_SpecialAttack);
	AssetTags.AddTag(ZCGameplayTags::Ability_Slot_Special);
	AssetTags.AddTag(ZCGameplayTags::State_Attacking);
	SetAssetTags(AssetTags);

	// 死亡 / 受击硬直 / 闪避中 / 连携中 / 终结技中 / 支援突击中 / 已在特殊技中（防连按重入）不可起手
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Hit);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dodging);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_ChainAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_AssistAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_SpecialAttacking);

	// 激活期间：攻击中（可被闪避/弹刀/受击打断）+ 特殊技动作锁（动画实例暂停朝向跟随/TurnBack）
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Attacking);
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_SpecialAttacking);

	// 默认配置：普通/强化动画、倍率、能耗、时序（可由角色数据资产的 SpecialAttack 配置段覆盖）
	ApplyConfig(FZCSpecialAttackConfig());
}

void UZCSpecialAttackAbility::ApplyConfig(const FZCSpecialAttackConfig& Config)
{
	SpecialAnimation = Config.SpecialAnimation;
	EnhancedSpecialAnimation = Config.EnhancedSpecialAnimation;
	NormalDamageMultiplier = Config.NormalDamageMultiplier;
	NormalDazeMultiplier = Config.NormalDazeMultiplier;
	EnhancedDamageMultiplier = Config.EnhancedDamageMultiplier;
	EnhancedDazeMultiplier = Config.EnhancedDazeMultiplier;
	EnhancedEnergyCost = Config.EnhancedEnergyCost;
	HitDelay = Config.HitDelay;
	EnhancedIFrameDuration = Config.EnhancedIFrameDuration;
	FallbackDuration = Config.FallbackDuration;
	BlendInTime = Config.BlendInTime;
	BlendOutTime = Config.BlendOutTime;
	bEnhancedHeavyAttack = Config.bEnhancedHeavyAttack;
}

void UZCSpecialAttackAbility::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyConfig(Data.SpecialAttack);
}

void UZCSpecialAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[特殊技] 提交失败（死亡/硬直/闪避/连携中）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	UZCAbilitySystemComponent* ASC = ActorInfo ? Cast<UZCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	if (!Avatar || !ASC || !CombatComponent)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[特殊技] 缺少角色 / ASC / 战斗组件，无法释放"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 先取消其他动作再决定数值：
	//   - 取消当前攻击技能（连招等），排除自己避免自取消（AssetTags 里的 State.Attacking 会匹配到自己）
	//   - 取消招架姿态（弹刀窗口）
	//   - 连招收招（连招技能已结束时仍在播的收招动画）用 CancelCombo 一并停掉
	ASC->CancelAttackingAbilities(this);
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Parry);
	if (UZCComboComponent* ComboComponent = Avatar->FindComponentByClass<UZCComboComponent>())
	{
		ComboComponent->CancelCombo();
	}

	// 按当前能量判定普通 / 强化
	const UZCAttributeSet* Attributes = CombatComponent->GetOwnerAttributeSet();
	const float EnergyBefore = Attributes ? Attributes->GetEnergy() : 0.0f;
	bEnhancedSpecial = ZCCanUseEnhancedSpecial(EnergyBefore, EnhancedEnergyCost);

	ActiveDamageMultiplier = bEnhancedSpecial ? EnhancedDamageMultiplier : NormalDamageMultiplier;
	ActiveDazeMultiplier = bEnhancedSpecial ? EnhancedDazeMultiplier : NormalDazeMultiplier;

	if (bEnhancedSpecial)
	{
		// 消耗能量（GrantResources 内部夹到 [0, 上限]，并输出 [资源] 日志）
		CombatComponent->GrantResources(-EnhancedEnergyCost, 0.0f, 0.0f);
	}

	// 选动画：强化优先专用动画，未配置则复用普通
	UAnimSequenceBase* Sequence = nullptr;
	if (bEnhancedSpecial && !EnhancedSpecialAnimation.IsNull())
	{
		Sequence = EnhancedSpecialAnimation.LoadSynchronous();
	}
	if (!Sequence)
	{
		Sequence = SpecialAnimation.LoadSynchronous();
	}

	float Duration = FallbackDuration;
	if (Sequence)
	{
		Duration = FMath::Max(Sequence->GetPlayLength(), 0.1f);

		// Slot 动态蒙太奇：RootMotionFromEverything 自动把根运动提取成胶囊位移
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				ActiveSpecialMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
					Sequence, TEXT("DefaultSlot"), BlendInTime, BlendOutTime, 1.0f, 1);
			}
		}
	}
	else
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[特殊技] 找不到特殊技动画（SpecialAnimation），仅执行逻辑与计时"));
	}

	// 强化特殊技无敌帧：起手挂 State.Invincible（放在取消其他技能之后，避免被被取消技能的清理误删）；
	// 到点由计时器移除，EndAbility 再兜底清理一次
	if (bEnhancedSpecial && EnhancedIFrameDuration > 0.0f)
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_Invincible);
		bInvincibleApplied = true;

		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				InvincibleTimerHandle,
				FTimerDelegate::CreateUObject(this, &UZCSpecialAttackAbility::ClearInvincible),
				EnhancedIFrameDuration,
				false);
		}
	}

	if (UWorld* World = GetWorld())
	{
		// 命中时刻：身前近战扫掠
		World->GetTimerManager().SetTimer(
			HitTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCSpecialAttackAbility::ApplySpecialHit),
			FMath::Max(HitDelay, 0.01f),
			false);

		// 结束时刻：动画播完恢复操作
		World->GetTimerManager().SetTimer(
			EndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCSpecialAttackAbility::FinishSpecial),
			Duration,
			false);
	}

	const FString EnergyNote = bEnhancedSpecial
		? FString::Printf(TEXT(" → %.0f（消耗 %.0f）"), FMath::Max(EnergyBefore - EnhancedEnergyCost, 0.0f), EnhancedEnergyCost)
		: FString();

	UE_LOG(LogZCCombat, Log,
		TEXT("[特殊技] %s：%s特殊技（动画=%s，持续=%.2fs，命中延迟=%.2fs，伤害×%.2f，失衡×%.2f，重击=%d，能量%.0f%s）"),
		*Avatar->GetName(),
		bEnhancedSpecial ? TEXT("强化") : TEXT("普通"),
		Sequence ? *Sequence->GetName() : TEXT("无动画"),
		Duration, HitDelay, ActiveDamageMultiplier, ActiveDazeMultiplier,
		(bEnhancedSpecial && bEnhancedHeavyAttack) ? 1 : 0,
		EnergyBefore, *EnergyNote);
}

void UZCSpecialAttackAbility::ApplySpecialHit()
{
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	ACharacter* Avatar = GetAvatarCharacter();
	if (!CombatComponent)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[特殊技] 命中结算跳过：缺少战斗组件"));
		return;
	}

	const bool bHeavy = bEnhancedSpecial && bEnhancedHeavyAttack;
	const int32 HitCount = CombatComponent->PerformMeleeAttack(ActiveDamageMultiplier, ActiveDazeMultiplier, bHeavy);
	UE_LOG(LogZCCombat, Log, TEXT("[特殊技] %s %s命中 %d 个目标（伤害 ×%.2f，失衡 ×%.2f，重击=%d）"),
		Avatar ? *Avatar->GetName() : TEXT("未知"),
		bEnhancedSpecial ? TEXT("强化特殊技") : TEXT("特殊技"),
		HitCount, ActiveDamageMultiplier, ActiveDazeMultiplier, bHeavy ? 1 : 0);
}

void UZCSpecialAttackAbility::FinishSpecial()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UZCSpecialAttackAbility::ClearInvincible()
{
	if (!bInvincibleApplied)
	{
		return;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Invincible);
	}
	bInvincibleApplied = false;
}

void UZCSpecialAttackAbility::StopSpecialMontage()
{
	if (!ActiveSpecialMontage)
	{
		return;
	}

	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveSpecialMontage))
				{
					AnimInstance->Montage_Stop(BlendOutTime, ActiveSpecialMontage);
				}
			}
		}
	}

	ActiveSpecialMontage = nullptr;
}

void UZCSpecialAttackAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HitTimerHandle);
		World->GetTimerManager().ClearTimer(EndTimerHandle);
		World->GetTimerManager().ClearTimer(InvincibleTimerHandle);
	}

	// 无敌状态不残留：正常结束或被取消都清理
	ClearInvincible();

	// 动画未播完就被结束（取消/异常）时停掉蒙太奇
	StopSpecialMontage();

	UE_LOG(LogZCCombat, Log, TEXT("[特殊技] 结束（%s，%s）"),
		bEnhancedSpecial ? TEXT("强化") : TEXT("普通"),
		bWasCancelled ? TEXT("被取消") : TEXT("正常"));

	bEnhancedSpecial = false;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
