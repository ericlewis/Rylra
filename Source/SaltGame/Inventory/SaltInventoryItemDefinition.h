// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"

#include "SaltInventoryItemDefinition.generated.h"

template <typename T> class TSubclassOf;

class USaltInventoryItemInstance;
struct FFrame;

//////////////////////////////////////////////////////////////////////

// Represents a fragment of an item definition
UCLASS(MinimalAPI, DefaultToInstanced, EditInlineNew, Abstract)
class USaltInventoryItemFragment : public UObject
{
	GENERATED_BODY()

public:
	virtual void OnInstanceCreated(USaltInventoryItemInstance* Instance) const {}
};

//////////////////////////////////////////////////////////////////////

/**
 * USaltInventoryItemDefinition
 */
UCLASS(Blueprintable, Const, Abstract)
class USaltInventoryItemDefinition : public UObject
{
	GENERATED_BODY()

public:
	USaltInventoryItemDefinition(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category=Display)
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category=Display, Instanced)
	TArray<TObjectPtr<USaltInventoryItemFragment>> Fragments;

public:
	const USaltInventoryItemFragment* FindFragmentByClass(TSubclassOf<USaltInventoryItemFragment> FragmentClass) const;
};

//@TODO: Make into a subsystem instead?
UCLASS()
class USaltInventoryFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

	UFUNCTION(BlueprintCallable, meta=(DeterminesOutputType=FragmentClass))
	static const USaltInventoryItemFragment* FindItemDefinitionFragment(TSubclassOf<USaltInventoryItemDefinition> ItemDef, TSubclassOf<USaltInventoryItemFragment> FragmentClass);
};
