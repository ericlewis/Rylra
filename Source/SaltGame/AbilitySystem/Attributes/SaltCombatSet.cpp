// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltCombatSet.h"

#include "AbilitySystem/Attributes/SaltAttributeSet.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltCombatSet)

class FLifetimeProperty;


USaltCombatSet::USaltCombatSet()
	: BaseDamage(0.0f)
	, BaseHeal(0.0f)
{
}

void USaltCombatSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(USaltCombatSet, BaseDamage, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(USaltCombatSet, BaseHeal, COND_OwnerOnly, REPNOTIFY_Always);
}

void USaltCombatSet::OnRep_BaseDamage(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(USaltCombatSet, BaseDamage, OldValue);
}

void USaltCombatSet::OnRep_BaseHeal(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(USaltCombatSet, BaseHeal, OldValue);
}

