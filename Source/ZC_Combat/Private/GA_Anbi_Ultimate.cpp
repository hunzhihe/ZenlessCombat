// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_Ultimate.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "ZCAbilityConfigs.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCAttributeSet.h"
#include "ZCCharacterDataAsset.h"
#include "ZCCombatComponent.h"
#include "ZCComboComponent.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

UGA_Anbi_Ultimate::UGA_Anbi_Ultimate()
{
	// AssetTags：不写 State.Attacking（否则取消攻击类技能时可能误伤自己）
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_Ultimate);
	AssetTags.AddTag(ZCGameplayTags::Ability_Slot_Ultimate);
	SetAssetTags(AssetTags);

	// 可随时触发、可打断其他所有状态：仅拦截 死亡 / 已在终结技中（受击硬直/闪避/连招/连携/特殊技/支援/变招等都不阻挡）
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);

	// 释放期间锁定动作：闪避/弹刀/连招/连携/特殊技/支援等的 BlockedTags 均含它，动画实例也据此暂停朝向跟随
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Ultimating);

	// 默认配置：蒙太奇 / 倍率 / 时序 / 规则（可由角色数据资产 Ultimate 配置段覆盖）
	ApplyConfig(FZCUltimateConfig());
	FallbackDuration = 4.9f;
}

void UGA_Anbi_Ultimate::ApplyConfig(const FZCUltimateConfig& Config)
{
	UltimateMontage = Config.UltimateMontage;
	UltimateDamageMultiplier = Config.UltimateDamageMultiplier;
	UltimateDazeMultiplier = Config.UltimateDazeMultiplier;
	HitDelay = Config.HitDelay;
	BlendInTime = Config.BlendInTime;
	BlendOutTime = Config.BlendOutTime;
	bInvincibleDuringUltimate = Config.bInvincibleDuringUltimate;
	bHeavyAttack = Config.bHeavyAttack;
	// AMT_UltimateAttack 总长 4.9s；配置值更短时仍以 4.9s 兜底（配置里填更长可覆盖）
	FallbackDuration = FMath::Max(Config.FallbackDuration, 4.9f);
}

void UGA_Anbi_Ultimate::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyConfig(Data.Ultimate);
}

bool UGA_Anbi_Ultimate::CanTriggerIgnoreOtherStates(bool bIsDead, bool bAlreadyUltimating)
{
	// 终结技可打断其他所有状态：只要未死亡且未在终结技中即可触发
	return !bIsDead && !bAlreadyUltimating;
}

bool UGA_Anbi_Ultimate::CanActivateAbility(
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

	// 资源门槛：队伍共享喧嚣值（当前上场角色持有）必须满值
	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const UZCCombatComponent* CombatComponent = AvatarActor ? AvatarActor->FindComponentByClass<UZCCombatComponent>() : nullptr;
	return CombatComponent && CombatComponent->IsUltimateReady();
}

void UGA_Anbi_Ultimate::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi终结技] 提交失败（死亡/已在终结技中）"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	UZCAbilitySystemComponent* ASC = ActorInfo ? Cast<UZCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	if (!Avatar || !ASC || !CombatComponent)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi终结技] 缺少角色 / ASC / 战斗组件，无法释放"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 消耗全部队伍共享喧嚣值（CanActivateAbility 已校验满值，这里兜底）
	const UZCAttributeSet* Attributes = CombatComponent->GetOwnerAttributeSet();
	const float DecibelBefore = Attributes ? Attributes->GetDecibel() : 0.0f;
	if (!CombatComponent->ConsumeUltimateCharge())
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi终结技] 喧嚣值未满（%.0f），取消释放"), DecibelBefore);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// —— 打断其他所有状态：取消所有其他技能（攻击/闪避/弹刀/连携/特殊技/分支技/变招/支援突击…），
	// 清理受击硬直与残留窗口、旧连招状态。必须在挂无敌标签之前，避免被取消技能在 EndAbility 中误清无敌。
	ASC->CancelAllAbilities(this);
	if (UZCComboComponent* ComboComponent = Avatar->FindComponentByClass<UZCComboComponent>())
	{
		ComboComponent->CancelCombo();
	}
	ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Hit);
	ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_DodgeCounterWindow);
	ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_PerfectDodgeWindow);
	ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_ChainAttackWindow);
	ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_AssistFollowUpWindow);
	CombatComponent->CloseChainAttackWindow();
	CombatComponent->CloseAssistFollowUpWindow();

	// 整段无敌：终结技为锁定动作，伤害结算层看到 State.Invincible 直接丢弃伤害
	if (bInvincibleDuringUltimate)
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_Invincible);
		bInvincibleApplied = true;
	}

	// 播放终结技蒙太奇：先停掉残留蒙太奇（如受击反应），再以混合时间混入
	UAnimMontage* Montage = UltimateMontage.LoadSynchronous();
	ActiveUltimateMontage = Montage;
	float Duration = FMath::Max(FallbackDuration, 0.1f);
	if (Montage)
	{
		Duration = FMath::Max(Montage->GetPlayLength(), 0.1f);

		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				AnimInstance->StopAllMontages(BlendInTime);
				AnimInstance->Montage_PlayWithBlendSettings(
					Montage,
					FMontageBlendSettings(FMath::Max(BlendInTime, 0.0f)),
					1.0f,
					EMontagePlayReturnType::MontageLength,
					0.0f,
					/*bStopAllMontages=*/false);
			}
		}
	}
	else
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi终结技] 找不到蒙太奇（UltimateMontage），仅执行逻辑与计时"));
	}

	if (UWorld* World = GetWorld())
	{
		// 命中时刻：身前近战扫掠
		World->GetTimerManager().SetTimer(
			HitTimerHandle,
			FTimerDelegate::CreateUObject(this, &UGA_Anbi_Ultimate::ApplyUltimateHit),
			FMath::Max(HitDelay, 0.01f),
			false);

		// 整段蒙太奇播完：正常结束技能恢复操作
		World->GetTimerManager().SetTimer(
			EndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UGA_Anbi_Ultimate::FinishUltimate),
			Duration,
			false);
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[Anbi终结技] %s：播放 %s（持续=%.2fs，命中延迟=%.2fs，伤害×%.2f，失衡×%.2f，重击=%d，无敌=%d，清空队伍喧嚣值 %.0f → 0，已取消其他所有技能）"),
		*Avatar->GetName(),
		Montage ? *Montage->GetName() : TEXT("无动画"),
		Duration, HitDelay, UltimateDamageMultiplier, UltimateDazeMultiplier,
		bHeavyAttack ? 1 : 0, bInvincibleDuringUltimate ? 1 : 0, DecibelBefore);
}

void UGA_Anbi_Ultimate::ApplyUltimateHit()
{
	UZCCombatComponent* CombatComponent = GetAvatarCombatComponent();
	ACharacter* Avatar = GetAvatarCharacter();
	if (!CombatComponent)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi终结技] 命中结算跳过：缺少战斗组件"));
		return;
	}

	const int32 HitCount = CombatComponent->PerformMeleeAttack(UltimateDamageMultiplier, UltimateDazeMultiplier, bHeavyAttack);
	UE_LOG(LogZCCombat, Log, TEXT("[Anbi终结技] %s 命中 %d 个目标（伤害 ×%.2f，失衡 ×%.2f，重击=%d）"),
		Avatar ? *Avatar->GetName() : TEXT("未知"),
		HitCount, UltimateDamageMultiplier, UltimateDazeMultiplier, bHeavyAttack ? 1 : 0);
}

void UGA_Anbi_Ultimate::FinishUltimate()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UGA_Anbi_Ultimate::ClearInvincible()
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

void UGA_Anbi_Ultimate::StopUltimateMontage()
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

void UGA_Anbi_Ultimate::EndAbility(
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

	// 未播完就被结束时停掉蒙太奇
	StopUltimateMontage();

	UE_LOG(LogZCCombat, Log, TEXT("[Anbi终结技] 结束（%s）"),
		bWasCancelled ? TEXT("被取消") : TEXT("正常"));

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
