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
#include "GameFramework/Character.h"
#include "ZCAttributeSet.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCombatTypes.h"
#include "ZCDamageGameplayEffect.h"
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

float UZCCombatComponent::ComputeDamage(float Attack, float Defense)
{
	// 保底 1 点伤害：避免高防目标完全免疫，保证战斗一定能推进
	return FMath::Max(1.0f, Attack - Defense);
}

int32 UZCCombatComponent::PerformMeleeAttack(float DamageMultiplier)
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
	const int32 HitCount = ApplyDamageToTargets(Targets, DamageMultiplier);

	UE_LOG(LogZCCombat, Log, TEXT("[Attack] %s 执行单次近战判定（范围 %.0f），命中 %d 个目标"),
		*Owner->GetName(), AttackRange, HitCount);

	return HitCount;
}

#if !UE_BUILD_SHIPPING
void UZCCombatComponent::LogTraceBonePositions(const TCHAR* Stage) const
{
	// 临时诊断：确认哪根骨骼真的被动画驱动。
	// 若武器骨骼位置恒定而手部骨骼在动，说明武器骨骼没被攻击动画驱动，
	// 应改用持武器的手部骨骼作为采样点。
	const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	const USkeletalMeshComponent* Mesh = OwnerCharacter ? OwnerCharacter->GetMesh() : nullptr;
	if (!Mesh)
	{
		return;
	}

	static const FName Candidates[] = {
		TEXT("Anbi_Weapon_02"), TEXT("Anbi_Weapon_01"),
		TEXT("Bip001_R_UpArmTwist02"), TEXT("Bip001_L_UpArmTwist02")
	};

	FString Line;
	for (const FName& BoneName : Candidates)
	{
		if (Mesh->DoesSocketExist(BoneName) || Mesh->GetBoneIndex(BoneName) != INDEX_NONE)
		{
			const FVector Location = Mesh->GetSocketLocation(BoneName);
			Line += FString::Printf(TEXT("%s=%s "), *BoneName.ToString(), *Location.ToCompactString());
		}
	}

	UE_LOG(LogZCCombat, Verbose, TEXT("[TraceBone] %s %s"), Stage, *Line);
}
#endif

void UZCCombatComponent::BeginMeleeTrace(float DamageMultiplier)
{
	if (!MeleeTrace)
	{
		return;
	}

	// 新一轮判定：清空"已命中"缓存，允许重复命中上一次打过的目标
	MeleeTrace->ResetHitCache();
	CurrentTraceMultiplier = FMath::Max(DamageMultiplier, 0.0f);

	LastTracePoint = ComputeTracePoint();
	TraceFirstPoint = LastTracePoint;
	TraceSampleCount = 0;
	bMeleeTraceActive = true;

#if !UE_BUILD_SHIPPING
	LogTraceBonePositions(TEXT("窗口开始"));

	if (bDrawWeaponTrail)
	{
		if (UWorld* World = GetWorld())
		{
			// 青色大球 = 这一帧的判定覆盖范围（半径 AttackRadius），2 秒后消失
			DrawDebugSphere(World, LastTracePoint, AttackRadius, 12, FColor::Cyan, false, 2.0f);
		}
	}
#endif
	UE_LOG(LogZCCombat, Verbose, TEXT("[Trace] 窗口开始：采样点 %s，角色 %s，范围 %.0f，半径 %.0f"),
		*LastTracePoint.ToString(),
		GetOwner() ? *GetOwner()->GetActorLocation().ToString() : TEXT("无"),
		AttackRange, AttackRadius);

	UE_LOG(LogZCCombat, Verbose, TEXT("[Trace] 窗口开始：采样点 %s，角色 %s，范围 %.0f，半径 %.0f"),
		*LastTracePoint.ToString(),
		GetOwner() ? *GetOwner()->GetActorLocation().ToString() : TEXT("无"),
		AttackRange, AttackRadius);

	if (!HasUsableWeaponSocket() && !bWarnedMissingWeaponSocket)
	{
		// 只提示一次：没有武器骨骼时会退回"身前固定点 + 全长度扫掠"
		bWarnedMissingWeaponSocket = true;
		UE_LOG(LogZCCombat, Warning,
			TEXT("[Trace] 骨骼网格上找不到武器 Socket/骨骼「%s」，改用身前固定点扫掠"), *WeaponSocketName.ToString());
	}
}

int32 UZCCombatComponent::TickMeleeTrace(float DeltaTime)
{
	if (!bMeleeTraceActive || !MeleeTrace)
	{
		return 0;
	}

	// 有武器 Socket 时：用"上一帧采样点 → 当前帧采样点"做扫掠，
	// 相当于把刀的运动轨迹连成一条带体积的管道，快速挥刀也不会从目标身上"跳过"。
	// 没有 Socket 时：采样点固定在身前，逐帧扫掠会退化成原地小球（攻击距离骤减），
	// 因此改为每帧做一次全长度扫掠，靠命中缓存避免重复伤害。
	const FVector CurrentPoint = ComputeTracePoint();

	FVector SweepStart = LastTracePoint;
	FVector SweepEnd = CurrentPoint;
	if (!HasUsableWeaponSocket())
	{
		const AActor* Owner = GetOwner();
		const FVector Forward = Owner ? Owner->GetActorForwardVector() : FVector::ForwardVector;
		SweepStart = ComputeTracePoint();
		SweepEnd = SweepStart + Forward * FMath::Max(AttackRange, 1.0f);
	}

	const TArray<AActor*> Targets = MeleeTrace->SweepOnce(SweepStart, SweepEnd, AttackRadius, GetOwner());
	LastTracePoint = CurrentPoint;
	++TraceSampleCount;

#if !UE_BUILD_SHIPPING
	if (bDrawWeaponTrail)
	{
		if (UWorld* World = GetWorld())
		{
			// 橙线 = 本帧刀走过的线段（连起来就是真实轨迹）；红球 = 当前采样点
			DrawDebugLine(World, SweepStart, SweepEnd, FColor::Orange, false, 1.0f, 0, 2.0f);
			DrawDebugSphere(World, SweepEnd, 4.0f, 8, FColor::Red, false, 1.0f);
		}
	}
#endif
	++TraceSampleCount;

#if !UE_BUILD_SHIPPING
	if (bDrawWeaponTrail)
	{
		if (UWorld* World = GetWorld())
		{
			// 橙线 = 本帧刀走过的线段；黄球 = 扫掠半径，直观看到"管道"是否连上
			DrawDebugLine(World, SweepStart, SweepEnd, FColor::Orange, false, 1.0f, 0, 2.0f);
			DrawDebugSphere(World, SweepEnd, AttackRadius, 8, FColor::Yellow, false, 1.0f);
		}
	}
#endif

	if (Targets.Num() > 0)
	{
		for (const AActor* Target : Targets)
		{
			UE_LOG(LogZCCombat, Verbose, TEXT("[Trace] 扫掠命中 %s（采样点到目标 %.1f cm）"),
				Target ? *Target->GetName() : TEXT("无效"),
				Target ? FVector::Dist(SweepEnd, Target->GetActorLocation()) : 0.0f);
		}
	}

	if (Targets.Num() > 0)
	{
		for (const AActor* Target : Targets)
		{
			UE_LOG(LogZCCombat, Verbose, TEXT("[Trace] 扫掠命中 %s（采样点到目标 %.1f cm）"),
				Target ? *Target->GetName() : TEXT("无效"),
				Target ? FVector::Dist(SweepEnd, Target->GetActorLocation()) : 0.0f);
		}
	}

	if (Targets.Num() == 0)
	{
		return 0;
	}

	const int32 HitCount = ApplyDamageToTargets(Targets, CurrentTraceMultiplier);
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
		// 位移能证明"刀真的在动"：固定点扫掠时这个值接近 0
		const float TravelDistance = FVector::Dist(TraceFirstPoint, LastTracePoint);
#if !UE_BUILD_SHIPPING
		LogTraceBonePositions(TEXT("窗口结束"));
#endif
		UE_LOG(LogZCCombat, Verbose,
			TEXT("[Trace] 判定窗口结束：采样 %d 帧，武器位移 %.1f cm"), TraceSampleCount, TravelDistance);
	}

	bMeleeTraceActive = false;
	TraceSampleCount = 0;
	LastTracePoint = FVector::ZeroVector;
}

bool UZCCombatComponent::HasUsableWeaponSocket() const
{
	if (WeaponSocketName == NAME_None)
	{
		return false;
	}

	const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter)
	{
		return false;
	}

	const USkeletalMeshComponent* Mesh = OwnerCharacter->GetMesh();
	if (!Mesh)
	{
		return false;
	}

	// 允许直接写骨骼名：Skeleton 上没建 Socket 时，用骨骼本身的位置也能取到轨迹
	return Mesh->DoesSocketExist(WeaponSocketName) || Mesh->GetBoneIndex(WeaponSocketName) != INDEX_NONE;
}

FVector UZCCombatComponent::ComputeTracePoint() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return FVector::ZeroVector;
	}

	// 优先用武器 Socket：挥刀时采样点跟着刀走，轨迹才是真实的
	if (WeaponSocketName != NAME_None)
	{
		if (const ACharacter* OwnerCharacter = Cast<ACharacter>(Owner))
		{
			if (const USkeletalMeshComponent* Mesh = OwnerCharacter->GetMesh())
			{
				if (Mesh->DoesSocketExist(WeaponSocketName))
				{
					return Mesh->GetSocketLocation(WeaponSocketName);
				}
			}
		}
	}

	// 没有武器 Socket（或没配）：退回角色前方偏移点，与单次扫掠的起点一致
	return Owner->GetActorLocation() + Owner->GetActorForwardVector() * ForwardOffset;
}

int32 UZCCombatComponent::ApplyDamageToTargets(const TArray<AActor*>& Targets, float DamageMultiplier)
{
	// 攻方攻击力
	const float AttackValue = GetOwnerAttributeSet() ? GetOwnerAttributeSet()->GetAttack() : 0.0f;
	const float SafeMultiplier = FMath::Max(DamageMultiplier, 0.0f);

	int32 HitCount = 0;

	for (AActor* Target : Targets)
	{
		if (!IsValid(Target))
		{
			continue;
		}

		// 取目标防御力；没有 ASC 的 Actor 视为防御 0（可被击中但不扣血）
		float DefenseValue = 0.0f;
		if (IAbilitySystemInterface* TargetASI = Cast<IAbilitySystemInterface>(Target))
		{
			if (const UAbilitySystemComponent* TargetASC = TargetASI->GetAbilitySystemComponent())
			{
				if (const UZCAttributeSet* TargetAttributes = TargetASC->GetSet<UZCAttributeSet>())
				{
					DefenseValue = TargetAttributes->GetDefense();
				}
			}
		}

		FZCDamageInfo DamageInfo;
		DamageInfo.Damage = ComputeDamage(AttackValue, DefenseValue) * SafeMultiplier;
		DamageInfo.DamageType = EZCDamageType::Melee;
		DamageInfo.SourceActor = GetOwner();
		DamageInfo.bCritical = false;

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

	// 已死亡目标不再结算，避免鞭尸与死亡后持续触发表现
	if (TargetASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead))
	{
		return false;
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

	UE_LOG(LogZCCombat, Verbose, TEXT("[Damage] %s → %s：%.1f 点 %s伤害"),
		*GetOwner()->GetName(), *TargetActor->GetName(), DamageInfo.Damage,
		DamageInfo.DamageType == EZCDamageType::Melee ? TEXT("近战") : TEXT("其他"));

	return true;
}
