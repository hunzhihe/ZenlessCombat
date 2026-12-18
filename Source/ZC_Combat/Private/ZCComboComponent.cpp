// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCComboComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/Character.h"
#include "ZCComboDataAsset.h"
#include "ZCCombatComponent.h"
#include "ZCLogChannels.h"

UZCComboComponent::UZCComboComponent()
{
	// 连招靠 Tick 推进时间轴：只有连招进行中才需要 Tick，平时保持关闭
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	// 临时默认：指向工程里现成的连招蒙太奇（AMT_NormalAttack 内含 Attack1~Attack4 四个 Section），
	// 保证不建蓝图也能直接看到四段不同动作。
	// 正式资产就绪后，在角色蓝图里覆盖 ComboMontage / SegmentMontages / SegmentSectionNames 即可，
	// 或者把这里改成你们的正式路径。
	ComboMontage = TSoftObjectPtr<UAnimMontage>(
		FSoftObjectPath(TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack.AMT_NormalAttack")));

	// 连招数据资产默认路径：资产存在就用资产（编辑器里改数值生效），不存在则回退内置四段
	ComboData = TSoftObjectPtr<UZCComboDataAsset>(
		FSoftObjectPath(TEXT("/Game/zzz/Data/DA_Combo_Anbi.DA_Combo_Anbi")));

	// 每段普攻的收招动画（默认与内置四段一一对应）
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FString AssetName = FString::Printf(TEXT("SK_Anbi03_Anbi_Attack_Normal_0%d_End"), Index + 1);
		RecoveryAnimations.Add(TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(
			FString::Printf(TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/%s.%s"), *AssetName, *AssetName))));
	}
}

void UZCComboComponent::BeginPlay()
{
	Super::BeginPlay();

	// 提前缓存，避免第一次攻击时再找组件
	GetCombatComponent();

	// 没配动画时给一次明确提示：连招照常能打，只是没有动作
	if (ComboMontage.IsNull() && SegmentMontages.Num() == 0)
	{
		UE_LOG(LogZCCombat, Warning,
			TEXT("[连招动画] 未配置蒙太奇：请给 ComboMontage（单蒙太奇+Section）或 SegmentMontages（每段一个）赋值，连招逻辑不受影响"));
	}
}

TArray<FZCComboSegment> UZCComboComponent::ResolveSegments() const
{
	// 优先用数据资产（编辑器里可改），没有资产再用内置四段，保证逻辑随时能跑
	if (UZCComboDataAsset* Asset = ComboData.LoadSynchronous())
	{
		if (Asset->Segments.Num() > 0)
		{
			UE_LOG(LogZCCombat, Verbose, TEXT("[连招] 段配置来自数据资产 %s（%d 段）"),
				*Asset->GetName(), Asset->Segments.Num());
			return Asset->Segments;
		}

		// 资产存在但段没配：不静默变成"打不出招"，告警一次
		UE_LOG(LogZCCombat, Warning,
			TEXT("[连招] 数据资产 %s 的 Segments 为空，已回退到内置四段"), *Asset->GetName());
	}
	else
	{
		UE_LOG(LogZCCombat, Verbose, TEXT("[连招] 未找到数据资产 %s，使用内置四段"), *ComboData.ToString());
	}

	return UZCComboDataAsset::MakeDefaultCombo();
}

float UZCComboComponent::GetCurrentDazeMultiplier() const
{
	const FZCComboSegment* Segment = Runtime.GetCurrentSegment();
	return Segment ? FMath::Max(Segment->DazeMultiplier, 0.0f) : 1.0f;
}

bool UZCComboComponent::IsCurrentSegmentHeavy() const
{
	// 闪避反击整轮按重击处理（参考 ZZZ：闪避反击具重击效果）
	if (bCurrentComboIsDodgeCounter)
	{
		return true;
	}

	const FZCComboSegment* Segment = Runtime.GetCurrentSegment();
	if (!Segment)
	{
		return false;
	}

	if (Segment->bHeavyAttack)
	{
		return true;
	}

	// 尾刀默认重击：兼容旧 DA_Combo_Anbi 资产里没有序列化 bHeavyAttack 字段的情况
	const int32 SegmentIndex = Runtime.GetCurrentSegmentIndex();
	return SegmentIndex != INDEX_NONE && SegmentIndex == Runtime.GetSegmentCount() - 1;
}

void UZCComboComponent::MarkCurrentComboAsDodgeCounter()
{
	bCurrentComboIsDodgeCounter = true;
}

UZCCombatComponent* UZCComboComponent::GetCombatComponent()
{
	if (!CachedCombatComponent)
	{
		CachedCombatComponent = GetOwner() ? GetOwner()->FindComponentByClass<UZCCombatComponent>() : nullptr;
	}
	return CachedCombatComponent;
}

bool UZCComboComponent::StartCombo()
{
	// 收招期间重新起手：先停掉收招动画（同一 Slot，避免两层叠加）
	if (bInRecovery)
	{
		StopRecovery(true);
	}

	if (Runtime.IsActive())
	{
		// 已在连招中：起手请求应当走 RequestNextAttack，这里直接拒绝，避免重置进度
		return false;
	}

	// 新一轮连招：清掉上一轮"闪避反击"重击标记
	bCurrentComboIsDodgeCounter = false;

	const TArray<FZCComboSegment> Segments = ResolveSegments();
	if (!Runtime.Start(Segments, ChainMode))
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连招] 段配置为空，无法起手"));
		return false;
	}

	SetComponentTickEnabled(true);

	// 先起动画再广播，监听方在回调里查询时动画已经在播
	PlaySegmentAnimation(Runtime.GetCurrentSegmentIndex());
	OnSegmentStarted.Broadcast(Runtime.GetCurrentSegmentIndex());

	if (bLogComboState)
	{
		UE_LOG(LogZCCombat, Log, TEXT("[连招] 起手，第 %d 段（共 %d 段）"),
			Runtime.GetCurrentSegmentIndex() + 1, Runtime.GetSegmentCount());
	}

	return true;
}

bool UZCComboComponent::RequestNextAttack()
{
	if (!Runtime.IsActive())
	{
		return false;
	}

	const bool bAccepted = Runtime.NotifyAttackInput();
	if (!bAccepted)
	{
		return false;
	}

	if (bLogComboState)
	{
		UE_LOG(LogZCCombat, Verbose, TEXT("[连招] 收到攻击输入（当前第 %d 段，窗口%s，已缓存%s）"),
			Runtime.GetCurrentSegmentIndex() + 1,
			Runtime.IsWindowOpen() ? TEXT("已开") : TEXT("未开"),
			Runtime.HasBufferedInput() ? TEXT("是") : TEXT("否"));
	}

	return true;
}

void UZCComboComponent::CancelCombo()
{
	// 收招期间被打断（受击/闪避/切人）：收招也一并停掉
	if (bInRecovery)
	{
		StopRecovery(true);
	}

	if (!Runtime.IsActive())
	{
		return;
	}

	UE_LOG(LogZCCombat, Log, TEXT("[连招] 被取消（第 %d 段）"), Runtime.GetCurrentSegmentIndex() + 1);
	FinishCombo(true);
}

void UZCComboComponent::FinishCombo(bool bBroadcast)
{
	// 先停战斗判定与动画，避免收招后还在判定或继续播蒙太奇
	if (UZCCombatComponent* CombatComponent = GetCombatComponent())
	{
		CombatComponent->EndMeleeTrace();
	}
	StopComboAnimation();

	Runtime.Stop();
	SetComponentTickEnabled(false);
	bCurrentComboIsDodgeCounter = false;

	if (bBroadcast)
	{
		// 先停状态再广播：监听方在回调里查询时看到的已经是"结束"状态，避免重入问题
		OnComboEnded.Broadcast();
	}
}

void UZCComboComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!Runtime.IsActive())
	{
		if (bInRecovery)
		{
			TickRecovery(DeltaTime);
		}
		else
		{
			SetComponentTickEnabled(false);
		}
		return;
	}

	// 段索引在 Tick 前记下：连招自然结束那一帧 Runtime.Tick 会 Stop() 并清空 CurrentIndex
	const int32 SegmentBeforeTick = Runtime.GetCurrentSegmentIndex();

	// 段总数先存下来：连招结束后 Runtime 会被清空，日志里仍要用到
	const int32 SegmentCount = Runtime.GetSegmentCount();
	const FZCComboTickEvents Events = Runtime.Tick(DeltaTime);

	UZCCombatComponent* CombatComponent = GetCombatComponent();

	// 1) 判定窗口打开：开启逐帧扫掠（真正的伤害在随后每一帧的 TickMeleeTrace 里结算）
	if (Events.bHitTriggered)
	{
		const int32 SegmentIndex = Events.HitSegmentIndex;
		OnSegmentHit.Broadcast(SegmentIndex, Events.HitDamageMultiplier);

		if (CombatComponent)
		{
			// 重击标记：尾刀/显式标记/闪避反击命中失衡敌人时由 CombatComponent 转入连携判定
			const bool bHeavy = IsCurrentSegmentHeavy();

			if (Runtime.IsTraceWindowOpen())
			{
				CombatComponent->BeginMeleeTrace(Events.HitDamageMultiplier, GetCurrentDazeMultiplier(), bHeavy);

				if (bLogComboState)
				{
					UE_LOG(LogZCCombat, Log, TEXT("[连招] 第 %d 段判定窗口打开（倍率 %.2f，重击=%d），开始逐帧扫掠"),
						SegmentIndex + 1, Events.HitDamageMultiplier, bHeavy ? 1 : 0);
				}
			}
			else
			{
				// 帧卡顿把整个判定窗口跳过（例如加载抖动一帧 60ms+）：
				// 退化成单次扫掠，宁可判定粗一点，也不能整段丢失伤害
				const int32 FallbackHits = CombatComponent->PerformMeleeAttack(Events.HitDamageMultiplier, GetCurrentDazeMultiplier(), bHeavy);

				UE_LOG(LogZCCombat, Warning,
					TEXT("[连招] 第 %d 段判定窗口被跳帧跳过（本帧 %.1f ms），退化为单次扫掠，命中 %d 个目标"),
					SegmentIndex + 1, DeltaTime * 1000.0f, FallbackHits);
			}
		}
		else
		{
			UE_LOG(LogZCCombat, Warning, TEXT("[连招] 角色上没有 CombatComponent，第 %d 段判定被跳过"), SegmentIndex + 1);
		}
	}

	// 2) 判定窗口内：每帧推进武器轨迹，命中的目标即时结算
	if (CombatComponent)
	{
		if (Runtime.IsTraceWindowOpen())
		{
			// 窗口在但尚未开启记录（例如上一帧刚好换段）：补一次开启
			if (!CombatComponent->IsMeleeTraceActive())
			{
				CombatComponent->BeginMeleeTrace(GetCurrentDamageMultiplier(), GetCurrentDazeMultiplier(), IsCurrentSegmentHeavy());
			}

			const int32 HitCount = CombatComponent->TickMeleeTrace(DeltaTime);
			if (HitCount > 0 && bLogComboState)
			{
				UE_LOG(LogZCCombat, Log, TEXT("[连招] 第 %d 段本帧命中 %d 个目标"),
					Runtime.GetCurrentSegmentIndex() + 1, HitCount);
			}
		}
		else if (CombatComponent->IsMeleeTraceActive())
		{
			CombatComponent->EndMeleeTrace();
		}
	}

	// 2) 进入新的一段：换动画，再广播
	if (Events.bSegmentStarted)
	{
		PlaySegmentAnimation(Events.StartedSegmentIndex);
		OnSegmentStarted.Broadcast(Events.StartedSegmentIndex);

		if (bLogComboState)
		{
			UE_LOG(LogZCCombat, Log, TEXT("[连招] 衔接至第 %d 段（共 %d 段）"),
				Events.StartedSegmentIndex + 1, SegmentCount);
		}
	}

	// 3) 连招结束（这里不再调用 FinishCombo 的广播分支，避免重复广播）
	if (Events.bComboEnded)
	{
		FinishCombo(true);

		if (bLogComboState)
		{
			UE_LOG(LogZCCombat, Log, TEXT("[连招] 结束"));
		}

		// 连招自然结束（无后续输入）：进入该段收招动画；有移动输入或新攻击会立刻打断
		PlayRecoveryAnimation(SegmentBeforeTick);
	}
}

float UZCComboComponent::GetCurrentDamageMultiplier() const
{
	const FZCComboSegment* Segment = Runtime.GetCurrentSegment();
	return Segment ? Segment->DamageMultiplier : 1.0f;
}

// ---------------------------------------------------------------------------
// 动画衔接
//
// 设计取舍：连招时序归状态机（前摇/窗口/收招由数据决定），动画只负责"看起来对"。
// 因此这里做两件事：
//   1. 段开始时播对应动画
//   2. 需要时按段时长缩放播放速率，让蒙太奇长度贴合逻辑时长
// 反过来（让动画 Notify 驱动判定）需要每段蒙太奇都配窗口 Notify，
// 阶段二后半段接动画之后再考虑，届时只需把 AttackWindow Notify 转成调用
// CombatComponent->PerformMeleeAttack，状态机不用改。
// ---------------------------------------------------------------------------

UAnimInstance* UZCComboComponent::GetOwnerAnimInstance() const
{
	const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter)
	{
		return nullptr;
	}

	const USkeletalMeshComponent* MeshComponent = OwnerCharacter->GetMesh();
	return MeshComponent ? MeshComponent->GetAnimInstance() : nullptr;
}

UAnimMontage* UZCComboComponent::ResolveSegmentMontage(int32 SegmentIndex, FName& OutSectionName) const
{
	OutSectionName = NAME_None;

	// 方案 B：每段独立蒙太奇优先
	if (SegmentMontages.IsValidIndex(SegmentIndex) && !SegmentMontages[SegmentIndex].IsNull())
	{
		return SegmentMontages[SegmentIndex].LoadSynchronous();
	}

	// 方案 A：单蒙太奇 + Section 名
	UAnimMontage* Montage = ComboMontage.IsNull() ? nullptr : ComboMontage.LoadSynchronous();
	if (!Montage)
	{
		return nullptr;
	}

	if (SegmentSectionNames.IsValidIndex(SegmentIndex) && SegmentSectionNames[SegmentIndex] != NAME_None)
	{
		// 显式配置的段名优先
		OutSectionName = SegmentSectionNames[SegmentIndex];
	}
	if (Montage->GetNumSections() > 1)
	{
		// 未显式配置时按 Section 顺序自动对应：
		// 只要在蒙太奇里按"第 1 段 → 最后一段"的顺序排好 Section，不用填任何名字
		const int32 SectionCount = Montage->GetNumSections();
		const int32 SectionIndex = FMath::Min(SegmentIndex, SectionCount - 1);

		// 段数多于 Section 数时复用最后一个 Section，并告警提示补齐资产；
		// 这比"退回整段播放"更接近预期（至少不会从第 1 段动作重新播一遍）
		if (SegmentIndex >= SectionCount)
		{
			UE_LOG(LogZCCombat, Warning,
				TEXT("[连招动画] 第 %d 段没有对应 Section（蒙太奇只有 %d 个），复用最后一个 Section"),
				SegmentIndex + 1, SectionCount);
		}

		OutSectionName = Montage->GetSectionName(SectionIndex);
	}

	return Montage;
}

void UZCComboComponent::PlaySegmentAnimation(int32 SegmentIndex)
{
	UAnimInstance* AnimInstance = GetOwnerAnimInstance();
	if (!AnimInstance)
	{
		// 没有骨骼网格或没挂 AnimBP 时不报错：纯逻辑仍然可以跑
		return;
	}

	FName SectionName = NAME_None;
	UAnimMontage* Montage = ResolveSegmentMontage(SegmentIndex, SectionName);
	if (!Montage)
	{
		// 提到 Warning：配错了必须能立刻看到，否则只会表现为"逻辑在跑、画面不动"
		UE_LOG(LogZCCombat, Warning,
			TEXT("[连招动画] 第 %d 段找不到蒙太奇，请检查 ComboMontage / SegmentMontages 的资产路径"),
			SegmentIndex + 1);
		return;
	}

	// 已经在播旧动画时先停掉，避免两层蒙太奇在同槽位叠加
	if (PlayingMontage && AnimInstance->Montage_IsPlaying(PlayingMontage))
	{
		AnimInstance->Montage_Stop(0.08f, PlayingMontage);
	}

	// 蒙太奇长度：有 Section 就用该 Section 的长度，没有就用整段长度
	const int32 SectionIndex = (SectionName != NAME_None) ? Montage->GetSectionIndex(SectionName) : INDEX_NONE;
	const float AnimationLength = (SectionIndex != INDEX_NONE)
		? Montage->GetSectionLength(SectionIndex)
		: Montage->GetPlayLength();

	const FZCComboSegment* CurrentSegment = Runtime.GetCurrentSegment();
	float PlayRatio = CurrentSegment ? FMath::Clamp(CurrentSegment->PlayRatio, 0.1f, 1.0f) : 1.0f;

	// 该段有收招动画时：攻击动画播完整段（忽略 PlayRatio 截断），收招由 _End 动画接上，
	// 否则在 0.65 处切到收招第一帧会有明显姿态跳变
	const bool bHasRecovery = RecoveryAnimations.IsValidIndex(SegmentIndex) && !RecoveryAnimations[SegmentIndex].IsNull();
	if (bHasRecovery && bPlayFullAttackBeforeRecovery)
	{
		PlayRatio = 1.0f;
	}

	float PlayRate = 1.0f;
	if (bDeriveSegmentDurationFromAnimation && AnimationLength > KINDA_SMALL_NUMBER)
	{
		// A 方案：段时长 = 动画长度 × 播放比例。
		// 动画保持原速；到点直接切下一段，等于砍掉这一段尾部的多余收招。
		Runtime.SetCurrentSegmentDuration(AnimationLength * PlayRatio);
	}
	else
	{
		// 反向做法：段时长以数据兜底值为准，用变速让动画刚好在该段结束时播完
		const bool bUsingSegmentMontage =
			SegmentMontages.IsValidIndex(SegmentIndex) && !SegmentMontages[SegmentIndex].IsNull();
		const float BaseDuration = Runtime.GetCurrentSegmentDuration();

		if (bUsingSegmentMontage && bSyncMontageRateToSegment
			&& Montage->GetPlayLength() > KINDA_SMALL_NUMBER && BaseDuration > KINDA_SMALL_NUMBER)
		{
			PlayRate = Montage->GetPlayLength() / BaseDuration;
		}
	}

	AnimInstance->Montage_Play(Montage, PlayRate);

	// Section 不存在时保持整段播放，避免因名字写错导致完全不播
	if (SectionName != NAME_None && Montage->GetSectionIndex(SectionName) != INDEX_NONE)
	{
		AnimInstance->Montage_JumpToSection(SectionName, Montage);
	}
	else if (SectionName != NAME_None)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连招动画] 蒙太奇 %s 找不到 Section「%s」，改为整段播放"),
			*Montage->GetName(), *SectionName.ToString());
	}

	PlayingMontage = Montage;

	// 没有 Slot 节点的动画图不会显示任何蒙太奇，
	// 所以这里把"实际播放到的 Slot 名"和 AnimInstance 类型一起打出来，便于对照 ABP
	const FName MontageSlotName = Montage->SlotAnimTracks.Num() > 0
		? Montage->SlotAnimTracks[0].SlotName
		: NAME_None;

	UE_LOG(LogZCCombat, Log,
		TEXT("[连招动画] 第 %d 段：%s  Section=%s  Slot=%s  AnimInstance=%s  实际在播=%s  速率=%.2f  动画长度=%.2fs  播放比例=%.2f  段时长=%.2fs  命中时刻=%.2fs"),
		SegmentIndex + 1,
		*Montage->GetName(),
		SectionName == NAME_None ? TEXT("整段") : *SectionName.ToString(),
		MontageSlotName == NAME_None ? TEXT("无") : *MontageSlotName.ToString(),
		*AnimInstance->GetClass()->GetName(),
		AnimInstance->Montage_IsPlaying(Montage) ? TEXT("是") : TEXT("否"),
		PlayRate,
		AnimationLength,
		PlayRatio,
		Runtime.GetCurrentSegmentDuration(),
		CurrentSegment ? CurrentSegment->HitRatio * Runtime.GetCurrentSegmentDuration() : 0.0f);
}

void UZCComboComponent::StopComboAnimation()
{
	if (!PlayingMontage)
	{
		return;
	}

	if (UAnimInstance* AnimInstance = GetOwnerAnimInstance())
	{
		if (AnimInstance->Montage_IsPlaying(PlayingMontage))
		{
			AnimInstance->Montage_Stop(MontageBlendOutTime, PlayingMontage);
		}
	}

	PlayingMontage = nullptr;
}

// ---------------------------------------------------------------------------
// 收招动画
// ---------------------------------------------------------------------------

void UZCComboComponent::PlayRecoveryAnimation(int32 SegmentIndex)
{
	if (!RecoveryAnimations.IsValidIndex(SegmentIndex) || RecoveryAnimations[SegmentIndex].IsNull())
	{
		// 该段没配收招：保持原行为，直接回 Idle
		return;
	}

	UAnimSequenceBase* Sequence = RecoveryAnimations[SegmentIndex].LoadSynchronous();
	if (!Sequence)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[连招] 第 %d 段收招动画加载失败：%s"),
			SegmentIndex + 1, *RecoveryAnimations[SegmentIndex].ToString());
		return;
	}

	UAnimInstance* AnimInstance = GetOwnerAnimInstance();
	if (!AnimInstance)
	{
		return;
	}

	const float Length = Sequence->GetPlayLength();
	if (Length <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	// Slot 动态蒙太奇：播一次收招序列，播完自动混出，回到状态机的 Idle
	RecoveryMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
		Sequence, TEXT("DefaultSlot"), RecoveryBlendInTime, RecoveryBlendOutTime, 1.0f, 1);

	bInRecovery = true;
	RecoveryTimer = Length;
	RecoveryDuration = Length;
	RecoverySegmentIndex = SegmentIndex;
	SetComponentTickEnabled(true);

	UE_LOG(LogZCCombat, Log, TEXT("[连招] 收招：第 %d 段 -> %s (%.2fs)"),
		SegmentIndex + 1, *Sequence->GetName(), Length);
}

void UZCComboComponent::TickRecovery(float DeltaSeconds)
{
	// 中途出现移动输入：立刻取消收招，身体交还给移动（WalkStart 等由动画实例驱动）
	if (const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
	{
		if (!OwnerCharacter->GetLastMovementInputVector().IsNearlyZero(0.01f))
		{
			UE_LOG(LogZCCombat, Log, TEXT("[连招] 收招被移动输入取消（第 %d 段）"), RecoverySegmentIndex + 1);
			StopRecovery(true);
			return;
		}
	}

	RecoveryTimer -= DeltaSeconds;
	if (RecoveryTimer <= 0.0f)
	{
		UE_LOG(LogZCCombat, Log, TEXT("[连招] 收招结束（第 %d 段，%.2fs）"), RecoverySegmentIndex + 1, RecoveryDuration);
		StopRecovery(true);
	}
}

void UZCComboComponent::StopRecovery(bool bStopAnimation)
{
	if (!bInRecovery)
	{
		return;
	}

	bInRecovery = false;
	RecoveryTimer = 0.0f;

	if (bStopAnimation)
	{
		if (UAnimInstance* AnimInstance = GetOwnerAnimInstance())
		{
			if (UAnimMontage* Montage = RecoveryMontage)
			{
				if (AnimInstance->Montage_IsPlaying(Montage))
				{
					AnimInstance->Montage_Stop(RecoveryBlendOutTime, Montage);
				}
			}
		}
	}

	RecoveryMontage = nullptr;
	RecoverySegmentIndex = INDEX_NONE;
	RecoveryDuration = 0.0f;
}
