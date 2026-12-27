// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCDodgeAbility.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCAbilityConfigs.h"
#include "ZCCharacterDataAsset.h"
#include "ZCCombatComponent.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UZCDodgeAbility::UZCDodgeAbility()
{
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_Dodge);
	SetAssetTags(AssetTags);

	// 死亡 / 受击硬直 / 连携技 / 终结技 / 支援突击 释放中不能闪避（均为不可取消的锁定动作）；
	// 特殊技不阻挡：闪避可取消特殊技（起手 CancelAttackingAbilities 会收掉它）
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Hit);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_ChainAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_AssistAttacking);

	// 闪避期间持有 State.Dodging（动画实例据此暂停朝向跟随 / TurnBack 判定）
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Dodging);

	// 默认配置：动画引用 / 时序 / 混合（可由角色数据资产的 Dodge 配置段覆盖）
	ApplyConfig(FZCDodgeAbilityConfig());
}

void UZCDodgeAbility::ApplyConfig(const FZCDodgeAbilityConfig& Config)
{
	BackEvadeAnimation = Config.BackEvadeAnimation;
	FrontEvadeAnimation = Config.FrontEvadeAnimation;
	FrontDodgeDuration = Config.FrontDodgeDuration;
	BackDodgeDuration = Config.BackDodgeDuration;
	IFrameDuration = Config.IFrameDuration;
	PerfectDodgeWindow = Config.PerfectDodgeWindow;
	DodgeCounterInputWindow = Config.DodgeCounterInputWindow;
	bGuaranteeDodgeDuringEnemyWindup = Config.bGuaranteeDodgeDuringEnemyWindup;
	BlendInTime = Config.BlendInTime;
	BlendOutTime = Config.BlendOutTime;
}

void UZCDodgeAbility::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyConfig(Data.Dodge);
}

void UZCDodgeAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[闪避] 提交失败（死亡/硬直等限制）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	UZCAbilitySystemComponent* ASC = ActorInfo ? Cast<UZCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	if (!Avatar || !ASC)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[闪避] 缺少角色或 ASC，无法闪避"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 闪避取消链：先打断当前攻击（连招技能被取消 -> EndAbility -> CancelCombo，蒙太奇与收招一并收掉）
	ASC->CancelAttackingAbilities();

	// 同时取消可能还开着的招架窗口，避免闪避/招架窗口叠加
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Parry);

	// 方向：有移动输入 → 前闪（转向输入方向）；无输入 → 后闪
	const FVector MoveInput = Avatar->GetLastMovementInputVector();
	const bool bHasMoveInput = !MoveInput.IsNearlyZero(0.1f);

	if (bHasMoveInput)
	{
		// 前闪的根运动沿角色正前方，先把角色转向输入方向
		Avatar->SetActorRotation(FRotator(0.0f, MoveInput.Rotation().Yaw, 0.0f));
	}

	UAnimSequenceBase* DodgeAnimation = (bHasMoveInput ? FrontEvadeAnimation : BackEvadeAnimation).LoadSynchronous();
	const float DodgeDuration = bHasMoveInput ? FrontDodgeDuration : BackDodgeDuration;

	// 播放闪避动画：Slot 动态蒙太奇，RootMotionFromEverything 自动把根运动提取成胶囊位移
	if (DodgeAnimation)
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				ActiveDodgeMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
					DodgeAnimation, TEXT("DefaultSlot"), BlendInTime, BlendOutTime, 1.0f, 1);
			}
		}
	}
	else
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[闪避] 找不到闪避动画（%s），只保留无敌帧与计时"),
			bHasMoveInput ? TEXT("Evade_Front") : TEXT("Evade_Back"));
	}

	// 无敌帧：起手立刻生效，IFrameDuration 后移除；技能结束时 EndAbility 还会兜底清理
	if (IFrameDuration > 0.0f)
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_Invincible);
		bInvincibleApplied = true;

		GetWorld()->GetTimerManager().SetTimer(
			InvincibleTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCDodgeAbility::ClearInvincible),
			IFrameDuration,
			false);
	}

	// 完美闪避窗口：起手开始计，窗口内被攻击命中判定为完美闪避（见 UZCCombatComponent::NotifyAttackDodgedByIFrame）
	if (PerfectDodgeWindow > 0.0f)
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_PerfectDodgeWindow);
		bPerfectWindowApplied = true;

		GetWorld()->GetTimerManager().SetTimer(
			PerfectWindowTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCDodgeAbility::ClearPerfectWindow),
			PerfectDodgeWindow,
			false);
	}

	// 闪避反击输入缓存窗口：按下闪避键即无条件开启（无论是否挡下攻击、是否完美闪避）。
	// 窗口内按左键 → 槽位 DodgeCounter → GA_Anbi_RushAttack（闪避反击），成功激活后消耗窗口；
	// 若期间触发完美闪避，UZCCombatComponent::NotifyAttackDodgedByIFrame 会按 DodgeCounterWindowDuration 重开/延长
	if (DodgeCounterInputWindow > 0.0f)
	{
		if (UZCCombatComponent* CombatComponent = Avatar->FindComponentByClass<UZCCombatComponent>())
		{
			CombatComponent->OpenDodgeCounterWindow(DodgeCounterInputWindow);
		}
	}

	// 前摇闪避规则：敌人攻击预警（State.EnemyWindup，默认 1.0s）期间按下闪避键即算闪避成功。
	// 给所有正在前摇的攻击者登记"该角色前摇期间已闪避"：接触点确认时即使无敌帧已结束，
	// 本次攻击也按完美闪避结算（由 UZCCombatComponent::ResolveDefensedHit 消费该登记）。
	if (bGuaranteeDodgeDuringEnemyWindup && Avatar->GetWorld())
	{
		int32 RegisteredAttackers = 0;
		for (TActorIterator<AActor> It(Avatar->GetWorld()); It; ++It)
		{
			AActor* Attacker = *It;
			if (!Attacker || Attacker == Avatar)
			{
				continue;
			}

			const IAbilitySystemInterface* AttackerASI = Cast<IAbilitySystemInterface>(Attacker);
			const UAbilitySystemComponent* AttackerASC = AttackerASI ? AttackerASI->GetAbilitySystemComponent() : nullptr;
			if (!AttackerASC || !AttackerASC->HasMatchingGameplayTag(ZCGameplayTags::State_EnemyWindup))
			{
				continue;
			}

			if (UZCCombatComponent* AttackerCombat = Attacker->FindComponentByClass<UZCCombatComponent>())
			{
				AttackerCombat->RegisterDodgeDuringWindup(Avatar);
				++RegisteredAttackers;
			}
		}

		if (RegisteredAttackers > 0)
		{
			UE_LOG(LogZCCombat, Log, TEXT("[闪避] %s 在敌人前摇期间按下闪避，已登记 %d 个前摇攻击者：本次攻击按闪避成功处理"),
				*Avatar->GetName(), RegisteredAttackers);
		}
	}

	// 有效位移段结束就结束技能（动画后面的长收招尾不占操作）
	GetWorld()->GetTimerManager().SetTimer(
		DodgeEndTimerHandle,
		FTimerDelegate::CreateUObject(this, &UZCDodgeAbility::FinishDodge),
		FMath::Max(DodgeDuration, 0.05f),
		false);

	UE_LOG(LogZCCombat, Log, TEXT("[闪避] %s：动画=%s，持续=%.2fs，无敌=%.2fs，完美窗口=%.2fs，反击输入窗口=%.2fs，取消攻击技能"),
		bHasMoveInput ? TEXT("前闪") : TEXT("后闪"),
		DodgeAnimation ? *DodgeAnimation->GetName() : TEXT("无"),
		DodgeDuration,
		IFrameDuration,
		PerfectDodgeWindow,
		DodgeCounterInputWindow);
}

void UZCDodgeAbility::FinishDodge()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UZCDodgeAbility::ClearInvincible()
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

void UZCDodgeAbility::ClearPerfectWindow()
{
	if (!bPerfectWindowApplied)
	{
		return;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_PerfectDodgeWindow);
	}
	bPerfectWindowApplied = false;
}

void UZCDodgeAbility::StopDodgeMontage(float OutBlendTime)
{
	if (!ActiveDodgeMontage)
	{
		return;
	}

	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveDodgeMontage))
				{
					AnimInstance->Montage_Stop(FMath::Max(OutBlendTime, 0.0f), ActiveDodgeMontage);
				}
			}
		}
	}

	ActiveDodgeMontage = nullptr;
}

void UZCDodgeAbility::StopForDodgeCounter()
{
	if (!IsActive())
	{
		return;
	}

	// 闪避反击接管：闪避动画以 0 混出立即停止，不残留根运动；随后 EndAbility 统一清理无敌/完美窗口/计时器
	bZeroBlendOutOnEnd = true;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UZCDodgeAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DodgeEndTimerHandle);
		World->GetTimerManager().ClearTimer(InvincibleTimerHandle);
		World->GetTimerManager().ClearTimer(PerfectWindowTimerHandle);
	}

	// 无敌状态不残留：无论正常结束还是被取消都要移除
	ClearInvincible();
	ClearPerfectWindow();

	// 停掉仍在播的闪避动画（正常结束时它还有长收招尾没播完）；
	// 闪避反击接管时用 0 混出立即停止，避免残余根运动叠加到 AMT_RushAttack 上
	StopDodgeMontage(bZeroBlendOutOnEnd ? 0.0f : BlendOutTime);
	bZeroBlendOutOnEnd = false;

	UE_LOG(LogZCCombat, Log, TEXT("[闪避] 结束（%s）"), bWasCancelled ? TEXT("被取消") : TEXT("正常"));

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
