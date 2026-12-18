// Copyright (c) ZenlessCombat. All Rights Reserved.

/**
 * 属性集实现。
 *
 * 数据的唯一写入口是 GameplayEffect，本文件负责三件事：
 *   1. 构造时给出各项属性的初始基值（BaseValue）
 *   2. PreAttributeChange：把即将写入的值裁剪到合法区间
 *   3. PostGameplayEffectExecute：GE 结算后做最终裁剪、调试输出与死亡状态标记
 *
 * 为什么死亡判定放在 PostGameplayEffectExecute 而不是 PreAttributeChange：
 * PreAttributeChange 只改"待写入值"，不保证一定写入成功；
 * 只有 PostXXX 才是"已经生效"的确定时机。
 */
#include "ZCAttributeSet.h"

#include "AbilitySystemComponent.h"
#include "GameplayEffectExtension.h"
#include "Engine/Engine.h"
#include "ZCLogChannels.h"
#include "ZCCombatComponent.h"
#include "ZCGameplayTags.h"

UZCAttributeSet::UZCAttributeSet()
{
	// 属性初始值。注意这些是 BaseValue，之后应通过 GameplayEffect 修改。
	InitHealth(100.0f);
	InitMaxHealth(100.0f);
	InitAttack(10.0f);
	InitDefense(2.0f);
	InitImpact(10.0f);
	InitEnergy(0.0f);
	InitMaxEnergy(100.0f);
	InitDecibel(0.0f);
	InitMaxDecibel(3000.0f);
	InitSupportPoints(0.0f);
	InitMaxSupportPoints(6.0f);
	InitDaze(0.0f);
	InitMaxDaze(100.0f);
}

void UZCAttributeSet::ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const
{
	if (Attribute == GetHealthAttribute())
	{
		// 生命值不允许为负，也不允许超过当前上限
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxHealth());
	}
	else if (Attribute == GetMaxHealthAttribute())
	{
		// 上限至少为 1，避免除零与"瞬间死亡"
		NewValue = FMath::Max(NewValue, 1.0f);
	}
	else if (Attribute == GetAttackAttribute() || Attribute == GetDefenseAttribute()
		|| Attribute == GetImpactAttribute())
	{
		// 攻防/失衡强度不允许为负，否则伤害或失衡公式会出现反向结果
		NewValue = FMath::Max(NewValue, 0.0f);
	}
	else if (Attribute == GetEnergyAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxEnergy());
	}
	else if (Attribute == GetMaxEnergyAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.0f);
	}
	else if (Attribute == GetDecibelAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxDecibel());
	}
	else if (Attribute == GetMaxDecibelAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.0f);
	}
	else if (Attribute == GetSupportPointsAttribute())
	{
		// 支援点数：0 ~ 上限（默认 6），不自动回复
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxSupportPoints());
	}
	else if (Attribute == GetMaxSupportPointsAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.0f);
	}
	else if (Attribute == GetDazeAttribute())
	{
		// 当前失衡值夹在 [0, MaxDaze]
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxDaze());
	}
	else if (Attribute == GetMaxDazeAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.0f);
	}
}

void UZCAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	ClampAttribute(Attribute, NewValue);
}

void UZCAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	const FGameplayAttribute ChangedAttribute = Data.EvaluatedData.Attribute;

	// ---------- 失衡值：累积到上限触发进入失衡（阶段四） ----------
	if (ChangedAttribute == GetDazeAttribute())
	{
		// GE 结算后仍可能越界（PreAttributeChange 不写回 BaseValue），再裁一次
		SetDaze(FMath::Clamp(GetDaze(), 0.0f, GetMaxDaze()));

		UAbilitySystemComponent& TargetASC = Data.Target;
		AActor* TargetAvatar = TargetASC.GetAvatarActor();
		if (!TargetAvatar || GetDaze() < GetMaxDaze() - KINDA_SMALL_NUMBER)
		{
			return;
		}

		// 已死亡或已在失衡中不重复触发
		if (TargetASC.HasMatchingGameplayTag(ZCGameplayTags::State_Dead)
			|| TargetASC.HasMatchingGameplayTag(ZCGameplayTags::State_Staggered))
		{
			return;
		}

		// 是否进入失衡由目标自己的战斗组件决定（bCanBeStaggered：敌人开启，玩家暂关闭）
		if (UZCCombatComponent* CombatComponent = TargetAvatar->FindComponentByClass<UZCCombatComponent>())
		{
			if (CombatComponent->bCanBeStaggered)
			{
				CombatComponent->EnterStaggered();
			}
		}
		return;
	}

	// ---------- 生命值：最终裁剪、调试输出与死亡判定 ----------
	if (ChangedAttribute != GetHealthAttribute())
	{
		return;
	}

	// GE 结算后 Health 仍可能越界（PreAttributeChange 不写回 BaseValue），再裁一次
	SetHealth(FMath::Clamp(GetHealth(), 0.0f, GetMaxHealth()));

	UAbilitySystemComponent& TargetASC = Data.Target;
	AActor* TargetAvatar = TargetASC.GetAvatarActor();
	const FString TargetName = TargetAvatar ? TargetAvatar->GetName() : TEXT("Unknown");

	UE_LOG(LogZCCombat, Log, TEXT("[伤害结算] 目标=%s 剩余生命=%.1f / %.1f"),
		*TargetName, GetHealth(), GetMaxHealth());

#if !UE_BUILD_SHIPPING
	// 阶段一还没有 HUD，先用屏幕调试信息给出即时反馈，方便 PIE 里肉眼验收
	if (GEngine && TargetAvatar)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Yellow,
			FString::Printf(TEXT("[ZC] %s 受到 %.1f 伤害，剩余 %.1f / %.1f"),
				*TargetName,
				Data.EvaluatedData.Magnitude < 0.0f ? -Data.EvaluatedData.Magnitude : Data.EvaluatedData.Magnitude,
				GetHealth(), GetMaxHealth()));
	}
#endif

	// 死亡：阶段一只打标记并记录日志，后续由角色模块负责播放死亡表现
	if (GetHealth() <= 0.0f && !TargetASC.HasMatchingGameplayTag(ZCGameplayTags::State_Dead))
	{
		TargetASC.AddLooseGameplayTag(ZCGameplayTags::State_Dead);
		UE_LOG(LogZCCombat, Log, TEXT("[死亡] %s 生命值归零"), *TargetName);
	}
}
