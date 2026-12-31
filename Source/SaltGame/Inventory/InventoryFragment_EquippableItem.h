// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Inventory/SaltInventoryItemDefinition.h"
#include "Templates/SubclassOf.h"

#include "InventoryFragment_EquippableItem.generated.h"

class USaltEquipmentDefinition;
class UObject;

UCLASS()
class UInventoryFragment_EquippableItem : public USaltInventoryItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category=Salt)
	TSubclassOf<USaltEquipmentDefinition> EquipmentDefinition;
};
