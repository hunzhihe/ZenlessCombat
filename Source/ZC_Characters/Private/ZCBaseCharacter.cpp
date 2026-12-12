// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCBaseCharacter.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "ZCAttributeSet.h"
#include "ZCAbilitySystemComponent.h"
#include "ZCGameplayTags.h"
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
	Movement->MaxWalkSpeed = 600.0f;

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

	// 动画蓝图：连招蒙太奇要靠 AnimInstance 播放，没有它就只剩逻辑没有动作。
	// 这里默认指向 Anbi 的 ABP；换角色时同步改路径，或在角色蓝图里覆盖 AnimClass。
	static ConstructorHelpers::FClassFinder<UAnimInstance> DefaultAnimBlueprintFinder(
		TEXT("/Game/zzz/Character/Anbi/Animations/ABP_Anbi_Base"));

	if (DefaultAnimBlueprintFinder.Succeeded() && GetMesh())
	{
		GetMesh()->SetAnimInstanceClass(DefaultAnimBlueprintFinder.Class);
	}
	else
	{
		UE_LOG(LogZCCharacter, Warning, TEXT("[角色] 未找到默认动画蓝图，蒙太奇不会播放（连招逻辑仍正常）"));
	}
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
