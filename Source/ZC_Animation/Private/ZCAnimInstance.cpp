// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCAnimInstance.h"

#include "GameFramework/Pawn.h"
#include "ZCComboComponent.h"

UZCComboComponent* UZCAnimInstance::GetComboComponent() const
{
	const APawn* OwnerPawn = TryGetPawnOwner();
	return OwnerPawn ? OwnerPawn->FindComponentByClass<UZCComboComponent>() : nullptr;
}

bool UZCAnimInstance::IsComboActive() const
{
	const UZCComboComponent* ComboComponent = GetComboComponent();
	return ComboComponent && ComboComponent->IsComboActive();
}

int32 UZCAnimInstance::GetComboSegmentIndex() const
{
	const UZCComboComponent* ComboComponent = GetComboComponent();
	return ComboComponent ? ComboComponent->GetCurrentSegmentIndex() : INDEX_NONE;
}

bool UZCAnimInstance::IsComboWindowOpen() const
{
	const UZCComboComponent* ComboComponent = GetComboComponent();
	return ComboComponent && ComboComponent->IsComboWindowOpen();
}
