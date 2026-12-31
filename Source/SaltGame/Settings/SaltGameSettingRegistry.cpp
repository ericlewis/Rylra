// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltGameSettingRegistry.h"

#include "GameSettingCollection.h"
#include "SaltSettingsLocal.h"
#include "SaltSettingsShared.h"
#include "Player/SaltLocalPlayer.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltGameSettingRegistry)

DEFINE_LOG_CATEGORY(LogSaltGameSettingRegistry);

#define LOCTEXT_NAMESPACE "Salt"

//--------------------------------------
// USaltGameSettingRegistry
//--------------------------------------

USaltGameSettingRegistry::USaltGameSettingRegistry()
{
}

USaltGameSettingRegistry* USaltGameSettingRegistry::Get(USaltLocalPlayer* InLocalPlayer)
{
	USaltGameSettingRegistry* Registry = FindObject<USaltGameSettingRegistry>(InLocalPlayer, TEXT("SaltGameSettingRegistry"), EFindObjectFlags::ExactClass);
	if (Registry == nullptr)
	{
		Registry = NewObject<USaltGameSettingRegistry>(InLocalPlayer, TEXT("SaltGameSettingRegistry"));
		Registry->Initialize(InLocalPlayer);
	}

	return Registry;
}

bool USaltGameSettingRegistry::IsFinishedInitializing() const
{
	if (Super::IsFinishedInitializing())
	{
		if (USaltLocalPlayer* LocalPlayer = Cast<USaltLocalPlayer>(OwningLocalPlayer))
		{
			if (LocalPlayer->GetSharedSettings() == nullptr)
			{
				return false;
			}
		}

		return true;
	}

	return false;
}

void USaltGameSettingRegistry::OnInitialize(ULocalPlayer* InLocalPlayer)
{
	USaltLocalPlayer* SaltLocalPlayer = Cast<USaltLocalPlayer>(InLocalPlayer);

	VideoSettings = InitializeVideoSettings(SaltLocalPlayer);
	InitializeVideoSettings_FrameRates(VideoSettings, SaltLocalPlayer);
	RegisterSetting(VideoSettings);

	AudioSettings = InitializeAudioSettings(SaltLocalPlayer);
	RegisterSetting(AudioSettings);

	GameplaySettings = InitializeGameplaySettings(SaltLocalPlayer);
	RegisterSetting(GameplaySettings);

	MouseAndKeyboardSettings = InitializeMouseAndKeyboardSettings(SaltLocalPlayer);
	RegisterSetting(MouseAndKeyboardSettings);

	GamepadSettings = InitializeGamepadSettings(SaltLocalPlayer);
	RegisterSetting(GamepadSettings);
}

void USaltGameSettingRegistry::SaveChanges()
{
	Super::SaveChanges();
	
	if (USaltLocalPlayer* LocalPlayer = Cast<USaltLocalPlayer>(OwningLocalPlayer))
	{
		// Game user settings need to be applied to handle things like resolution, this saves indirectly
		LocalPlayer->GetLocalSettings()->ApplySettings(false);
		
		LocalPlayer->GetSharedSettings()->ApplySettings();
		LocalPlayer->GetSharedSettings()->SaveSettings();
	}
}

#undef LOCTEXT_NAMESPACE

