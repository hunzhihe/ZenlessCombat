// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCTeamSubsystem.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "ZCAttributeSet.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCBaseCharacter.h"
#include "ZCGameplayTags.h"
#include "ZCLogChannels.h"
#include "ZCPlayerCharacter.h"

bool UZCTeamSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	// 只在游戏 / PIE 世界创建；编辑器预览、关卡编辑器等世界不建小队
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		return World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE;
	}
	return false;
}

void UZCTeamSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (World->GetTimerManager().IsTimerActive(AssistParryTimerHandle))
		{
			World->GetTimerManager().ClearTimer(AssistParryTimerHandle);
		}
	}
	AssistParryMember = nullptr;
	TeamMembers.Reset();
	ActiveIndex = INDEX_NONE;

	Super::Deinitialize();
}

// ---------------------------------------------------------------------------
// 初始化
// ---------------------------------------------------------------------------

bool UZCTeamSubsystem::InitializeTeam(AZCPlayerCharacter* Leader)
{
	if (!Leader)
	{
		return false;
	}

	// 幂等：已经初始化过直接返回
	if (TeamMembers.Num() > 0)
	{
		return true;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	TeamMembers.Reset();
	TeamMembers.Add(Leader);
	ActiveIndex = 0;

	// 其余队员：用 Leader 的实际职业（含蓝图子类）生成，先放到 Leader 侧后方，
	// 隐藏 + 关闭碰撞 + 停用移动，等待换人时传送到上场角色位置
	for (int32 Index = 1; Index < DefaultTeamSize; ++Index)
	{
		const FVector SpawnLocation = Leader->GetActorLocation() + FVector(0.0f, -120.0f * Index, 0.0f);

		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParameters.Owner = nullptr;

		AZCPlayerCharacter* Member = World->SpawnActor<AZCPlayerCharacter>(
			Leader->GetClass(), SpawnLocation, Leader->GetActorRotation(), SpawnParameters);
		if (!Member)
		{
			UE_LOG(LogZCCharacter, Warning, TEXT("[小队] 生成第 %d 名队员失败"), Index + 1);
			continue;
		}

		Member->SetTeamDormant(true);
		TeamMembers.Add(Member);
	}

	UE_LOG(LogZCCharacter, Log, TEXT("[小队] 初始化完成：%d 人小队（1 号位=%s）"),
		TeamMembers.Num(), *Leader->GetName());

	LogTeamStatus();
	return TeamMembers.Num() > 0;
}

// ---------------------------------------------------------------------------
// 规则（纯逻辑）
// ---------------------------------------------------------------------------

bool UZCTeamSubsystem::CanSwitchCharacter(int32 FromIndex, int32 ToIndex, int32 InTeamSize, bool bFromAlive, bool bToAlive, bool bOutgoingLocked)
{
	if (InTeamSize <= 0)
	{
		return false;
	}
	if (FromIndex < 0 || FromIndex >= InTeamSize)
	{
		return false;
	}
	if (ToIndex < 0 || ToIndex >= InTeamSize)
	{
		return false;
	}
	if (FromIndex == ToIndex)
	{
		return false;
	}
	if (!bFromAlive || !bToAlive)
	{
		return false;
	}
	if (bOutgoingLocked)
	{
		return false;
	}
	return true;
}

bool UZCTeamSubsystem::CanTriggerAssistParry(int32 SupportPoints, bool bEnemyWindingUp)
{
	return bEnemyWindingUp && SupportPoints >= 1;
}

FVector UZCTeamSubsystem::ComputeSwitchEntryOffset(bool bReverseOrder, float BackOffset, float SideOffset)
{
	// 局部空间：X=角色前方，Y=角色右侧。
	// 顺序（E）→ 右后方：(-Back, +Side)；逆序（Q）→ 左后方：(-Back, -Side)
	const float Back = FMath::Max(BackOffset, 0.0f);
	const float Side = FMath::Max(SideOffset, 0.0f);
	return bReverseOrder ? FVector(-Back, -Side, 0.0f) : FVector(-Back, Side, 0.0f);
}

FVector UZCTeamSubsystem::ComputeSwitchEntryLocation(const FVector& OutgoingLocation, const FRotator& OutgoingRotation, bool bReverseOrder, float BackOffset, float SideOffset)
{
	const FRotator YawRotation(0.0f, OutgoingRotation.Yaw, 0.0f);
	const FVector LocalOffset = ComputeSwitchEntryOffset(bReverseOrder, BackOffset, SideOffset);
	return OutgoingLocation + YawRotation.RotateVector(LocalOffset);
}

// ---------------------------------------------------------------------------
// 查询
// ---------------------------------------------------------------------------

AZCPlayerCharacter* UZCTeamSubsystem::GetActiveMember() const
{
	return TeamMembers.IsValidIndex(ActiveIndex) ? TeamMembers[ActiveIndex].Get() : nullptr;
}

AZCPlayerCharacter* UZCTeamSubsystem::GetMember(int32 Index) const
{
	return TeamMembers.IsValidIndex(Index) ? TeamMembers[Index].Get() : nullptr;
}

bool UZCTeamSubsystem::IsAssistThreatActive(const AZCPlayerCharacter* Member) const
{
	const UWorld* World = GetWorld();
	if (!World || !Member)
	{
		return false;
	}

	const FVector MemberLocation = Member->GetActorLocation();
	for (TActorIterator<AActor> It(const_cast<UWorld*>(World)); It; ++It)
	{
		const AActor* Actor = *It;
		if (!Actor || Actor == Member)
		{
			continue;
		}

		// 敌人前摇标签：只认世界状态，不依赖 ZC_AI 具体类型（ZC_Characters 不反向依赖 ZC_AI）
		const IAbilitySystemInterface* ASI = Cast<IAbilitySystemInterface>(Actor);
		const UAbilitySystemComponent* ASC = ASI ? ASI->GetAbilitySystemComponent() : nullptr;
		if (!ASC || !ASC->HasMatchingGameplayTag(ZCGameplayTags::State_EnemyWindup))
		{
			continue;
		}

		if (AssistThreatRange <= 0.0f || FVector::Dist2D(Actor->GetActorLocation(), MemberLocation) <= AssistThreatRange)
		{
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// 换人
// ---------------------------------------------------------------------------

bool UZCTeamSubsystem::SwitchTo(int32 TargetIndex, bool bReverseOrder)
{
	if (!TeamMembers.IsValidIndex(TargetIndex) || !TeamMembers.IsValidIndex(ActiveIndex))
	{
		return false;
	}
	if (TargetIndex == ActiveIndex)
	{
		return false;
	}

	AZCPlayerCharacter* Outgoing = TeamMembers[ActiveIndex].Get();
	AZCPlayerCharacter* Incoming = TeamMembers[TargetIndex].Get();
	if (!IsValid(Outgoing) || !IsValid(Incoming))
	{
		UE_LOG(LogZCCharacter, Warning, TEXT("[小队] 切换失败：角色无效"));
		return false;
	}

	const UZCAbilitySystemComponent* OutgoingASC = Outgoing->GetZCAbilitySystemComponent();
	const UZCAbilitySystemComponent* IncomingASC = Incoming->GetZCAbilitySystemComponent();

	const bool bOutgoingAlive = OutgoingASC && !OutgoingASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead);
	const bool bIncomingAlive = IncomingASC && !IncomingASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead);

	// 锁定动作：终结技 / 连携 / 支援突击 期间不可换人（可取消的普通攻击、特殊技、闪避、招架、收招可被换人取消）
	const bool bOutgoingLocked = OutgoingASC && (OutgoingASC->HasMatchingGameplayTag(ZCGameplayTags::State_Ultimating)
		|| OutgoingASC->HasMatchingGameplayTag(ZCGameplayTags::State_ChainAttacking)
		|| OutgoingASC->HasMatchingGameplayTag(ZCGameplayTags::State_AssistAttacking));

	if (!CanSwitchCharacter(ActiveIndex, TargetIndex, TeamMembers.Num(), bOutgoingAlive, bIncomingAlive, bOutgoingLocked))
	{
		UE_LOG(LogZCCharacter, Log, TEXT("[小队] 换人被拒绝（%d → %d）：当前存活=%d 目标存活=%d 锁定动作中=%d"),
			ActiveIndex + 1, TargetIndex + 1, bOutgoingAlive ? 1 : 0, bIncomingAlive ? 1 : 0, bOutgoingLocked ? 1 : 0);
		return false;
	}

	// 上一轮换人弹刀窗口若还开着（场上角色即将换下），先清掉旧窗口
	ClearAssistParryWindow();

	// 极限支援判定：附近有敌人前摇 且 支援点 ≥ 1 → 本次换人触发换人弹刀
	const UZCAttributeSet* OutgoingAttributes = Outgoing->GetZCAttributeSet();
	const int32 SupportPoints = OutgoingAttributes ? FMath::FloorToInt(OutgoingAttributes->GetSupportPoints()) : 0;
	const bool bEnemyWindingUp = IsAssistThreatActive(Outgoing);
	const bool bAssistParry = CanTriggerAssistParry(SupportPoints, bEnemyWindingUp);

	APlayerController* PlayerController = Cast<APlayerController>(Outgoing->GetController());
	if (!PlayerController)
	{
		UE_LOG(LogZCCharacter, Warning, TEXT("[小队] 切换失败：当前上场角色没有 PlayerController"));
		return false;
	}

	const int32 FromIndex = ActiveIndex;
	const FTransform SwitchTransform = Outgoing->GetActorTransform();
	const FRotator IncomingRotation(0.0f, SwitchTransform.Rotator().Yaw, 0.0f);
	const FVector IncomingLocation = ComputeSwitchEntryLocation(
		SwitchTransform.GetLocation(), IncomingRotation, bReverseOrder, SwitchInBackOffset, SwitchInSideOffset);

	// 1) 下场角色：取消所有动作与窗口，停止位移；随后原地进入退场表现
	//    （保持显示、播放退场动画 SwitchOut_Normal、关闭碰撞、无敌、停用移动，播完自动隐藏休眠）
	Outgoing->PrepareForSwitchOut();
	Outgoing->BeginSwitchOutExit();

	// 2) 上场角色：移到入场位置（顺序=E 右后方 / 逆序=Q 左后方，面向与下场角色一致），恢复显示/碰撞/移动；
	//    被替换角色不位移，因此恰好位于新角色的另一侧前方（顺序=左前方 / 逆序=右前方）
	Incoming->SetActorLocationAndRotation(IncomingLocation, IncomingRotation, false, nullptr, ETeleportType::TeleportPhysics);
	Incoming->SetTeamDormant(false);

	// 3) 接管控制权：Possess 内部会自动 UnPossess 旧 Pawn（其 UnPossessed 摘掉旧输入映射），
	//    并触发新 Pawn 的 PawnClientRestart（挂新输入映射、绑定输入）。
	//    镜头：暂时关闭自动切镜头，避免 Possess 直接把 ViewTarget 硬切到新角色。
	//    关键：APlayerController::OnUnPossess 在 ViewTarget==旧 Pawn 时会执行 SetViewTarget(this)，
	//    把观察者镜头临时换到 PlayerController 本体（位置在原出生点=角色身体中间）；
	//    bFollowIncomingWithCamera=false（默认）时必须在 Possess 后把 ViewTarget 还原为原目标并恢复原控制旋转 ——
	//    视角完全不动，方便在编辑器 / PIE 里从任意角度（例如正上方）观察入场与退场动画；
	//    true 时才过渡到新角色相机。
	AActor* const PreviousViewTarget = PlayerController->GetViewTarget();
	const FRotator PreviousControlRotation = PlayerController->GetControlRotation();
	const bool bPrevAutoManageCamera = PlayerController->bAutoManageActiveCameraTarget;
	PlayerController->bAutoManageActiveCameraTarget = false;
	PlayerController->Possess(Incoming);
	PlayerController->bAutoManageActiveCameraTarget = bPrevAutoManageCamera;

	if (bFollowIncomingWithCamera)
	{
		PlayerController->SetControlRotation(FRotator(0.0f, IncomingRotation.Yaw, 0.0f));
		if (SwitchCameraBlendTime > 0.0f)
		{
			PlayerController->SetViewTargetWithBlend(Incoming, SwitchCameraBlendTime, VTBlend_Cubic);
		}
		else
		{
			PlayerController->SetViewTarget(Incoming);
		}
	}
	else
	{
		// Possess 内部会把控制旋转设为新 Pawn 朝向；这里恢复成 Possess 前的值，保证相机朝向不跳
		PlayerController->SetControlRotation(PreviousControlRotation);

		// Possess → UnPossess 会把 ViewTarget 改成 PlayerController 本体；还原成换人前的相机目标，视角原地不动
		if (IsValid(PreviousViewTarget) && PlayerController->GetViewTarget() != PreviousViewTarget)
		{
			PlayerController->SetViewTarget(PreviousViewTarget);
			UE_LOG(LogZCCharacter, Log, TEXT("[小队] 换人保持观察视角：ViewTarget 还原为 %s（不切换/不混合镜头）"),
				*PreviousViewTarget->GetName());
		}
	}

	// 4) 全队共享资源随上场角色走（喧响值 / 支援点）；HP 与能量保持各自独立
	TransferSharedResources(Outgoing, Incoming);

	ActiveIndex = TargetIndex;

	// 5) 换人弹刀：消耗 1 支援点 + 播 Parry_H 换人弹刀动画 + 开启招架窗口；否则播普通入场动画
	if (bAssistParry)
	{
		UZCAttributeSet* IncomingAttributes = Incoming->GetZCAttributeSet();
		UZCAbilitySystemComponent* IncomingASCWritable = Incoming->GetZCAbilitySystemComponent();
		if (IncomingAttributes && IncomingASCWritable)
		{
			const float PointsBefore = IncomingAttributes->GetSupportPoints();
			const float PointsAfter = FMath::Max(PointsBefore - 1.0f, 0.0f);
			IncomingASCWritable->SetNumericAttributeBase(UZCAttributeSet::GetSupportPointsAttribute(), PointsAfter);
			UE_LOG(LogZCCharacter, Log, TEXT("[支援] 极限支援（换人弹刀）：%s 消耗 1 支援点（%.0f → %.0f）"),
				*Incoming->GetName(), PointsBefore, PointsAfter);
		}

		Incoming->PlaySwitchInAnimation(true);
		StartAssistParryWindow(Incoming);
	}
	else
	{
		Incoming->PlaySwitchInAnimation(false);
	}

	OnTeamSwitched.Broadcast(FromIndex, TargetIndex);

	UE_LOG(LogZCCharacter, Log, TEXT("[小队] 换人 %d → %d（%s）：%s 从%s入场（位置=%s），%s 原地退场（%s）"),
		FromIndex + 1, TargetIndex + 1, bReverseOrder ? TEXT("Q/逆序") : TEXT("E/顺序"),
		*Incoming->GetName(), bReverseOrder ? TEXT("左后方") : TEXT("右后方"),
		*IncomingLocation.ToCompactString(), *Outgoing->GetName(),
		bAssistParry ? TEXT("换人弹刀/普通退场") : TEXT("普通退场"));

#if !UE_BUILD_SHIPPING
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.5f, bAssistParry ? FColor::Orange : FColor::Cyan,
			FString::Printf(TEXT("[小队] %s 上场（%d/%d，%s入场）%s"),
				*Incoming->GetName(), TargetIndex + 1, TeamMembers.Num(),
				bReverseOrder ? TEXT("左后方") : TEXT("右后方"),
				bAssistParry ? TEXT(" 极限支援·换人弹刀！") : TEXT("")));
	}
#endif

	return true;
}

bool UZCTeamSubsystem::SwitchNext()
{
	const int32 TeamCount = TeamMembers.Num();
	if (TeamCount <= 1 || !TeamMembers.IsValidIndex(ActiveIndex))
	{
		return false;
	}

	// 找下一个存活队员（顺序循环；跳过已阵亡的）
	for (int32 Offset = 1; Offset < TeamCount; ++Offset)
	{
		const int32 Candidate = (ActiveIndex + Offset) % TeamCount;
		const AZCPlayerCharacter* Member = TeamMembers[Candidate];
		const UZCAbilitySystemComponent* ASC = Member ? Member->GetZCAbilitySystemComponent() : nullptr;
		if (ASC && !ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead))
		{
			return SwitchTo(Candidate, /*bReverseOrder=*/false);
		}
	}
	return false;
}

bool UZCTeamSubsystem::SwitchPrevious()
{
	const int32 TeamCount = TeamMembers.Num();
	if (TeamCount <= 1 || !TeamMembers.IsValidIndex(ActiveIndex))
	{
		return false;
	}

	// 找上一个存活队员（逆序循环；跳过已阵亡的）
	for (int32 Offset = 1; Offset < TeamCount; ++Offset)
	{
		const int32 Candidate = (ActiveIndex - Offset + TeamCount) % TeamCount;
		const AZCPlayerCharacter* Member = TeamMembers[Candidate];
		const UZCAbilitySystemComponent* ASC = Member ? Member->GetZCAbilitySystemComponent() : nullptr;
		if (ASC && !ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead))
		{
			return SwitchTo(Candidate, /*bReverseOrder=*/true);
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// 共享资源 / 换人弹刀窗口
// ---------------------------------------------------------------------------

void UZCTeamSubsystem::TransferSharedResources(AZCBaseCharacter* Outgoing, AZCBaseCharacter* Incoming)
{
	if (!Outgoing || !Incoming)
	{
		return;
	}

	UZCAttributeSet* OutgoingAttributes = Outgoing->GetZCAttributeSet();
	UZCAttributeSet* IncomingAttributes = Incoming->GetZCAttributeSet();
	UZCAbilitySystemComponent* OutgoingASC = Outgoing->GetZCAbilitySystemComponent();
	UZCAbilitySystemComponent* IncomingASC = Incoming->GetZCAbilitySystemComponent();
	if (!OutgoingAttributes || !IncomingAttributes || !OutgoingASC || !IncomingASC)
	{
		return;
	}

	// 喧响值（全队共享，终结技释放依据）：搬到上场角色，下场清零
	const float Decibel = OutgoingAttributes->GetDecibel();
	IncomingASC->SetNumericAttributeBase(UZCAttributeSet::GetDecibelAttribute(), Decibel);
	OutgoingASC->SetNumericAttributeBase(UZCAttributeSet::GetDecibelAttribute(), 0.0f);

	// 支援点（全队共享，换人弹刀消耗）：同样随上场角色走
	const float SupportPoints = OutgoingAttributes->GetSupportPoints();
	IncomingASC->SetNumericAttributeBase(UZCAttributeSet::GetSupportPointsAttribute(), SupportPoints);
	OutgoingASC->SetNumericAttributeBase(UZCAttributeSet::GetSupportPointsAttribute(), 0.0f);

	UE_LOG(LogZCCharacter, Log, TEXT("[小队] 共享资源转移 %s → %s：喧响 %.0f，支援点 %.0f（能量与 HP 各自独立）"),
		*Outgoing->GetName(), *Incoming->GetName(), Decibel, SupportPoints);
}

void UZCTeamSubsystem::StartAssistParryWindow(AZCPlayerCharacter* Member)
{
	ClearAssistParryWindow();

	UZCAbilitySystemComponent* ASC = Member ? Member->GetZCAbilitySystemComponent() : nullptr;
	if (!ASC)
	{
		return;
	}

	// 与普通招架共用 State.Parrying（伤害结算层看到它即进入弹刀判定），
	// State.AssistParry 用于区分"换人弹刀"，弹刀成功后据此开启支援追击窗口
	ASC->AddLooseGameplayTag(ZCGameplayTags::State_Parrying);
	ASC->AddLooseGameplayTag(ZCGameplayTags::State_AssistParry);
	AssistParryMember = Member;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			AssistParryTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCTeamSubsystem::ClearAssistParryWindow),
			FMath::Max(AssistParryWindow, 0.05f),
			false);
	}

	UE_LOG(LogZCCharacter, Log, TEXT("[支援] %s 进入换人弹刀窗口（%.2fs）"),
		*Member->GetName(), AssistParryWindow);
}

void UZCTeamSubsystem::ClearAssistParryWindow()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AssistParryTimerHandle);
	}

	if (AZCPlayerCharacter* Member = AssistParryMember.Get())
	{
		if (UZCAbilitySystemComponent* ASC = Member->GetZCAbilitySystemComponent())
		{
			ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Parrying);
			ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_AssistParry);
		}
	}
	AssistParryMember = nullptr;
}

// ---------------------------------------------------------------------------
// 调试
// ---------------------------------------------------------------------------

void UZCTeamSubsystem::LogTeamStatus() const
{
	UE_LOG(LogZCCharacter, Log, TEXT("[小队] 当前 %d 人小队，上场=%d 号位"), TeamMembers.Num(), ActiveIndex + 1);

	for (int32 Index = 0; Index < TeamMembers.Num(); ++Index)
	{
		const AZCPlayerCharacter* Member = TeamMembers[Index].Get();
		if (!Member)
		{
			UE_LOG(LogZCCharacter, Log, TEXT("  #%d：无效"), Index + 1);
			continue;
		}

		const UZCAttributeSet* Attributes = Member->GetZCAttributeSet();
		const UZCAbilitySystemComponent* ASC = Member->GetZCAbilitySystemComponent();
		const bool bDead = ASC && ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead);

		UE_LOG(LogZCCharacter, Log,
			TEXT("  #%d %s%s：HP %.0f/%.0f 能量 %.0f/%.0f 喧响 %.0f/%.0f 支援点 %.0f/%.0f 死亡=%d"),
			Index + 1, (Index == ActiveIndex) ? TEXT("[上场] ") : TEXT(""), *Member->GetName(),
			Attributes ? Attributes->GetHealth() : 0.0f, Attributes ? Attributes->GetMaxHealth() : 0.0f,
			Attributes ? Attributes->GetEnergy() : 0.0f, Attributes ? Attributes->GetMaxEnergy() : 0.0f,
			Attributes ? Attributes->GetDecibel() : 0.0f, Attributes ? Attributes->GetMaxDecibel() : 0.0f,
			Attributes ? Attributes->GetSupportPoints() : 0.0f, Attributes ? Attributes->GetMaxSupportPoints() : 0.0f,
			bDead ? 1 : 0);
	}
}
