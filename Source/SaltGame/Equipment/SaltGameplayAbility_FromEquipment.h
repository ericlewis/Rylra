// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AbilitySystem/Abilities/SaltGameplayAbility.h"

#include "SaltGameplayAbility_FromEquipment.generated.h"

class USaltEquipmentInstance;
class USaltInventoryItemInstance;

/**
 * USaltGameplayAbility_FromEquipment
 *
 * An ability granted by and associated with an equipment instance
 */
UCLASS()
class USaltGameplayAbility_FromEquipment : public USaltGameplayAbility
{
	GENERATED_BODY()

public:

	USaltGameplayAbility_FromEquipment(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UFUNCTION(BlueprintCallable, Category="Salt|Ability")
	USaltEquipmentInstance* GetAssociatedEquipment() const;

	UFUNCTION(BlueprintCallable, Category = "Salt|Ability")
	USaltInventoryItemInstance* GetAssociatedItem() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

};
