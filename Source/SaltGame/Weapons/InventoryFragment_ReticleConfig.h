// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Inventory/SaltInventoryItemDefinition.h"

#include "InventoryFragment_ReticleConfig.generated.h"

class USaltReticleWidgetBase;
class UObject;

UCLASS()
class UInventoryFragment_ReticleConfig : public USaltInventoryItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Reticle)
	TArray<TSubclassOf<USaltReticleWidgetBase>> ReticleWidgets;
};
