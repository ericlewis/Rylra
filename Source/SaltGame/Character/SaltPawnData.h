// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Engine/DataAsset.h"

#include "SaltPawnData.generated.h"

#define UE_API SALTGAME_API

class APawn;
class USaltAbilitySet;
class USaltAbilityTagRelationshipMapping;
class USaltCameraMode;
class USaltInputConfig;
class UObject;


/**
 * USaltPawnData
 *
 *	Non-mutable data asset that contains properties used to define a pawn.
 */
UCLASS(MinimalAPI, BlueprintType, Const, Meta = (DisplayName = "Salt Pawn Data", ShortTooltip = "Data asset used to define a Pawn."))
class USaltPawnData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UE_API USaltPawnData(const FObjectInitializer& ObjectInitializer);

public:

	// Class to instantiate for this pawn (should usually derive from ASaltPawn or ASaltCharacter).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Salt|Pawn")
	TSubclassOf<APawn> PawnClass;

	// Ability sets to grant to this pawn's ability system.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Salt|Abilities")
	TArray<TObjectPtr<USaltAbilitySet>> AbilitySets;

	// What mapping of ability tags to use for actions taking by this pawn
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Salt|Abilities")
	TObjectPtr<USaltAbilityTagRelationshipMapping> TagRelationshipMapping;

	// Input configuration used by player controlled pawns to create input mappings and bind input actions.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Salt|Input")
	TObjectPtr<USaltInputConfig> InputConfig;

	// Default camera mode used by player controlled pawns.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Salt|Camera")
	TSubclassOf<USaltCameraMode> DefaultCameraMode;
};

#undef UE_API
