// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCUltimateAbility.h"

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

UZCUltimateAbility::UZCUltimateAbility()
{
	// AssetTags：不写 State.Attacking（否则起手 CancelAttackingAbilities() 会取消自己）
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_Ultimate);
	AssetTags.AddTag(ZCGameplayTags::Ability_Slot_Ultimate);
	SetAssetTags(AssetTags);

	// 死亡 / 受击硬直 / 连携中 / 已在终结技中 不可释放
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Hit);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_ChainAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);

	// 终结技释放中：锁定动作（闪避/弹刀/连招/连携/特殊技的 BlockedTags 均含它）
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Ultimating);

	// 默认配置：动画 / 倍率 / 时序 / 规则（可由角色数据资产的 Ultimate 配置段覆盖）
	ApplyConfig(FZCUltimateConfig());
}

void UZCUltimateAbility::ApplyConfig(const FZCUltimateConfig& Config)
{
	UltimateAnimation = Config.UltimateAnimation;
	UltimateDamageMultiplier = Config.UltimateDamageMultiplier;
	UltimateDazeMultiplier = Config.UltimateDazeMultiplier;
	HitDelay = Config.HitDelay;
	FallbackDuration = Config.FallbackDuration;
	BlendInTime = Config.BlendInTime;
	BlendOutTime = Config.BlendOutTime;
	bInvincibleDuringUltimate = Config.bInvincibleDuringUltimate;
	bHeavyAttack = Config.bHeavyAttack;
}

void UZCUltimateAbility::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyConfig(Data.Ultimate);
}

bool UZCUltimateAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	// 资源门槛：喧响值必须满值（未满时静默拒绝，输入层已给出提示日志）
	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const UZCCombatComponent* CombatComponent = AvatarActor ? AvatarActor->FindComponentByClass<UZCCombatComponent>() : nullptr;
	return CombatComponent && CombatComponent->IsUltimateReady();
}

void UZCUltimateAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[终结技] 提交失败（死亡/受击/连携中等限制）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	UZCAbilitySystemComponent* ASC = ActorInfo ? Cast<UZCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	if (!Avatar || !ASC || !CombatComponent)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[终结技] 缺少角色 / ASC / 战斗组件，无法释放"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 消耗全部喧响值（CanActivateAbility 已校验满值，这里兜底）
	if (!CombatComponent->ConsumeUltimateCharge())
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[终结技] 喧响值未满，取消释放"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 终结技优先级最高：先取消当前攻击（连招/收招）、闪避、招架姿态。
	// 注意顺序：必须先取消再挂无敌，避免被取消的闪避技能在 EndAbility 里误删我们的无敌标签
	ASC->CancelAttackingAbilities();
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Dodge);
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Parry);
	if (UZCComboComponent* ComboComponent = Avatar->FindComponentByClass<UZCComboComponent>())
	{
		ComboComponent->CancelCombo();
	}

	// 整段无敌：终结技为锁定动作，不可被受击打断（State.Invincible 由伤害结算层直接丢弃伤害）
	if (bInvincibleDuringUltimate)
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_Invincible);
		bInvincibleApplied = true;
	}

	// 播放终结技动画：Slot 动态蒙太奇，RootMotionFromEverything 提取根运动
	UAnimSequenceBase* Sequence = UltimateAnimation.LoadSynchronous();
	float Duration = FallbackDuration;
	if (Sequence)
	{
		Duration = FMath::Max(Sequence->GetPlayLength(), 0.1f);

		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				ActiveUltimateMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
					Sequence, TEXT("DefaultSlot"), BlendInTime, BlendOutTime, 1.0f, 1);
			}
		}
	}
	else
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[终结技] 找不到终结技动画（UltimateAnimation），仅执行逻辑与计时"));
	}

	if (UWorld* World = GetWorld())
	{
		// 命中时刻：身前近战扫掠
		World->GetTimerManager().SetTimer(
			HitTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCUltimateAbility::ApplyUltimateHit),
			FMath::Max(HitDelay, 0.01f),
			false);

		// 结束时刻：动画播完恢复操作
		World->GetTimerManager().SetTimer(
			EndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCUltimateAbility::FinishUltimate),
			Duration,
			false);
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[终结技] %s：播放 %s（持续=%.2fs，命中延迟=%.2fs，伤害×%.2f，失衡×%.2f，重击=%d，无敌=%d，清空喧响值）"),
		*Avatar->GetName(),
		Sequence ? *Sequence->GetName() : TEXT("无动画"),
		Duration, HitDelay, UltimateDamageMultiplier, UltimateDazeMultiplier,
		bHeavyAttack ? 1 : 0, bInvincibleDuringUltimate ? 1 : 0);
}

void UZCUltimateAbility::ApplyUltimateHit()
{
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	ACharacter* Avatar = GetAvatarCharacter();
	if (!CombatComponent)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[终结技] 命中结算跳过：缺少战斗组件"));
		return;
	}

	const int32 HitCount = CombatComponent->PerformMeleeAttack(UltimateDamageMultiplier, UltimateDazeMultiplier, bHeavyAttack);
	UE_LOG(LogZCCombat, Log, TEXT("[终结技] %s 命中 %d 个目标（伤害 ×%.2f，失衡 ×%.2f，重击=%d）"),
		Avatar ? *Avatar->GetName() : TEXT("未知"),
		HitCount, UltimateDamageMultiplier, UltimateDazeMultiplier, bHeavyAttack ? 1 : 0);
}

void UZCUltimateAbility::FinishUltimate()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UZCUltimateAbility::ClearInvincible()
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

void UZCUltimateAbility::StopUltimateMontage()
{
	if (!ActiveUltimateMontage)
	{
		return;
	}

	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveUltimateMontage))
				{
					AnimInstance->Montage_Stop(BlendOutTime, ActiveUltimateMontage);
				}
			}
		}
	}

	ActiveUltimateMontage = nullptr;
}

void UZCUltimateAbility::EndAbility(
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

	// 无敌状态不残留：正常结束或被取消都清理
	ClearInvincible();

	// 动画未播完就被结束（取消/异常）时停掉蒙太奇
	StopUltimateMontage();

	UE_LOG(LogZCCombat, Log, TEXT("[终结技] 结束（%s）"),
		bWasCancelled ? TEXT("被取消") : TEXT("正常"));

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
