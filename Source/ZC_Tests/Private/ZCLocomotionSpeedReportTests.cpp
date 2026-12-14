// Copyright (c) ZenlessCombat. All Rights Reserved.

/**
 * 工具：量出移动动画的根运动速度，用于配置 BlendSpace 轴与角色移动速度。
 *
 * 测试路径故意不叫 ZC.*，避免日常 `Automation RunTests ZC` 每次都加载这些动画资产；
 * 需要重新量时单独跑：-ExecCmds="Automation RunTests Locomotion.ReportSpeeds; Quit"
 */

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimationAsset.h"
#include "Animation/AnimSequence.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCLocomotionSpeedReportTest,
	"Locomotion.ReportSpeeds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCLocomotionSpeedReportTest::RunTest(const FString& Parameters)
{
	struct FEntry
	{
		const TCHAR* Name;
		const TCHAR* Path;
	};

	static const FEntry Entries[] = {
		{ TEXT("Idle"),       TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/SK_Anbi01_Anbi_Idle.SK_Anbi01_Anbi_Idle") },
		{ TEXT("Walk"),       TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/SK_Anbi02_Anbi_Walk.SK_Anbi02_Anbi_Walk") },
		{ TEXT("Walk_Start"), TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/SK_Anbi02_Anbi_Walk_Start.SK_Anbi02_Anbi_Walk_Start") },
		{ TEXT("Run"),        TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/SK_Anbi02_Anbi_Run.SK_Anbi02_Anbi_Run") },
		{ TEXT("Run_End"),    TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/SK_Anbi02_Anbi_Run_End.SK_Anbi02_Anbi_Run_End") },
		{ TEXT("TurnBack"),   TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/SK_Anbi02_Anbi_TurnBack.SK_Anbi02_Anbi_TurnBack") },
	};

	for (const FEntry& Entry : Entries)
	{
		UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, Entry.Path);
		if (!Sequence)
		{
			UE_LOG(LogTemp, Display, TEXT("[Locomotion] %s 加载失败：%s"), Entry.Name, Entry.Path);
			continue;
		}

		const double Length = Sequence->GetPlayLength();
		if (Length <= KINDA_SMALL_NUMBER)
		{
			UE_LOG(LogTemp, Display, TEXT("[Locomotion] %s 长度为 0"), Entry.Name);
			continue;
		}

		FAnimExtractContext Context;
		const FTransform RootMotion = Sequence->ExtractRootMotionFromRange(0.0, Length, Context);
		const FVector Delta = RootMotion.GetTranslation();
		const double Speed = Delta.Size2D() / Length;

		// 分段速度曲线：每 1/8 时长里根运动的水平速度，判断是否匀速
		{
			const int32 Pieces = 8;
			FString Profile;
			for (int32 Piece = 0; Piece < Pieces; ++Piece)
			{
				const double T0 = Length * Piece / Pieces;
				const double T1 = Length * (Piece + 1) / Pieces;
				FAnimExtractContext PieceContext;
				const FVector PieceDelta = Sequence->ExtractRootMotionFromRange(T0, T1, PieceContext).GetTranslation();
				Profile += FString::Printf(TEXT("%.0f "), PieceDelta.Size2D() / (T1 - T0));
			}
			UE_LOG(LogTemp, Display, TEXT("[Locomotion] %-10s 分段速度(cm/s)：%s"), Entry.Name, *Profile);
		}

		UE_LOG(LogTemp, Display,
			TEXT("[Locomotion] %-10s 长度=%.2fs 根位移=(X=%.1f Y=%.1f Z=%.1f) 水平距离=%.1fcm 平均速度=%.0f cm/s 根运动=%s"),
			Entry.Name, Length, Delta.X, Delta.Y, Delta.Z, Delta.Size2D(), Speed,
			Sequence->bEnableRootMotion ? TEXT("开") : TEXT("关"));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
