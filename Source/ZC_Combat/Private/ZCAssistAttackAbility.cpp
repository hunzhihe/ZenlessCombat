// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCAssistAttackAbility.h"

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
#include "ZCCharacterDataAsset.h"
#include "ZCCombatComponent.h"
#include "ZCComboComponent.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCAssistAttackAbility::UZCAssistAttackAbility()
{
	// AssetTags：含 Ability.AssistAttack（供终结技取消）与 State.Attacking（受击可打断；起手取消连招时排除自己）
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_AssistAttack);
	AssetTags.AddTag(ZCGameplayTags::Ability_Slot_AssistFollowUp);
	AssetTags.AddTag(ZCGameplayTags::State_Attacking);
	SetAssetTags(AssetTags);

	// 死亡 / 受击硬直 / 连携中 / 终结技中 / 特殊技中 / 已在支援突击中 不可释放
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Hit);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_ChainAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_SpecialAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_AssistAttacking);

	// 激活期间：攻击中（受击/终结技可打断）+ 支援突击锁定标记（闪避/弹刀/连招/特殊技/连携/换人被阻挡）
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Attacking);
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_AssistAttacking);

	// 默认配置：动画 / 倍率 / 时序（可由角色数据资产的 AssistAttack 配置段覆盖）
	ApplyConfig(FZCAssistAttackConfig());
}

void UZCAssistAttackAbility::ApplyConfig(const FZCAssistAttackConfig& Config)
{
	AssistAttackAnimation = Config.AssistAttackAnimation;
	DamageMultiplier = Config.DamageMultiplier;
	DazeMultiplier = Config.DazeMultiplier;
	HitDelay = Config.HitDelay;
	ActiveDuration = Config.ActiveDuration;
	FallbackDuration = Config.FallbackDuration;
	BlendInTime = Config.BlendInTime;
	BlendOutTime = Config.BlendOutTime;
	bHeavyAttack = Config.bHeavyAttack;
}

void UZCAssistAttackAbility::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyConfig(Data.AssistAttack);
}

void UZCAssistAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[支援突击] 提交失败（死亡/硬直/锁定动作中）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	UZCAbilitySystemComponent* ASC = ActorInfo ? Cast<UZCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	if (!Avatar || !ASC || !CombatComponent)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[支援突击] 缺少角色 / ASC / 战斗组件，无法释放"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 必须在取消其他动作之前消耗窗口：自消耗保证一次支援追击只能放一次
	if (!CombatComponent->ConsumeAssistFollowUpWindow())
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[支援突击] 支援追击窗口已失效（超时或已消耗）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 支援突击优先于当前攻击：取消连招/收招与招架/闪避技能（排除自己，AssetTags 里也有 State.Attacking）
	ASC->CancelAttackingAbilities(this);
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Parry);
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Dodge);
	if (UZCComboComponent* ComboComponent = Avatar->FindComponentByClass<UZCComboComponent>())
	{
		ComboComponent->CancelCombo();
	}

	ActiveDamageMultiplier = DamageMultiplier;
	ActiveDazeMultiplier = DazeMultiplier;
	bActiveHeavyAttack = bHeavyAttack;

	// 播放支援突击动画
	UAnimSequenceBase* Sequence = AssistAttackAnimation.LoadSynchronous();
	float Duration = FallbackDuration;
	if (Sequence)
	{
		Duration = FMath::Max(Sequence->GetPlayLength(), 0.1f);

		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				ActiveAssistMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
					Sequence, TEXT("DefaultSlot"), BlendInTime, BlendOutTime, 1.0f, 1);
			}
		}
	}
	else
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[支援突击] 找不到支援突击动画（AssistAttackAnimation），仅执行逻辑与计时"));
	}

	// 有效动作时长：默认 1.8s 后混出恢复操作（动画整段 2.9s 的收招尾不锁操作）；≤0 用满整段
	if (ActiveDuration > 0.0f)
	{
		Duration = FMath::Min(Duration, ActiveDuration);
	}

	if (UWorld* World = GetWorld())
	{
		// 命中时刻：身前近战扫掠
		World->GetTimerManager().SetTimer(
			HitTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCAssistAttackAbility::ApplyAssistHit),
			FMath::Max(HitDelay, 0.01f),
			false);

		// 结束时刻：恢复操作
		World->GetTimerManager().SetTimer(
			EndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCAssistAttackAbility::FinishAssistAttack),
			Duration,
			false);
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[支援突击] %s：播放 %s（有效时长 %.2fs，命中延迟 %.2fs，伤害 ×%.2f，失衡 ×%.2f，重击=%d，锁定不可闪避/换人）"),
		*Avatar->GetName(),
		Sequence ? *Sequence->GetName() : TEXT("无动画"),
		Duration, HitDelay, ActiveDamageMultiplier, ActiveDazeMultiplier,
		bActiveHeavyAttack ? 1 : 0);
}

void UZCAssistAttackAbility::ApplyAssistHit()
{
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	ACharacter* Avatar = GetAvatarCharacter();
	if (!CombatComponent)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[支援突击] 命中结算跳过：缺少战斗组件"));
		return;
	}

	const int32 HitCount = CombatComponent->PerformMeleeAttack(ActiveDamageMultiplier, ActiveDazeMultiplier, bActiveHeavyAttack);
	UE_LOG(LogZCCombat, Log, TEXT("[支援突击] %s 命中 %d 个目标（伤害 ×%.2f，失衡 ×%.2f，重击=%d）"),
		Avatar ? *Avatar->GetName() : TEXT("未知"),
		HitCount, ActiveDamageMultiplier, ActiveDazeMultiplier, bActiveHeavyAttack ? 1 : 0);
}

void UZCAssistAttackAbility::FinishAssistAttack()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UZCAssistAttackAbility::StopAssistMontage()
{
	if (!ActiveAssistMontage)
	{
		return;
	}

	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveAssistMontage))
				{
					AnimInstance->Montage_Stop(BlendOutTime, ActiveAssistMontage);
				}
			}
		}
	}

	ActiveAssistMontage = nullptr;
}

void UZCAssistAttackAbility::EndAbility(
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
	}

	// 动画未播完就被结束（取消/异常）时停掉蒙太奇
	StopAssistMontage();

	UE_LOG(LogZCCombat, Log, TEXT("[支援突击] 结束（%s）"),
		bWasCancelled ? TEXT("被取消/未生效") : TEXT("正常"));

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
