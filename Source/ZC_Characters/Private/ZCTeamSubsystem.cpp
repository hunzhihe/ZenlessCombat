// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCTeamSubsystem.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GA_Parry_H.h"
#include "GA_Parry_L.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "ZCAttributeSet.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCBaseCharacter.h"
#include "ZCCombatComponent.h"
#include "ZCDodgeAbility.h"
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
	LastSwitchTimeSeconds = -1000000.0f;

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
	LastSwitchTimeSeconds = -1000000.0f;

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

bool UZCTeamSubsystem::ShouldDodgeInsteadOfSwitch(int32 SupportPoints, bool bEnemyWindingUp)
{
	// 支援点耗尽（0）且敌人正在前摇：换人键不再换人，改为触发闪避 GA 应急
	return bEnemyWindingUp && SupportPoints <= 0;
}

bool UZCTeamSubsystem::IsSwitchCooldownActive(float NowSeconds, float LastSwitchTimeSeconds, float CooldownSeconds)
{
	if (CooldownSeconds <= 0.0f)
	{
		return false;
	}
	const float Elapsed = NowSeconds - LastSwitchTimeSeconds;
	// Elapsed < 0 视为无效/尚未换过（初始极值或时间回退），不处于冷却
	return Elapsed >= 0.0f && Elapsed < CooldownSeconds;
}

TSubclassOf<UZCGameplayAbility> UZCTeamSubsystem::SelectAssistParryAbilityClass(bool bEnemyHeavyWindup)
{
	// 重攻击前摇 → GA_Parry_H（AMT_Parry_H）；轻攻击前摇 → GA_Parry_L（AMT_Parry_L）
	return bEnemyHeavyWindup
		? TSubclassOf<UZCGameplayAbility>(UGA_Parry_H::StaticClass())
		: TSubclassOf<UZCGameplayAbility>(UGA_Parry_L::StaticClass());
}

float UZCTeamSubsystem::GetSwitchCooldownRemaining() const
{
	const float NowSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	if (!IsSwitchCooldownActive(NowSeconds, LastSwitchTimeSeconds, SwitchCooldown))
	{
		return 0.0f;
	}
	return FMath::Max(0.0f, SwitchCooldown - (NowSeconds - LastSwitchTimeSeconds));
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

FVector UZCTeamSubsystem::ComputeLightParryApproachLocation(const FVector& OutgoingLocation, const FVector& OutgoingForward, float ApproachDistance)
{
	const FVector Forward = OutgoingForward.GetSafeNormal2D();
	const float Distance = FMath::Max(ApproachDistance, 0.0f);
	// 水平正后方（俯仰不影响站位）
	return OutgoingLocation - Forward * Distance;
}

FVector UZCTeamSubsystem::ComputeHeavyParryStandLocation(const FVector& OutgoingLocation, const FVector& OutgoingForward, const FVector& EnemyLocation, const FVector& EnemyForward, float HeavyAttackMaxReach)
{
	const FVector OutForward = OutgoingForward.GetSafeNormal2D();
	const FVector EnemyFwd = EnemyForward.GetSafeNormal2D();
	if (OutForward.IsNearlyZero() || EnemyFwd.IsNearlyZero())
	{
		return OutgoingLocation;
	}

	// 敌人前向攻击判定轴的最远点（轴上末端，不含球半径）
	const FVector FarthestPoint = EnemyLocation + EnemyFwd * FMath::Max(HeavyAttackMaxReach, 0.0f);
	// 把最远点投影到 A 的正后方轴：B = A - OutForward * d
	const float Distance = FMath::Max(0.0f, FVector::DotProduct(FarthestPoint - OutgoingLocation, -OutForward));
	return OutgoingLocation - OutForward * Distance;
}

FRotator UZCTeamSubsystem::ComputeParryFacingRotation(const FVector& IncomingLocation, const FVector& EnemyLocation, float FallbackYaw)
{
	const FVector ToEnemy = EnemyLocation - IncomingLocation;
	if (ToEnemy.SizeSquared2D() <= KINDA_SMALL_NUMBER * KINDA_SMALL_NUMBER)
	{
		return FRotator(0.0f, FallbackYaw, 0.0f);
	}
	return FRotator(0.0f, ToEnemy.Rotation().Yaw, 0.0f);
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
	bool bOutHeavy = false;
	return FindAssistThreat(Member, bOutHeavy);
}

bool UZCTeamSubsystem::FindAssistThreat(const AZCPlayerCharacter* Member, bool& bOutHeavy) const
{
	bOutHeavy = false;
	return FindAssistThreatActor(Member, bOutHeavy) != nullptr;
}

AActor* UZCTeamSubsystem::FindAssistThreatActor(const AZCPlayerCharacter* Member, bool& bOutHeavy) const
{
	bOutHeavy = false;

	const UWorld* World = GetWorld();
	if (!World || !Member)
	{
		return nullptr;
	}

	AActor* FirstLightThreat = nullptr;
	const FVector MemberLocation = Member->GetActorLocation();
	for (TActorIterator<AActor> It(const_cast<UWorld*>(World)); It; ++It)
	{
		AActor* Actor = *It;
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

		if (AssistThreatRange > 0.0f && FVector::Dist2D(Actor->GetActorLocation(), MemberLocation) > AssistThreatRange)
		{
			continue;
		}

		// 重攻击前摇优先（同时有轻/重多个前摇时选重弹刀 GA / 重击弹刀站位）
		if (ASC->HasMatchingGameplayTag(ZCGameplayTags::State_EnemyWindup_Heavy))
		{
			bOutHeavy = true;
			return Actor;
		}
		if (!FirstLightThreat)
		{
			FirstLightThreat = Actor;
		}
	}
	return FirstLightThreat;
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

	// 支援点为 0 且敌人正在前摇：Q/E 不换人，改为由当前角色触发闪避 GA
	// （闪避 GA 会走前摇闪避登记：前摇 1s 内按闪避即算闪避成功，接触点按完美闪避结算 + 开闪避反击窗口）
	{
		bool bThreatHeavyDummy = false;
		const AActor* WindupThreat = FindAssistThreatActor(Outgoing, bThreatHeavyDummy);
		const UZCAttributeSet* OutgoingAttributesForDodge = Outgoing->GetZCAttributeSet();
		const int32 SupportPointsForDodge = OutgoingAttributesForDodge
			? FMath::FloorToInt(OutgoingAttributesForDodge->GetSupportPoints()) : 0;
		if (ShouldDodgeInsteadOfSwitch(SupportPointsForDodge, WindupThreat != nullptr))
		{
			UZCAbilitySystemComponent* OutgoingASCWritable = Outgoing->GetZCAbilitySystemComponent();
			const bool bDodgeActivated = OutgoingASCWritable
				&& OutgoingASCWritable->TryActivateAbilityByClassSafe(UZCDodgeAbility::StaticClass());
			UE_LOG(LogZCCharacter, Log,
				TEXT("[支援] 支援点为 0，敌人前摇期间按换人键：不换人，改为触发 %s 的闪避 GA（%s）"),
				*Outgoing->GetName(), bDodgeActivated ? TEXT("已触发") : TEXT("激活失败（受击/锁定动作中）"));
			return false;
		}
	}

	// 换人冷却：一次成功换人后 SwitchCooldown 秒内拒绝再次换人（防止误触/连按连续换人）
	{
		const float NowSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
		if (IsSwitchCooldownActive(NowSeconds, LastSwitchTimeSeconds, SwitchCooldown))
		{
			UE_LOG(LogZCCharacter, Log, TEXT("[小队] 换人被拒绝（%d → %d）：换人冷却中（剩余 %.2fs）"),
				ActiveIndex + 1, TargetIndex + 1, GetSwitchCooldownRemaining());
			return false;
		}
	}

	const UZCAbilitySystemComponent* OutgoingASC = Outgoing->GetZCAbilitySystemComponent();
	const UZCAbilitySystemComponent* IncomingASC = Incoming->GetZCAbilitySystemComponent();

	const bool bOutgoingAlive = OutgoingASC && !OutgoingASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead);
	const bool bIncomingAlive = IncomingASC && !IncomingASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead);

	// 锁定动作：终结技 / 连携 / 支援突击 / 重击弹刀定格击退 期间不可换人（可取消的普通攻击、特殊技、闪避、招架、收招可被换人取消）
	const bool bOutgoingLocked = OutgoingASC && (OutgoingASC->HasMatchingGameplayTag(ZCGameplayTags::State_Ultimating)
		|| OutgoingASC->HasMatchingGameplayTag(ZCGameplayTags::State_ChainAttacking)
		|| OutgoingASC->HasMatchingGameplayTag(ZCGameplayTags::State_AssistAttacking)
		|| OutgoingASC->HasMatchingGameplayTag(ZCGameplayTags::State_AssistParryKnockback));

	if (!CanSwitchCharacter(ActiveIndex, TargetIndex, TeamMembers.Num(), bOutgoingAlive, bIncomingAlive, bOutgoingLocked))
	{
		UE_LOG(LogZCCharacter, Log, TEXT("[小队] 换人被拒绝（%d → %d）：当前存活=%d 目标存活=%d 锁定动作中=%d"),
			ActiveIndex + 1, TargetIndex + 1, bOutgoingAlive ? 1 : 0, bIncomingAlive ? 1 : 0, bOutgoingLocked ? 1 : 0);
		return false;
	}

	// 上一轮换人弹刀窗口若还开着（场上角色即将换下），先清掉旧窗口
	ClearAssistParryWindow();

	// 极限支援判定：附近有敌人前摇 且 支援点 ≥ 1 → 本次换人触发换人弹刀；
	// 并根据敌人前摇的轻重（重攻击额外带 State.EnemyWindup.Heavy）选择 GA_Parry_H / GA_Parry_L
	const UZCAttributeSet* OutgoingAttributes = Outgoing->GetZCAttributeSet();
	const int32 SupportPoints = OutgoingAttributes ? FMath::FloorToInt(OutgoingAttributes->GetSupportPoints()) : 0;
	bool bEnemyHeavyWindup = false;
	AActor* ThreatActor = FindAssistThreatActor(Outgoing, bEnemyHeavyWindup);
	const bool bEnemyWindingUp = ThreatActor != nullptr;
	const bool bAssistParry = CanTriggerAssistParry(SupportPoints, bEnemyWindingUp);
	const TSubclassOf<UZCGameplayAbility> AssistParryAbilityClass = SelectAssistParryAbilityClass(bEnemyHeavyWindup);

	APlayerController* PlayerController = Cast<APlayerController>(Outgoing->GetController());
	if (!PlayerController)
	{
		UE_LOG(LogZCCharacter, Warning, TEXT("[小队] 切换失败：当前上场角色没有 PlayerController"));
		return false;
	}

	const int32 FromIndex = ActiveIndex;
	const FTransform SwitchTransform = Outgoing->GetActorTransform();
	const FVector OutgoingLocation = SwitchTransform.GetLocation();
	const FVector OutgoingForward = SwitchTransform.GetRotation().GetForwardVector();
	FRotator IncomingRotation(0.0f, SwitchTransform.Rotator().Yaw, 0.0f);
	FVector IncomingLocation = ComputeSwitchEntryLocation(
		OutgoingLocation, IncomingRotation, bReverseOrder, SwitchInBackOffset, SwitchInSideOffset);

	// 换人弹刀不走普通换人的左/右后侧入场，B 的落点按弹刀类型统一计算：
	//   B 在 A 正后方（A 朝向的反方向），且位于敌人当前攻击判定沿敌人前向的最远处
	//   （轻攻击：ForwardOffset + AttackRange；重攻击：ForwardOffset + HeavyAttackRange）。
	//   A 退场：轻击 / 重击弹刀均保留退场根运动位移（MOVE_Flying 承载根运动）。
	if (bAssistParry)
	{
		if (ThreatActor)
		{
			const UZCCombatComponent* EnemyCombat = ThreatActor->FindComponentByClass<UZCCombatComponent>();
			const float EnemyAttackMaxReach = EnemyCombat ? EnemyCombat->GetCurrentAttackMaxReach() : 0.0f;
			IncomingLocation = ComputeHeavyParryStandLocation(
				OutgoingLocation, OutgoingForward,
				ThreatActor->GetActorLocation(), ThreatActor->GetActorForwardVector(), EnemyAttackMaxReach);
			UE_LOG(LogZCCharacter, Log,
				TEXT("[支援] %s弹刀站位：B 在 A 正后方、敌人（%s）攻击判定最远处 —— A=%s B=%s（距 A %.0f cm，敌人当前判定最远 %.0f cm）"),
				bEnemyHeavyWindup ? TEXT("重击") : TEXT("轻击"),
				*ThreatActor->GetName(), *OutgoingLocation.ToCompactString(), *IncomingLocation.ToCompactString(),
				FVector::Dist2D(OutgoingLocation, IncomingLocation), EnemyAttackMaxReach);
		}

		// 换人弹刀入场朝向：B 面向被弹刀敌人（水平 Yaw；弹刀蒙太奇/根运动因此正对敌人方向）
		if (ThreatActor)
		{
			const float FallbackYaw = SwitchTransform.Rotator().Yaw;
			IncomingRotation = ComputeParryFacingRotation(IncomingLocation, ThreatActor->GetActorLocation(), FallbackYaw);
			UE_LOG(LogZCCharacter, Log,
				TEXT("[支援] 换人弹刀入场朝向：B 面向敌人 %s（Yaw %.1f°）"), *ThreatActor->GetName(), IncomingRotation.Yaw);
		}
	}

	// 记录旧角色此刻的移动档位（walk/run）：新角色开始移动时继承（A 奔跑换人后 B 也直接奔跑，反之行走）
	const bool bOutgoingWasRunning = Outgoing->IsRunningLocomotion();

	// 1) 下场角色：取消所有动作与窗口，停止位移；进入待退场（保持显示站定、无碰撞、无敌、停用移动），
	//    普通换人时与 B 的入场同步播放退场（在下方 OnTeamSwitched 之后一起触发）
	Outgoing->PrepareForSwitchOut();
	Outgoing->PrepareSwitchOutStandby();

	// 2) 上场角色：移到入场位置（顺序=E 右后方 / 逆序=Q 左后方，面向与下场角色一致），恢复显示/碰撞/移动；
	//    被替换角色不位移，因此恰好位于新角色的另一侧前方（顺序=左前方 / 逆序=右前方）
	Incoming->SetActorLocationAndRotation(IncomingLocation, IncomingRotation, false, nullptr, ETeleportType::TeleportPhysics);
	Incoming->SetTeamDormant(false);

	// 继承旧角色的移动档位：B 入场后一旦按住/推动方向键开始移动，就按 A 当时的 walk/run 档位起步
	// （换人弹刀由弹刀 GA 接管动作，不继承移动档位）
	if (!bAssistParry)
	{
		Incoming->InheritLocomotionState(bOutgoingWasRunning);
	}

	// 3) 接管控制权：Possess 内部会自动 UnPossess 旧 Pawn（其 UnPossessed 摘掉旧输入映射），
	//    并触发新 Pawn 的 PawnClientRestart（挂新输入映射、绑定输入）。
	//    镜头由表现层独立相机系统接管（UZCCameraSubsystem 已关闭 PlayerController 自动切镜头并持有 ViewTarget=相机导演）：
	//    P1 普通换人：按下换人键后相机立即切到 B 的主机位（同样 600cm 环绕距离 + 当前环绕视角），
	//    视角继承靠"Possess 前后保存/恢复 ControlRotation"实现（Possess 会把俯仰归零；
	//    相机导演用 ControlRotation + 默认 -45° 俯仰计算环绕角，所以换人前鼠标拉到正上方，换人后 B 仍是正上方俯视）。
	const FRotator ControlRotationBeforeSwitch = PlayerController->GetControlRotation();
	PlayerController->Possess(Incoming);
	PlayerController->SetControlRotation(ControlRotationBeforeSwitch);

	// 4) 全队共享资源随上场角色走（喧响值 / 支援点）；HP 与能量保持各自独立
	TransferSharedResources(Outgoing, Incoming);

	ActiveIndex = TargetIndex;

	// 通知表现层（相机系统）换人：相机立即切到 B 的主机位并继承当前视角
	OnTeamSwitched.Broadcast(FromIndex, TargetIndex);

	// 5) 换人表现顺序：
	//    普通换人：B 入场蒙太奇 AMT_SwitchIn_Normal 与 A 退场蒙太奇 AMT_SwitchOut_Normal 同步开始播放
	//    （A 待退期间保持显示/无碰撞/无敌/停用移动，退场由根运动带走）；
	//    换人弹刀：A 同样播退场蒙太奇 AMT_SwitchOut_Normal，B 触发对应的弹刀 GA（轻攻击 → GA_Parry_L / 重攻击 → GA_Parry_H）
	//    —— GA 自己播弹刀蒙太奇（AMT_Parry_L / AMT_Parry_H）并开启招架窗口（State.Parrying + State.AssistParry）
	if (bAssistParry)
	{
		// A 退场表现：轻击 / 重击弹刀都保留退场根运动位移（MOVE_Flying 承载根运动）
		Outgoing->BeginSwitchOutExit(/*bApplyRootMotion=*/true);

		UZCAttributeSet* IncomingAttributes = Incoming->GetZCAttributeSet();
		UZCAbilitySystemComponent* IncomingParryASC = Incoming->GetZCAbilitySystemComponent();
		if (IncomingAttributes && IncomingParryASC)
		{
			const float PointsBefore = IncomingAttributes->GetSupportPoints();
			const float PointsAfter = FMath::Max(PointsBefore - 1.0f, 0.0f);
			IncomingParryASC->SetNumericAttributeBase(UZCAttributeSet::GetSupportPointsAttribute(), PointsAfter);
			UE_LOG(LogZCCharacter, Log, TEXT("[支援] 极限支援（换人弹刀）：%s 消耗 1 支援点（%.0f → %.0f）"),
				*Incoming->GetName(), PointsBefore, PointsAfter);
		}

		// B 触发弹刀 GA：重攻击前摇 → GA_Parry_H（AMT_Parry_H），轻攻击前摇 → GA_Parry_L（AMT_Parry_L）
		const TSubclassOf<UGameplayAbility> ParryAbilityClass = AssistParryAbilityClass;
		const bool bParryActivated = IncomingParryASC && ParryAbilityClass
			&& IncomingParryASC->TryActivateAbilityByClassSafe(ParryAbilityClass);
		UE_LOG(LogZCCharacter, Log, TEXT("[支援] 换人弹刀：%s 触发 %s（敌人前摇=%s攻击）"),
			*Incoming->GetName(),
			ParryAbilityClass ? *ParryAbilityClass.Get()->GetName() : TEXT("无"),
			bEnemyHeavyWindup ? TEXT("重") : TEXT("轻"));
		if (!bParryActivated)
		{
			UE_LOG(LogZCCharacter, Warning, TEXT("[支援] 换人弹刀 GA 激活失败：%s（确认 DefaultAbilities 已授予 GA_Parry_L / GA_Parry_H）"),
				*Incoming->GetName());
		}
	}
	else
	{
		// P1 普通换人：B 入场与 A 退场同步开始（不再等 B 入场播完再退场）
		Incoming->PlaySwitchInAnimation(false);
		Outgoing->BeginSwitchOutExit();
	}

	UE_LOG(LogZCCharacter, Log, TEXT("[小队] 换人 %d → %d（%s）：%s 从%s入场（位置=%s），%s %s（%s）"),
		FromIndex + 1, TargetIndex + 1, bReverseOrder ? TEXT("Q/逆序") : TEXT("E/顺序"),
		*Incoming->GetName(), bReverseOrder ? TEXT("左后方") : TEXT("右后方"),
		*IncomingLocation.ToCompactString(), *Outgoing->GetName(),
		bAssistParry ? TEXT("同步退场") : TEXT("与入场同步退场"),
		bAssistParry ? TEXT("换人弹刀") : TEXT("普通换人"));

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

	// 记录成功换人时间：本次换人起 SwitchCooldown 秒内拒绝再次换人
	LastSwitchTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	UE_LOG(LogZCCharacter, Log, TEXT("[小队] 换人冷却开始：%.2fs 内不可再次换人"), SwitchCooldown);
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
