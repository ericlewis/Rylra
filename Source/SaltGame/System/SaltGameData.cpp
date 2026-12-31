// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltGameData.h"
#include "SaltAssetManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltGameData)

USaltGameData::USaltGameData()
{
}

const USaltGameData& USaltGameData::USaltGameData::Get()
{
	return USaltAssetManager::Get().GetGameData();
}
