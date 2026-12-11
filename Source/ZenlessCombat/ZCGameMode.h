// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ZCGameMode.generated.h"

/**
 * 阶段一 GameMode。
 *
 * 只做两件事：
 *   1. 指定默认 Pawn 为 ZCPlayerCharacter（带 GAS、相机、Enhanced Input）
 *   2. 在关卡里自动生成一个可被攻击的测试目标，便于立刻验证
 *      "攻击 → 命中 → 扣血"整条链路，不必先手动摆关卡
 *
 * 阶段六会把这里换成正式的关卡流程（战斗开始/结束、刷怪、Boss 触发）。
 */
UCLASS()
class ZENLESSCOMBAT_API AZCGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AZCGameMode();

	virtual void StartPlay() override;

protected:
	/** 生成一个测试用敌人（仅用于阶段一联调） */
	void SpawnDebugTarget();

	/** 是否在关卡开始时自动生成测试目标 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Debug")
	bool bSpawnDebugTarget = true;

	/** 测试目标类型，默认是 ZC_AI 的敌人基类 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Debug")
	TSubclassOf<AActor> DebugTargetClass;

	/** 测试目标出现在玩家前方的距离 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Debug", meta = (ClampMin = "50.0"))
	float DebugTargetDistance = 350.0f;

	/** 已生成的测试目标，避免重复生成 */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> SpawnedDebugTarget;
};
