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
#include "Engine/Engine.h"
#include "GameplayEffect.h"
#include "ZCAttributeSet.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCCombatTypes.h"
#include "ZCDamageGameplayEffect.h"
#include "ZCGameplayTags.h"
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
		DamageInfo.SourceActor = Owner;
		DamageInfo.bCritical = false;

		if (ApplyDamageToActor(Target, DamageInfo))
		{
			++HitCount;
		}
	}

	UE_LOG(LogZCCombat, Log, TEXT("[Attack] %s 执行近战判定（攻击力 %.1f，范围 %.0f），命中 %d 个目标"),
		*Owner->GetName(), AttackValue, AttackRange, HitCount);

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

	UE_LOG(LogZCCombat, Verbose, TEXT("[Damage] %s → %s：%.1f 点 %s伤害"),
		*GetOwner()->GetName(), *TargetActor->GetName(), DamageInfo.Damage,
		DamageInfo.DamageType == EZCDamageType::Melee ? TEXT("近战") : TEXT("其他"));

	return true;
}
