// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCBaseCharacter.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "TimerManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "ZCAttributeSet.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCGameplayTags.h"
#include "ZCHitReactionAbility.h"
#include "ZCLogChannels.h"

AZCBaseCharacter::AZCBaseCharacter()
{
	PrimaryActorTick.bCanEverTick = false;

	// 胶囊体：二次元动作游戏常用尺寸，先按 42 半径 / 96 半高起步
	GetCapsuleComponent()->InitCapsuleSize(42.0f, 96.0f);

	// 朝向由控制器/移动方向决定，避免相机拖动时角色原地转圈
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.0f, 540.0f, 0.0f);
	Movement->JumpZVelocity = 500.0f;
	Movement->AirControl = 0.35f;
	// 注：移动已由动画根运动（RootMotionFromEverything）驱动，MaxWalkSpeed / MaxAcceleration /
	// BrakingDecelerationWalking 不再影响移动表现，保持引擎默认值即可

	// GAS：ASC 与属性集作为子对象创建，保证每个角色各持一份
	AbilitySystemComponent = CreateDefaultSubobject<UZCAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UZCAttributeSet>(TEXT("AttributeSet"));

	// 阶段一先用现成的角色网格，避免出现"隐形胶囊"难以肉眼验收。
	// 资产路径若变动（或换角色）只需改这里；找不到时角色仍可移动，仅无外观。
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> DefaultMeshFinder(
		TEXT("/Game/zzz/Character/Anbi/Model/SK_Anbi/SkeletalMeshes/SK_Anbi.SK_Anbi"));

	if (DefaultMeshFinder.Succeeded() && GetMesh())
	{
		GetMesh()->SetSkeletalMeshAsset(DefaultMeshFinder.Object);
		// UE 角色网格默认朝 +Y，需要转 -90 度对齐胶囊体朝向
		GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -96.0f));
		GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	}
	else
	{
		UE_LOG(LogZCCharacter, Warning, TEXT("[角色] 未找到默认骨骼网格，角色将以胶囊体形式出现"));
	}

	// 动画实例兜底：先挂一个引擎原生 UAnimInstance。
	// 原因：工程里现有的 ABP_Anbi_Base 父类是 /Script/zzz.ZzzAnimInstance（来自另一个工程），
	// 在本工程加载失败，直接挂它会让角色在 CDO 构造时报错。
	// 原生 UAnimInstance 足以播放蒙太奇，先保证"连招有动作"；
	// 等动画蓝图修好后，BeginPlay 会自动升级（见 TryUpgradeAnimBlueprint）。
	if (GetMesh())
	{
		GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
	}
}

void AZCBaseCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 运行时尝试升级到项目动画蓝图（软路径加载，失败只提示不报错）
	TryUpgradeAnimBlueprint();
}

void AZCBaseCharacter::TryUpgradeAnimBlueprint()
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	if (!MeshComponent)
	{
		return;
	}

	// 已经挂的不是兜底类，说明蓝图里指定过，尊重外部配置
	if (MeshComponent->GetAnimClass() && MeshComponent->GetAnimClass() != UAnimInstance::StaticClass())
	{
		return;
	}

	// 蓝图路径集中在这里；换角色时只改这一行
	const TCHAR* AnimBlueprintPath = TEXT("/Game/zzz/Character/Anbi/Animations/ABP_Anbi_Base.ABP_Anbi_Base_C");

	UClass* AnimBlueprintClass = LoadClass<UAnimInstance>(nullptr, AnimBlueprintPath);
	if (!AnimBlueprintClass)
	{
		// 这是可预期状态（蓝图可能尚未修好），只记一次普通日志
		UE_LOG(LogZCCharacter, Log,
			TEXT("[角色] 未找到可用的动画蓝图 %s，使用原生 UAnimInstance：蒙太奇可播，但缺少移动/待机动画"),
			AnimBlueprintPath);
		return;
	}

	MeshComponent->SetAnimInstanceClass(AnimBlueprintClass);
	UE_LOG(LogZCCharacter, Log, TEXT("[角色] 已升级到动画蓝图 %s"), *AnimBlueprintClass->GetName());
}

UAbilitySystemComponent* AZCBaseCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AZCBaseCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 角色已 Spawn、子对象已创建，此时初始化 GAS 最稳妥
	InitializeAbilitySystem();
}

void AZCBaseCharacter::InitializeAbilitySystem()
{
	if (bAbilitySystemInitialized || !AbilitySystemComponent)
	{
		return;
	}

	// 单机：Owner 与 Avatar 都是角色自身
	AbilitySystemComponent->InitAbilityActorInfo(this, this);

	// 授予默认技能（内部会去重）
	AbilitySystemComponent->GrantAbilities(DefaultAbilities);

	bAbilitySystemInitialized = true;

	UE_LOG(LogZCCharacter, Log, TEXT("[角色] %s 完成 GAS 初始化（技能 %d 个，HP %.0f）"),
		*GetName(), DefaultAbilities.Num(), GetHealth());
}

// ---------------------------------------------------------------------------
// 属性读取便捷函数
// 统一做空判断，避免 UI / AI 在属性集尚未创建时访问导致崩溃
// ---------------------------------------------------------------------------
float AZCBaseCharacter::GetHealth() const
{
	return AttributeSet ? AttributeSet->GetHealth() : 0.0f;
}

float AZCBaseCharacter::GetMaxHealth() const
{
	return AttributeSet ? AttributeSet->GetMaxHealth() : 0.0f;
}

float AZCBaseCharacter::GetAttack() const
{
	return AttributeSet ? AttributeSet->GetAttack() : 0.0f;
}

float AZCBaseCharacter::GetDefense() const
{
	return AttributeSet ? AttributeSet->GetDefense() : 0.0f;
}

bool AZCBaseCharacter::IsDead() const
{
	return AbilitySystemComponent
		&& AbilitySystemComponent->HasMatchingGameplayTag(ZCGameplayTags::State_Dead);
}

// ---------------------------------------------------------------------------
// 受击反馈
//
// 设计取舍：数值与状态走 GAS（GE 扣 HP、标签表示硬直），但"播什么动作、
// 退多远"属于表现，放在角色自己身上，避免战斗模块反向依赖角色模块
// （战斗组件只通过 IZCHitReactionInterface 通知，不认识具体角色类）。
// ---------------------------------------------------------------------------

void AZCBaseCharacter::HandleHitReceived(const FZCDamageInfo& DamageInfo, const FVector& HitDirection)
{
	UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent();

	// 已死亡：不再做受击反馈，避免"尸体抖动"
	if (ASC && ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Dead))
	{
		return;
	}

	// 无敌状态不受受击影响（完美技能 / 终结技 / 闪避无敌帧 / 强化特殊技 / 连携）：
	// 正常伤害结算层在无敌时已丢弃伤害不会走到这里，这里兜底防御
	if (ASC && ASC->HasMatchingGameplayTag(ZCGameplayTags::State_Invincible))
	{
		UE_LOG(LogZCCharacter, Log, TEXT("[受击] %s 处于无敌状态（State.Invincible），忽略本次受击"), *GetName());
		return;
	}

	const AActor* SourceActor = DamageInfo.SourceActor.Get();
	const bool bFromBack = UZCHitReactionAbility::IsHitFromBack(HitDirection, GetActorForwardVector());

	// 受击 GA 路由：重/轻 × 背后/正面 → 四个受击 GA 之一（角色已授予该 GA 才走；敌人/未授予走旧兜底）
	bool bHitAbilityActivated = false;
	if (ASC)
	{
		const TSubclassOf<UZCHitReactionAbility> HitAbilityClass =
			UZCHitReactionAbility::SelectHitReactionAbilityClass(DamageInfo.bHeavyAttack, bFromBack);
		if (HitAbilityClass && ASC->FindAbilitySpecFromClass(HitAbilityClass))
		{
			bHitAbilityActivated = ASC->TryActivateAbilityByClassSafe(HitAbilityClass);
		}
	}

	UE_LOG(LogZCCharacter, Log,
		TEXT("[受击] %s 受到 %.1f 点伤害（来源 %s，受击=%s/%s）→ %s"),
		*GetName(),
		DamageInfo.Damage,
		SourceActor ? *SourceActor->GetName() : TEXT("未知"),
		DamageInfo.bHeavyAttack ? TEXT("重击") : TEXT("轻击"),
		bFromBack ? TEXT("背后") : TEXT("正面"),
		bHitAbilityActivated ? TEXT("受击 GA 接管（State.Hit + 蒙太奇根位移）") : TEXT("旧硬直/击退兜底"));

	if (bHitAbilityActivated)
	{
		// 受击 GA 负责 State.Hit（OwnedTags）、受击蒙太奇与自带根运动位移；
		// 不再额外施加旧击退（避免与蒙太奇 104/203cm 的根位移叠加）
		return;
	}

	// 旧兜底（敌人 / 未授予受击 GA 的角色）：硬直标签 + 可选旧受击蒙太奇 + 击退
	if (ASC && HitStunDuration > 0.0f)
	{
		ASC->AddLooseGameplayTag(ZCGameplayTags::State_Hit);
		GetWorldTimerManager().SetTimer(
			HitStunTimerHandle,
			this,
			&AZCBaseCharacter::ClearHitStun,
			FMath::Max(HitStunDuration, 0.01f),
			false);
	}

	PlayHitReactionAnimation();
	ApplyHitKnockback(HitDirection);
}

void AZCBaseCharacter::ClearHitStun()
{
	if (UZCAbilitySystemComponent* ASC = GetZCAbilitySystemComponent())
	{
		ASC->RemoveLooseGameplayTag(ZCGameplayTags::State_Hit);
	}
}

void AZCBaseCharacter::PlayHitReactionAnimation()
{
	// 没有配置受击蒙太奇时只保留硬直与击退，不报错（美术资产可以后补）
	if (HitReactMontage.IsNull())
	{
		return;
	}

	UAnimMontage* Montage = HitReactMontage.LoadSynchronous();
	if (!Montage)
	{
		return;
	}

	USkeletalMeshComponent* MeshComponent = GetMesh();
	UAnimInstance* AnimInstance = MeshComponent ? MeshComponent->GetAnimInstance() : nullptr;
	if (AnimInstance)
	{
		AnimInstance->Montage_Play(Montage);
	}
}

void AZCBaseCharacter::ApplyHitKnockback(const FVector& HitDirection)
{
	if (KnockbackStrength <= 0.0f)
	{
		return;
	}

	// 受击方向为水平向量；方向缺失时退化为"向后退"
	FVector Direction = HitDirection.GetSafeNormal2D();
	if (Direction.IsNearlyZero())
	{
		Direction = -GetActorForwardVector();
	}

	// 带一点向上分量，落地更有"被打飞"的感觉；XY/Z 都覆盖，避免与移动输入打架
	LaunchCharacter(Direction * KnockbackStrength + FVector(0.0f, 0.0f, 120.0f), true, true);
}
