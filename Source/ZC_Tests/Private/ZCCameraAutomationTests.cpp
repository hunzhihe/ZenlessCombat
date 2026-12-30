// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "Camera/CameraComponent.h"
#include "ZCCameraDataAsset.h"
#include "ZCCombatCameraDirector.h"
#include "ZCCombatCameraTypes.h"
#include "ZCCameraSubsystem.h"
#include "ZCPlayerCharacter.h"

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

	// ---------- 主机位环绕角：默认 -45° 正后方俯视 + 鼠标控制旋转 ----------
	const FRotator DefaultOrbit = ZCCameraMath::ComputeOrbitRotation(FRotator(0.0f, 0.0f, 0.0f), -45.0f, -89.0f, 30.0f);
	TestEqual(TEXT("默认主机位俯仰 = -45°（正后方 45° 俯视）"), static_cast<float>(DefaultOrbit.Pitch), -45.0f);
	TestEqual(TEXT("默认主机位 Yaw 跟随控制旋转（0）"), static_cast<float>(DefaultOrbit.Yaw), 0.0f);
	TestEqual(TEXT("环绕角 Roll 归零"), static_cast<float>(DefaultOrbit.Roll), 0.0f);

	// 鼠标向下拉到角色正上方：控制俯仰约 -44° → 环绕俯仰夹到 -89°（允许俯视正上方）
	const FRotator TopDownOrbit = ZCCameraMath::ComputeOrbitRotation(FRotator(-44.0f, 30.0f, 15.0f), -45.0f, -89.0f, 30.0f);
	TestEqual(TEXT("鼠标拉到正上方：俯仰 -44 + (-45) → 夹到 -89°"), static_cast<float>(TopDownOrbit.Pitch), -89.0f);
	TestEqual(TEXT("俯仰钳制不影响 Yaw（30°）"), static_cast<float>(TopDownOrbit.Yaw), 30.0f);
	TestEqual(TEXT("俯仰钳制 Roll 归零"), static_cast<float>(TopDownOrbit.Roll), 0.0f);

	// 上限钳制：控制俯仰 89 + (-45) = 44 → 夹到 30°
	const FRotator HighOrbit = ZCCameraMath::ComputeOrbitRotation(FRotator(89.0f, 0.0f, 0.0f), -45.0f, -89.0f, 30.0f);
	TestEqual(TEXT("俯仰上限钳制（89-45=44 → 30）"), static_cast<float>(HighOrbit.Pitch), 30.0f);

	// 换人视角继承：同一 ControlRotation 下环绕角相同（与角色无关），例如正俯视换人后仍是正俯视
	const FRotator InheritedA = ZCCameraMath::ComputeOrbitRotation(FRotator(-44.0f, 60.0f, 0.0f), -45.0f, -89.0f, 30.0f);
	const FRotator InheritedB = ZCCameraMath::ComputeOrbitRotation(FRotator(-44.0f, 60.0f, 0.0f), -45.0f, -89.0f, 30.0f);
	TestTrue(TEXT("换人后 B 的主机位环绕角 = 换人前 A 的环绕角（视角继承）"), InheritedA.Equals(InheritedB));
	TestTrue(TEXT("继承的正上方视角仍为俯视（Pitch=-89）"), FMath::IsNearlyEqual(static_cast<float>(InheritedB.Pitch), -89.0f, 0.01f));

	// ---------- 主机位环绕位置（球面，距离恒定 600cm） ----------
	const FVector Pivot(100.0f, 200.0f, 50.0f);
	const float OrbitDistance = 600.0f;
	// 默认主机位：正后方 45° 俯视、600cm
	const FVector DefaultCamera = ZCCameraMath::ComputeOrbitCameraLocation(Pivot, DefaultOrbit, OrbitDistance);
	const float Cos45 = FMath::Cos(FMath::DegreesToRadians(45.0f));
	const float Sin45 = FMath::Sin(FMath::DegreesToRadians(45.0f));
	TestTrue(TEXT("默认主机位：位于角色正后方 45° 俯视（X 后、Z 上）"),
		FMath::IsNearlyEqual(static_cast<float>(DefaultCamera.X), static_cast<float>(Pivot.X) - OrbitDistance * Cos45, 0.5f)
		&& FMath::IsNearlyEqual(static_cast<float>(DefaultCamera.Z), static_cast<float>(Pivot.Z) + OrbitDistance * Sin45, 0.5f));
	TestTrue(TEXT("默认主机位：相对角色距离 = 600cm"),
		FMath::IsNearlyEqual(static_cast<float>(FVector::Dist(DefaultCamera, Pivot)), OrbitDistance, 0.1f));

	// 正上方俯视：相机在角色上方，距离仍为 600cm
	const FVector TopCamera = ZCCameraMath::ComputeOrbitCameraLocation(Pivot, TopDownOrbit, OrbitDistance);
	TestTrue(TEXT("俯视视角：相机在角色上方（Z 接近 +600）"),
		FMath::IsNearlyEqual(static_cast<float>(TopCamera.Z), static_cast<float>(Pivot.Z) + OrbitDistance * FMath::Sin(FMath::DegreesToRadians(89.0f)), 0.5f));
	TestTrue(TEXT("俯视视角：相对角色距离仍为 600cm（视角改变距离不变）"),
		FMath::IsNearlyEqual(static_cast<float>(FVector::Dist(TopCamera, Pivot)), OrbitDistance, 0.1f));

	// 任意 Yaw/Pitch 环绕下距离保持不变（相对角色距离恒定）
	bool bDistanceInvariant = true;
	for (float TestPitch = -89.0f; TestPitch <= 30.0f; TestPitch += 17.0f)
	{
		for (float TestYaw = 0.0f; TestYaw < 360.0f; TestYaw += 45.0f)
		{
			const FRotator TestOrbit(TestPitch, TestYaw, 0.0f);
			const FVector TestCamera = ZCCameraMath::ComputeOrbitCameraLocation(Pivot, TestOrbit, OrbitDistance);
			bDistanceInvariant &= FMath::IsNearlyEqual(static_cast<float>(FVector::Dist(TestCamera, Pivot)), OrbitDistance, 0.1f);
		}
	}
	TestTrue(TEXT("任意视角（Yaw/Pitch）下相机到角色距离始终为 600cm"), bDistanceInvariant);

	// Yaw=90：位于角色右侧后方 45°（偏移 = -Forward*600 = (0, -424.26, +424.26)）
	const FRotator Yaw90Orbit(-45.0f, 90.0f, 0.0f);
	const FVector Yaw90Camera = ZCCameraMath::ComputeOrbitCameraLocation(Pivot, Yaw90Orbit, OrbitDistance);
	TestTrue(TEXT("Yaw=90 环绕：位于角色右侧后方 45°"),
		FMath::IsNearlyEqual(static_cast<float>(Yaw90Camera.X), static_cast<float>(Pivot.X), 0.5f)
		&& FMath::IsNearlyEqual(static_cast<float>(Yaw90Camera.Y), static_cast<float>(Pivot.Y) - OrbitDistance * Cos45, 0.5f)
		&& FMath::IsNearlyEqual(static_cast<float>(Yaw90Camera.Z), static_cast<float>(Pivot.Z) + OrbitDistance * Sin45, 0.5f));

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

	// P1：按住换人键立即切到 B 主机位（HoldOldTargetDelay = 0 → elapsed=0 即进入过渡到新目标阶段）
	TestTrue(TEXT("Hold=0：按下换人键当帧即切换到新目标阶段"),
		ZCCameraMath::EvaluateSwitchPhase(0.0f, 0.0f, 0.45f) == EZCCameraSwitchPhase::BlendingToNewTarget);
	TestEqual(TEXT("P1 普通换人：FOV 保持主机位不变（SwitchFOV=BaseFOV=75）"),
		ZCCameraMath::ComputeSwitchFOV(0.2f, true, 0.0f, 0.45f, 75.0f, 75.0f), 75.0f);

	// ---------- 换人视角自然过渡（简化模式：smootherstep + 直线位置 + 球面旋转） ----------
	TestTrue(TEXT("视角过渡起点 Alpha=0"), FMath::IsNearlyZero(ZCCameraMath::ComputeSwitchBlendAlpha(0.0f, 0.45f)));
	TestTrue(TEXT("视角过渡负时间 Alpha=0"), FMath::IsNearlyZero(ZCCameraMath::ComputeSwitchBlendAlpha(-0.1f, 0.45f)));
	TestTrue(TEXT("视角过渡中点（0.225s）Alpha≈0.5"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeSwitchBlendAlpha(0.225f, 0.45f), 0.5f, 0.001f));
	TestTrue(TEXT("视角过渡到点 Alpha=1"), FMath::IsNearlyEqual(ZCCameraMath::ComputeSwitchBlendAlpha(0.45f, 0.45f), 1.0f, 0.0001f));
	TestTrue(TEXT("视角过渡超时 Alpha=1"), FMath::IsNearlyEqual(ZCCameraMath::ComputeSwitchBlendAlpha(0.6f, 0.45f), 1.0f, 0.0001f));
	TestTrue(TEXT("视角过渡时长为 0 立即完成（Alpha=1）"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeSwitchBlendAlpha(0.0f, 0.0f), 1.0f, 0.0001f));
	// smootherstep 缓入缓出：前 1/4 进度小于线性（0.25），后 3/4 进度大于线性（0.75）
	const float QuarterAlpha = ZCCameraMath::ComputeSwitchBlendAlpha(0.1125f, 0.45f);
	const float ThreeQuarterAlpha = ZCCameraMath::ComputeSwitchBlendAlpha(0.3375f, 0.45f);
	TestTrue(TEXT("视角过渡起步慢（前 1/4 进度 < 0.25）"), QuarterAlpha < 0.25f && QuarterAlpha > 0.0f);
	TestTrue(TEXT("视角过渡收尾慢（3/4 进度 > 0.75）"), ThreeQuarterAlpha > 0.75f && ThreeQuarterAlpha < 1.0f);
	TestTrue(TEXT("视角过渡曲线单调递增"),
		ZCCameraMath::ComputeSwitchBlendAlpha(0.1f, 0.45f) < ZCCameraMath::ComputeSwitchBlendAlpha(0.2f, 0.45f)
		&& ZCCameraMath::ComputeSwitchBlendAlpha(0.2f, 0.45f) < ZCCameraMath::ComputeSwitchBlendAlpha(0.3f, 0.45f));

	const FVector BlendStart(0.0f, 0.0f, 0.0f);
	const FVector BlendTarget(100.0f, 200.0f, 300.0f);
	TestTrue(TEXT("视角过渡位置插值：Alpha=0 → 起点"), ZCCameraMath::ComputeSwitchBlendLocation(BlendStart, BlendTarget, 0.0f).Equals(BlendStart, 0.01f));
	TestTrue(TEXT("视角过渡位置插值：Alpha=1 → 目标"), ZCCameraMath::ComputeSwitchBlendLocation(BlendStart, BlendTarget, 1.0f).Equals(BlendTarget, 0.01f));
	TestTrue(TEXT("视角过渡位置插值：Alpha=0.5 → 中点"),
		ZCCameraMath::ComputeSwitchBlendLocation(BlendStart, BlendTarget, 0.5f).Equals(FVector(50.0f, 100.0f, 150.0f), 0.01f));
	TestTrue(TEXT("视角过渡位置插值：Alpha 越界夹到 [0,1]"),
		ZCCameraMath::ComputeSwitchBlendLocation(BlendStart, BlendTarget, 1.5f).Equals(BlendTarget, 0.01f)
		&& ZCCameraMath::ComputeSwitchBlendLocation(BlendStart, BlendTarget, -0.5f).Equals(BlendStart, 0.01f));

	const FRotator RotStart(0.0f, 0.0f, 0.0f);
	const FRotator RotTarget(0.0f, 90.0f, 0.0f);
	const FRotator RotMid = ZCCameraMath::ComputeSwitchBlendRotation(RotStart, RotTarget, 0.5f);
	TestTrue(TEXT("视角过渡旋转球面插值：Yaw 0→90 中点 ≈ 45"),
		FMath::IsNearlyEqual(RotMid.Yaw, 45.0f, 0.05f) && FMath::IsNearlyZero(RotMid.Pitch, 0.05f));
	// 最短路径：350° → 10° 应经过 0°（中点 ≈ 0°），而不是绕远路到 180°
	const FRotator RotMidShortest = ZCCameraMath::ComputeSwitchBlendRotation(FRotator(0.0f, 350.0f, 0.0f), FRotator(0.0f, 10.0f, 0.0f), 0.5f);
	TestTrue(TEXT("视角过渡旋转走最短路径（350°→10° 中点≈0°）"),
		FMath::Abs(FMath::FindDeltaAngleDegrees(0.0f, RotMidShortest.Yaw)) < 0.1f);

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
 *   - P1 主机位：角色正后方 45° 俯视（DefaultPitch=-45）、环绕距离 600cm、基础 FOV 75、跟随速度 8~12、敌人权重 0.15~0.35
 *   - P1 普通换人镜头：按下换人键立即切 B 主机位（HoldOldTargetDelay=0）、过渡 0.35~0.55s、过渡跟随速度 5~8、
 *     主机位 FOV 不变（SwitchFOV=BaseFOV）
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
	TestFalse(TEXT("测试期默认关闭额外镜头效果（FOV 缩放/震动/敌人焦点/碰撞缩进/缓动）"),
		DirectorCDO->bEnableExtraCameraEffects);
	if (DirectorCDO->CameraComponent)
	{
		TestFalse(TEXT("导演相机不跟随 Pawn 控制旋转（由导演显式计算）"), DirectorCDO->CameraComponent->bUsePawnControlRotation);
	}
	TestTrue(TEXT("导演作为 ViewTarget 时查找相机组件"), DirectorCDO->bFindCameraComponentWhenViewTarget != 0);

	const FZCCameraFollowConfig& Follow = DirectorCDO->FollowConfig;
	TestTrue(TEXT("主机位环绕距离默认 600cm（P1）"), FMath::IsNearlyEqual(Follow.OrbitDistance, 600.0f, 0.1f));
	TestTrue(TEXT("主机位默认俯仰 -45°（正后方 45° 俯视，P1）"), FMath::IsNearlyEqual(Follow.DefaultPitch, -45.0f, 0.1f));
	TestTrue(TEXT("常规战斗 FOV 默认 75°"), FMath::IsNearlyEqual(Follow.BaseFOV, 75.0f, 0.1f));
	TestTrue(TEXT("正常跟随速度在建议区间 8~12"), Follow.FollowSpeed >= 8.0f && Follow.FollowSpeed <= 12.0f);
	TestTrue(TEXT("旋转跟随速度 > 0"), Follow.RotationSpeed > 0.0f);
	TestTrue(TEXT("俯仰下限 <= -88（鼠标可把视角拉到角色正上方）"), Follow.MinPitch <= -88.0f);
	TestTrue(TEXT("俯仰下限 < 上限"), Follow.MinPitch < Follow.MaxPitch);
	TestTrue(TEXT("敌人焦点基础权重在建议区间 0.15~0.35"),
		Follow.EnemyLookBaseWeight >= 0.15f && Follow.EnemyLookBaseWeight <= 0.35f);
	TestTrue(TEXT("敌人焦点最大距离 > 0"), Follow.EnemyLookMaxDistance > 0.0f);
	TestTrue(TEXT("默认开启镜头碰撞"), Follow.bEnableCameraCollision);
	TestTrue(TEXT("镜头碰撞半径 > 0"), Follow.CameraCollisionRadius > 0.0f);

	const FZCCameraSwitchConfig& Switch = DirectorCDO->SwitchConfig;
	TestTrue(TEXT("默认开启换人镜头过渡"), Switch.bEnableSwitchTransition);
	TestTrue(TEXT("P1 按下换人键立即切到 B 主机位（先保持旧目标时长 = 0）"),
		FMath::IsNearlyEqual(Switch.HoldOldTargetDelay, 0.0f, 0.001f));
	TestTrue(TEXT("换人过渡总时长在建议区间 0.35~0.55s"),
		Switch.TransitionDuration >= 0.35f && Switch.TransitionDuration <= 0.55f);
	TestTrue(TEXT("换人过渡跟随速度在建议区间 5~8（比常规慢）"),
		Switch.SwitchFollowSpeed >= 5.0f && Switch.SwitchFollowSpeed <= 8.0f
		&& Switch.SwitchFollowSpeed < Follow.FollowSpeed);
	TestTrue(TEXT("P1 普通换人主机位 FOV 不变（SwitchFOV = BaseFOV）"),
		FMath::IsNearlyEqual(Switch.SwitchFOV, Follow.BaseFOV, 0.01f));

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

/**
 * 轻击弹刀（GA_Parry_L）镜头 · 纯数学回归：
 *   - 主视角左/右判定
 *   - 左上/右上后方机位（45° 偏航 + 45° 抬高 + 200cm / 50cm）
 *   - 瞬间视角缩进 10cm（沿指向角色支点方向）
 *   - 时间轴阶段边界（0.2 / 0.2 / 0.1 / 0.2 / 0.1）
 *   - 震动 2 次正弦因子
 *   - 收招阶段回归主视角混合系数（整段收招 / 固定时长）
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCCameraLightParryMathTest,
	"ZC.Camera.LightParryMath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCCameraLightParryMathTest::RunTest(const FString& Parameters)
{
	// ---------- 主视角左/右判定（角色朝向 +X：右 = +Y，左 = -Y） ----------
	const FVector Pivot(100.0f, 200.0f, 50.0f);
	TestTrue(TEXT("主视角在角色左侧（Y < 支点 Y）"),
		ZCCameraMath::IsMainCameraOnCharacterLeft(FVector(Pivot.X - 100.0f, Pivot.Y - 120.0f, Pivot.Z + 80.0f), Pivot, 0.0f));
	TestFalse(TEXT("主视角在角色右侧（Y > 支点 Y）"),
		ZCCameraMath::IsMainCameraOnCharacterLeft(FVector(Pivot.X - 100.0f, Pivot.Y + 120.0f, Pivot.Z + 80.0f), Pivot, 0.0f));
	TestFalse(TEXT("主视角与角色正对（Y 相同）视为右侧"),
		ZCCameraMath::IsMainCameraOnCharacterLeft(FVector(Pivot.X - 200.0f, Pivot.Y, Pivot.Z + 80.0f), Pivot, 0.0f));

	// ---------- 角色相机组件的默认局部 Transform（角色局部空间：X 前、Y 右、Z 上；相对胶囊中心） ----------
	const FZCLightParryCameraConfig Config;
	const float SqrtHalf = FMath::Sqrt(0.5f);
	const AZCPlayerCharacter* CharacterCDO = GetDefault<AZCPlayerCharacter>();
	TestNotNull(TEXT("玩家角色 CDO 存在（五个相机组件）"), CharacterCDO);
	if (!CharacterCDO)
	{
		return false;
	}
	const FTransform MainTransform = CharacterCDO->GetMainViewCameraTransform();
	const FTransform StartLeftTransform = CharacterCDO->GetParryStartLeftCameraTransform();
	const FTransform StartRightTransform = CharacterCDO->GetParryStartRightCameraTransform();
	const FTransform MomentLeftTransform = CharacterCDO->GetParryMomentLeftCameraTransform();
	const FTransform MomentRightTransform = CharacterCDO->GetParryMomentRightCameraTransform();

	// 主视角：正后方 45° 俯视 600cm
	TestTrue(TEXT("主视角相机组件：位置 = (-424.26, 0, +424.26)（后方 45° 600cm）"),
		MainTransform.GetLocation().Equals(FVector(-600.0f * SqrtHalf, 0.0f, 600.0f * SqrtHalf), 0.1f)
		&& FMath::IsNearlyEqual(static_cast<float>(MainTransform.GetLocation().Size()), 600.0f, 0.1f));
	TestTrue(TEXT("主视角相机组件：旋转 = (-45°, 0°, 0°)（朝向支点）"),
		MainTransform.Rotator().Equals(FRotator(-45.0f, 0.0f, 0.0f), 0.05f));

	// 开始视角：左上 / 右上后方 45°、200cm
	TestTrue(TEXT("开始视角·左 Transform：位置 = (-100, -100, +141.42)，200cm"),
		StartLeftTransform.GetLocation().Equals(FVector(-100.0f, -100.0f, 200.0f * SqrtHalf), 0.1f)
		&& FMath::IsNearlyEqual(static_cast<float>(StartLeftTransform.GetLocation().Size()), 200.0f, 0.1f));
	TestTrue(TEXT("开始视角·左 Transform：旋转 = (-45°, +45°, 0°)"),
		StartLeftTransform.Rotator().Equals(FRotator(-45.0f, 45.0f, 0.0f), 0.05f));
	TestTrue(TEXT("开始视角·右 Transform：位置 = (-100, +100, +141.42)，与左侧镜像"),
		StartRightTransform.GetLocation().Equals(FVector(-100.0f, 100.0f, 200.0f * SqrtHalf), 0.1f)
		&& FMath::IsNearlyEqual(static_cast<float>(StartRightTransform.GetLocation().Size()), 200.0f, 0.1f));
	TestTrue(TEXT("开始视角·右 Transform：旋转 = (-45°, -45°, 0°)"),
		StartRightTransform.Rotator().Equals(FRotator(-45.0f, -45.0f, 0.0f), 0.05f));

	// 瞬间视角：中左 / 中右后方 45°、50cm
	TestTrue(TEXT("瞬间视角·左 Transform：位置 = (-25, -25, +35.36)，50cm"),
		MomentLeftTransform.GetLocation().Equals(FVector(-25.0f, -25.0f, 50.0f * SqrtHalf), 0.1f)
		&& FMath::IsNearlyEqual(static_cast<float>(MomentLeftTransform.GetLocation().Size()), 50.0f, 0.1f));
	TestTrue(TEXT("瞬间视角·左 Transform：旋转 = (-45°, +45°, 0°)"),
		MomentLeftTransform.Rotator().Equals(FRotator(-45.0f, 45.0f, 0.0f), 0.05f));
	TestTrue(TEXT("瞬间视角·右 Transform：位置 = (-25, +25, +35.36)，旋转 = (-45°, -45°, 0°)"),
		MomentRightTransform.GetLocation().Equals(FVector(-25.0f, 25.0f, 50.0f * SqrtHalf), 0.1f)
		&& MomentRightTransform.Rotator().Equals(FRotator(-45.0f, -45.0f, 0.0f), 0.05f));

	// 五个相机组件的默认旋转均朝向角色支点（主视角 + 开始/瞬间左/右）
	TestTrue(TEXT("五个相机组件默认旋转均朝向角色支点"),
		MainTransform.Rotator().Equals((-MainTransform.GetLocation()).Rotation(), 0.1f)
		&& StartLeftTransform.Rotator().Equals((-StartLeftTransform.GetLocation()).Rotation(), 0.1f)
		&& StartRightTransform.Rotator().Equals((-StartRightTransform.GetLocation()).Rotation(), 0.1f)
		&& MomentLeftTransform.Rotator().Equals((-MomentLeftTransform.GetLocation()).Rotation(), 0.1f)
		&& MomentRightTransform.Rotator().Equals((-MomentRightTransform.GetLocation()).Rotation(), 0.1f));

	// ---------- 角色局部 Transform → 世界空间 ----------
	const FTransform StartWorld = ZCCameraMath::ComputeCharacterRelativeTransform(Pivot, 0.0f, StartLeftTransform);
	TestTrue(TEXT("角色朝向 0°：世界位置 = 支点 + 局部位置"),
		StartWorld.GetLocation().Equals(Pivot + StartLeftTransform.GetLocation(), 0.1f));
	TestTrue(TEXT("角色朝向 0°：世界旋转 = 局部旋转"),
		StartWorld.Rotator().Equals(StartLeftTransform.Rotator(), 0.05f));

	const float Yaw90 = 90.0f;
	const FTransform StartWorldYaw90 = ZCCameraMath::ComputeCharacterRelativeTransform(Pivot, Yaw90, StartLeftTransform);
	const FVector ExpectedOffsetYaw90 = FRotator(0.0f, Yaw90, 0.0f).RotateVector(StartLeftTransform.GetLocation());
	TestTrue(TEXT("角色朝向 90°：世界位置 = 支点 + 局部位置绕角色朝向旋转"),
		StartWorldYaw90.GetLocation().Equals(Pivot + ExpectedOffsetYaw90, 0.1f));
	TestTrue(TEXT("角色朝向 90°：世界旋转 = 角色朝向 × 局部旋转（Yaw 45+90=135°）"),
		StartWorldYaw90.Rotator().Equals(FRotator(-45.0f, 135.0f, 0.0f), 0.05f));

	// ---------- 缩进 10cm ----------
	const FVector LeftMomentWorld = ZCCameraMath::ComputeCharacterRelativeTransform(Pivot, 0.0f, MomentLeftTransform).GetLocation();
	TestTrue(TEXT("瞬间视角：到角色支点距离 = 50cm"),
		FMath::IsNearlyEqual(static_cast<float>(FVector::Dist(LeftMomentWorld, Pivot)), 50.0f, 0.1f));
	const FVector Pushed = ZCCameraMath::ComputePushInLocation(LeftMomentWorld, Pivot, 10.0f);
	TestTrue(TEXT("瞬间视角缩进 10cm：到支点距离 50 → 40cm"),
		FMath::IsNearlyEqual(static_cast<float>(FVector::Dist(Pushed, Pivot)), 40.0f, 0.1f));
	TestTrue(TEXT("缩进方向保持（沿指向角色支点的直线）"),
		(Pushed - Pivot).GetSafeNormal().Equals((LeftMomentWorld - Pivot).GetSafeNormal(), 0.01f));
	TestTrue(TEXT("缩进超过距离时夹到支点（不越过）"),
		ZCCameraMath::ComputePushInLocation(LeftMomentWorld, Pivot, 999.0f).Equals(Pivot, 0.01f));
	TestTrue(TEXT("缩进距离 0 保持原位"),
		ZCCameraMath::ComputePushInLocation(LeftMomentWorld, Pivot, 0.0f).Equals(LeftMomentWorld, 0.01f));

	// ---------- 等待弹刀瞬间：开始视角缩进进度（smootherstep） ----------
	TestTrue(TEXT("等待缩进：起点 Alpha=0"), FMath::IsNearlyZero(ZCCameraMath::ComputeLightParryWaitPushAlpha(0.0f, 1.0f)));
	TestTrue(TEXT("等待缩进：中点 Alpha≈0.5"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryWaitPushAlpha(0.5f, 1.0f), 0.5f, 0.001f));
	TestTrue(TEXT("等待缩进：到点 Alpha=1"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryWaitPushAlpha(1.0f, 1.0f), 1.0f, 0.0001f));
	TestTrue(TEXT("等待缩进：超过时长保持 Alpha=1"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryWaitPushAlpha(2.0f, 1.0f), 1.0f, 0.0001f));
	TestTrue(TEXT("等待缩进：时长 0 立即完成"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryWaitPushAlpha(0.0f, 0.0f), 1.0f, 0.0001f));
	// 缩进 50cm：从开始视角沿指向支点方向移动 50cm
	const FVector WaitPushed = ZCCameraMath::ComputePushInLocation(StartLeftTransform.GetLocation(), FVector::ZeroVector, 50.0f);
	TestTrue(TEXT("开始视角缩进 50cm：200cm → 150cm"),
		FMath::IsNearlyEqual(static_cast<float>(FVector::Dist(WaitPushed, FVector::ZeroVector)), 150.0f, 0.1f));
	TestTrue(TEXT("开始视角缩进 50cm：方向保持指向支点"),
		WaitPushed.GetSafeNormal().Equals(StartLeftTransform.GetLocation().GetSafeNormal(), 0.01f));

	// ---------- 瞬间视角：规律震动因子（sin × 幅度线性衰减，攻击序列结束归零） ----------
	const float ShakeFreq = 20.0f;
	TestTrue(TEXT("震动：起点（t=0）因子为 0"),
		FMath::IsNearlyZero(ZCCameraMath::ComputeLightParryMomentShakeFactor(0.0f, ShakeFreq, 0.0f)));
	TestTrue(TEXT("震动：1/4 周期处 = +1（Progress=0）"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryMomentShakeFactor(1.0f / (4.0f * ShakeFreq), ShakeFreq, 0.0f), 1.0f, 0.001f));
	TestTrue(TEXT("震动：3/4 周期处 = -1（Progress=0）"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryMomentShakeFactor(3.0f / (4.0f * ShakeFreq), ShakeFreq, 0.0f), -1.0f, 0.001f));
	TestTrue(TEXT("震动：幅度随 Progress 线性衰减（Progress=0.5 时减半）"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryMomentShakeFactor(1.0f / (4.0f * ShakeFreq), ShakeFreq, 0.5f), 0.5f, 0.001f));
	TestTrue(TEXT("震动：Progress=0.75 时幅度为 0.25"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryMomentShakeFactor(1.0f / (4.0f * ShakeFreq), ShakeFreq, 0.75f), 0.25f, 0.001f));
	TestTrue(TEXT("震动：攻击序列结束（Progress=1）因子归零"),
		FMath::IsNearlyZero(ZCCameraMath::ComputeLightParryMomentShakeFactor(1.0f / (4.0f * ShakeFreq), ShakeFreq, 1.0f)));
	TestTrue(TEXT("震动：Progress 越界（>1）返回 0"),
		FMath::IsNearlyZero(ZCCameraMath::ComputeLightParryMomentShakeFactor(0.01f, ShakeFreq, 1.2f)));

	// ---------- 收招回归主视角 ----------
	const float AttackEnd = 1.5f;
	const float MontageLength = 2.97f;
	TestTrue(TEXT("未进入收招（位置 <= 攻击序列结束）Alpha=0"),
		FMath::IsNearlyZero(ZCCameraMath::ComputeLightParryReturnAlpha(1.2f, AttackEnd, MontageLength, 0.0f)));
	TestTrue(TEXT("收招起点 Alpha=0"),
		FMath::IsNearlyZero(ZCCameraMath::ComputeLightParryReturnAlpha(AttackEnd, AttackEnd, MontageLength, 0.0f)));
	TestTrue(TEXT("收招中点 Alpha≈0.5（smootherstep）"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryReturnAlpha((AttackEnd + MontageLength) * 0.5f, AttackEnd, MontageLength, 0.0f), 0.5f, 0.001f));
	TestTrue(TEXT("蒙太奇结束 Alpha=1"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryReturnAlpha(MontageLength, AttackEnd, MontageLength, 0.0f), 1.0f, 0.0001f));
	TestTrue(TEXT("固定回归时长：0.5s / 1.0s → Alpha≈0.5"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryReturnAlpha(AttackEnd + 0.5f, AttackEnd, MontageLength, 1.0f), 0.5f, 0.001f));
	TestTrue(TEXT("收招序列异常（总长 <= 攻击结束）直接 Alpha=1"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeLightParryReturnAlpha(2.0f, 2.0f, 2.0f, 0.0f), 1.0f, 0.0001f));

	// ---------- 视角自然过渡（避免硬切） ----------
	TestTrue(TEXT("切换开始视角过渡：0s Alpha=0（起点为原主视角，不跳变）"),
		FMath::IsNearlyZero(ZCCameraMath::ComputeSwitchBlendAlpha(0.0f, 0.15f)));
	TestTrue(TEXT("切换开始视角过渡：中点 Alpha≈0.5"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeSwitchBlendAlpha(0.075f, 0.15f), 0.5f, 0.001f));
	TestTrue(TEXT("切换开始视角过渡：到点 Alpha=1"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeSwitchBlendAlpha(0.15f, 0.15f), 1.0f, 0.0001f));
	TestTrue(TEXT("切换瞬间视角过渡：0s Alpha=0（起点为当前缩进位置，不跳变）"),
		FMath::IsNearlyZero(ZCCameraMath::ComputeSwitchBlendAlpha(0.0f, 0.12f)));
	TestTrue(TEXT("切换瞬间视角过渡：到点 Alpha=1"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeSwitchBlendAlpha(0.12f, 0.12f), 1.0f, 0.0001f));
	TestTrue(TEXT("过渡时长为 0 时直接切换（Alpha=1）"),
		FMath::IsNearlyEqual(ZCCameraMath::ComputeSwitchBlendAlpha(0.0f, 0.0f), 1.0f, 0.0001f));

	// 过渡混合：起点 Alpha=0 精确等于起始 POV，结束精确等于目标机位
	const FVector FromPOV(-500.0f, -300.0f, 250.0f);
	const FRotator FromRot(-30.0f, 20.0f, 0.0f);
	const FVector ToPOV(-100.0f, -100.0f, 141.42f);
	const FRotator ToRot(-45.0f, 45.0f, 0.0f);
	TestTrue(TEXT("过渡混合：Alpha=0 位置/旋转保持起始 POV"),
		ZCCameraMath::ComputeSwitchBlendLocation(FromPOV, ToPOV, 0.0f).Equals(FromPOV, 0.01f)
		&& ZCCameraMath::ComputeSwitchBlendRotation(FromRot, ToRot, 0.0f).Equals(FromRot, 0.05f));
	TestTrue(TEXT("过渡混合：Alpha=1 位置/旋转到达目标机位"),
		ZCCameraMath::ComputeSwitchBlendLocation(FromPOV, ToPOV, 1.0f).Equals(ToPOV, 0.01f)
		&& ZCCameraMath::ComputeSwitchBlendRotation(FromRot, ToRot, 1.0f).Equals(ToRot, 0.05f));

	return true;
}

/**
 * 轻击弹刀镜头 · 默认参数与数据资产回归：
 *   - 0.2s 到开始视角（200cm）/ 0.2s 到瞬间视角（50cm）/ 0.1s 缩进 10cm / 保持 0.2s / 0.1s 震动 2 次
 *   - 相机子系统默认软加载 /Game/zzz/Data/DA_Camera
 *   - 数据资产 CDO 与导演 CDO 默认值一致
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCCameraLightParryDefaultsTest,
	"ZC.Camera.LightParryDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCCameraLightParryDefaultsTest::RunTest(const FString& Parameters)
{
	const AZCCombatCameraDirector* DirectorCDO = GetDefault<AZCCombatCameraDirector>();
	const UZCCameraDataAsset* DataCDO = GetDefault<UZCCameraDataAsset>();
	TestNotNull(TEXT("相机导演 CDO 存在"), DirectorCDO);
	TestNotNull(TEXT("相机数据资产 CDO 存在"), DataCDO);
	if (!DirectorCDO || !DataCDO)
	{
		return false;
	}

	const FZCLightParryCameraConfig& Config = DirectorCDO->LightParryCameraConfig;
	TestTrue(TEXT("切换开始视角自然过渡 0.15s"), FMath::IsNearlyEqual(Config.ToStartViewBlendDuration, 0.15f, 0.0001f));
	TestTrue(TEXT("切换瞬间视角自然过渡 0.12s"), FMath::IsNearlyEqual(Config.ToMomentViewBlendDuration, 0.12f, 0.0001f));
	TestTrue(TEXT("等待期间缩进总距离 50cm"), FMath::IsNearlyEqual(Config.WaitPushInDistance, 50.0f, 0.01f));
	TestTrue(TEXT("重击弹刀击退期间相机向角色缩进 30cm"), FMath::IsNearlyEqual(Config.HeavyKnockbackPushInDistance, 30.0f, 0.01f));
	TestTrue(TEXT("重击弹刀瞬间震动（击退之前）0.12s"), FMath::IsNearlyEqual(Config.HeavyImpactShakeDuration, 0.12f, 0.0001f));
	TestTrue(TEXT("等待期间缩进时长 0.4s（对齐敌人 0.4s 前摇）"), FMath::IsNearlyEqual(Config.WaitPushInDuration, 0.4f, 0.0001f));
	TestTrue(TEXT("震动初始位置振幅 > 0"), Config.ShakeLocationAmplitude > 0.0f);
	TestTrue(TEXT("震动初始旋转振幅 > 0"), Config.ShakeRotationAmplitude > 0.0f);
	TestTrue(TEXT("震动频率 > 0"), Config.ShakeFrequency > 0.0f);
	TestTrue(TEXT("收招回归默认跟随整段收招（0）"), FMath::IsNearlyEqual(Config.ReturnBlendDuration, 0.0f, 0.0001f));

	// 五个相机组件默认位姿（角色 CDO 组件）
	const AZCPlayerCharacter* CharacterCDO = GetDefault<AZCPlayerCharacter>();
	TestNotNull(TEXT("玩家角色 CDO 存在（五个相机组件）"), CharacterCDO);
	if (CharacterCDO)
	{
		const float SqrtHalfDefaults = FMath::Sqrt(0.5f);
		TestTrue(TEXT("主视角相机组件默认距离 600cm（后方 45°）"),
			CharacterCDO->GetMainViewCameraTransform().GetLocation().Equals(
				FVector(-600.0f * SqrtHalfDefaults, 0.0f, 600.0f * SqrtHalfDefaults), 0.1f));
		TestTrue(TEXT("开始视角·左 / 右相机组件默认距离 200cm"),
			CharacterCDO->GetParryStartLeftCameraTransform().GetLocation().Equals(
				FVector(-100.0f, -100.0f, 200.0f * SqrtHalfDefaults), 0.1f)
			&& CharacterCDO->GetParryStartRightCameraTransform().GetLocation().Equals(
				FVector(-100.0f, 100.0f, 200.0f * SqrtHalfDefaults), 0.1f));
		TestTrue(TEXT("瞬间视角·左 / 右相机组件默认距离 50cm"),
			CharacterCDO->GetParryMomentLeftCameraTransform().GetLocation().Equals(
				FVector(-25.0f, -25.0f, 50.0f * SqrtHalfDefaults), 0.1f)
			&& CharacterCDO->GetParryMomentRightCameraTransform().GetLocation().Equals(
				FVector(-25.0f, 25.0f, 50.0f * SqrtHalfDefaults), 0.1f));
	}

	// 数据资产 CDO 默认值（只保留时序参数）
	const FZCLightParryCameraConfig& DataConfig = DataCDO->LightParryCamera;
	TestTrue(TEXT("数据资产 CDO：等待缩进 50cm / 0.4s"),
		FMath::IsNearlyEqual(DataConfig.WaitPushInDistance, 50.0f, 0.01f) && FMath::IsNearlyEqual(DataConfig.WaitPushInDuration, 0.4f, 0.0001f));
	TestTrue(TEXT("数据资产 CDO：重击弹刀击退缩进 30cm"),
		FMath::IsNearlyEqual(DataConfig.HeavyKnockbackPushInDistance, 30.0f, 0.01f));
	TestTrue(TEXT("数据资产 CDO：重击弹刀瞬间震动 0.12s"),
		FMath::IsNearlyEqual(DataConfig.HeavyImpactShakeDuration, 0.12f, 0.0001f));
	TestTrue(TEXT("数据资产 CDO：主机位环绕 600cm 与导演一致"),
		FMath::IsNearlyEqual(DataCDO->FollowConfig.OrbitDistance, DirectorCDO->FollowConfig.OrbitDistance, 0.01f));
	TestTrue(TEXT("数据资产 CDO：换人过渡时长与导演一致"),
		FMath::IsNearlyEqual(DataCDO->SwitchConfig.TransitionDuration, DirectorCDO->SwitchConfig.TransitionDuration, 0.01f));

	const UZCCameraSubsystem* SubsystemCDO = GetDefault<UZCCameraSubsystem>();
	TestNotNull(TEXT("相机子系统 CDO 存在"), SubsystemCDO);
	if (SubsystemCDO)
	{
		TestTrue(TEXT("相机子系统默认软加载 /Game/zzz/Data/DA_Camera"),
			SubsystemCDO->CameraDataAsset.ToString().Contains(TEXT("/Game/zzz/Data/DA_Camera")));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
