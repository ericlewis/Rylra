// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "ShooterTestsActorTestHelper.h"

#include "Character/SaltCharacter.h"
#include "Components/SkeletalMeshComponent.h"

FShooterTestsActorTestHelper::FShooterTestsActorTestHelper(APawn* Pawn)
{
	checkf(Pawn, TEXT("Pawn is invalid."));

	SaltCharacter = Cast<ASaltCharacter>(Pawn);
	checkf(SaltCharacter, TEXT("Cannot cast Pawn to a Salt Character."));

	UActorComponent* ActorComponent = SaltCharacter->GetComponentByClass(USkeletalMeshComponent::StaticClass());
	checkf(ActorComponent, TEXT("Cannot find SkeletalMeshComponent from the SaltCharacter."));

	SkeletalMeshComponent = Cast<USkeletalMeshComponent>(ActorComponent);
	checkf(SkeletalMeshComponent, TEXT("Cannot cast component to SkeletalMeshComponent."));
	
	AbilitySystemComponent = SaltCharacter->GetSaltAbilitySystemComponent();
	checkf(AbilitySystemComponent, TEXT("Salt Character does not have a valid AbilitySystemComponent."));

	const FName CharacterSpawn = TEXT("GameplayCue.Character.Spawn");
	GameplayCueCharacterSpawnTag = FGameplayTag::RequestGameplayTag(CharacterSpawn, true);
}

bool FShooterTestsActorTestHelper::IsPawnFullySpawned()
{
	bool bIsCurrentlySpawning = AbilitySystemComponent->IsGameplayCueActive(GameplayCueCharacterSpawnTag);
	return !bIsCurrentlySpawning;
}

FShooterTestsActorInputTestHelper::FShooterTestsActorInputTestHelper(APawn* Pawn) : FShooterTestsActorTestHelper(Pawn)
{
	PawnActions = MakeUnique<FShooterTestsPawnTestActions>(Pawn);
}

void FShooterTestsActorInputTestHelper::PerformInput(InputActionType Type)
{
	switch (Type)
	{
		case InputActionType::Crouch:
			PawnActions->ToggleCrouch();
			break;
		case InputActionType::Melee:
			PawnActions->PerformMelee();
			break;
		case InputActionType::Jump:
			PawnActions->PerformJump();
			break;
		case InputActionType::MoveForward:
			PawnActions->MoveForward();
			break;
		case InputActionType::MoveBackward:
			PawnActions->MoveBackward();
			break;
		case InputActionType::StrafeLeft:
			PawnActions->StrafeLeft();
			break;
		case InputActionType::StrafeRight:
			PawnActions->StrafeRight();
			break;
		default:
			checkNoEntry();
	}
}

void FShooterTestsActorInputTestHelper::StopAllInput()
{
	PawnActions->StopAllActions();
}