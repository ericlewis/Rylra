// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AssetTypeActions_SaltContextEffectsLibrary.h"

#include "Feedback/ContextEffects/SaltContextEffectsLibrary.h"

class UClass;

#define LOCTEXT_NAMESPACE "AssetTypeActions"

UClass* FAssetTypeActions_SaltContextEffectsLibrary::GetSupportedClass() const
{
	return USaltContextEffectsLibrary::StaticClass();
}

#undef LOCTEXT_NAMESPACE
