// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltInventoryItemDefinition.h"

#include "Templates/SubclassOf.h"
#include "UObject/ObjectPtr.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltInventoryItemDefinition)

//////////////////////////////////////////////////////////////////////
// USaltInventoryItemDefinition

USaltInventoryItemDefinition::USaltInventoryItemDefinition(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

const USaltInventoryItemFragment* USaltInventoryItemDefinition::FindFragmentByClass(TSubclassOf<USaltInventoryItemFragment> FragmentClass) const
{
	if (FragmentClass != nullptr)
	{
		for (USaltInventoryItemFragment* Fragment : Fragments)
		{
			if (Fragment && Fragment->IsA(FragmentClass))
			{
				return Fragment;
			}
		}
	}

	return nullptr;
}

//////////////////////////////////////////////////////////////////////
// USaltInventoryItemDefinition

const USaltInventoryItemFragment* USaltInventoryFunctionLibrary::FindItemDefinitionFragment(TSubclassOf<USaltInventoryItemDefinition> ItemDef, TSubclassOf<USaltInventoryItemFragment> FragmentClass)
{
	if ((ItemDef != nullptr) && (FragmentClass != nullptr))
	{
		return GetDefault<USaltInventoryItemDefinition>(ItemDef)->FindFragmentByClass(FragmentClass);
	}
	return nullptr;
}

