// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GA_Anbi_NormalAttack.h"
#include "GA_Anbi_L4_Perfect.generated.h"

class UAnimMontage;

/**
 * GA_Anbi_L4_Perfect：Anbi 完美普攻变招 L4（单段 GA，默认播放 AMT_NormalAttack_End_Perfect_4）。
 *
 * 由 GA_Anbi_L3_Perfect 在完美输入窗口内收到攻击键后切换进入。
 * 参数与普攻连段一致（单段）：攻击片段起止时间、输入缓存窗口比例、攻击序列播放倍率、衔接/取消混合时长，
 * 配置来源为 UZCCharacterDataAsset::NormalAttack::PerfectSegments[1]；蒙太奇内部含「攻击序列 + 收招序列」。
 * 行为：
 *   1. 正常播放 AMT_NormalAttack_End_Perfect_4：攻击片段内按缓存窗口缓存输入 → 衔接点跳过收招（混合切换）
 *   2. 缓存窗口/收招序列内再按攻击键：接回正常普攻第 1 段（GA_Anbi_NormalAttack L1）
 *   3. 无输入：攻击片段播完后进入收招，整段播完结束；移动输入可忽略/取消收招；受击/闪避/弹刀等可取消
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_L4_Perfect : public UGA_Anbi_NormalAttack
{
	GENERATED_BODY()

public:
	UGA_Anbi_L4_Perfect();

	/** 应用角色数据资产的完美变招配置（PerfectSegments[1] + 混合时长） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

protected:
	virtual void AdvanceToNextSegment() override;
	virtual void RestartFromFirstSegment(float CurrentPosition) override;
};
