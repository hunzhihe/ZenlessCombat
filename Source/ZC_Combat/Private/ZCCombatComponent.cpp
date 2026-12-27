// Copyright (c) ZenlessCombat. All Rights Reserved.

/**
 * 战斗组件实现。
 *
 * 一次攻击的完整链路：
 *   角色朝向 → 计算扫描起点/终点 → MeleeTrace 球形扫掠 → 逐目标算伤害 → GE 结算
 *
 * 这里刻意不碰动画和表现：
 *   - 什么时候打、打第几段由技能与连招决定
 *   - 打中了什么、掉多少血由本组件决定
 *   - 打中之后放什么特效由表现层订阅事件决定
 * 三条链路各自独立，改其中一条不会牵动另外两条。
 */
#include "ZCCombatComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "GameplayEffect.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/Character.h"
#include "ZCAttributeSet.h"
#include "ZCParryAbility.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCombatTypes.h"
#include "ZCDamageGameplayEffect.h"
#include "ZCDazeGameplayEffect.h"
#include "ZCGameplayTags.h"
#include "ZCHitReactionInterface.h"
#include "ZCLogChannels.h"
#include "ZCMeleeTraceComponent.h"

UZCCombatComponent::UZCCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 命中判定组件随角色一起创建，避免蓝图里漏挂
	MeleeTrace = CreateDefaultSubobject<UZCMeleeTraceComponent>(TEXT("MeleeTrace"));
}

void UZCCombatComponent::BeginPlay()
{
	Super::BeginPlay();

	// 角色此时已经完成 Possess / ASC 初始化，可以安全解析
	CacheAbilitySystem();

	// 失衡值属性变化 → 推送失衡条视图数据（表现层订阅；只读，不改战斗状态）
	if (CachedASC)
	{
		CachedASC->GetGameplayAttributeValueChangeDelegate(UZCAttributeSet::GetDazeAttribute())
			.AddUObject(this, &UZCCombatComponent::HandleStaggerAttributeChanged);
		CachedASC->GetGameplayAttributeValueChangeDelegate(UZCAttributeSet::GetMaxDazeAttribute())
			.AddUObject(this, &UZCCombatComponent::HandleStaggerAttributeChanged);
	}
}

void UZCCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (CachedASC)
	{
		CachedASC->GetGameplayAttributeValueChangeDelegate(UZCAttributeSet::GetDazeAttribute()).RemoveAll(this);
		CachedASC->GetGameplayAttributeValueChangeDelegate(UZCAttributeSet::GetMaxDazeAttribute()).RemoveAll(this);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChainAttackWindowTimerHandle);
		World->GetTimerManager().ClearTimer(AssistFollowUpWindowTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void UZCCombatComponent::CacheAbilitySystem()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (IAbilitySystemInterface* ASI = Cast<IAbilitySystemInterface>(Owner))
	{
		CachedASC = Cast<UZCAbilitySystemComponent>(ASI->GetAbilitySystemComponent());
	}

	if (CachedASC)
	{
		// GetSet 返回 const 指针；本组件只读取属性值，这里转成非 const 仅为缓存统一类型
		CachedAttributeSet = const_cast<UZCAttributeSet*>(CachedASC->GetSet<UZCAttributeSet>());
	}

	if (!CachedASC)
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Combat] %s 上找不到 ZCAbilitySystemComponent，攻击判定将无法结算伤害"), *Owner->GetName());
	}
}

UZCAbilitySystemComponent* UZCCombatComponent::GetOwnerASC()
{
	if (!CachedASC)
	{
		CacheAbilitySystem();
	}
	return CachedASC;
}

UZCAttributeSet* UZCCombatComponent::GetOwnerAttributeSet()
{
	if (!CachedAttributeSet)
	{
		CacheAbilitySystem();
	}
	return CachedAttributeSet;
}

float UZCCombatComponent::ComputeDamage(float Attack, float Defense, float InDefenseFactor)
{
	// 平滑减伤：Attack × F / (F + Defense)，无减法公式的"破不了防"问题
	const float SafeAttack = FMath::Max(Attack, 0.0f);
	const float SafeDefense = FMath::Max(Defense, 0.0f);
	const float SafeFactor = FMath::Max(InDefenseFactor, 0.01f);
	return SafeAttack * SafeFactor / (SafeFactor + SafeDefense);
}

EZCDefenseOutcome UZCCombatComponent::ClassifyDefenseOutcome(bool bTargetDead, bool bParrying, bool bInvincible, bool bWindupDodgeSuccess)
{
	// 优先级固定：死亡 > 招架窗口 > 闪避（无敌帧 / 前摇闪避成功）> 正常命中
	if (bTargetDead)
	{
		return EZCDefenseOutcome::IgnoredByDead;
	}
	if (bParrying)
	{
		return EZCDefenseOutcome::Parried;
	}
	if (bInvincible || bWindupDodgeSuccess)
	{
		return EZCDefenseOutcome::DodgedByIFrame;
	}
	return EZCDefenseOutcome::Hit;
}

EZCDodgeOutcome UZCCombatComponent::ClassifyDodgeOutcome(bool bInPerfectWindow)
{
	return bInPerfectWindow ? EZCDodgeOutcome::PerfectDodge : EZCDodgeOutcome::NormalBlock;
}

int32 UZCCombatComponent::PerformMeleeAttack(float DamageMultiplier, float DazeMultiplier, bool bHeavyAttack)
{
	AActor* Owner = GetOwner();
	if (!Owner || !MeleeTrace)
	{
		return 0;
	}

	// 每次攻击开启新的判定窗口：允许再次命中之前打过的目标
	MeleeTrace->ResetHitCache();

	const FVector Forward = Owner->GetActorForwardVector();
	const FVector Start = Owner->GetActorLocation() + Forward * ForwardOffset;
	const FVector End = Start + Forward * FMath::Max(AttackRange, 1.0f);

	const TArray<AActor*> Targets = MeleeTrace->SweepOnce(Start, End, AttackRadius, Owner);
	const int32 HitCount = ApplyDamageToTargets(Targets, DamageMultiplier, DazeMultiplier, bHeavyAttack);

	UE_LOG(LogZCCombat, Log, TEXT("[Attack] %s 执行单次近战判定（范围 %.0f），命中 %d 个目标"),
		*Owner->GetName(), AttackRange, HitCount);

	return HitCount;
}

#if !UE_BUILD_SHIPPING
void UZCCombatComponent::LogWeaponPoints(const TCHAR* Stage) const
{
	TArray<FVector> Points;
	ResolveWeaponPoints(Points);

	FString Line;
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		Line += FString::Printf(TEXT("#%d=%s "), Index, *Points[Index].ToCompactString());
	}

	UE_LOG(LogZCCombat, Verbose, TEXT("[Trace] %s 采样点 %d 个：%s"), Stage, Points.Num(), *Line);
}
#endif

void UZCCombatComponent::BeginMeleeTrace(float DamageMultiplier, float DazeMultiplier, bool bHeavyAttack)
{
	if (!MeleeTrace)
	{
		return;
	}

	// 新一轮判定：清空"已命中"缓存，允许重复命中上一次打过的目标
	MeleeTrace->ResetHitCache();
	CurrentTraceMultiplier = FMath::Max(DamageMultiplier, 0.0f);
	CurrentTraceDazeMultiplier = FMath::Max(DazeMultiplier, 0.0f);
	bCurrentTraceHeavyAttack = bHeavyAttack;

	ResolveWeaponPoints(FirstWeaponPoints);
	LastWeaponPoints = FirstWeaponPoints;
	TraceSampleCount = 0;
	bWarnedStaticWeapon = false;
	bMeleeTraceActive = true;

	if (!HasUsableWeaponSockets() && !bWarnedMissingWeaponSocket)
	{
		// 只提示一次：没有武器插槽时会退回"身前固定点 + 全长度扫掠"
		bWarnedMissingWeaponSocket = true;
		UE_LOG(LogZCCombat, Warning,
			TEXT("[Trace] 骨骼网格上找不到以「%s」开头的插槽，改用身前固定点扫掠"),
			*WeaponSocketPrefix.ToString());
	}

#if !UE_BUILD_SHIPPING
	LogWeaponPoints(TEXT("窗口开始"));

	if (bDrawWeaponTrail)
	{
		if (UWorld* World = GetWorld())
		{
			// 青色球 = 每个采样点的判定半径，2 秒后消失
			for (const FVector& Point : LastWeaponPoints)
			{
				DrawDebugSphere(World, Point, AttackRadius, 10, FColor::Cyan, false, 2.0f);
			}
		}
	}
#endif

	// 有效射程 = 最靠前的刀身采样点 + 半径；刀没被动画驱动时这个值会明显偏小
	float MaxForwardReach = 0.0f;
	if (const AActor* Owner = GetOwner())
	{
		const FVector Origin = Owner->GetActorLocation();
		const FVector Forward = Owner->GetActorForwardVector();
		for (const FVector& Point : LastWeaponPoints)
		{
			MaxForwardReach = FMath::Max(MaxForwardReach, FVector::DotProduct(Point - Origin, Forward));
		}
	}

	UE_LOG(LogZCCombat, Verbose,
		TEXT("[Trace] 窗口开始：采样点 %d 个，最远刀点前方 %.0f cm，有效射程 %.0f cm，半径 %.0f"),
		LastWeaponPoints.Num(), MaxForwardReach, MaxForwardReach + AttackRadius, AttackRadius);
}

int32 UZCCombatComponent::TickMeleeTrace(float DeltaTime)
{
	if (!bMeleeTraceActive || !MeleeTrace)
	{
		return 0;
	}

	TArray<FVector> CurrentPoints;
	ResolveWeaponPoints(CurrentPoints);

	// 采样点数量变化（换武器 / 插槽被删）时重置上一帧点，避免跨点错位扫掠
	if (LastWeaponPoints.Num() != CurrentPoints.Num())
	{
		LastWeaponPoints = CurrentPoints;
	}

	TArray<AActor*> Targets;
	const bool bUseSockets = HasUsableWeaponSockets();
	const AActor* Owner = GetOwner();

	if (bUseSockets)
	{
		// 每个插槽单独做"上一帧 → 当前帧"扫掠：整把刀扫过的体积都算命中
		for (int32 Index = 0; Index < CurrentPoints.Num(); ++Index)
		{
			const FVector& From = LastWeaponPoints[Index];
			const FVector& To = CurrentPoints[Index];
			Targets.Append(MeleeTrace->SweepOnce(From, To, AttackRadius, Owner));

#if !UE_BUILD_SHIPPING
			if (bDrawWeaponTrail)
			{
				if (UWorld* World = GetWorld())
				{
					// 橙线 = 该插槽本帧走过的线段，多条连起来就是整把刀的轨迹
					DrawDebugLine(World, From, To, FColor::Orange, false, 1.0f, 0, 2.0f);
				}
			}
#endif
		}
	}
	else
	{
		// 没有插槽：采样点固定，逐帧增量扫掠会退化成原地小球（攻击距离骤减），
		// 因此改为每帧做一次全长度扫掠，靠命中缓存避免重复伤害
		const FVector Forward = Owner ? Owner->GetActorForwardVector() : FVector::ForwardVector;
		const FVector Start = CurrentPoints.Num() > 0 ? CurrentPoints[0] : ComputeFallbackTracePoint();
		const FVector End = Start + Forward * FMath::Max(AttackRange, 1.0f);
		Targets = MeleeTrace->SweepOnce(Start, End, AttackRadius, Owner);

#if !UE_BUILD_SHIPPING
		if (bDrawWeaponTrail)
		{
			if (UWorld* World = GetWorld())
			{
				DrawDebugLine(World, Start, End, FColor::Orange, false, 1.0f, 0, 2.0f);
			}
		}
#endif
	}

	// 刀身"没跟着动画动"检测：位移长时间接近 0 说明武器骨骼没有动画轨道，
	// 此时多采样点等于一堆原地小球，判定会几乎打空；补一次全长度扫掠兜底，
	// 保证游戏可玩，同时每段告警一次提示资产问题。
	if (bUseSockets && TraceSampleCount >= 5 && !bWarnedStaticWeapon)
	{
		float MaxTravel = 0.0f;
		const int32 Count = FMath::Min(FirstWeaponPoints.Num(), CurrentPoints.Num());
		for (int32 Index = 0; Index < Count; ++Index)
		{
			MaxTravel = FMath::Max(MaxTravel, FVector::Dist(FirstWeaponPoints[Index], CurrentPoints[Index]));
		}

		if (MaxTravel < 1.0f)
		{
			bWarnedStaticWeapon = true;

			const FVector Forward = Owner ? Owner->GetActorForwardVector() : FVector::ForwardVector;
			const FVector Start = ComputeFallbackTracePoint();
			const FVector End = Start + Forward * FMath::Max(AttackRange, 1.0f);
			Targets.Append(MeleeTrace->SweepOnce(Start, End, AttackRadius, Owner));

			UE_LOG(LogZCCombat, Warning,
				TEXT("[Trace] 刀身本段几乎没有位移（<1cm），判定降级为全长度扫掠；请检查武器骨骼是否被攻击动画驱动"));
		}
	}

	LastWeaponPoints = CurrentPoints;
	++TraceSampleCount;

#if !UE_BUILD_SHIPPING
	if (bDrawWeaponTrail)
	{
		if (UWorld* World = GetWorld())
		{
			// 红球 = 当前帧的每个采样点
			for (const FVector& Point : CurrentPoints)
			{
				DrawDebugSphere(World, Point, 3.0f, 6, FColor::Red, false, 1.0f);
			}
		}
	}
#endif

	if (Targets.Num() == 0)
	{
		return 0;
	}

	for (const AActor* Target : Targets)
	{
		UE_LOG(LogZCCombat, Verbose, TEXT("[Trace] 扫掠命中 %s"), Target ? *Target->GetName() : TEXT("无效"));
	}

	const int32 HitCount = ApplyDamageToTargets(Targets, CurrentTraceMultiplier, CurrentTraceDazeMultiplier, bCurrentTraceHeavyAttack);
	if (HitCount > 0)
	{
		UE_LOG(LogZCCombat, Verbose, TEXT("[Trace] 本帧新增命中 %d 个目标"), HitCount);
	}
	return HitCount;
}

void UZCCombatComponent::EndMeleeTrace()
{
	if (bMeleeTraceActive && TraceSampleCount > 0)
	{
		// 位移证明"刀真的在动"：所有插槽里走得最远的那个
		float MaxTravel = 0.0f;
		const int32 Count = FMath::Min(FirstWeaponPoints.Num(), LastWeaponPoints.Num());
		for (int32 Index = 0; Index < Count; ++Index)
		{
			MaxTravel = FMath::Max(MaxTravel, FVector::Dist(FirstWeaponPoints[Index], LastWeaponPoints[Index]));
		}

#if !UE_BUILD_SHIPPING
		LogWeaponPoints(TEXT("窗口结束"));
#endif
		UE_LOG(LogZCCombat, Verbose,
			TEXT("[Trace] 判定窗口结束：采样 %d 帧，插槽 %d 个，最大位移 %.1f cm"),
			TraceSampleCount, Count, MaxTravel);
	}

	bMeleeTraceActive = false;
	TraceSampleCount = 0;
	FirstWeaponPoints.Reset();
	LastWeaponPoints.Reset();
}

void UZCCombatComponent::ResolveWeaponSocketNames(TArray<FName>& OutNames) const
{
	OutNames.Reset();

	// 1) 手动列表优先
	if (WeaponSocketNames.Num() > 0)
	{
		OutNames = WeaponSocketNames;
		return;
	}

	// 2) 按前缀自动收集：Anbi_Weapon_02插槽 / _0 / _1 ... 全部命中
	const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	const USkeletalMeshComponent* Mesh = OwnerCharacter ? OwnerCharacter->GetMesh() : nullptr;
	const USkeletalMesh* SkeletalMeshAsset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (!SkeletalMeshAsset || WeaponSocketPrefix == NAME_None)
	{
		return;
	}

	const FString PrefixString = WeaponSocketPrefix.ToString();

	// 插槽可能挂在两处：SkeletalMesh 的 mesh-only 列表，或共享 Skeleton 上。
	// 编辑器中给骨骼加插槽时通常落在 Skeleton，因此两处都要扫。
	for (USkeletalMeshSocket* Socket : SkeletalMeshAsset->GetMeshOnlySocketList())
	{
		if (Socket && Socket->SocketName.ToString().StartsWith(PrefixString))
		{
			OutNames.Add(Socket->SocketName);
		}
	}

	if (const USkeleton* Skeleton = SkeletalMeshAsset->GetSkeleton())
	{
		for (const TObjectPtr<USkeletalMeshSocket>& Socket : Skeleton->Sockets)
		{
			if (Socket && Socket->SocketName.ToString().StartsWith(PrefixString))
			{
				OutNames.Add(Socket->SocketName);
			}
		}
	}

	// 插槽存储顺序不保证稳定，按名字排序保证"首/末采样点"可复现
	OutNames.Sort([](const FName& A, const FName& B)
	{
		return A.ToString() < B.ToString();
	});
}

void UZCCombatComponent::ResolveWeaponPoints(TArray<FVector>& OutPoints) const
{
	OutPoints.Reset();

	TArray<FName> Names;
	ResolveWeaponSocketNames(Names);

	const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	const USkeletalMeshComponent* Mesh = OwnerCharacter ? OwnerCharacter->GetMesh() : nullptr;

	for (const FName& Name : Names)
	{
		if (Mesh && (Mesh->DoesSocketExist(Name) || Mesh->GetBoneIndex(Name) != INDEX_NONE))
		{
			OutPoints.Add(Mesh->GetSocketLocation(Name));
		}
	}

	if (OutPoints.Num() == 0)
	{
		OutPoints.Add(ComputeFallbackTracePoint());
	}
}

bool UZCCombatComponent::HasUsableWeaponSockets() const
{
	TArray<FName> Names;
	ResolveWeaponSocketNames(Names);
	return Names.Num() > 0;
}

FVector UZCCombatComponent::ComputeFallbackTracePoint() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return FVector::ZeroVector;
	}

	// 没有武器插槽：退回角色身前偏移点，与单次扫掠的起点一致
	return Owner->GetActorLocation() + Owner->GetActorForwardVector() * ForwardOffset;
}

int32 UZCCombatComponent::ApplyDamageToTargets(const TArray<AActor*>& Targets, float DamageMultiplier, float DazeMultiplier, bool bHeavyAttack)
{
	// 攻方攻击力 / 失衡强度（Impact）
	const UZCAttributeSet* OwnerAttributes = GetOwnerAttributeSet();
	const float AttackValue = OwnerAttributes ? OwnerAttributes->GetAttack() : 0.0f;
	const float AttackerImpact = OwnerAttributes ? OwnerAttributes->GetImpact() : 0.0f;
	const float SafeMultiplier = FMath::Max(DamageMultiplier, 0.0f);


	int32 HitCount = 0;

	for (AActor* Target : Targets)
	{
		if (!IsValid(Target))
		{
			continue;
		}

		// 取目标防御力与失衡状态；没有 ASC 的 Actor 视为防御 0（可被击中但不扣血）
		float DefenseValue = 0.0f;
		bool bTargetStaggered = false;
		if (IAbilitySystemInterface* TargetASI = Cast<IAbilitySystemInterface>(Target))
		{
			if (const UAbilitySystemComponent* TargetASC = TargetASI->GetAbilitySystemComponent())
			{
				bTargetStaggered = TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Staggered);

				if (const UZCAttributeSet* TargetAttributes = TargetASC->GetSet<UZCAttributeSet>())
				{
					DefenseValue = TargetAttributes->GetDefense();
				}
			}
		}

		// 失衡链路（同一次命中独立结算）：Daze 增量 = 攻方 Impact × DazeMultiplier；
		// 失衡易伤：目标带 State.Staggered 时伤害 × StaggeredDamageMultiplier

		FZCDamageInfo DamageInfo;
		DamageInfo.Damage = ApplyStaggerDamageMultiplier(
			ComputeDamage(AttackValue, DefenseValue, DefenseFactor) * SafeMultiplier,
			bTargetStaggered, StaggeredDamageMultiplier);
		DamageInfo.DamageType = EZCDamageType::Melee;
		DamageInfo.SourceActor = GetOwner();
		DamageInfo.bCritical = false;
		DamageInfo.DazeDamage = ComputeDazeDelta(AttackerImpact, DazeMultiplier);
		DamageInfo.bHeavyAttack = bHeavyAttack;

		if (ApplyDamageToActor(Target, DamageInfo))
		{
			++HitCount;
		}
	}

	return HitCount;
}

bool UZCCombatComponent::ApplyDamageToActor(AActor* TargetActor, const FZCDamageInfo& DamageInfo)
{
	if (!IsValid(TargetActor))
	{
		return false;
	}

	IAbilitySystemInterface* TargetASI = Cast<IAbilitySystemInterface>(TargetActor);
	UAbilitySystemComponent* TargetASC = TargetASI ? TargetASI->GetAbilitySystemComponent() : nullptr;
	if (!TargetASC)
	{
		// 目标没有 GAS：不是可受伤单位，直接跳过
		return false;
	}

	UZCAbilitySystemComponent* SourceASC = GetOwnerASC();
	if (!SourceASC)
	{
		return false;
	}

	// 防御归类：死亡 > 招架窗口 > 无敌帧 > 正常命中。
	// 四种非命中情况都直接丢弃本次伤害（不改 HP、不触发受击表现/硬直），
	// 招架与无敌帧再通知受击方做弹刀/完美闪避判定。
	const EZCDefenseOutcome DefenseOutcome = ClassifyDefenseOutcome(
		TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead),
		TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Parrying),
		TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Invincible));

	if (DefenseOutcome != EZCDefenseOutcome::Hit)
	{
		UZCCombatComponent* TargetCombat = TargetActor->FindComponentByClass<UZCCombatComponent>();

		switch (DefenseOutcome)
		{
		case EZCDefenseOutcome::IgnoredByDead:
			// 已死亡目标不再结算，避免鞭尸与死亡后持续触发表现
			return false;

		case EZCDefenseOutcome::Parried:
			// 招架窗口：由受击方处理弹刀成功（消耗窗口、硬直攻击者、广播 OnParrySuccess）
			if (TargetCombat)
			{
				TargetCombat->NotifyAttackParried(GetOwner());
			}
			return false;

		case EZCDefenseOutcome::DodgedByIFrame:
			// 无敌帧：若在完美闪避窗口内会触发 OnPerfectDodge + 闪避反击窗口
			if (TargetCombat)
			{
				TargetCombat->NotifyAttackDodgedByIFrame(GetOwner());
			}
			UE_LOG(LogZCCombat, Verbose, TEXT("[Damage] 目标 %s 处于无敌状态（State.Invincible），本次伤害被丢弃"),
				*TargetActor->GetName());
			return false;

		default:
			break;
		}
	}

	// 构造 GE 上下文：记录伤害来源，供后续表现层与仇恨/助攻使用
	FGameplayEffectContextHandle EffectContext = SourceASC->MakeEffectContext();
	EffectContext.AddSourceObject(this);
	EffectContext.AddInstigator(GetOwner(), GetOwner());

	const FGameplayEffectSpecHandle SpecHandle =
		SourceASC->MakeOutgoingSpec(UZCDamageGameplayEffect::StaticClass(), 1.0f, EffectContext);

	if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
	{
		UE_LOG(LogZCCombat, Warning, TEXT("[Damage] 构造伤害 GameplayEffectSpec 失败"));
		return false;
	}

	// SetByCaller 传负值：伤害 GE 对 Health 做加法，负数即扣血
	SpecHandle.Data->SetSetByCallerMagnitude(ZCGameplayTags::Data_Damage, -FMath::Abs(DamageInfo.Damage));

	SourceASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data.Get(), TargetASC);

	// 失衡链路：同一次命中额外累积失衡值（不改 HP；满值由 AttributeSet 触发进入失衡）。
	// 若本次伤害已把目标打死则不再累积
	if (DamageInfo.DazeDamage > 0.0f && !TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead))
	{
		const FGameplayEffectSpecHandle DazeSpecHandle =
			SourceASC->MakeOutgoingSpec(UZCDazeGameplayEffect::StaticClass(), 1.0f, EffectContext);
		if (DazeSpecHandle.IsValid() && DazeSpecHandle.Data.IsValid())
		{
			DazeSpecHandle.Data->SetSetByCallerMagnitude(
				ZCGameplayTags::Data_Daze, FMath::Max(DamageInfo.DazeDamage, 0.0f));
			SourceASC->ApplyGameplayEffectSpecToTarget(*DazeSpecHandle.Data.Get(), TargetASC);
		}
	}

	// 伤害已入账：通知受击方做反馈（受击动画 / 硬直 / 打断技能）
	// 走接口而不是 Cast 到具体角色类，避免 ZC_Combat 反向依赖 ZC_Characters
	if (IZCHitReactionInterface* Reactor = Cast<IZCHitReactionInterface>(TargetActor))
	{
		const AActor* SourceActor = GetOwner();
		const FVector HitDirection = SourceActor
			? (TargetActor->GetActorLocation() - SourceActor->GetActorLocation()).GetSafeNormal2D()
			: FVector::ZeroVector;

		Reactor->HandleHitReceived(DamageInfo, HitDirection);
	}

	// 重击命中失衡目标：通知受击方转入连携判定（由它打开攻击方的 QTE 窗口）
	if (DamageInfo.bHeavyAttack)
	{
		if (UZCCombatComponent* TargetCombat = TargetActor->FindComponentByClass<UZCCombatComponent>())
		{
			TargetCombat->NotifyHeavyHitWhileStaggered(GetOwner());
		}
	}

	// 命中资源：普攻等命中自动积攒能量 / 喧响值（玩家在角色构造里开启；敌人保持关闭）
	if (bGainResourcesOnHit)
	{
		GrantResources(EnergyGainPerHit, DecibelGainPerHit, 0.0f);
	}

	UE_LOG(LogZCCombat, Verbose, TEXT("[Damage] %s → %s：%.1f 点 %s伤害"),
		*GetOwner()->GetName(), *TargetActor->GetName(), DamageInfo.Damage,
		DamageInfo.DamageType == EZCDamageType::Melee ? TEXT("近战") : TEXT("其他"));

	return true;
}

// ---------------------------------------------------------------------------
// 接触点确认（敌人攻击：锁定单目标）
// ---------------------------------------------------------------------------

EZCMeleeContactResult UZCCombatComponent::ResolveMeleeContact(AActor* TargetActor, float DamageMultiplier, float DazeMultiplier, bool bHeavyAttack)
{
	AActor* Owner = GetOwner();
	if (!Owner || !TargetActor || !IsValid(TargetActor) || !MeleeTrace)
	{
		return EZCMeleeContactResult::Miss;
	}

	// 几何判定：锁定目标必须落在本次武器扫掠范围内，否则视为落空（走位闪开）
	// 重攻击（CombatComponent->bUseHeavyAttackRange=true）使用放大的 HeavyAttackRange / HeavyAttackRadius
	MeleeTrace->ResetHitCache();
	const FVector Forward = Owner->GetActorForwardVector();
	const FVector Start = Owner->GetActorLocation() + Forward * ForwardOffset;
	const FVector End = Start + Forward * FMath::Max(GetCurrentAttackRange(), 1.0f);
	const TArray<AActor*> Overlaps = MeleeTrace->SweepOnce(Start, End, GetCurrentAttackRadius(), Owner);
	bool bInSweepRange = Overlaps.Contains(TargetActor);
	if (!bInSweepRange)
	{
		// 换人弹刀（极限支援）豁免：B 在 A 正后方冲来/停在敌人重击判定最远处，招架窗口内直接按招架成功结算，
		// 不受本次扫掠几何限制（轻击弹刀 B 距敌人较远、敌人轻击判定够不到时仍能弹开）
		const IAbilitySystemInterface* TargetASI = Cast<IAbilitySystemInterface>(TargetActor);
		const UAbilitySystemComponent* TargetASC = TargetASI ? TargetASI->GetAbilitySystemComponent() : nullptr;
		if (TargetASC && TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Parrying)
			&& TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_AssistParry))
		{
			bInSweepRange = true;
		}
	}
	if (!bInSweepRange)
	{
		// 落空也消耗前摇闪避登记，避免残留到下一次攻击
		ClearWindupDodgeRegistration();
		return EZCMeleeContactResult::Miss;
	}

	return ResolveDefensedHit(TargetActor, DamageMultiplier, DazeMultiplier, bHeavyAttack);
}

bool UZCCombatComponent::PerformLockedHeavyStrike(AActor* TargetActor, float DamageMultiplier, float DazeMultiplier)
{
	// 连携技等 QTE 招式：目标已锁定，不做几何扫掠（根运动位移允许穿过目标）
	return ResolveDefensedHit(TargetActor, DamageMultiplier, DazeMultiplier, true) == EZCMeleeContactResult::Hit;
}

EZCMeleeContactResult UZCCombatComponent::ResolveDefensedHit(AActor* TargetActor, float DamageMultiplier, float DazeMultiplier, bool bHeavyAttack)
{
	AActor* Owner = GetOwner();
	if (!Owner || !TargetActor || !IsValid(TargetActor))
	{
		return EZCMeleeContactResult::Miss;
	}

	// 防御状态归类：死亡 > 招架 > 闪避（无敌帧 / 前摇闪避成功）> 命中（顺序与 ApplyDamageToActor 相同）
	UZCAbilitySystemComponent* SourceASC = GetOwnerASC();
	UZCCombatComponent* TargetCombat = TargetActor->FindComponentByClass<UZCCombatComponent>();
	const IAbilitySystemInterface* TargetASI = Cast<IAbilitySystemInterface>(TargetActor);
	const UAbilitySystemComponent* TargetASC = TargetASI ? TargetASI->GetAbilitySystemComponent() : nullptr;
	if (!SourceASC || !TargetCombat || !TargetASC)
	{
		return EZCMeleeContactResult::Miss;
	}

	// 前摇闪避成功：目标在本次前摇期间按下过闪避键（由闪避技能登记）；
	// 无论此刻无敌帧是否还在，本次接触都按闪避成功（完美闪避）结算。每次接触只消费一次登记。
	const bool bWindupDodgeSuccess = IsWindupDodgeRegisteredFor(TargetActor);
	ClearWindupDodgeRegistration();

	const EZCDefenseOutcome DefenseOutcome = ClassifyDefenseOutcome(
		TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead),
		TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Parrying),
		TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Invincible),
		bWindupDodgeSuccess);

	switch (DefenseOutcome)
	{
	case EZCDefenseOutcome::IgnoredByDead:
		return EZCMeleeContactResult::IgnoredDead;

	case EZCDefenseOutcome::Parried:
		TargetCombat->NotifyAttackParried(Owner);
		return EZCMeleeContactResult::Parried;

	case EZCDefenseOutcome::DodgedByIFrame:
		TargetCombat->NotifyAttackDodgedByIFrame(Owner, bWindupDodgeSuccess);
		return EZCMeleeContactResult::Dodged;

	default:
		break;
	}

	// 命中：按攻防公式结算一次（与 ApplyDamageToTargets 同公式 / 同失衡链路）
	const UZCAttributeSet* OwnerAttributes = GetOwnerAttributeSet();
	const float AttackValue = OwnerAttributes ? OwnerAttributes->GetAttack() : 0.0f;
	const float AttackerImpact = OwnerAttributes ? OwnerAttributes->GetImpact() : 0.0f;
	float DefenseValue = 0.0f;
	if (const UZCAttributeSet* TargetAttributes = TargetASC->GetSet<UZCAttributeSet>())
	{
		DefenseValue = TargetAttributes->GetDefense();
	}

	const bool bTargetStaggered = TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Staggered);

	FZCDamageInfo DamageInfo;
	DamageInfo.Damage = ApplyStaggerDamageMultiplier(
		ComputeDamage(AttackValue, DefenseValue, DefenseFactor) * FMath::Max(DamageMultiplier, 0.0f),
		bTargetStaggered, StaggeredDamageMultiplier);
	DamageInfo.DamageType = EZCDamageType::Melee;
	DamageInfo.SourceActor = Owner;
	DamageInfo.DazeDamage = ComputeDazeDelta(AttackerImpact, DazeMultiplier);
	DamageInfo.bHeavyAttack = bHeavyAttack;

	return ApplyDamageToActor(TargetActor, DamageInfo)
		? EZCMeleeContactResult::Hit
		: EZCMeleeContactResult::Miss;
}

// ---------------------------------------------------------------------------
// 防御侧：完美闪避
// ---------------------------------------------------------------------------

void UZCCombatComponent::NotifyAttackDodgedByIFrame(AActor* Attacker, bool bGuaranteedPerfect)
{
	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	AActor* Owner = GetOwner();
	if (!ASC || !Owner)
	{
		return;
	}

	// 前摇期间按下闪避键（bGuaranteedPerfect）或仍处于完美闪避窗口：都按完美闪避结算
	const EZCDodgeOutcome DodgeOutcome = ClassifyDodgeOutcome(
		bGuaranteedPerfect || ASC->HasMatchingGameplayTag(ZCGameplayTags::State_PerfectDodgeWindow));

	if (DodgeOutcome == EZCDodgeOutcome::PerfectDodge)
	{
		// 消耗完美窗口：一次闪避只触发一次完美闪避
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_PerfectDodgeWindow);

		// 完美闪避：按反击窗口时长重开/延长闪避反击窗口（覆盖起手时无条件开启的短缓存窗口）
		OpenDodgeCounterWindow(DodgeCounterWindowDuration);

		UE_LOG(LogZCCombat, Log, TEXT("[完美闪避] %s %s闪开了 %s 的攻击（反击窗口 %.2fs）"),
			*Owner->GetName(),
			bGuaranteedPerfect ? TEXT("在敌人前摇期间按下闪避，") : TEXT("在完美窗口中"),
			Attacker ? *Attacker->GetName() : TEXT("未知"),
			DodgeCounterWindowDuration);

		OnPerfectDodge.Broadcast(Attacker);
	}
	else
	{
		UE_LOG(LogZCCombat, Log, TEXT("[闪避] %s 的无敌帧挡下了 %s 的攻击（未在完美窗口内）"),
			*Owner->GetName(),
			Attacker ? *Attacker->GetName() : TEXT("未知"));
	}
}

void UZCCombatComponent::RegisterDodgeDuringWindup(AActor* DodgingActor)
{
	if (!DodgingActor)
	{
		return;
	}

	WindupDodgeActor = DodgingActor;
	UE_LOG(LogZCCombat, Log, TEXT("[闪避] %s 在 %s 攻击前摇期间按下闪避：本次攻击按闪避成功处理"),
		*DodgingActor->GetName(), GetOwner() ? *GetOwner()->GetName() : TEXT("未知"));
}

void UZCCombatComponent::ClearWindupDodgeRegistration()
{
	WindupDodgeActor = nullptr;
}

bool UZCCombatComponent::IsWindupDodgeRegisteredFor(const AActor* TargetActor) const
{
	return TargetActor && WindupDodgeActor.Get() == TargetActor;
}

void UZCCombatComponent::OpenDodgeCounterWindow(float Duration)
{
	if (Duration <= 0.0f)
	{
		return;
	}

	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	if (!ASC)
	{
		return;
	}

	ASC->AddLooseGameplayTag(ZCGameplayTags::State_DodgeCounterWindow);

	if (UWorld* World = GetWorld())
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		TimerManager.ClearTimer(DodgeCounterWindowTimerHandle);
		TimerManager.SetTimer(
			DodgeCounterWindowTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCCombatComponent::ClearDodgeCounterWindow),
			Duration,
			false);
	}
}

void UZCCombatComponent::CloseDodgeCounterWindow()
{
	ClearDodgeCounterWindow();
}

void UZCCombatComponent::ClearDodgeCounterWindow()
{
	if (UZCAbilitySystemComponent* ASC = GetOwnerASC())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_DodgeCounterWindow);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DodgeCounterWindowTimerHandle);
	}
}

bool UZCCombatComponent::IsDodgeCounterWindowOpen() const
{
	UZCCombatComponent* MutableThis = const_cast<UZCCombatComponent*>(this);
	UZCAbilitySystemComponent* ASC = MutableThis->GetOwnerASC();
	return ASC && ASC->HasMatchingGameplayTag(ZCGameplayTags::State_DodgeCounterWindow);
}

bool UZCCombatComponent::ConsumeDodgeCounterWindow()
{
	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	if (!ASC || !ASC->HasMatchingGameplayTag(ZCGameplayTags::State_DodgeCounterWindow))
	{
		return false;
	}

	// 一次闪避只能换来一次闪避反击（无论普通闪避输入窗口还是完美闪避延长窗口）
	ClearDodgeCounterWindow();
	return true;
}

// ---------------------------------------------------------------------------
// 防御侧：弹刀
// ---------------------------------------------------------------------------

void UZCCombatComponent::NotifyAttackParried(AActor* Attacker)
{
	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	AActor* Owner = GetOwner();
	if (!ASC || !Owner)
	{
		return;
	}

	// 只有处于招架窗口内才算弹刀成功（调用方已按 State.Parrying 进入，这里做防御性检查）
	if (!ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Parrying))
	{
		return;
	}

	// 换人弹刀（阶段五）：没有招架技能持有窗口，而是换人时挂上的 loose tag；
	// 先记下来，成功清理后用来开启支援追击窗口
	const bool bWasAssistParry = ASC->HasMatchingGameplayTag(ZCGameplayTags::State_AssistParry);

	// 普通弹刀成功动作：先让仍在激活的招架技能播一次成功动作（Parry_L_00 前冲反击斩），
	// 再取消招架技能——其 EndAbility 只停窗口姿态，不影响成功动作。
	// 换人弹刀由 Parry_H 动画本身承担，且招架技能未激活，跳过（避免覆盖换人弹刀动作）
	if (FGameplayAbilitySpec* ParrySpec = ASC->FindAbilitySpecFromClass(UZCParryAbility::StaticClass()))
	{
		if (ParrySpec->IsActive())
		{
			if (UZCParryAbility* ParryAbility = Cast<UZCParryAbility>(ParrySpec->GetPrimaryInstance()))
			{
				ParryAbility->PlayParrySuccessAnimation();
			}
		}
	}

	// 消耗窗口：取消招架技能（State.Parrying 来自 ActivationOwnedTags，取消后自动移除）；
	// 换人弹刀的 State.Parrying 是 loose tag，技能取消不到，需手工移除
	ASC->CancelAbilitiesByTag(ZCGameplayTags::Ability_Parry);
	if (ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Parrying))
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Parrying);
	}
	ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_AssistParry);

	// 弹刀成功：给攻击者施加硬直（打断敌人前摇 / 进入硬直）
	if (Attacker)
	{
		if (UZCCombatComponent* AttackerCombat = Attacker->FindComponentByClass<UZCCombatComponent>())
		{
			AttackerCombat->ApplyParriedStagger(ParryStaggerDuration);
		}
	}

	UE_LOG(LogZCCombat, Log, TEXT("[弹刀] %s 弹开了 %s 的攻击（%s，攻击者硬直 %.2fs）"),
		*Owner->GetName(),
		Attacker ? *Attacker->GetName() : TEXT("未知"),
		bWasAssistParry ? TEXT("换人弹刀/极限支援") : TEXT("普通招架"),
		ParryStaggerDuration);

	OnParrySuccess.Broadcast(Attacker);

	// 换人弹刀成功 → 开启支援追击窗口（窗口内按左键释放支援突击）
	if (bWasAssistParry && bCanTriggerAssistFollowUp && OpenAssistFollowUpWindow())
	{
		UE_LOG(LogZCCombat, Log, TEXT("[支援] %s 换人弹刀成功：支援追击窗口开启（%.2fs，按左键释放支援突击）"),
			*Owner->GetName(), AssistFollowUpWindowDuration);
	}
}

// ---------------------------------------------------------------------------
// 支援追击窗口（阶段五）
// ---------------------------------------------------------------------------

bool UZCCombatComponent::OpenAssistFollowUpWindow()
{
	if (!bCanTriggerAssistFollowUp)
	{
		return false;
	}

	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	if (!ASC)
	{
		return false;
	}

	ASC->AddLooseGameplayTag(ZCGameplayTags::State_AssistFollowUpWindow);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AssistFollowUpWindowTimerHandle);
		World->GetTimerManager().SetTimer(
			AssistFollowUpWindowTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCCombatComponent::HandleAssistFollowUpWindowTimeout),
			FMath::Max(AssistFollowUpWindowDuration, 0.1f),
			false);
	}

	if (!bAssistFollowUpWindowOpen)
	{
		bAssistFollowUpWindowOpen = true;
		OnAssistFollowUpWindowChanged.Broadcast(true);
	}
	return true;
}

void UZCCombatComponent::CloseAssistFollowUpWindow()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AssistFollowUpWindowTimerHandle);
	}

	if (!bAssistFollowUpWindowOpen)
	{
		return;
	}

	bAssistFollowUpWindowOpen = false;

	if (UZCAbilitySystemComponent* ASC = GetOwnerASC())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_AssistFollowUpWindow);
	}

	OnAssistFollowUpWindowChanged.Broadcast(false);
}

bool UZCCombatComponent::ConsumeAssistFollowUpWindow()
{
	if (!bAssistFollowUpWindowOpen)
	{
		return false;
	}
	CloseAssistFollowUpWindow();
	return true;
}

void UZCCombatComponent::HandleAssistFollowUpWindowTimeout()
{
	if (!bAssistFollowUpWindowOpen)
	{
		return;
	}

	UE_LOG(LogZCCombat, Log, TEXT("[支援] %s 的支援追击窗口超时关闭（未触发）"),
		GetOwner() ? *GetOwner()->GetName() : TEXT("未知"));
	CloseAssistFollowUpWindow();
}

void UZCCombatComponent::ApplyParriedStagger(float Duration)
{
	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	if (!ASC)
	{
		return;
	}

	ASC->AddLooseGameplayTag(ZCGameplayTags::State_Hit);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ParryStaggerTimerHandle);
		World->GetTimerManager().SetTimer(
			ParryStaggerTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCCombatComponent::ClearParriedStagger),
			FMath::Max(Duration, 0.05f),
			false);
	}
}

void UZCCombatComponent::ClearParriedStagger()
{
	if (UZCAbilitySystemComponent* ASC = GetOwnerASC())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Hit);
	}
}

// ---------------------------------------------------------------------------
// 失衡（阶段四）
// ---------------------------------------------------------------------------

float UZCCombatComponent::ComputeDazeDelta(float AttackerImpact, float DazeMultiplier)
{
	return FMath::Max(AttackerImpact, 0.0f) * FMath::Max(DazeMultiplier, 0.0f);
}

float UZCCombatComponent::ApplyStaggerDamageMultiplier(float BaseDamage, bool bTargetStaggered, float InStaggeredMultiplier)
{
	if (!bTargetStaggered)
	{
		return BaseDamage;
	}
	return BaseDamage * FMath::Max(InStaggeredMultiplier, 1.0f);
}

bool UZCCombatComponent::IsStaggered() const
{
	UZCAbilitySystemComponent* ASC = const_cast<UZCCombatComponent*>(this)->GetOwnerASC();
	return ASC && ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Staggered);
}

void UZCCombatComponent::EnterStaggered()
{
	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	AActor* Owner = GetOwner();
	if (!ASC || !Owner)
	{
		return;
	}

	// 死亡 / 已在失衡中不重复触发
	if (ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead)
		|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Staggered))
	{
		return;
	}

	ASC->AddLooseGameplayTag(ZCGameplayTags::State_Staggered);

	// 新一轮失衡：重置"本轮可触发连携次数"（普通敌人 1，精英/首领可配 2/3）
	ChainAttacksUsedThisStagger = 0;

	// 失衡打断当前攻击中技能（若正在普攻/连招标记，连招一并收掉）
	ASC->CancelAttackingAbilities();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StaggerTimerHandle);
		World->GetTimerManager().SetTimer(
			StaggerTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCCombatComponent::ExitStaggered),
			FMath::Max(StaggerDuration, 0.05f),
			false);
	}

	UE_LOG(LogZCCombat, Log, TEXT("[失衡] %s 失衡值已满，进入失衡（%.2fs，受伤×%.2f）"),
		*Owner->GetName(), StaggerDuration, StaggeredDamageMultiplier);

	OnStaggerStateChanged.Broadcast(true);

	// 失衡状态变化后再推一次视图数据（此时带 bStaggered=true、倒计时比例≈1）
	BroadcastStaggerBarUpdated();
}

void UZCCombatComponent::ExitStaggered()
{
	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	if (!ASC)
	{
		return;
	}

	AActor* Owner = GetOwner();
	const bool bDead = ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead);

	ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Staggered);
	// 失衡结束：失衡值清零，重新开始累积
	ASC->SetNumericAttributeBase(UZCAttributeSet::GetDazeAttribute(), 0.0f);

	// 失衡值归零 / 标签移除后推一次视图数据（死亡时也要推，让失衡条隐藏）
	BroadcastStaggerBarUpdated();

	if (bDead)
	{
		// 失衡期间死亡：只清理状态，不广播恢复
		return;
	}

	UE_LOG(LogZCCombat, Log, TEXT("[失衡] %s 失衡结束，恢复（失衡值清零）"),
		Owner ? *Owner->GetName() : TEXT("未知"));

	OnStaggerStateChanged.Broadcast(false);
}

FZCStaggerBarViewData UZCCombatComponent::GetStaggerBarViewData() const
{
	UZCCombatComponent* MutableThis = const_cast<UZCCombatComponent*>(this);
	UZCAbilitySystemComponent* ASC = MutableThis->GetOwnerASC();
	const UZCAttributeSet* Attributes = MutableThis->GetOwnerAttributeSet();
	if (!ASC || !Attributes)
	{
		// 无 ASC / 属性集：返回不可见的默认数据
		return FZCStaggerBarViewData();
	}

	const float CurrentDaze = Attributes->GetDaze();
	const float MaxDaze = Attributes->GetMaxDaze();
	const bool bStaggered = ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Staggered);
	const bool bDead = ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead);

	// 失衡中：读恢复计时剩余比例，给 UI 做"失衡时间倒计时"条
	float RemainingRatio = 0.0f;
	if (bStaggered && StaggerDuration > KINDA_SMALL_NUMBER)
	{
		if (const UWorld* World = GetWorld())
		{
			RemainingRatio = World->GetTimerManager().GetTimerRemaining(StaggerTimerHandle) / StaggerDuration;
		}
	}

	return ZCMakeStaggerBarViewData(CurrentDaze, MaxDaze, bStaggered, bCanBeStaggered, bDead, RemainingRatio);
}

void UZCCombatComponent::HandleStaggerAttributeChanged(const FOnAttributeChangeData& Data)
{
	BroadcastStaggerBarUpdated();
}

void UZCCombatComponent::BroadcastStaggerBarUpdated()
{
	OnStaggerBarUpdated.Broadcast(GetStaggerBarViewData());
}

// ---------------------------------------------------------------------------
// 连携技（阶段四：重击失衡敌人 → QTE 窗口 → 连携技）
// ---------------------------------------------------------------------------

bool UZCCombatComponent::CanOpenChainAttackOnStaggered(bool bTargetStaggered, int32 InChainsUsedThisStagger, int32 InMaxChainsPerStagger)
{
	return bTargetStaggered
		&& InMaxChainsPerStagger > 0
		&& InChainsUsedThisStagger >= 0
		&& InChainsUsedThisStagger < InMaxChainsPerStagger;
}

void UZCCombatComponent::NotifyHeavyHitWhileStaggered(AActor* Attacker)
{
	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	AActor* Owner = GetOwner();
	if (!ASC || !Owner || !Attacker)
	{
		return;
	}

	// 失衡中且未死亡；若本轮连携次数已用尽则不再开窗
	const bool bTargetStaggered = ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Staggered)
		&& !ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead);
	if (!CanOpenChainAttackOnStaggered(bTargetStaggered, ChainAttacksUsedThisStagger, MaxChainAttacksPerStagger))
	{
		return;
	}

	// 只有能触发连携的攻击方（玩家）才开 QTE 窗口
	UZCCombatComponent* AttackerCombat = Attacker->FindComponentByClass<UZCCombatComponent>();
	if (!AttackerCombat || !AttackerCombat->bCanTriggerChainAttack)
	{
		return;
	}

	if (AttackerCombat->TryOpenChainAttackWindow(Owner))
	{
		UE_LOG(LogZCCombat, Log, TEXT("[连携] %s 重击失衡目标 %s：连携窗口开启（%.2fs，本轮连携 %d/%d）"),
			*Attacker->GetName(), *Owner->GetName(), AttackerCombat->ChainAttackWindowDuration,
			ChainAttacksUsedThisStagger, MaxChainAttacksPerStagger);
	}
}

bool UZCCombatComponent::TryOpenChainAttackWindow(AActor* Target)
{
	if (!bCanTriggerChainAttack || !IsValid(Target))
	{
		return false;
	}

	if (bChainAttackWindowOpen && ChainAttackTarget.Get() == Target)
	{
		// 同一目标的窗口已开：不重置计时，避免连续重击反复延长窗口
		return false;
	}

	ChainAttackTarget = Target;
	bChainAttackWindowOpen = true;

	if (UZCAbilitySystemComponent* ASC = GetOwnerASC())
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_ChainAttackWindow);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChainAttackWindowTimerHandle);
		World->GetTimerManager().SetTimer(
			ChainAttackWindowTimerHandle,
			FTimerDelegate::CreateUObject(this, &UZCCombatComponent::HandleChainAttackWindowTimeout),
			FMath::Max(ChainAttackWindowDuration, 0.1f),
			false);
	}

	OnChainAttackWindowChanged.Broadcast(true, Target);
	return true;
}

AActor* UZCCombatComponent::ConsumeChainAttackWindow()
{
	if (!bChainAttackWindowOpen)
	{
		return nullptr;
	}

	AActor* Target = ChainAttackTarget.Get();
	CloseChainAttackWindow();
	return Target;
}

void UZCCombatComponent::CloseChainAttackWindow()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChainAttackWindowTimerHandle);
	}

	if (!bChainAttackWindowOpen)
	{
		return;
	}

	AActor* Target = ChainAttackTarget.Get();
	bChainAttackWindowOpen = false;
	ChainAttackTarget = nullptr;

	if (UZCAbilitySystemComponent* ASC = GetOwnerASC())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_ChainAttackWindow);
	}

	OnChainAttackWindowChanged.Broadcast(false, Target);
}

void UZCCombatComponent::HandleChainAttackWindowTimeout()
{
	if (!bChainAttackWindowOpen)
	{
		return;
	}

	UE_LOG(LogZCCombat, Log, TEXT("[连携] %s 的连携窗口超时关闭（未触发）"),
		GetOwner() ? *GetOwner()->GetName() : TEXT("未知"));
	CloseChainAttackWindow();
}

bool UZCCombatComponent::ConsumeChainAttackCharge()
{
	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	AActor* Owner = GetOwner();
	if (!ASC || !Owner)
	{
		return false;
	}

	// 必须仍处于失衡且未死亡；次数上限用完则拒绝（普通敌人 1 次）
	if (!ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Staggered)
		|| ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead))
	{
		return false;
	}
	if (ChainAttacksUsedThisStagger >= MaxChainAttacksPerStagger)
	{
		return false;
	}

	++ChainAttacksUsedThisStagger;
	UE_LOG(LogZCCombat, Log, TEXT("[连携] %s 消耗一次失衡连携次数（%d/%d）"),
		*Owner->GetName(), ChainAttacksUsedThisStagger, MaxChainAttacksPerStagger);
	return true;
}

// ---------------------------------------------------------------------------
// 命中资源（阶段四：能量 / 喧响值 / 支援点）
// ---------------------------------------------------------------------------

void UZCCombatComponent::GrantResources(float EnergyDelta, float DecibelDelta, float SupportPointDelta)
{
	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	UZCAttributeSet* Attributes = GetOwnerAttributeSet();
	AActor* Owner = GetOwner();
	if (!ASC || !Attributes || !Owner)
	{
		return;
	}

	FString Parts;

	auto ApplyGain = [&](float Delta, const FGameplayAttribute& Attribute, float Current, float MaxValue, const TCHAR* Label)
	{
		if (FMath::IsNearlyZero(Delta))
		{
			return;
		}

		const float NewValue = ZCApplyResourceGain(Current, Delta, MaxValue);
		ASC->SetNumericAttributeBase(Attribute, NewValue);
		Parts += FString::Printf(TEXT("%s %+.0f（%.0f/%.0f） "), Label, NewValue - Current, NewValue, FMath::Max(MaxValue, 0.0f));
	};

	ApplyGain(EnergyDelta, UZCAttributeSet::GetEnergyAttribute(),
		Attributes->GetEnergy(), Attributes->GetMaxEnergy(), TEXT("能量"));
	ApplyGain(DecibelDelta, UZCAttributeSet::GetDecibelAttribute(),
		Attributes->GetDecibel(), Attributes->GetMaxDecibel(), TEXT("喧响"));
	ApplyGain(SupportPointDelta, UZCAttributeSet::GetSupportPointsAttribute(),
		Attributes->GetSupportPoints(), Attributes->GetMaxSupportPoints(), TEXT("支援点"));

	if (!Parts.IsEmpty())
	{
		UE_LOG(LogZCCombat, Log, TEXT("[资源] %s：%s"), *Owner->GetName(), *Parts);
	}
}

bool UZCCombatComponent::IsUltimateReady() const
{
	UZCCombatComponent* MutableThis = const_cast<UZCCombatComponent*>(this);
	const UZCAttributeSet* Attributes = MutableThis->GetOwnerAttributeSet();
	return Attributes && ZCIsUltimateReady(Attributes->GetDecibel(), Attributes->GetMaxDecibel());
}

bool UZCCombatComponent::ConsumeUltimateCharge()
{
	UZCAbilitySystemComponent* ASC = GetOwnerASC();
	const UZCAttributeSet* Attributes = GetOwnerAttributeSet();
	AActor* Owner = GetOwner();
	if (!ASC || !Attributes || !Owner)
	{
		return false;
	}

	// 喧响值未满拒绝消耗（与释放门槛一致）
	if (!ZCIsUltimateReady(Attributes->GetDecibel(), Attributes->GetMaxDecibel()))
	{
		return false;
	}

	const float DecibelBefore = Attributes->GetDecibel();
	ASC->SetNumericAttributeBase(UZCAttributeSet::GetDecibelAttribute(), 0.0f);

	UE_LOG(LogZCCombat, Log, TEXT("[终结技] %s 清空喧响值（%.0f → 0）"), *Owner->GetName(), DecibelBefore);
	return true;
}
