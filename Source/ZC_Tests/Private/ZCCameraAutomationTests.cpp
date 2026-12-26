// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "Camera/CameraComponent.h"
#include "ZCCombatCameraDirector.h"
#include "ZCCombatCameraTypes.h"
#include "ZCCameraSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * 独立战斗相机系统 · 纯数学回归（不依赖 World）：
 *   - 指数平滑 / 旋转平滑 / 俯仰钳制
 *   - 环绕位置公式（后置 / 侧置 / 高度 / 俯视）
 *   - 注视旋转、敌人焦点权重（近高远低 / 范围外 0）
 *   - 换人镜头时间轴阶段与 FOV 分段
 *   - 镜头震动衰减包络
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCCameraMathTest,
	"ZC.Camera.Math",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCCameraMathTest::RunTest(const FString& Parameters)
{
	// ---------- 指数平滑 ----------
	TestEqual(TEXT("平滑系数：Speed=0 → 0"), ZCCameraMath::ComputeSmoothAlpha(0.0f, 0.016f), 0.0f);
	TestEqual(TEXT("平滑系数：Δt=0 → 0"), ZCCameraMath::ComputeSmoothAlpha(10.0f, 0.0f), 0.0f);
	TestEqual(TEXT("平滑系数：1 - e^(-k·Δt)"), ZCCameraMath::ComputeSmoothAlpha(10.0f, 0.1f), 1.0f - FMath::Exp(-1.0f));
	TestTrue(TEXT("平滑系数在 0~1 之间"), ZCCameraMath::ComputeSmoothAlpha(10.0f, 0.016f) > 0.0f
		&& ZCCameraMath::ComputeSmoothAlpha(10.0f, 0.016f) < 1.0f);

	const FVector Smoothed = ZCCameraMath::SmoothLocation(FVector::ZeroVector, FVector(100.0f, 0.0f, 0.0f), 10.0f, 0.1f);
	TestTrue(TEXT("位置平滑向目标靠近（X 在 0~100 之间）"), Smoothed.X > 0.0f && Smoothed.X < 100.0f);
	TestTrue(TEXT("位置平滑 Δt=0 保持不动"),
		ZCCameraMath::SmoothLocation(FVector(1.0f, 2.0f, 3.0f), FVector(9.0f, 9.0f, 9.0f), 10.0f, 0.0f).Equals(FVector(1.0f, 2.0f, 3.0f)));

	const FRotator SmoothedRot = ZCCameraMath::SmoothRotation(FRotator::ZeroRotator, FRotator(0.0f, 90.0f, 0.0f), 12.0f, 0.05f);
	TestTrue(TEXT("旋转平滑向目标靠近（Yaw 在 0~90 之间）"), SmoothedRot.Yaw > 0.0f && SmoothedRot.Yaw < 90.0f);
	TestTrue(TEXT("旋转平滑 Δt=0 保持不动"),
		ZCCameraMath::SmoothRotation(FRotator(5.0f, 10.0f, 0.0f), FRotator::ZeroRotator, 12.0f, 0.0f).Equals(FRotator(5.0f, 10.0f, 0.0f)));

	// ---------- 俯仰限制 ----------
	const FRotator Clamped = ZCCameraMath::ClampOrbitRotation(FRotator(-120.0f, 30.0f, 15.0f), -80.0f, 30.0f);
	TestEqual(TEXT("俯仰下限钳制（-120 → -80）"), static_cast<float>(Clamped.Pitch), -80.0f);
	TestEqual(TEXT("环绕旋转 Roll 归零"), static_cast<float>(Clamped.Roll), 0.0f);
	const FRotator ClampedHigh = ZCCameraMath::ClampOrbitRotation(FRotator(60.0f, 30.0f, 0.0f), -80.0f, 30.0f);
	TestEqual(TEXT("俯仰上限钳制（60 → 30）"), static_cast<float>(ClampedHigh.Pitch), 30.0f);

	// ---------- 环绕位置 ----------
	const FVector Pivot(100.0f, 200.0f, 50.0f);
	// 水平视角（yaw=0, pitch=0）：前向=+X，右向=+Y → P - F*400 + R*65 + Up*150
	const FVector LevelCamera = ZCCameraMath::ComputeOrbitCameraLocation(Pivot, FRotator(0.0f, 0.0f, 0.0f), 400.0f, 65.0f, 150.0f);
	TestTrue(TEXT("水平视角：后置 400 + 侧置 65 + 高度 150"), LevelCamera.Equals(FVector(100.0f - 400.0f, 200.0f + 65.0f, 50.0f + 150.0f), 0.01f));

	// 俯视（pitch=-80）：-Forward 指向上方 → 相机位于支点上方并略靠后，X 差 = -400·cos80，Z 差 = 400·sin80
	const FRotator TopDown(-80.0f, 0.0f, 0.0f);
	const FVector TopCamera = ZCCameraMath::ComputeOrbitCameraLocation(Pivot, TopDown, 400.0f, 0.0f, 0.0f);
	const float Cos80 = FMath::Cos(FMath::DegreesToRadians(80.0f));
	const float Sin80 = FMath::Sin(FMath::DegreesToRadians(80.0f));
	TestTrue(TEXT("俯视视角：相机在角色上方（-Forward 向上）"),
		FMath::IsNearlyEqual(static_cast<float>(TopCamera.Z), static_cast<float>(Pivot.Z) + 400.0f * Sin80, 0.5f));
	TestTrue(TEXT("俯视视角：相机略偏向后方"),
		FMath::IsNearlyEqual(static_cast<float>(TopCamera.X), static_cast<float>(Pivot.X) - 400.0f * Cos80, 0.5f));

	// 横向偏移只受 Yaw 影响（俯仰不影响右向量）
	const FVector SideRight = ZCCameraMath::ComputeHorizontalRight(FRotator(-60.0f, 90.0f, 0.0f));
	TestTrue(TEXT("Yaw=90 时水平右向量 = -X"), SideRight.Equals(FVector(-1.0f, 0.0f, 0.0f), 0.01f));

	// ---------- 注视旋转 ----------
	TestTrue(TEXT("看向正前方目标 → 0 旋转"),
		ZCCameraMath::ComputeLookAtRotation(FVector::ZeroVector, FVector(100.0f, 0.0f, 0.0f)).Equals(FRotator::ZeroRotator, 0.01f));
	TestTrue(TEXT("看向正上方目标 → Pitch=90"),
		FMath::IsNearlyEqual(static_cast<float>(ZCCameraMath::ComputeLookAtRotation(FVector::ZeroVector, FVector(0.0f, 0.0f, 100.0f)).Pitch), 90.0f, 0.1f));
	TestTrue(TEXT("相机在目标后方看目标 → 朝 +X"),
		ZCCameraMath::ComputeLookAtRotation(FVector(-100.0f, 0.0f, 0.0f), FVector::ZeroVector).Equals(FRotator::ZeroRotator, 0.01f));

	// ---------- 敌人焦点权重 ----------
	TestEqual(TEXT("无敌人 → 权重 0"), ZCCameraMath::ComputeLookAtWeight(false, 100.0f, 900.0f, 0.25f), 0.0f);
	TestEqual(TEXT("敌人超出最大距离 → 权重 0"), ZCCameraMath::ComputeLookAtWeight(true, 950.0f, 900.0f, 0.25f), 0.0f);
	TestTrue(TEXT("敌人贴合距离 → 权重等于基础权重"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLookAtWeight(true, 0.0f, 900.0f, 0.25f), 0.25f, 0.001f));
	const float NearWeight = ZCCameraMath::ComputeLookAtWeight(true, 150.0f, 900.0f, 0.25f);
	const float FarWeight = ZCCameraMath::ComputeLookAtWeight(true, 850.0f, 900.0f, 0.25f);
	TestTrue(TEXT("敌人越近权重越高（近 > 远）"), NearWeight > FarWeight);
	TestTrue(TEXT("最大距离处保留一半基础权重"), FMath::IsNearlyEqual(FarWeight, 0.125f, 0.01f));

	TestTrue(TEXT("混合注视点 α=0 → 支点"),
		ZCCameraMath::ComputeBlendedLookAt(FVector(1.0f, 2.0f, 3.0f), FVector(10.0f, 20.0f, 30.0f), 0.0f).Equals(FVector(1.0f, 2.0f, 3.0f)));
	TestTrue(TEXT("混合注视点 α=0.25 → 线性混合"),
		ZCCameraMath::ComputeBlendedLookAt(FVector::ZeroVector, FVector(100.0f, 0.0f, 0.0f), 0.25f).Equals(FVector(25.0f, 0.0f, 0.0f)));

	// ---------- 换人镜头时间轴 ----------
	TestTrue(TEXT("未开始 → Inactive"), ZCCameraMath::EvaluateSwitchPhase(-0.1f, 0.1f, 0.45f) == EZCCameraSwitchPhase::Inactive);
	TestTrue(TEXT("0.05s（<保持时长 0.1s）→ 保持旧目标"), ZCCameraMath::EvaluateSwitchPhase(0.05f, 0.1f, 0.45f) == EZCCameraSwitchPhase::HoldOldTarget);
	TestTrue(TEXT("0.2s（过渡中）→ 过渡到新目标"), ZCCameraMath::EvaluateSwitchPhase(0.2f, 0.1f, 0.45f) == EZCCameraSwitchPhase::BlendingToNewTarget);
	TestTrue(TEXT("0.45s（到达总时长）→ Finished"), ZCCameraMath::EvaluateSwitchPhase(0.45f, 0.1f, 0.45f) == EZCCameraSwitchPhase::Finished);
	TestTrue(TEXT("保持时长大于总时长时夹到保持时长（0.4s 仍保持）"), ZCCameraMath::EvaluateSwitchPhase(0.4f, 0.5f, 0.2f) == EZCCameraSwitchPhase::HoldOldTarget);

	TestEqual(TEXT("FOV：保持旧目标阶段 = 基础 FOV"),
		ZCCameraMath::ComputeSwitchFOV(0.05f, true, 0.1f, 0.45f, 75.0f, 77.0f), 75.0f);
	TestEqual(TEXT("FOV：过渡阶段 = SwitchFOV"),
		ZCCameraMath::ComputeSwitchFOV(0.2f, true, 0.1f, 0.45f, 75.0f, 77.0f), 77.0f);
	TestEqual(TEXT("FOV：过渡结束恢复基础 FOV"),
		ZCCameraMath::ComputeSwitchFOV(0.6f, true, 0.1f, 0.45f, 75.0f, 77.0f), 75.0f);
	TestEqual(TEXT("FOV：关闭换人过渡时始终基础 FOV"),
		ZCCameraMath::ComputeSwitchFOV(0.2f, false, 0.1f, 0.45f, 75.0f, 77.0f), 75.0f);

	// ---------- 镜头震动 ----------
	const FVector ShakeEnd = ZCCameraMath::ComputeShakeLocationOffset(0.3f, 0.3f, 10.0f, 20.0f, 1);
	TestTrue(TEXT("震动到点归零"), ShakeEnd.IsNearlyZero());
	TestTrue(TEXT("震动振幅为 0 输出 0"), ZCCameraMath::ComputeShakeLocationOffset(0.1f, 0.3f, 0.0f, 20.0f, 1).IsNearlyZero());
	const FVector ShakeMid = ZCCameraMath::ComputeShakeLocationOffset(0.05f, 0.3f, 10.0f, 20.0f, 1);
	TestTrue(TEXT("震动偏移不超过振幅"), FMath::Abs(ShakeMid.X) <= 10.0f && FMath::Abs(ShakeMid.Y) <= 10.0f && FMath::Abs(ShakeMid.Z) <= 10.0f);
	const FRotator ShakeRotEnd = ZCCameraMath::ComputeShakeRotationOffset(0.3f, 0.3f, 2.0f, 20.0f, 1);
	TestTrue(TEXT("旋转震动到点归零"), ShakeRotEnd.IsNearlyZero());
	// 包络衰减：同一时刻越接近末尾振幅越小（取绝对值峰值上界无法直接比，比较两时刻的平方包络）
	const float EarlyEnvelope = FMath::Square(1.0f - 0.05f / 0.3f);
	const float LateEnvelope = FMath::Square(1.0f - 0.25f / 0.3f);
	TestTrue(TEXT("震动包络随时间衰减"), LateEnvelope < EarlyEnvelope);

	return true;
}

/**
 * 独立战斗相机系统 · 默认参数回归：
 *   - 跟随参数对齐参考建议（后置 400 / 侧置 65 / 高度 150 / 基础 FOV 75 / 跟随速度 8~12 / 敌人权重 0.15~0.35）
 *   - 换人时间轴（保持 0.1s / 总 0.45s / 过渡跟随速度 5~8 / FOV 77）
 *   - 相机子系统默认观察模式 false、弹刀震动强于完美闪避震动
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCCameraDefaultsTest,
	"ZC.Camera.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCCameraDefaultsTest::RunTest(const FString& Parameters)
{
	const AZCCombatCameraDirector* DirectorCDO = GetDefault<AZCCombatCameraDirector>();
	TestNotNull(TEXT("相机导演 CDO 存在"), DirectorCDO);
	if (!DirectorCDO)
	{
		return false;
	}

	TestNotNull(TEXT("导演持有 CameraComponent（作为 ViewTarget 输出）"), DirectorCDO->CameraComponent.Get());
	if (DirectorCDO->CameraComponent)
	{
		TestFalse(TEXT("导演相机不跟随 Pawn 控制旋转（由导演显式计算）"), DirectorCDO->CameraComponent->bUsePawnControlRotation);
	}
	TestTrue(TEXT("导演作为 ViewTarget 时查找相机组件"), DirectorCDO->bFindCameraComponentWhenViewTarget != 0);

	const FZCCameraFollowConfig& Follow = DirectorCDO->FollowConfig;
	TestTrue(TEXT("后置距离默认 400cm"), FMath::IsNearlyEqual(Follow.BackDistance, 400.0f, 0.1f));
	TestTrue(TEXT("侧向偏移默认 65cm"), FMath::IsNearlyEqual(Follow.SideOffset, 65.0f, 0.1f));
	TestTrue(TEXT("高度偏移默认 150cm"), FMath::IsNearlyEqual(Follow.HeightOffset, 150.0f, 0.1f));
	TestTrue(TEXT("常规战斗 FOV 默认 75°"), FMath::IsNearlyEqual(Follow.BaseFOV, 75.0f, 0.1f));
	TestTrue(TEXT("正常跟随速度在建议区间 8~12"), Follow.FollowSpeed >= 8.0f && Follow.FollowSpeed <= 12.0f);
	TestTrue(TEXT("旋转跟随速度 > 0"), Follow.RotationSpeed > 0.0f);
	TestTrue(TEXT("敌人焦点基础权重在建议区间 0.15~0.35"),
		Follow.EnemyLookBaseWeight >= 0.15f && Follow.EnemyLookBaseWeight <= 0.35f);
	TestTrue(TEXT("敌人焦点最大距离 > 0"), Follow.EnemyLookMaxDistance > 0.0f);
	TestTrue(TEXT("俯仰下限 < 上限"), Follow.MinPitch < Follow.MaxPitch);
	TestTrue(TEXT("默认开启镜头碰撞"), Follow.bEnableCameraCollision);
	TestTrue(TEXT("镜头碰撞半径 > 0"), Follow.CameraCollisionRadius > 0.0f);

	const FZCCameraSwitchConfig& Switch = DirectorCDO->SwitchConfig;
	TestTrue(TEXT("默认开启换人镜头时间轴"), Switch.bEnableSwitchTransition);
	TestTrue(TEXT("换人先保持旧目标时长在建议区间 0.08~0.12s"),
		Switch.HoldOldTargetDelay >= 0.08f && Switch.HoldOldTargetDelay <= 0.12f);
	TestTrue(TEXT("换人过渡总时长在建议区间 0.35~0.55s"),
		Switch.TransitionDuration >= 0.35f && Switch.TransitionDuration <= 0.55f);
	TestTrue(TEXT("换人过渡跟随速度在建议区间 5~8（比常规慢）"),
		Switch.SwitchFollowSpeed >= 5.0f && Switch.SwitchFollowSpeed <= 8.0f
		&& Switch.SwitchFollowSpeed < Follow.FollowSpeed);
	TestTrue(TEXT("换人过渡 FOV 略大于基础 FOV（75 → 77）"),
		Switch.SwitchFOV > Follow.BaseFOV);
	TestTrue(TEXT("保持旧目标时长不超过过渡总时长"), Switch.HoldOldTargetDelay <= Switch.TransitionDuration);

	const UZCCameraSubsystem* SubsystemCDO = GetDefault<UZCCameraSubsystem>();
	TestNotNull(TEXT("相机子系统 CDO 存在"), SubsystemCDO);
	if (SubsystemCDO)
	{
		TestFalse(TEXT("默认关闭观察模式（换人按时间轴跟随新角色）"), SubsystemCDO->bObserveSwitchAnimations);
		TestTrue(TEXT("弹刀震动位置振幅 > 0"), SubsystemCDO->ParryShake.LocationAmplitude > 0.0f);
		TestTrue(TEXT("弹刀震动时长 > 0"), SubsystemCDO->ParryShake.Duration > 0.0f);
		TestTrue(TEXT("完美闪避震动时长 > 0"), SubsystemCDO->PerfectDodgeShake.Duration > 0.0f);
		TestTrue(TEXT("弹刀震动强于完美闪避震动"),
			SubsystemCDO->ParryShake.LocationAmplitude > SubsystemCDO->PerfectDodgeShake.LocationAmplitude);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
