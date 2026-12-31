// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltWeaponDebugSettings.h"
#include "Misc/App.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltWeaponDebugSettings)

USaltWeaponDebugSettings::USaltWeaponDebugSettings()
{
}

FName USaltWeaponDebugSettings::GetCategoryName() const
{
	return FApp::GetProjectName();
}

