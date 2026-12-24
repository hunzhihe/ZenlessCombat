// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "GA_Anbi_L3_Perfect.h"

#include "Animation/AnimMontage.h"
#include "GA_Anbi_L4_Perfect.h"
#include "GA_Anbi_L4_Skill.h"
#include "ZCCharacterDataAsset.h"
#include "ZCLogChannels.h"

UGA_Anbi_L3_Perfect::UGA_Anbi_L3_Perfect()
{
	// 默认单段配置：复用普攻 L3 蒙太奇 AMT_NormalAttack_End_3（参数同普攻连段段配置）
	FZCPerfectAttackSegmentData DefaultSegment;
	DefaultSegment.PerfectAttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/zzz/Character/Anbi/Animations/AMT_NormalAttack_End_3.AMT_NormalAttack_End_3")));
	DefaultSegment.AttackStartTime = 0.0f;
	DefaultSegment.AttackEndTime = 0.0f;
	DefaultSegment.BufferWindowStartRatio = 0.0f;
	DefaultSegment.BufferWindowEndRatio = 1.0f;
	DefaultSegment.AttackPhasePlayRate = 1.2f;
	ApplyPerfectSegmentConfig(DefaultSegment);

	PerfectInputWindow = 0.5f;
}

void UGA_Anbi_L3_Perfect::ApplyCharacterData(const UZCCharacterDataAsset& Data)
{
	ComboTransitionBlendTime = FMath::Max(Data.NormalAttack.ComboTransitionBlendTime, 0.0f);
	CancelBlendOutTime = FMath::Max(Data.NormalAttack.CancelBlendOutTime, 0.0f);
	PerfectInputWindow = FMath::Max(Data.NormalAttack.PerfectInputWindow, 0.0f);

	// 完美变招链第 1 段 = L3_Perfect；配置缺失时保留类默认值
	if (Data.NormalAttack.PerfectSegments.IsValidIndex(0))
	{
		ApplyPerfectSegmentConfig(Data.NormalAttack.PerfectSegments[0]);
	}
}

bool UGA_Anbi_L3_Perfect::IsInPerfectInputWindow(float Position, float AttackPhaseStartTime, float AttackPhaseEndTime, float InPerfectInputWindow)
{
	const float Window = FMath::Max(InPerfectInputWindow, 0.0f);
	if (Window <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	const float Start = FMath::Max(AttackPhaseStartTime, 0.0f);
	const float End = FMath::Max(AttackPhaseEndTime, Start);

	// 攻击序列最后 Window 秒（若攻击片段短于窗口则整段都是完美窗口），闭区间（带浮点容差，避免 1.2f-0.5f 类边界误差）
	const float WindowStart = FMath::Max(Start, End - Window);
	return Position >= WindowStart - KINDA_SMALL_NUMBER && Position <= End + KINDA_SMALL_NUMBER;
}

bool UGA_Anbi_L3_Perfect::NotifyAttackInput()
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

	const float Position = GetCurrentMontagePosition();

	// 收招序列中按攻击键：按普攻连段规则切回第 1 段（由 GA_Anbi_NormalAttack 从 L1 重新开始）
	if (IsInRecoveryPhase(Position, ActiveAttackPhaseEndTime, bRecoveryPhase))
	{
		RestartFromFirstSegment(Position);
		return true;
	}

	// 完美输入窗口：普攻 L3 攻击序列最后 PerfectInputWindow 秒内按攻击键
	// → 不触发正常普攻 L4，改为 GA_Anbi_L4_Perfect（未到衔接点则先缓存，到点再切）
	if (IsInPerfectInputWindow(Position, ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime, PerfectInputWindow))
	{
		bBufferedAttackInput = true;
		bBufferedPerfectInput = true;

		const float WindowStart = FMath::Max(ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime - FMath::Max(PerfectInputWindow, 0.0f));
		UE_LOG(LogZCCombat, Log,
			TEXT("[Anbi完美变招] %s 第 %d 段 完美窗口内按下攻击键（位置 %.2fs，完美窗口 %.2fs~%.2fs，衔接点 %.2fs）：%s"),
			*GetName(), CurrentSegmentIndex + 1, Position, WindowStart, ActiveAttackPhaseEndTime, TransitionTime,
			Position >= TransitionTime
				? TEXT("立即切换到 GA_Anbi_L4_Perfect（不触发正常 L4）")
				: TEXT("缓存完美输入，衔接点切换到 GA_Anbi_L4_Perfect（不触发正常 L4）"));

		if (Position >= TransitionTime)
		{
			AdvanceToNextSegment();
			return true;
		}
		RefreshPlayRate();
		return true;
	}

	// 非完美窗口：走普通 L3 输入缓存窗口（过早/过晚忽略），命中后衔接正常 L4
	const FZCComboBufferTiming Timing = ComputeBufferTiming(
		ActiveAttackPhaseDuration, Segment->BufferWindowStartRatio, Segment->BufferWindowEndRatio,
		ComboTransitionBlendTime, ActiveAttackPhaseStartTime);
	if (!IsPositionInBufferWindow(Position, Timing))
	{
		UE_LOG(LogZCCombat, Log,
			TEXT("[Anbi完美变招] %s 第 %d 段 忽略攻击输入：位置 %.2fs 不在缓存窗口 [%.2fs, %.2fs]，也不在完美窗口（%s）"),
			*GetName(), CurrentSegmentIndex + 1, Position, Timing.BufferStartTime, Timing.BufferEndTime,
			Position < Timing.BufferStartTime ? TEXT("过早") : TEXT("过晚/已进入收招"));
		return false;
	}

	bBufferedAttackInput = true;
	bBufferedPerfectInput = false;
	UE_LOG(LogZCCombat, Log,
		TEXT("[Anbi完美变招] %s 第 %d 段 缓存普通攻击输入（位置 %.2fs，缓存窗口 %.2fs~%.2fs，衔接点 %.2fs）"),
		*GetName(), CurrentSegmentIndex + 1, Position, Timing.BufferStartTime, Timing.BufferEndTime, Timing.TransitionTime);

	if (Position >= Timing.TransitionTime)
	{
		AdvanceToNextSegment();
		return true;
	}
	RefreshPlayRate();
	return true;
}

bool UGA_Anbi_L3_Perfect::BeginSegment(int32 SegmentIndex)
{
	if (!Super::BeginSegment(SegmentIndex))
	{
		return false;
	}

	bBufferedPerfectInput = false;
	return true;
}

void UGA_Anbi_L3_Perfect::AdvanceToNextSegment()
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// L3 缓存窗口内按过右键：优先切到 GA_Anbi_L4_Skill（L3 攻击序列播完按能量播放 3toNormalSkill / 3toPerfectSkill；
	// 优先于缓存左键的完美/正常 L4）
	if (bPendingL4SkillRequest)
	{
		UE_LOG(LogZCCombat, Log,
			TEXT("[L4技能] %s 第 %d 段 攻击序列播完（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：L3 右键请求生效 → 切换到 GA_Anbi_L4_Skill（%.2fs 混合，按当前能量选择 3toNormalSkill / 3toPerfectSkill）"),
			*GetName(), CurrentSegmentIndex + 1, GetCurrentMontagePosition(), ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime, ComboTransitionBlendTime);
		bIsAdvancing = true;
		HandOffToAbility(UGA_Anbi_L4_Skill::StaticClass(), 0);
		return;
	}

	if (bBufferedPerfectInput)
	{
		// 完美输入：不触发正常普攻 L4，切到 GA_Anbi_L4_Perfect
		UE_LOG(LogZCCombat, Log,
			TEXT("[Anbi完美变招] %s 第 %d 段 → GA_Anbi_L4_Perfect：完美输入触发，不触发正常普攻 L4（以 %.2fs 混合切换）"),
			*GetName(), CurrentSegmentIndex + 1, ComboTransitionBlendTime);
		bIsAdvancing = true;
		HandOffToAbility(UGA_Anbi_L4_Perfect::StaticClass(), 0);
		return;
	}

	// 普通输入（窗口内但早于完美窗口）：正常衔接普攻 L4（GA_Anbi_NormalAttack 索引 3 的 L4 段）
	UE_LOG(LogZCCombat, Log,
		TEXT("[Anbi完美变招] %s 第 %d 段 → 正常普攻 L4：普通输入衔接（以 %.2fs 混合切回 GA_Anbi_NormalAttack 第 4 段）"),
		*GetName(), CurrentSegmentIndex + 1, ComboTransitionBlendTime);
	bIsAdvancing = true;
	HandOffToAbility(UGA_Anbi_NormalAttack::StaticClass(), 3);
}

void UGA_Anbi_L3_Perfect::RestartFromFirstSegment(float CurrentPosition)
{
	if (!IsActive() || bIsAdvancing)
	{
		return;
	}

	// 收招期间按攻击键：按普攻连段规则切回第 1 段重新开始（由 GA_Anbi_NormalAttack 从 L1 起手）
	UE_LOG(LogZCCombat, Log,
		TEXT("[Anbi完美变招] %s 第 %d 段 收招序列中按下攻击键（位置 %.2fs / 攻击片段 %.2fs~%.2fs）：忽略剩余收招，切回普攻第 1 段"),
		*GetName(), CurrentSegmentIndex + 1, CurrentPosition, ActiveAttackPhaseStartTime, ActiveAttackPhaseEndTime);
	bIsAdvancing = true;
	HandOffToAbility(UGA_Anbi_NormalAttack::StaticClass(), 0);
}
