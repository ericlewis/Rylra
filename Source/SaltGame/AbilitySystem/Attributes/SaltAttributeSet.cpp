// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltAttributeSet.h"

#include "AbilitySystem/SaltAbilitySystemComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltAttributeSet)

class UWorld;


USaltAttributeSet::USaltAttributeSet()
{
}

UWorld* USaltAttributeSet::GetWorld() const
{
	const UObject* Outer = GetOuter();
	check(Outer);

	return Outer->GetWorld();
}

USaltAbilitySystemComponent* USaltAttributeSet::GetSaltAbilitySystemComponent() const
{
	return Cast<USaltAbilitySystemComponent>(GetOwningAbilitySystemComponent());
}

