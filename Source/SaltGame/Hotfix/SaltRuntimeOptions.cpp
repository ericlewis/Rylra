// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltRuntimeOptions.h"

#include "UObject/Class.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltRuntimeOptions)

USaltRuntimeOptions::USaltRuntimeOptions()
{
	OptionCommandPrefix = TEXT("ro");
}

USaltRuntimeOptions* USaltRuntimeOptions::GetRuntimeOptions()
{
	return GetMutableDefault<USaltRuntimeOptions>();
}

const USaltRuntimeOptions& USaltRuntimeOptions::Get()
{
	const USaltRuntimeOptions& RuntimeOptions = *GetDefault<USaltRuntimeOptions>();
	return RuntimeOptions;
}
