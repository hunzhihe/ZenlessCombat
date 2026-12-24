// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_NormalAttack.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Animation/AnimCompositeBase.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameplayAbilitySpec.h"
#include "TimerManager.h"
#include "GA_Anbi_L3_Perfect.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCharacterDataAsset.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"

namespace
{
	/** 播放倍率合法区间 */
	constexpr float ZCMinAttackPlayRate = 0.1f;
	constexpr float ZCMaxAttackPlayRate = 4.0f;

	/** 轮询移动输入的间隔（秒） */
	constexpr float ZCMoveInputPollInterval = 0.02f;
}

UGA_Anbi_NormalAttack::UGA_Anbi_NormalAttack()
{
	// AssetTags 含 State.Attacking：供闪避/弹刀/特殊技/终结技/受击的 CancelAttackingAbilities 取消本技能
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ZCGameplayTags::Ability_Combo_Attack);
	AssetTags.AddTag(ZCGameplayTags::State_Attacking);
	SetAssetTags(AssetTags);

	// 死亡 / 连携 / 终结技 / 特殊技 / 支援突击 / 已有攻击技能（含本连段未结束时）不可起手
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_ChainAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Ultimating);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_SpecialAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_AssistAttacking);
	ActivationBlockedTags.AddTag(ZCGameplayTags::State_Attacking);

	// 激活期间持有 State.Attacking：可被受击/闪避/弹刀/特殊技/终结技打断
	ActivationOwnedTags.AddTag(ZCGameplayTags::State_Attacking);

	// 默认 4 段连段：AMT_NormalAttack_End_1~4 + 默认缓存窗口（与 UZCCharacterDataAsset::NormalAttack 默认一致）
	const FZCNormalAttackComboData Defaults;
	ApplyComboConfig(Defaults);

	// 连段推进到 L3 时默认交给 GA_Anbi_L3_Perfect（角色未授予该技能时回退内部 L3 段）
	L3PerfectAbilityClass = UGA_Anbi_L3_Perfect::StaticClass();
}

void UGA_Anbi_NormalAttack::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ApplyComboConfig(Data.NormalAttack);
}

void UGA_Anbi_NormalAttack::ApplyComboConfig(const FZCNormalAttackComboData& Combo)
{
	Segments = Combo.Segments;
	ComboTransitionBlendTime = FMath::Max(Combo.ComboTransitionBlendTime, 0.0f);
	CancelBlendOutTime = FMath::Max(Combo.CancelBlendOutTime, 0.0f);
}

void UGA_Anbi_NormalAttack::ApplySingleSegmentConfig(const FZCNormalAttackSegmentData& Segment)
{
	Segments.Reset();
	Segments.Add(Segment);
}

void UGA_Anbi_NormalAttack::ApplyPerfectSegmentConfig(const FZCPerfectAttackSegmentData& PerfectSegment)
{
	// 完美变招每段独立配置一个蒙太奇：映射为单段普攻配置，复用全部计时/缓存/倍率逻辑
	FZCNormalAttackSegmentData Segment;
	Segment.Montage = PerfectSegment.PerfectAttackMontage;
	Segment.AttackPhaseStartTime = PerfectSegment.AttackStartTime;
	Segment.AttackPhaseEndTime = PerfectSegment.AttackEndTime;
	Segment.BufferWindowStartRatio = PerfectSegment.BufferWindowStartRatio;
	Segment.BufferWindowEndRatio = PerfectSegment.BufferWindowEndRatio;
	Segment.AttackPhasePlayRate = PerfectSegment.AttackPhasePlayRate;

	Segments.Reset();
	Segments.Add(Segment);
}

bool UGA_Anbi_NormalAttack::RequestBranchSkill(AActor* Owner, TSubclassOf<UGA_Anbi_NormalAttack> SkillAbilityClass)
{
	if (!Owner || !SkillAbilityClass)
	{
		return false;
	}

	const IAbilitySystemInterface* AbilitySystemInterface = Cast<IAbilitySystemInterface>(Owner);
	UZCAbilitySystemComponent* ASC = AbilitySystemInterface
		? Cast<UZCAbilitySystemComponent>(AbilitySystemInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!ASC)
	{
		return false;
	}

	if (!IsAbilityGranted(Owner, SkillAbilityClass))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[分支技] 目标技能 %s 未授予，忽略右键"), *SkillAbilityClass->GetName());
		return false;
	}

	if (UGA_Anbi_NormalAttack* Active = FindActiveAttack(Owner))
	{
		if (Active->IsBranchSkillAbility())
		{
			UE_LOG(LogZCCombat, Log, TEXT("[分支技] 右键忽略：分支技 %s 正在释放中"), *Active->GetName());
			return false;
		}

		const float Position = Active->GetCurrentMontagePosition();

		// 普攻收招部分：可被打断 → 立即混出收招并切换到分支技
		if (IsInRecoveryPhase(Position, Active->ActiveAttackPhaseEndTime, Active->bRecoveryPhase))
		{
			UE_LOG(LogZCCombat, Log,
				TEXT("[分支技] %s 收招中按右键（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：立即打断收招，切换到 %s（%.2fs 混合）"),
				*Active->GetName(), Position, Active->ActiveAttackPhaseStartTime, Active->ActiveAttackPhaseEndTime,
				*SkillAbilityClass->GetName(), Active->ComboTransitionBlendTime);
			Active->bIsAdvancing = true;
			Active->HandOffToAbility(SkillAbilityClass, 0);
			return true;
		}

		// 普攻攻击序列中：不可打断，排队等攻击序列播完（衔接点/攻击片段末尾）再释放
		Active->bPendingBranchSkillRequested = true;
		Active->PendingBranchSkillClass = SkillAbilityClass;
		UE_LOG(LogZCCombat, Log,
			TEXT("[分支技] %s 攻击序列中按右键（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：等待普攻攻击序列播完后释放 %s（不打断普攻攻击序列）"),
			*Active->GetName(), Position, Active->ActiveAttackPhaseStartTime, Active->ActiveAttackPhaseEndTime, *SkillAbilityClass->GetName());
		return true;
	}

	const bool bActivated = ASC->TryActivateAbilityByClassSafe(SkillAbilityClass);
	UE_LOG(LogZCCombat, Log, TEXT("[分支技] 直接释放 %s：%s"),
		*SkillAbilityClass->GetName(), bActivated ? TEXT("成功") : TEXT("失败（可能被状态阻挡）"));
	return bActivated;
}

bool UGA_Anbi_NormalAttack::TryExecutePendingBranchSkill()
{
	if (!bPendingBranchSkillRequested || !PendingBranchSkillClass)
	{
		return false;
	}

	bPendingBranchSkillRequested = false;
	const TSubclassOf<UGA_Anbi_NormalAttack> TargetClass = PendingBranchSkillClass;
	PendingBranchSkillClass = nullptr;

	UE_LOG(LogZCCombat, Log, TEXT("[分支技] %s 普攻攻击序列播完：立即释放 %s（忽略普攻收招）"),
		*GetName(), *TargetClass->GetName());
	bIsAdvancing = true;
	HandOffToAbility(TargetClass, 0);
	return true;
}

void UGA_Anbi_NormalAttack::ClearPendingBranchSkill()
{
	bPendingBranchSkillRequested = false;
	PendingBranchSkillClass = nullptr;
}

bool UGA_Anbi_NormalAttack::IsAbilityGranted(const AActor* Owner, TSubclassOf<UGA_Anbi_NormalAttack> AbilityClass)
{
	if (!Owner || !AbilityClass)
	{
		return false;
	}

	const IAbilitySystemInterface* AbilitySystemInterface = Cast<IAbilitySystemInterface>(Owner);
	UZCAbilitySystemComponent* ASC = AbilitySystemInterface
		? Cast<UZCAbilitySystemComponent>(AbilitySystemInterface->GetAbilitySystemComponent())
		: nullptr;
	return ASC && ASC->FindAbilitySpecFromClass(AbilityClass) != nullptr;
}

void UGA_Anbi_NormalAttack::RequestActivateAbilityAtSegment(AActor* Owner, TSubclassOf<UGA_Anbi_NormalAttack> AbilityClass, int32 StartSegmentIndex)
{
	if (!Owner || !AbilityClass)
	{
		return;
	}

	UWorld* World = Owner->GetWorld();
	if (!World)
	{
		return;
	}

	// 延迟到下一帧：等当前 GA 结束（State.Attacking 等 OwnedTags 移除）后再激活目标技能，避免被 ActivationBlockedTags 挡住
	TWeakObjectPtr<AActor> WeakOwner(Owner);
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Owner, [WeakOwner, AbilityClass, StartSegmentIndex]()
	{
		AActor* Actor = WeakOwner.Get();
		if (!Actor)
		{
			return;
		}

		const IAbilitySystemInterface* AbilitySystemInterface = Cast<IAbilitySystemInterface>(Actor);
		UZCAbilitySystemComponent* ASC = AbilitySystemInterface
			? Cast<UZCAbilitySystemComponent>(AbilitySystemInterface->GetAbilitySystemComponent())
			: nullptr;
		if (!ASC)
		{
			return;
		}

		FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(AbilityClass);
		if (!Spec)
		{
			UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] 切换目标技能 %s 未授予，取消切换"), *AbilityClass->GetName());
			return;
		}

		if (UGA_Anbi_NormalAttack* TargetAbility = Cast<UGA_Anbi_NormalAttack>(Spec->GetPrimaryInstance()))
		{
			TargetAbility->PendingStartSegmentIndex = StartSegmentIndex;
		}

		if (!ASC->TryActivateAbilityByClassSafe(AbilityClass))
		{
			UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] 切换目标技能 %s 激活失败（可能被状态 Tag 阻挡）"), *AbilityClass->GetName());
		}
	}));
}

void UGA_Anbi_NormalAttack::HandOffToAbility(TSubclassOf<UGA_Anbi_NormalAttack> AbilityClass, int32 StartSegmentIndex)
{
	AActor* OwnerActor = GetAvatarActorFromActorInfo();
	if (!OwnerActor || !AbilityClass)
	{
		return;
	}

	// 标记本次结束为跨 GA 切换（日志区分），当前蒙太奇以衔接混合时长混出，目标 GA 下一帧以同样时长混入
	bHandoffTransition = true;
	bIsAdvancing = true;
	StopActiveMontage(ComboTransitionBlendTime);
	ActiveMontage = nullptr;

	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	RequestActivateAbilityAtSegment(OwnerActor, AbilityClass, StartSegmentIndex);
}

UGA_Anbi_NormalAttack* UGA_Anbi_NormalAttack::FindActiveAttack(const AActor* Owner)
{
	if (!Owner)
	{
		return nullptr;
	}

	const IAbilitySystemInterface* AbilitySystemInterface = Cast<IAbilitySystemInterface>(Owner);
	const UZCAbilitySystemComponent* ASC = AbilitySystemInterface
		? Cast<UZCAbilitySystemComponent>(AbilitySystemInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!ASC)
	{
		return nullptr;
	}

	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (!Spec.IsActive())
		{
			continue;
		}

		UGA_Anbi_NormalAttack* Ability = Cast<UGA_Anbi_NormalAttack>(Spec.GetPrimaryInstance());
		if (Ability && Ability->IsActive())
		{
			return Ability;
		}
	}
	return nullptr;
}

// ---------------------------------------------------------------------------
// 纯逻辑
// ---------------------------------------------------------------------------

FZCComboAttackPhaseRange UGA_Anbi_NormalAttack::ResolveAttackPhaseRange(float MontageLength, float AutoAttackEndTime, float ConfigStartTime, float ConfigEndTime)
{
	const float TotalLength = FMath::Max(MontageLength, 0.05f);

	// 起始时间夹到 [0, 蒙太奇总长]
	float Start = FMath::Clamp(ConfigStartTime, 0.0f, TotalLength);

	// 配置终止 > 0 用配置值，否则（0 = 自动）取第一段动画结束时间；夹到蒙太奇总长
	const float AutoEnd = FMath::Clamp(AutoAttackEndTime, 0.0f, TotalLength);
	float End = ConfigEndTime > 0.0f ? FMath::Clamp(ConfigEndTime, 0.0f, TotalLength) : AutoEnd;

	// 非法区间（终止 <= 起始，例如起点已越过自动终止或配置写反）：回退为播完剩余整段蒙太奇
	if (End <= Start)
	{
		End = TotalLength;
	}
	if (End <= Start)
	{
		// 蒙太奇总长异常（几乎为 0）：退化为整段最小范围
		Start = 0.0f;
		End = TotalLength;
	}

	FZCComboAttackPhaseRange Range;
	Range.StartTime = Start;
	Range.EndTime = End;
	Range.Duration = End - Start;
	return Range;
}

FZCComboBufferTiming UGA_Anbi_NormalAttack::ComputeBufferTiming(float AttackPhaseDuration, float BufferStartRatio, float BufferEndRatio, float TransitionBlendTime, float AttackPhaseStartTime)
{
	FZCComboBufferTiming Timing;
	Timing.AttackPhaseStartTime = FMath::Max(AttackPhaseStartTime, 0.0f);
	Timing.AttackPhaseDuration = FMath::Max(AttackPhaseDuration, 0.0f);

	// 缓存比例夹到 [0,1]；起止写反时自动交换，避免区间为空
	const float StartRatio = FMath::Clamp(FMath::Min(BufferStartRatio, BufferEndRatio), 0.0f, 1.0f);
	const float EndRatio = FMath::Clamp(FMath::Max(BufferStartRatio, BufferEndRatio), 0.0f, 1.0f);

	// 缓存窗口与衔接点都落在 [起始, 起始 + 有效时长] 的实际播放区间内
	Timing.BufferStartTime = Timing.AttackPhaseStartTime + Timing.AttackPhaseDuration * StartRatio;
	Timing.BufferEndTime = Timing.AttackPhaseStartTime + Timing.AttackPhaseDuration * EndRatio;
	// 衔接时刻 = 攻击片段末尾 − 混合时长（混合在攻击片段快结束时发生，之后不再播收招；不低于起始时间）
	const float AttackPhaseEndTime = Timing.AttackPhaseStartTime + Timing.AttackPhaseDuration;
	Timing.TransitionTime = FMath::Max(AttackPhaseEndTime - FMath::Max(TransitionBlendTime, 0.0f), Timing.AttackPhaseStartTime);
	return Timing;
}

bool UGA_Anbi_NormalAttack::IsPositionInBufferWindow(float Position, const FZCComboBufferTiming& Timing)
{
	return Position >= Timing.BufferStartTime && Position <= Timing.BufferEndTime;
}

float UGA_Anbi_NormalAttack::ComputeAttackPhaseDuration(const UAnimMontage* Montage)
{
	if (!Montage)
	{
		return 0.0f;
	}

	// 蒙太奇轨道结构：[攻击序列 | 收招序列]，第一段动画（GetEndPos 为它在蒙太奇上的结束时间）即攻击序列
	for (const FSlotAnimationTrack& Track : Montage->SlotAnimTracks)
	{
		for (const FAnimSegment& Segment : Track.AnimTrack.AnimSegments)
		{
			const float SegmentEnd = Segment.GetEndPos();
			if (SegmentEnd > KINDA_SMALL_NUMBER)
			{
				return SegmentEnd;
			}
		}
	}

	// 没有轨道信息（异常资产）：退回整段蒙太奇长度
	return Montage->GetPlayLength();
}

int32 UGA_Anbi_NormalAttack::GetNextSegmentIndex(int32 InCurrentIndex, int32 InSegmentCount)
{
	if (InSegmentCount <= 0 || InCurrentIndex < 0 || InCurrentIndex >= InSegmentCount)
	{
		return INDEX_NONE;
	}

	// 循环连段：末段（L4）之后回到第 1 段（L1），重新开始一个新的普攻循环
	return (InCurrentIndex + 1) % InSegmentCount;
}

float UGA_Anbi_NormalAttack::ResolveAttackPlayRate(bool bHasNextStepInput, float ConfiguredPlayRate, bool bInAttackPhase)
{
	// 没有下一步输入或已进入收招序列：完整比例 1.0
	if (!bInAttackPhase || !bHasNextStepInput)
	{
		return 1.0f;
	}

	return FMath::Clamp(ConfiguredPlayRate, ZCMinAttackPlayRate, ZCMaxAttackPlayRate);
}

float UGA_Anbi_NormalAttack::ComputeRealTimeRemaining(float CurrentPosition, float TargetPosition, float PlayRate)
{
	const float Delta = FMath::Max(TargetPosition - CurrentPosition, 0.0f);
	return Delta / FMath::Max(PlayRate, ZCMinAttackPlayRate);
}

float UGA_Anbi_NormalAttack::ComputeRealTimeToMontageEnd(float CurrentPosition, float AttackPhaseEndTime, float MontageLength, float AttackPlayRate)
{
	const float AttackEnd = FMath::Max(AttackPhaseEndTime, 0.0f);
	const float TotalLength = FMath::Max(MontageLength, AttackEnd);
	if (CurrentPosition >= AttackEnd)
	{
		// 收招序列固定按 1.0 倍率播放
		return FMath::Max(TotalLength - CurrentPosition, 0.0f);
	}

	// 剩余攻击片段按 AttackPlayRate 折算 + 收招序列按 1.0 折算
	const float AttackRemaining = ComputeRealTimeRemaining(CurrentPosition, AttackEnd, AttackPlayRate);
	return AttackRemaining + FMath::Max(TotalLength - AttackEnd, 0.0f);
}

bool UGA_Anbi_NormalAttack::ShouldSkipRecoveryByMoveInput(bool bHasMoveInput, bool bHasBufferedAttackInput)
{
	// 已缓存攻击输入时优先衔接下一段；只有“下一步是移动输入”才忽略收招
	return bHasMoveInput && !bHasBufferedAttackInput;
}

bool UGA_Anbi_NormalAttack::IsInRecoveryPhase(float CurrentPosition, float AttackPhaseEndTime, bool bRecoveryPhaseFlag)
{
	// 收招阶段标记由攻击段结束计时器置位（可能比位置越界早一帧），或位置已超出攻击片段终止时间
	return bRecoveryPhaseFlag || CurrentPosition > FMath::Max(AttackPhaseEndTime, 0.0f);
}

// ---------------------------------------------------------------------------
// 技能流程
// ---------------------------------------------------------------------------

void UGA_Anbi_NormalAttack::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] %s 提交失败（死亡/硬直/锁定动作等限制）"), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	UZCAbilitySystemComponent* ASC = ActorInfo ? Cast<UZCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	if (!Avatar || !ASC)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] %s 缺少角色或 ASC，无法释放"), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 防叠加：取消其他"攻击中"的技能（排除自己，AssetTags 里的 State.Attacking 会匹配到自己）
	ASC->CancelAttackingAbilities(this);

	CurrentSegmentIndex = INDEX_NONE;
	bBufferedAttackInput = false;
	bIsAdvancing = false;
	ClearPendingBranchSkill();

	if (Segments.Num() == 0)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] %s 未配置任何连段段（Segments 为空），无法释放"), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 起始段：默认从第 1 段（L1）起手；跨 GA 切换（如 L3_Perfect 普通输入衔接 L4）时使用外部指定段
	int32 StartSegmentIndex = 0;
	if (PendingStartSegmentIndex >= 0 && PendingStartSegmentIndex < Segments.Num())
	{
		StartSegmentIndex = PendingStartSegmentIndex;
	}
	PendingStartSegmentIndex = 0;

	if (!BeginSegment(StartSegmentIndex))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
	}
}

bool UGA_Anbi_NormalAttack::BeginSegment(int32 SegmentIndex)
{
	if (!Segments.IsValidIndex(SegmentIndex))
	{
		return false;
	}

	ACharacter* Avatar = GetAvatarCharacter();
	USkeletalMeshComponent* Mesh = Avatar ? Avatar->GetMesh() : nullptr;
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] %s 角色没有可用的 AnimInstance，无法播放第 %d 段"), *GetName(), SegmentIndex + 1);
		return false;
	}

	const FZCNormalAttackSegmentData& Segment = Segments[SegmentIndex];
	UAnimMontage* Montage = Segment.Montage.LoadSynchronous();
	if (!Montage)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Anbi连段] %s 第 %d 段未配置或找不到蒙太奇（Segments[%d].Montage）"),
			*GetName(), SegmentIndex + 1, SegmentIndex);
		return false;
	}

	ActiveMontage = Montage;
	CurrentSegmentIndex = SegmentIndex;
	bBufferedAttackInput = false;
	bIsAdvancing = false;
	bHandoffTransition = false;
	bMoveInputDetected = false;
	bEndedByMoveInput = false;

	// 解析攻击片段实际起止范围（秒，蒙太奇时间）：配置起始/终止；终止 0 = 自动取第一段动画结束
	const float AutoAttackEnd = ComputeAttackPhaseDuration(Montage);
	ActiveMontageLength = FMath::Max3(Montage->GetPlayLength(), AutoAttackEnd, 0.05f);
	const FZCComboAttackPhaseRange PhaseRange = ResolveAttackPhaseRange(
		ActiveMontageLength, AutoAttackEnd, Segment.AttackPhaseStartTime, Segment.AttackPhaseEndTime);
	ActiveAttackPhaseStartTime = PhaseRange.StartTime;
	ActiveAttackPhaseEndTime = PhaseRange.EndTime;
	ActiveAttackPhaseDuration = PhaseRange.Duration;

	bRecoveryPhase = false;
	const FZCComboBufferTiming Timing = ComputeBufferTiming(
		ActiveAttackPhaseDuration, Segment.BufferWindowStartRatio, Segment.BufferWindowEndRatio,
		ComboTransitionBlendTime, ActiveAttackPhaseStartTime);
	TransitionTime = Timing.TransitionTime;

	// 初始按完整比例 1.0 播放：尚未缓存下一步攻击输入
	ActivePlayRate = 1.0f;

	// 播放本段蒙太奇（攻击片段 + 收招序列一整条）：
	// 从配置的 AttackPhaseStartTime 开始播（InTimeToStartMontageAt）；
	// 用 ComboTransitionBlendTime 作为混入；bStopAllMontages=false 让上一段正在混出的蒙太奇自然淡出，形成交叉混合
	AnimInstance->Montage_PlayWithBlendSettings(
		Montage,
		FMontageBlendSettings(FMath::Max(ComboTransitionBlendTime, 0.0f)),
		ActivePlayRate,
		EMontagePlayReturnType::MontageLength,
		ActiveAttackPhaseStartTime,
		/*bStopAllMontages=*/false);

	if (UWorld* World = GetWorld())
	{
		StartTimeSeconds = World->GetTimeSeconds();

		// 衔接时刻 / 攻击片段结束 / 整段结束：计时器按当前播放倍率折算真实时间（当前位置 = 起始时间）
		SchedulePhaseTimers(ActiveAttackPhaseStartTime);

		// 轮询移动输入：攻击序列期间检测到移动输入 → 攻击序列结束后忽略收招（收招期间检测到则立即结束连段）
		World->GetTimerManager().SetTimer(
			MoveInputPollTimerHandle,
			FTimerDelegate::CreateUObject(this, &UGA_Anbi_NormalAttack::HandleMoveInputPoll),
			ZCMoveInputPollInterval,
			true);
	}

	UE_LOG(LogZCCombat, Log,
		TEXT("[Anbi连段] %s 第 %d/%d 段 播放 %s（攻击片段 %.2fs~%.2fs / 总长 %.2fs，缓存窗口 %.2fs~%.2fs，衔接点 %.2fs，混合 %.2fs，下一步输入时攻击倍率 %.2f）"),
		*GetName(),
		SegmentIndex + 1,
		Segments.Num(),
		*Montage->GetName(),
		ActiveAttackPhaseStartTime,
		ActiveAttackPhaseEndTime,
		ActiveMontageLength,
		Timing.BufferStartTime,
		Timing.BufferEndTime,
		Timing.TransitionTime,
		ComboTransitionBlendTime,
		Segment.AttackPhasePlayRate);

	return true;
}

bool UGA_Anbi_NormalAttack::NotifyAttackInput()
{
	if (!IsActive() || bIsAdvancing || !ActiveMontage)
	{
		return false;
	}

	const FZCNormalAttackSegmentData* Segment = GetCurrentSegmentConfig();
	if (!Segment)
	{
		return false;
	}

	// 非攻击序列（收招序列）中按攻击键：立即忽略剩余收招，切换到第 1 段（L1）重新开始新一轮普攻
	const float Position = GetCurrentMontagePosition();
	if (IsInRecoveryPhase(Position, ActiveAttackPhaseEndTime, bRecoveryPhase))
	{
		RestartFromFirstSegment(Position);
		return true;
	}

	// 找不到下一段（配置异常/越界）时忽略输入
	if (GetNextSegmentIndex(CurrentSegmentIndex, Segments.Num()) == INDEX_NONE)
	{
		UE_LOG(LogZCCombat, Verbose, TEXT("[Anbi连段] %s 第 %d 段无有效下一段，忽略攻击输入"),
			*GetName(), CurrentSegmentIndex + 1);
		return false;
	}

	const FZCComboBufferTiming Timing = ComputeBufferTiming(
		ActiveAttackPhaseDuration, Segment->BufferWindowStartRatio, Segment->BufferWindowEndRatio,
		ComboTransitionBlendTime, ActiveAttackPhaseStartTime);

	if (!IsPositionInBufferWindow(Position, Timing))
	{
		UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s 第 %d 段 忽略攻击输入：位置 %.2fs 不在缓存窗口 [%.2fs, %.2fs]（%s）"),
			*GetName(), CurrentSegmentIndex + 1, Position, Timing.BufferStartTime, Timing.BufferEndTime,
			Position < Timing.BufferStartTime ? TEXT("过早") : TEXT("过晚/已进入收招"));
		return false;
	}

	bBufferedAttackInput = true;
	UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s 第 %d 段 缓存攻击输入（位置 %.2fs，缓存窗口 %.2fs~%.2fs，衔接点 %.2fs）"),
		*GetName(), CurrentSegmentIndex + 1, Position, Timing.BufferStartTime, Timing.BufferEndTime, Timing.TransitionTime);

	// 输入到达时已到/过了衔接点（例如窗口末端才按）：立即切下一段，不等计时器
	if (Position >= Timing.TransitionTime)
	{
		AdvanceToNextSegment();
		return true;
	}

	// 已缓存下一步攻击输入：第一段动画序列立即按配置倍率加速播放，并重排计时器
	RefreshPlayRate();
	return true;
}

void UGA_Anbi_NormalAttack::HandleTransitionTimeReached()
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// 只有缓存了攻击输入才跳过收招；没有输入则继续播完攻击序列 → 收招，等整段结束计时器
	if (bBufferedAttackInput)
	{
		AdvanceToNextSegment();
	}
}

float UGA_Anbi_NormalAttack::ComputeDesiredPlayRate(float CurrentPosition) const
{
	const FZCNormalAttackSegmentData* Segment = GetCurrentSegmentConfig();
	if (!Segment)
	{
		return 1.0f;
	}

	const bool bInAttackPhase = !bRecoveryPhase && CurrentPosition < ActiveAttackPhaseEndTime;
	return ResolveAttackPlayRate(bBufferedAttackInput, Segment->AttackPhasePlayRate, bInAttackPhase);
}

void UGA_Anbi_NormalAttack::RefreshPlayRate()
{
	if (!IsActive() || bIsAdvancing || !ActiveMontage)
	{
		return;
	}

	const float Position = GetCurrentMontagePosition();
	const float DesiredRate = ComputeDesiredPlayRate(Position);
	if (FMath::IsNearlyEqual(DesiredRate, ActivePlayRate, KINDA_SMALL_NUMBER))
	{
		return;
	}

	ApplyActivePlayRate(DesiredRate);

	// 倍率变了：按新倍率重排衔接 / 攻击段结束 / 整段结束计时器
	SchedulePhaseTimers(Position);

	UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s 第 %d 段 播放倍率 → %.2f（位置 %.2fs，%s）"),
		*GetName(), CurrentSegmentIndex + 1, ActivePlayRate, Position,
		bBufferedAttackInput ? TEXT("已缓存下一步攻击输入") : TEXT("无下一步攻击输入"));
}

void UGA_Anbi_NormalAttack::ApplyActivePlayRate(float NewRate)
{
	const float ClampedRate = FMath::Clamp(NewRate, ZCMinAttackPlayRate, ZCMaxAttackPlayRate);
	if (FMath::IsNearlyEqual(ActivePlayRate, ClampedRate, KINDA_SMALL_NUMBER))
	{
		ActivePlayRate = ClampedRate;
		return;
	}

	ActivePlayRate = ClampedRate;

	if (ActiveMontage)
	{
		if (ACharacter* Avatar = GetAvatarCharacter())
		{
			if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
			{
				if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
				{
					if (AnimInstance->Montage_IsPlaying(ActiveMontage))
					{
						AnimInstance->Montage_SetPlayRate(ActiveMontage, ActivePlayRate);
					}
				}
			}
		}
	}
}

void UGA_Anbi_NormalAttack::SchedulePhaseTimers(float CurrentPosition)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FTimerManager& TimerManager = World->GetTimerManager();
	TimerManager.ClearTimer(TransitionTimerHandle);
	TimerManager.ClearTimer(AttackEndTimerHandle);
	TimerManager.ClearTimer(EndTimerHandle);

	const float Rate = FMath::Max(ActivePlayRate, ZCMinAttackPlayRate);

	// 衔接时刻：若缓存了攻击输入 → 跳过收招，混合切到下一段
	if (CurrentPosition < TransitionTime)
	{
		const float Delay = ComputeRealTimeRemaining(CurrentPosition, TransitionTime, Rate);
		TimerManager.SetTimer(
			TransitionTimerHandle,
			FTimerDelegate::CreateUObject(this, &UGA_Anbi_NormalAttack::HandleTransitionTimeReached),
			FMath::Max(Delay, 0.01f),
			false);
	}

	// 攻击片段结束（终止时间到达进入收招）：收招固定 1.0 倍率，到点后恢复倍率
	if (CurrentPosition < ActiveAttackPhaseEndTime)
	{
		const float Delay = ComputeRealTimeRemaining(CurrentPosition, ActiveAttackPhaseEndTime, Rate);
		TimerManager.SetTimer(
			AttackEndTimerHandle,
			FTimerDelegate::CreateUObject(this, &UGA_Anbi_NormalAttack::HandleAttackPhaseEnded),
			FMath::Max(Delay, 0.01f),
			false);
	}

	// 整段（攻击片段 + 收招）播完：结束整个连段
	const float EndDelay = ComputeRealTimeToMontageEnd(CurrentPosition, ActiveAttackPhaseEndTime, ActiveMontageLength, Rate);
	TimerManager.SetTimer(
		EndTimerHandle,
		FTimerDelegate::CreateUObject(this, &UGA_Anbi_NormalAttack::HandleMontageFinished),
		FMath::Max(EndDelay, 0.01f),
		false);
}

void UGA_Anbi_NormalAttack::HandleAttackPhaseEnded()
{
	if (!IsActive() || bIsAdvancing || !ActiveMontage)
	{
		return;
	}

	// 排队的分支技请求：普攻攻击序列刚播完 → 立即释放分支技，跳过普攻收招
	if (TryExecutePendingBranchSkill())
	{
		return;
	}

	// 攻击序列播完：若检测到移动输入（且没有缓存下一段攻击，缓存会在衔接点提前切段并清掉本计时器），
	// 忽略收招序列并直接混出结束连段，把控制权交还给移动
	if (ShouldSkipRecoveryByMoveInput(bMoveInputDetected || HasMoveInput(), bBufferedAttackInput))
	{
		bEndedByMoveInput = true;
		UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s 第 %d 段 攻击序列结束：检测到移动输入，忽略收招并结束连段"),
			*GetName(), CurrentSegmentIndex + 1);
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		return;
	}

	// 进入收招序列：不受下一步输入影响，恢复完整比例 1.0 播放
	bRecoveryPhase = true;
	if (!FMath::IsNearlyEqual(ActivePlayRate, 1.0f, KINDA_SMALL_NUMBER))
	{
		ApplyActivePlayRate(1.0f);
	}
}

bool UGA_Anbi_NormalAttack::HasMoveInput() const
{
	if (const ACharacter* Avatar = GetAvatarCharacter())
	{
		// 与动画实例同源：最近一帧移动输入非零即视为存在移动输入
		return !Avatar->GetLastMovementInputVector().IsNearlyZero(0.1f);
	}
	return false;
}

void UGA_Anbi_NormalAttack::HandleMoveInputPoll()
{
	if (!IsActive() || bIsAdvancing || !ActiveMontage)
	{
		return;
	}

	if (!HasMoveInput())
	{
		return;
	}

	if (!bMoveInputDetected)
	{
		bMoveInputDetected = true;
		UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s 第 %d 段 检测到移动输入：攻击序列结束后将忽略收招"),
			*GetName(), CurrentSegmentIndex + 1);
	}

	// 已进入收招序列（攻击片段已播完）：移动输入立即取消收招，结束连段把控制权交还给移动
	if (IsInRecoveryPhase(GetCurrentMontagePosition(), ActiveAttackPhaseEndTime, bRecoveryPhase))
	{
		bEndedByMoveInput = true;
		UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s 第 %d 段 收招期间检测到移动输入：立即取消收招并结束连段"),
			*GetName(), CurrentSegmentIndex + 1);
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UGA_Anbi_NormalAttack::AdvanceToNextSegment()
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// 若普攻期间排队了右键分支技：攻击序列播完（衔接点）后优先释放分支技，忽略普攻收招
	if (TryExecutePendingBranchSkill())
	{
		return;
	}

	const int32 NextIndex = GetNextSegmentIndex(CurrentSegmentIndex, Segments.Num());
	if (NextIndex == INDEX_NONE)
	{
		return;
	}

	// 推进到第 3 段（索引 2 = L3）时，若 L3 完美变招 GA 已授予：交给它接管（在其内做“最后 0.5s 输入 → L4_Perfect”的判定）
	if (NextIndex == 2 && L3PerfectAbilityClass && IsAbilityGranted(GetAvatarCharacter(), L3PerfectAbilityClass))
	{
		UE_LOG(LogZCCombat, Log,
			TEXT("[Anbi连段] %s 第 %d 段 → 第 3 段：由完美变招 %s 接管（切换混合 %.2fs）"),
			*GetName(), CurrentSegmentIndex + 1, *L3PerfectAbilityClass->GetName(), ComboTransitionBlendTime);
		bIsAdvancing = true;
		HandOffToAbility(L3PerfectAbilityClass, 0);
		return;
	}

	bIsAdvancing = true;

	const float Position = GetCurrentMontagePosition();
	UE_LOG(LogZCCombat, Log,
		TEXT("[Anbi连段] %s 第 %d 段 → 第 %d 段：攻击片段末尾（位置 %.2fs / 攻击片段 %.2fs~%.2fs）以 %.2fs 混合衔接，跳过收招%s"),
		*GetName(), CurrentSegmentIndex + 1, NextIndex + 1, Position, ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime, ComboTransitionBlendTime,
		NextIndex == 0 ? TEXT("（末段回环，开始新一轮普攻循环）") : TEXT(""));

	// 清掉本段计时器；本段蒙太奇以衔接混合时长混出，紧接着下一段以同样的混入时长接上，形成交叉混合
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		TimerManager.ClearTimer(TransitionTimerHandle);
		TimerManager.ClearTimer(AttackEndTimerHandle);
		TimerManager.ClearTimer(EndTimerHandle);
		TimerManager.ClearTimer(MoveInputPollTimerHandle);
	}
	StopActiveMontage(ComboTransitionBlendTime);
	ActiveMontage = nullptr;

	if (!BeginSegment(NextIndex))
	{
		// 下一段资源缺失/无 AnimInstance：直接结束，避免卡在空状态
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UGA_Anbi_NormalAttack::RestartFromFirstSegment(float CurrentPosition)
{
	if (!IsActive() || bIsAdvancing || !ActiveMontage)
	{
		return;
	}

	bIsAdvancing = true;

	UE_LOG(LogZCCombat, Log,
		TEXT("[Anbi连段] %s 第 %d 段 收招序列中按下攻击键（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：忽略剩余收招，立即切换到第 1 段开始新一轮普攻"),
		*GetName(), CurrentSegmentIndex + 1, CurrentPosition, ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime);

	// 清掉本段计时器；当前段蒙太奇以衔接混合时长混出，第 1 段以同样时长混入
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		TimerManager.ClearTimer(TransitionTimerHandle);
		TimerManager.ClearTimer(AttackEndTimerHandle);
		TimerManager.ClearTimer(EndTimerHandle);
		TimerManager.ClearTimer(MoveInputPollTimerHandle);
	}
	StopActiveMontage(ComboTransitionBlendTime);
	ActiveMontage = nullptr;

	// 从第 1 段（索引 0）重新开始：BeginSegment 会重置缓存/倍率/移动标记并重启计时器
	if (!BeginSegment(0))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UGA_Anbi_NormalAttack::HandleMontageFinished()
{
	if (IsActive() && !bIsAdvancing)
	{
		// 当前段（含收招）完整播完：结束整个连段
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

float UGA_Anbi_NormalAttack::GetCurrentMontagePosition() const
{
	if (ActiveMontage)
	{
		if (ACharacter* Avatar = GetAvatarCharacter())
		{
			if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
			{
				if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
				{
					if (AnimInstance->Montage_IsPlaying(ActiveMontage))
					{
						return AnimInstance->Montage_GetPosition(ActiveMontage);
					}
				}
			}
		}
	}

	// 兜底：读不到 AnimInstance / 蒙太奇时，用本段开始后经过的世界时间估算
	if (const UWorld* World = GetWorld())
	{
		if (StartTimeSeconds >= 0.0)
		{
			return FMath::Max(static_cast<float>(World->GetTimeSeconds() - StartTimeSeconds), 0.0f);
		}
	}
	return 0.0f;
}

const FZCNormalAttackSegmentData* UGA_Anbi_NormalAttack::GetCurrentSegmentConfig() const
{
	return Segments.IsValidIndex(CurrentSegmentIndex) ? &Segments[CurrentSegmentIndex] : nullptr;
}

void UGA_Anbi_NormalAttack::StopActiveMontage(float BlendOutTime)
{
	if (!ActiveMontage)
	{
		return;
	}

	if (ACharacter* Avatar = GetAvatarCharacter())
	{
		if (USkeletalMeshComponent* Mesh = Avatar->GetMesh())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				if (AnimInstance->Montage_IsPlaying(ActiveMontage))
				{
					AnimInstance->Montage_Stop(FMath::Max(BlendOutTime, 0.0f), ActiveMontage);
				}
			}
		}
	}
}

void UGA_Anbi_NormalAttack::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		TimerManager.ClearTimer(TransitionTimerHandle);
		TimerManager.ClearTimer(AttackEndTimerHandle);
		TimerManager.ClearTimer(EndTimerHandle);
		TimerManager.ClearTimer(MoveInputPollTimerHandle);
	}

	// 被取消（受击/闪避/弹刀/特殊技等）或异常结束时，把当前段蒙太奇按取消混合时长混出；
	// 自然播完时蒙太奇通常已结束，调用无副作用；移动输入忽略收招时也在这里以混出收尾
	StopActiveMontage(CancelBlendOutTime);

	const TCHAR* EndReason = bWasCancelled
		? TEXT("被取消")
		: (bHandoffTransition
			? TEXT("衔接变招切换")
			: (bEndedByMoveInput ? TEXT("移动输入忽略收招") : TEXT("攻击+收招播完")));
	UE_LOG(LogZCCombat, Log, TEXT("[Anbi连段] %s 结束于第 %d/%d 段（%s）"),
		*GetName(),
		CurrentSegmentIndex >= 0 ? CurrentSegmentIndex + 1 : 0,
		Segments.Num(),
		EndReason);

	bIsAdvancing = false;
	bHandoffTransition = false;
	PendingStartSegmentIndex = 0;
	ClearPendingBranchSkill();
	bBufferedAttackInput = false;
	bMoveInputDetected = false;
	bEndedByMoveInput = false;
	ActiveMontage = nullptr;
	CurrentSegmentIndex = INDEX_NONE;
	ActiveAttackPhaseStartTime = 0.0f;
	ActiveAttackPhaseEndTime = 0.0f;
	ActiveAttackPhaseDuration = 0.0f;
	ActiveMontageLength = 0.0f;
	ActivePlayRate = 1.0f;
	bRecoveryPhase = false;
	TransitionTime = 0.0f;
	StartTimeSeconds = -1.0;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
