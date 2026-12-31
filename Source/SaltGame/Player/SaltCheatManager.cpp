// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltCheatManager.h"
#include "GameFramework/Pawn.h"
#include "SaltPlayerController.h"
#include "SaltDebugCameraController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Console.h"
#include "GameFramework/HUD.h"
#include "System/SaltAssetManager.h"
#include "System/SaltGameData.h"
#include "SaltGameplayTags.h"
#include "AbilitySystem/SaltAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/SaltHealthComponent.h"
#include "Character/SaltPawnExtensionComponent.h"
#include "System/SaltSystemStatics.h"
#include "Development/SaltDeveloperSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltCheatManager)

DEFINE_LOG_CATEGORY(LogSaltCheat);

namespace SaltCheat
{
	static const FName NAME_Fixed = FName(TEXT("Fixed"));
	
	static bool bEnableDebugCameraCycling = false;
	static FAutoConsoleVariableRef CVarEnableDebugCameraCycling(
		TEXT("SaltCheat.EnableDebugCameraCycling"),
		bEnableDebugCameraCycling,
		TEXT("If true then you can cycle the debug camera while running the game."),
		ECVF_Cheat);

	static bool bStartInGodMode = false;
	static FAutoConsoleVariableRef CVarStartInGodMode(
		TEXT("SaltCheat.StartInGodMode"),
		bStartInGodMode,
		TEXT("If true then the God cheat will be applied on begin play"),
		ECVF_Cheat);
};


USaltCheatManager::USaltCheatManager()
{
	DebugCameraControllerClass = ASaltDebugCameraController::StaticClass();
}

void USaltCheatManager::InitCheatManager()
{
	Super::InitCheatManager();

#if WITH_EDITOR
	if (GIsEditor)
	{
		APlayerController* PC = GetOuterAPlayerController();
		for (const FSaltCheatToRun& CheatRow : GetDefault<USaltDeveloperSettings>()->CheatsToRun)
		{
			if (CheatRow.Phase == ECheatExecutionTime::OnCheatManagerCreated)
			{
				PC->ConsoleCommand(CheatRow.Cheat, /*bWriteToLog=*/ true);
			}
		}
	}
#endif

	if (SaltCheat::bStartInGodMode)
	{
		God();	
	}
}

void USaltCheatManager::CheatOutputText(const FString& TextToOutput)
{
#if USING_CHEAT_MANAGER
	// Output to the console.
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->ViewportConsole)
	{
		GEngine->GameViewport->ViewportConsole->OutputText(TextToOutput);
	}

	// Output to log.
	UE_LOG(LogSaltCheat, Display, TEXT("%s"), *TextToOutput);
#endif // USING_CHEAT_MANAGER
}

void USaltCheatManager::Cheat(const FString& Msg)
{
	if (ASaltPlayerController* SaltPC = Cast<ASaltPlayerController>(GetOuterAPlayerController()))
	{
		SaltPC->ServerCheat(Msg.Left(128));
	}
}

void USaltCheatManager::CheatAll(const FString& Msg)
{
	if (ASaltPlayerController* SaltPC = Cast<ASaltPlayerController>(GetOuterAPlayerController()))
	{
		SaltPC->ServerCheatAll(Msg.Left(128));
	}
}

void USaltCheatManager::PlayNextGame()
{
	USaltSystemStatics::PlayNextGame(this);
}

void USaltCheatManager::EnableDebugCamera()
{
	Super::EnableDebugCamera();
}

void USaltCheatManager::DisableDebugCamera()
{
	FVector DebugCameraLocation;
	FRotator DebugCameraRotation;

	ADebugCameraController* DebugCC = Cast<ADebugCameraController>(GetOuter());
	APlayerController* OriginalPC = nullptr;

	if (DebugCC)
	{
		OriginalPC = DebugCC->OriginalControllerRef;
		DebugCC->GetPlayerViewPoint(DebugCameraLocation, DebugCameraRotation);
	}

	Super::DisableDebugCamera();

	if (OriginalPC && OriginalPC->PlayerCameraManager && (OriginalPC->PlayerCameraManager->CameraStyle == SaltCheat::NAME_Fixed))
	{
		OriginalPC->SetInitialLocationAndRotation(DebugCameraLocation, DebugCameraRotation);

		OriginalPC->PlayerCameraManager->ViewTarget.POV.Location = DebugCameraLocation;
		OriginalPC->PlayerCameraManager->ViewTarget.POV.Rotation = DebugCameraRotation;
		OriginalPC->PlayerCameraManager->PendingViewTarget.POV.Location = DebugCameraLocation;
		OriginalPC->PlayerCameraManager->PendingViewTarget.POV.Rotation = DebugCameraRotation;
	}
}

bool USaltCheatManager::InDebugCamera() const
{
	return (Cast<ADebugCameraController>(GetOuter()) ? true : false);
}

void USaltCheatManager::EnableFixedCamera()
{
	const ADebugCameraController* DebugCC = Cast<ADebugCameraController>(GetOuter());
	APlayerController* PC = (DebugCC ? ToRawPtr(DebugCC->OriginalControllerRef) : GetOuterAPlayerController());

	if (PC && PC->PlayerCameraManager)
	{
		PC->SetCameraMode(SaltCheat::NAME_Fixed);
	}
}

void USaltCheatManager::DisableFixedCamera()
{
	const ADebugCameraController* DebugCC = Cast<ADebugCameraController>(GetOuter());
	APlayerController* PC = (DebugCC ? ToRawPtr(DebugCC->OriginalControllerRef) : GetOuterAPlayerController());

	if (PC && PC->PlayerCameraManager)
	{
		PC->SetCameraMode(NAME_Default);
	}
}

bool USaltCheatManager::InFixedCamera() const
{
	const ADebugCameraController* DebugCC = Cast<ADebugCameraController>(GetOuter());
	const APlayerController* PC = (DebugCC ? ToRawPtr(DebugCC->OriginalControllerRef) : GetOuterAPlayerController());

	if (PC && PC->PlayerCameraManager)
	{
		return (PC->PlayerCameraManager->CameraStyle == SaltCheat::NAME_Fixed);
	}

	return false;
}

void USaltCheatManager::ToggleFixedCamera()
{
	if (InFixedCamera())
	{
		DisableFixedCamera();
	}
	else
	{
		EnableFixedCamera();
	}
}

void USaltCheatManager::CycleDebugCameras()
{
	if (!SaltCheat::bEnableDebugCameraCycling)
	{
		return;
	}
	
	if (InDebugCamera())
	{
		EnableFixedCamera();
		DisableDebugCamera();
	}
	else if (InFixedCamera())
	{
		DisableFixedCamera();
		DisableDebugCamera();
	}
	else
	{
		EnableDebugCamera();
		DisableFixedCamera();
	}
}

void USaltCheatManager::CycleAbilitySystemDebug()
{
	APlayerController* PC = Cast<APlayerController>(GetOuterAPlayerController());

	if (PC && PC->MyHUD)
	{
		if (!PC->MyHUD->bShowDebugInfo || !PC->MyHUD->DebugDisplay.Contains(TEXT("AbilitySystem")))
		{
			PC->MyHUD->ShowDebug(TEXT("AbilitySystem"));
		}

		PC->ConsoleCommand(TEXT("AbilitySystem.Debug.NextCategory"));
	}
}

void USaltCheatManager::CancelActivatedAbilities()
{
	if (USaltAbilitySystemComponent* SaltASC = GetPlayerAbilitySystemComponent())
	{
		const bool bReplicateCancelAbility = true;
		SaltASC->CancelInputActivatedAbilities(bReplicateCancelAbility);
	}
}

void USaltCheatManager::AddTagToSelf(FString TagName)
{
	FGameplayTag Tag = SaltGameplayTags::FindTagByString(TagName, true);
	if (Tag.IsValid())
	{
		if (USaltAbilitySystemComponent* SaltASC = GetPlayerAbilitySystemComponent())
		{
			SaltASC->AddDynamicTagGameplayEffect(Tag);
		}
	}
	else
	{
		UE_LOG(LogSaltCheat, Display, TEXT("AddTagToSelf: Could not find any tag matching [%s]."), *TagName);
	}
}

void USaltCheatManager::RemoveTagFromSelf(FString TagName)
{
	FGameplayTag Tag = SaltGameplayTags::FindTagByString(TagName, true);
	if (Tag.IsValid())
	{
		if (USaltAbilitySystemComponent* SaltASC = GetPlayerAbilitySystemComponent())
		{
			SaltASC->RemoveDynamicTagGameplayEffect(Tag);
		}
	}
	else
	{
		UE_LOG(LogSaltCheat, Display, TEXT("RemoveTagFromSelf: Could not find any tag matching [%s]."), *TagName);
	}
}

void USaltCheatManager::DamageSelf(float DamageAmount)
{
	if (USaltAbilitySystemComponent* SaltASC = GetPlayerAbilitySystemComponent())
	{
		ApplySetByCallerDamage(SaltASC, DamageAmount);
	}
}

void USaltCheatManager::DamageTarget(float DamageAmount)
{
	if (ASaltPlayerController* SaltPC = Cast<ASaltPlayerController>(GetOuterAPlayerController()))
	{
		if (SaltPC->GetNetMode() == NM_Client)
		{
			// Automatically send cheat to server for convenience.
			SaltPC->ServerCheat(FString::Printf(TEXT("DamageTarget %.2f"), DamageAmount));
			return;
		}

		FHitResult TargetHitResult;
		AActor* TargetActor = GetTarget(SaltPC, TargetHitResult);

		if (USaltAbilitySystemComponent* SaltTargetASC = Cast<USaltAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor)))
		{
			ApplySetByCallerDamage(SaltTargetASC, DamageAmount);
		}
	}
}

void USaltCheatManager::ApplySetByCallerDamage(USaltAbilitySystemComponent* SaltASC, float DamageAmount)
{
	check(SaltASC);

	TSubclassOf<UGameplayEffect> DamageGE = USaltAssetManager::GetSubclass(USaltGameData::Get().DamageGameplayEffect_SetByCaller);
	FGameplayEffectSpecHandle SpecHandle = SaltASC->MakeOutgoingSpec(DamageGE, 1.0f, SaltASC->MakeEffectContext());

	if (SpecHandle.IsValid())
	{
		SpecHandle.Data->SetSetByCallerMagnitude(SaltGameplayTags::SetByCaller_Damage, DamageAmount);
		SaltASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
	}
}

void USaltCheatManager::HealSelf(float HealAmount)
{
	if (USaltAbilitySystemComponent* SaltASC = GetPlayerAbilitySystemComponent())
	{
		ApplySetByCallerHeal(SaltASC, HealAmount);
	}
}

void USaltCheatManager::HealTarget(float HealAmount)
{
	if (ASaltPlayerController* SaltPC = Cast<ASaltPlayerController>(GetOuterAPlayerController()))
	{
		FHitResult TargetHitResult;
		AActor* TargetActor = GetTarget(SaltPC, TargetHitResult);

		if (USaltAbilitySystemComponent* SaltTargetASC = Cast<USaltAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor)))
		{
			ApplySetByCallerHeal(SaltTargetASC, HealAmount);
		}
	}
}

void USaltCheatManager::ApplySetByCallerHeal(USaltAbilitySystemComponent* SaltASC, float HealAmount)
{
	check(SaltASC);

	TSubclassOf<UGameplayEffect> HealGE = USaltAssetManager::GetSubclass(USaltGameData::Get().HealGameplayEffect_SetByCaller);
	FGameplayEffectSpecHandle SpecHandle = SaltASC->MakeOutgoingSpec(HealGE, 1.0f, SaltASC->MakeEffectContext());

	if (SpecHandle.IsValid())
	{
		SpecHandle.Data->SetSetByCallerMagnitude(SaltGameplayTags::SetByCaller_Heal, HealAmount);
		SaltASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
	}
}

USaltAbilitySystemComponent* USaltCheatManager::GetPlayerAbilitySystemComponent() const
{
	if (ASaltPlayerController* SaltPC = Cast<ASaltPlayerController>(GetOuterAPlayerController()))
	{
		return SaltPC->GetSaltAbilitySystemComponent();
	}
	return nullptr;
}

void USaltCheatManager::DamageSelfDestruct()
{
	if (ASaltPlayerController* SaltPC = Cast<ASaltPlayerController>(GetOuterAPlayerController()))
	{
 		if (const USaltPawnExtensionComponent* PawnExtComp = USaltPawnExtensionComponent::FindPawnExtensionComponent(SaltPC->GetPawn()))
		{
			if (PawnExtComp->HasReachedInitState(SaltGameplayTags::InitState_GameplayReady))
			{
				if (USaltHealthComponent* HealthComponent = USaltHealthComponent::FindHealthComponent(SaltPC->GetPawn()))
				{
					HealthComponent->DamageSelfDestruct();
				}
			}
		}
	}
}

void USaltCheatManager::God()
{
	if (ASaltPlayerController* SaltPC = Cast<ASaltPlayerController>(GetOuterAPlayerController()))
	{
		if (SaltPC->GetNetMode() == NM_Client)
		{
			// Automatically send cheat to server for convenience.
			SaltPC->ServerCheat(FString::Printf(TEXT("God")));
			return;
		}

		if (USaltAbilitySystemComponent* SaltASC = SaltPC->GetSaltAbilitySystemComponent())
		{
			const FGameplayTag Tag = SaltGameplayTags::Cheat_GodMode;
			const bool bHasTag = SaltASC->HasMatchingGameplayTag(Tag);

			if (bHasTag)
			{
				SaltASC->RemoveDynamicTagGameplayEffect(Tag);
			}
			else
			{
				SaltASC->AddDynamicTagGameplayEffect(Tag);
			}
		}
	}
}

void USaltCheatManager::UnlimitedHealth(int32 Enabled)
{
	if (USaltAbilitySystemComponent* SaltASC = GetPlayerAbilitySystemComponent())
	{
		const FGameplayTag Tag = SaltGameplayTags::Cheat_UnlimitedHealth;
		const bool bHasTag = SaltASC->HasMatchingGameplayTag(Tag);

		if ((Enabled == -1) || ((Enabled > 0) && !bHasTag) || ((Enabled == 0) && bHasTag))
		{
			if (bHasTag)
			{
				SaltASC->RemoveDynamicTagGameplayEffect(Tag);
			}
			else
			{
				SaltASC->AddDynamicTagGameplayEffect(Tag);
			}
		}
	}
}

