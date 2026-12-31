// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "Tests/SaltTestControllerStartEliminationTest.h"

#include "GameModes/SaltExperienceDefinition.h"
#include "GameModes/SaltExperienceManagerComponent.h"
#include "System/SaltGameInstance.h"


#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltTestControllerStartEliminationTest)

bool USaltTestControllerStartEliminationTest::IsBootProcessComplete() const
{

	if (const UWorld* World = GetWorld(); World != nullptr && World->IsGameWorld())
	{
		AGameStateBase* GameState = World->GetGameState();
		if (GameState != nullptr)
		{
			USaltExperienceManagerComponent* ExperienceComponent = GameState->FindComponentByClass<USaltExperienceManagerComponent>();
			if (ExperienceComponent != nullptr && ExperienceComponent->IsExperienceLoaded())
			{
				return ExperienceComponent->GetCurrentExperienceChecked()->GetName().Contains("Elimination");
			}
		}
	}

	return false;
}
