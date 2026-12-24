// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GA_Anbi_NormalAttack.h"
#include "GA_Anbi_L3_Perfect.generated.h"

class UAnimMontage;

/**
 * GA_Anbi_L3_Perfect：Anbi 普攻 L3 完美变招阶段（单段 GA，默认播放普攻 L3 蒙太奇 AMT_NormalAttack_End_3）。
 *
 * 由 GA_Anbi_NormalAttack 推进到第 3 段时接管（角色已授予本技能时生效）。
 * 行为：
 *   1. 攻击序列最后 PerfectInputWindow 秒（默认 0.5s，编辑器/数据资产可调）内按攻击键：
 *        · 不触发正常普攻 L4，而是切换到 GA_Anbi_L4_Perfect（以 ComboTransitionBlendTime 交叉混合）
 *        · 未到衔接时刻则先缓存完美输入，到衔接时刻（攻击片段末尾 − 混合时长）再切换
 *   2. 较早在普通输入缓存窗口（BufferWindowStart/EndRatio）内按攻击键（不在最后 0.5s）：
 *        · 正常衔接普攻 L4（切回 GA_Anbi_NormalAttack 并从索引 3 的 L4 段开始）
 *   3. 收招序列中按攻击键：按普攻连段规则切回第 1 段（GA_Anbi_NormalAttack L1）
 *   4. 没有输入：攻击片段播完进入收招（移动输入可忽略/取消收招），整段播完结束
 *
 * 动画/时序参数与普攻连段一致：攻击片段起止时间、输入缓存窗口比例、攻击序列播放倍率、衔接/取消混合时长，
 * 配置来源为 UZCCharacterDataAsset::NormalAttack::PerfectSegments[0] 与 PerfectInputWindow。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_L3_Perfect : public UGA_Anbi_NormalAttack
{
	GENERATED_BODY()

public:
	UGA_Anbi_L3_Perfect();

	/** 应用角色数据资产的完美变招配置（PerfectSegments[0] + PerfectInputWindow + 混合时长） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/** 攻击键输入：优先判定完美输入窗口（最后 PerfectInputWindow 秒），其余走普通缓存窗口 */
	virtual bool NotifyAttackInput() override;

	/** L3 阶段恒为 true（本 GA 承载普攻 L3）：L3 缓存窗口内右键请求 L4 变招技能在此生效 */
	virtual bool IsL3AttackStage() const override { return true; }

	/** 完美输入窗口（秒）：攻击序列最后该时长内按攻击键 → 触发 GA_Anbi_L4_Perfect 而非正常普攻 L4（默认 0.5s） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Perfect", meta = (ClampMin = "0.0"))
	float PerfectInputWindow = 0.5f;

	/**
	 * 纯逻辑：位置（秒，蒙太奇时间）是否落在攻击序列最后 InPerfectInputWindow 秒的完美输入窗口内（闭区间）。
	 * 窗口起点 = max(攻击片段起始, 攻击片段终止 − 窗口时长)；窗口时长 <= 0 时不触发；
	 * 攻击片段比窗口还短时整段都视为完美窗口。
	 */
	static bool IsInPerfectInputWindow(float Position, float AttackPhaseStartTime, float AttackPhaseEndTime, float InPerfectInputWindow);

protected:
	virtual bool BeginSegment(int32 SegmentIndex) override;
	virtual void AdvanceToNextSegment() override;
	virtual void RestartFromFirstSegment(float CurrentPosition) override;

private:
	/** 已缓存的下一步攻击输入是否来自完美输入窗口（到达衔接时刻据此选择 L4_Perfect） */
	bool bBufferedPerfectInput = false;
};
