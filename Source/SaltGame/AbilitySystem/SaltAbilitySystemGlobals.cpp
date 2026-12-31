// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltAbilitySystemGlobals.h"

#include "SaltGameplayEffectContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltAbilitySystemGlobals)

struct FGameplayEffectContext;

USaltAbilitySystemGlobals::USaltAbilitySystemGlobals(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

FGameplayEffectContext* USaltAbilitySystemGlobals::AllocGameplayEffectContext() const
{
	return new FSaltGameplayEffectContext();
}

