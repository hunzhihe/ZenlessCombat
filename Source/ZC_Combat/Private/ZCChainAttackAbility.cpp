// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCChainAttackAbility.h"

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
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCChainAttackAbility::UZCChainAttackAbility()
{
	// AssetTags：取消链只认 AssetTags（CancelAbilities 不匹配 ActivationOwnedTags）。
	// 连携不挂 State.Attacking —— 这样 Release 时调 CancelAttackingAbilities() 不会取消到自己；
	// 需要"不可被闪避/弹刀取消"通过独立的 State.ChainAttacking 阻挡实现。
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_ChainAttack);
	AssetTags.AddTag(ZCGameplayTags::Ability_Slot_ChainAttack);
	SetAssetTags(AssetTags);

	// 死亡 / 受击硬直 / 连携中不可再次释放 / 终结技中 / 支援突击中不可释放
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Hit);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_ChainAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_AssistAttacking);

	// 连携释放中持有：闪避 / 弹刀 / 连招的 ActivationBlockedTags 都包含它
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_ChainAttacking);

	// 默认配置：连携动画 / 倍率 / 奖励 / 时序（可由角色数据资产的 ChainAttack 配置段覆盖）
	ApplyConfig(FZCChainAttackConfig());
}

void UZCChainAttackAbility::ApplyConfig(const FZCChainAttackConfig& Config)
{
	ChainAttackAnimation = Config.ChainAttackAnimation;
	ChainDamageMultiplier = Config.ChainDamageMultiplier;
	ChainDazeMultiplier = Config.ChainDazeMultiplier;
	HitDelay = Config.HitDelay;
	IFrameDuration = Config.IFrameDuration;
	FallbackDuration = Config.FallbackDuration;
	ChainDecibelGain = Config.ChainDecibelGain;
	ChainSupportPointGain = Config.ChainSupportPointGain;
	BlendInTime = Config.BlendInTime;
	BlendOutTime = Config.BlendOutTime;
}

void UZCChainAttackAbility::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyConfig(Data.ChainAttack);
}

void UZCChainAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连携技] 提交失败（死亡/受击等限制）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	UZCAbilitySystemComponent* ASC = ActorInfo ? Cast<UZCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	if (!Avatar || !ASC || !CombatComponent)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连携技] 缺少角色 / ASC / 战斗组件，无法释放"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 连携优先级最高：取消当前攻击（连招/收招）、闪避、招架（它们的 EndAbility 会清理各自蒙太奇与标签）
	ASC->CancelAttackingAbilities();
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Dodge);
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Parry);

	// 消耗 QTE 窗口并取出锁定目标
	AActor* Target = CombatComponent->ConsumeChainAttackWindow();
	if (!Target)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连携技] 连携窗口已失效（可能已超时），取消释放"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 目标必须仍然处于失衡且本轮连携次数未用尽
	UZCCombatComponent* TargetCombat = Target->FindComponentByClass<UZCCombatComponent>();
	if (!TargetCombat || !TargetCombat->ConsumeChainAttackCharge())
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连携技] 目标 %s 已不满足连携条件（失衡结束或次数用尽）"), *Target->GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ChainTarget = Target;

	// 无敌：整段连携期间挂 State.Invincible（伤害结算层直接丢弃伤害）；结束/取消时兜底移除
	if (IFrameDuration > 0.0f)
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_Invincible);
		bInvincibleApplied = true;

		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				InvincibleTimerHandle,
				FTimerDelegate::CreateUObject(this, &UZCChainAttackAbility::ClearInvincible),
				IFrameDuration,
				false);
		}
	}

	// 播放连携动画：Slot 动态蒙太奇，RootMotionFromEverything 提取根运动（前冲，胶囊跟着走）
	UAnimSequenceBase* Sequence = ChainAttackAnimation.LoadSynchronous();
	float Duration = FallbackDuration;
	if (Sequence)
	{
		Duration = FMath::Max(Sequence->GetPlayLength(), 0.1f);

		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				ActiveChainMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
					Sequence, TEXT("DefaultSlot"), BlendInTime, BlendOutTime, 1.0f, 1);
			}
		}
	}
	else
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连携技] 找不到连携动画（ChainAttackAnimation），仅执行逻辑与计时"));
	}

	// 连携奖励：喧响值大幅积攒 + 回复 1 点支援点
	CombatComponent->GrantResources(0.0f, ChainDecibelGain, ChainSupportPointGain);

	if (UWorld* World = GetWorld())
	{
		// 命中时刻：对锁定目标结算一次重击（不做几何扫掠）
		World->GetTimerManager().SetTimer(
			ChainHitTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCChainAttackAbility::ApplyChainHit),
			FMath::Max(HitDelay, 0.01f),
			false);

		// 结束时刻：动画播完恢复操作
		World->GetTimerManager().SetTimer(
			ChainEndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCChainAttackAbility::FinishChainAttack),
			Duration,
			false);
	}

	UE_LOG(LogZCCombat, Log, TEXT("[连携技] %s → %s：播放 %s（%.2fs，命中延迟 %.2fs，无敌 %.2fs，重击 ×%.2f，失衡 ×%.2f）"),
		*Avatar->GetName(), *Target->GetName(),
		Sequence ? *Sequence->GetName() : TEXT("无动画"),
		Duration, HitDelay, IFrameDuration, ChainDamageMultiplier, ChainDazeMultiplier);
}

void UZCChainAttackAbility::ApplyChainHit()
{
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	AActor* Target = ChainTarget.Get();
	ACharacter* Avatar = GetAvatarCharacter();
	if (!CombatComponent || !IsValid(Target))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连携技] 命中结算跳过：战斗组件或目标无效（目标可能已被销毁）"));
		return;
	}

	const bool bHit = CombatComponent->PerformLockedHeavyStrike(Target, ChainDamageMultiplier, ChainDazeMultiplier);
	UE_LOG(LogZCCombat, Log, TEXT("[连携技] %s 连携攻击 %s：%s（伤害 ×%.2f，失衡 ×%.2f）"),
		Avatar ? *Avatar->GetName() : TEXT("未知"), *Target->GetName(),
		bHit ? TEXT("命中") : TEXT("未生效（目标已死亡/脱离失衡等）"),
		ChainDamageMultiplier, ChainDazeMultiplier);
}

void UZCChainAttackAbility::FinishChainAttack()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UZCChainAttackAbility::ClearInvincible()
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

void UZCChainAttackAbility::StopChainMontage()
{
	if (!ActiveChainMontage)
	{
		return;
	}

	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveChainMontage))
				{
					AnimInstance->Montage_Stop(BlendOutTime, ActiveChainMontage);
				}
			}
		}
	}

	ActiveChainMontage = nullptr;
}

void UZCChainAttackAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChainEndTimerHandle);
		World->GetTimerManager().ClearTimer(ChainHitTimerHandle);
		World->GetTimerManager().ClearTimer(InvincibleTimerHandle);
	}

	// 无敌状态不残留：正常结束或被取消都清理
	ClearInvincible();

	// 动画还没播完就被结束（取消/异常）时停掉蒙太奇
	StopChainMontage();

	ChainTarget = nullptr;

	UE_LOG(LogZCCombat, Log, TEXT("[连携技] 结束（%s）"),
		bWasCancelled ? TEXT("被取消/未生效") : TEXT("正常"));

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
