// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltGameplayAbility_Jump.h"

#include "AbilitySystem/Abilities/SaltGameplayAbility.h"
#include "Character/SaltCharacter.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltGameplayAbility_Jump)

struct FGameplayTagContainer;


USaltGameplayAbility_Jump::USaltGameplayAbility_Jump(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
}

bool USaltGameplayAbility_Jump::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!ActorInfo || !ActorInfo->AvatarActor.IsValid())
	{
		return false;
	}

	const ASaltCharacter* SaltCharacter = Cast<ASaltCharacter>(ActorInfo->AvatarActor.Get());
	if (!SaltCharacter || !SaltCharacter->CanJump())
	{
		return false;
	}

	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	return true;
}

void USaltGameplayAbility_Jump::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// Stop jumping in case the ability blueprint doesn't call it.
	CharacterJumpStop();

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void USaltGameplayAbility_Jump::CharacterJumpStart()
{
	if (ASaltCharacter* SaltCharacter = GetSaltCharacterFromActorInfo())
	{
		if (SaltCharacter->IsLocallyControlled() && !SaltCharacter->bPressedJump)
		{
			SaltCharacter->UnCrouch();
			SaltCharacter->Jump();
		}
	}
}

void USaltGameplayAbility_Jump::CharacterJumpStop()
{
	if (ASaltCharacter* SaltCharacter = GetSaltCharacterFromActorInfo())
	{
		if (SaltCharacter->IsLocallyControlled() && SaltCharacter->bPressedJump)
		{
			SaltCharacter->StopJumping();
		}
	}
}

