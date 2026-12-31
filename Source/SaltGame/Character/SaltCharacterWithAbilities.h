// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Character/SaltCharacter.h"

#include "SaltCharacterWithAbilities.generated.h"

#define UE_API SALTGAME_API

class UAbilitySystemComponent;
class USaltAbilitySystemComponent;
class UObject;

// ASaltCharacter typically gets the ability system component from the possessing player state
// This represents a character with a self-contained ability system component.
UCLASS(MinimalAPI, Blueprintable)
class ASaltCharacterWithAbilities : public ASaltCharacter
{
	GENERATED_BODY()

public:
	UE_API ASaltCharacterWithAbilities(const FObjectInitializer& ObjectInitializer);

	UE_API virtual void PostInitializeComponents() override;

	UE_API virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

private:

	// The ability system component sub-object used by player characters.
	UPROPERTY(VisibleAnywhere, Category = "Salt|PlayerState")
	TObjectPtr<USaltAbilitySystemComponent> AbilitySystemComponent;
	
	// Health attribute set used by this actor.
	UPROPERTY()
	TObjectPtr<const class USaltHealthSet> HealthSet;
	// Combat attribute set used by this actor.
	UPROPERTY()
	TObjectPtr<const class USaltCombatSet> CombatSet;
};

#undef UE_API
