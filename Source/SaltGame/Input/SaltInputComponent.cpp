// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltInputComponent.h"

#include "EnhancedInputSubsystems.h"
#include "Player/SaltLocalPlayer.h"
#include "Settings/SaltSettingsLocal.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltInputComponent)

class USaltInputConfig;

USaltInputComponent::USaltInputComponent(const FObjectInitializer& ObjectInitializer)
{
}

void USaltInputComponent::AddInputMappings(const USaltInputConfig* InputConfig, UEnhancedInputLocalPlayerSubsystem* InputSubsystem) const
{
	check(InputConfig);
	check(InputSubsystem);

	// Here you can handle any custom logic to add something from your input config if required
}

void USaltInputComponent::RemoveInputMappings(const USaltInputConfig* InputConfig, UEnhancedInputLocalPlayerSubsystem* InputSubsystem) const
{
	check(InputConfig);
	check(InputSubsystem);

	// Here you can handle any custom logic to remove input mappings that you may have added above
}

void USaltInputComponent::RemoveBinds(TArray<uint32>& BindHandles)
{
	for (uint32 Handle : BindHandles)
	{
		RemoveBindingByHandle(Handle);
	}
	BindHandles.Reset();
}
