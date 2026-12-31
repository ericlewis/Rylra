// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltSettingsShared.h"

#include "Framework/Application/SlateApplication.h"
#include "Internationalization/Culture.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Player/SaltLocalPlayer.h"
#include "PlatformFeatures.h"
#include "Rylra/RylraSaveReader.h"
#include "SaveGameSystem.h"
#include "Rendering/SlateRenderer.h"
#include "SubtitleDisplaySubsystem.h"
#include "EnhancedInputSubsystems.h"
#include "UserSettings/EnhancedInputUserSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltSettingsShared)

static FString SHARED_SETTINGS_SLOT_NAME = TEXT("SharedGameSettings");

namespace SaltSettingsSharedCVars
{
	static float DefaultGamepadLeftStickInnerDeadZone = 0.25f;
	static FAutoConsoleVariableRef CVarGamepadLeftStickInnerDeadZone(
		TEXT("gpad.DefaultLeftStickInnerDeadZone"),
		DefaultGamepadLeftStickInnerDeadZone,
		TEXT("Gamepad left stick inner deadzone")
	);

	static float DefaultGamepadRightStickInnerDeadZone = 0.25f;
	static FAutoConsoleVariableRef CVarGamepadRightStickInnerDeadZone(
		TEXT("gpad.DefaultRightStickInnerDeadZone"),
		DefaultGamepadRightStickInnerDeadZone,
		TEXT("Gamepad right stick inner deadzone")
	);	
}

USaltSettingsShared::USaltSettingsShared()
{
	FInternationalization::Get().OnCultureChanged().AddUObject(this, &ThisClass::OnCultureChanged);

	GamepadMoveStickDeadZone = SaltSettingsSharedCVars::DefaultGamepadLeftStickInnerDeadZone;
	GamepadLookStickDeadZone = SaltSettingsSharedCVars::DefaultGamepadRightStickInnerDeadZone;
}

int32 USaltSettingsShared::GetLatestDataVersion() const
{
	// 0 = before subclassing ULocalPlayerSaveGame
	// 1 = first proper version
	return 1;
}

USaltSettingsShared* USaltSettingsShared::CreateTemporarySettings(const USaltLocalPlayer* LocalPlayer)
{
	// This is not loaded from disk but should be set up to save
	USaltSettingsShared* SharedSettings = Cast<USaltSettingsShared>(CreateNewSaveGameForLocalPlayer(USaltSettingsShared::StaticClass(), LocalPlayer, SHARED_SETTINGS_SLOT_NAME));

	SharedSettings->ApplySettings();

	return SharedSettings;
}

USaltSettingsShared* USaltSettingsShared::LoadOrCreateSettings(const USaltLocalPlayer* LocalPlayer)
{
	const int32 Index = LocalPlayer->GetPlatformUserIndex();
	USaltSettingsShared* Loaded = UGameplayStatics::DoesSaveGameExist(SHARED_SETTINGS_SLOT_NAME, Index)
		? RylraSave::Load<USaltSettingsShared>(SHARED_SETTINGS_SLOT_NAME, Index) : nullptr;
	return FinishLoad(LocalPlayer, Loaded);
}

USaltSettingsShared* USaltSettingsShared::FinishLoad(const USaltLocalPlayer* LocalPlayer, USaveGame* Loaded)
{
	const int32 Index = LocalPlayer->GetPlatformUserIndex();
	USaltSettingsShared* SharedSettings = CastChecked<USaltSettingsShared>(
		ProcessLoadedSave(Loaded, SHARED_SETTINGS_SLOT_NAME, Index, StaticClass(), LocalPlayer));
	SharedSettings->bPreserveUnreadableSlot = !Loaded && UGameplayStatics::DoesSaveGameExist(SHARED_SETTINGS_SLOT_NAME, Index);
	SharedSettings->ApplySettings();
	return SharedSettings;
}

bool USaltSettingsShared::AsyncLoadOrCreateSettings(const USaltLocalPlayer* LocalPlayer, FOnSettingsLoadedEvent Delegate)
{
	// Use the platform's asynchronous read so old class names can be resolved
	// before Unreal would replace an unrecognized slot with default settings.
	ISaveGameSystem* System = IPlatformFeaturesModule::Get().GetSaveGameSystem();
	if (!System || !LocalPlayer) return false;
	const FPlatformUserId User = FPlatformMisc::GetPlatformUserForUserIndex(LocalPlayer->GetPlatformUserIndex());
	System->LoadGameIfExistsAsync(false, *SHARED_SETTINGS_SLOT_NAME, User,
		[Player = TWeakObjectPtr<const USaltLocalPlayer>(LocalPlayer), Delegate]
		(const FString&, FPlatformUserId, bool bSuccess, const TArray<uint8>& Data)
		{
			check(IsInGameThread());
			if (!Player.IsValid()) return;
			USaveGame* Loaded = bSuccess ? RylraSave::Read(Data, StaticClass()) : nullptr;
			Delegate.ExecuteIfBound(FinishLoad(Player.Get(), Loaded));
		});
	return true;
}

void USaltSettingsShared::SaveSettings()
{
	if (!bPreserveUnreadableSlot) AsyncSaveGameToSlotForLocalPlayer();
	else UE_LOG(LogTemp, Warning, TEXT("[Rylra save] Preserving unreadable shared settings."));

	// TODO_BH: Move this to the serialize function instead with a bumped version number
	if (UEnhancedInputLocalPlayerSubsystem* System = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(OwningPlayer))
	{
		if (UEnhancedInputUserSettings* InputSettings = System->GetUserSettings())
		{
			InputSettings->AsyncSaveSettings();
		}
	}
}

void USaltSettingsShared::ApplySettings()
{
	ApplySubtitleOptions();
	ApplyBackgroundAudioSettings();
	ApplyCultureSettings();

	if (UEnhancedInputLocalPlayerSubsystem* System = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(OwningPlayer))
	{
		if (UEnhancedInputUserSettings* InputSettings = System->GetUserSettings())
		{
			InputSettings->ApplySettings();
		}
	}
}

void USaltSettingsShared::SetColorBlindStrength(int32 InColorBlindStrength)
{
	InColorBlindStrength = FMath::Clamp(InColorBlindStrength, 0, 10);
	if (ColorBlindStrength != InColorBlindStrength)
	{
		ColorBlindStrength = InColorBlindStrength;
		FSlateApplication::Get().GetRenderer()->SetColorVisionDeficiencyType(
			(EColorVisionDeficiency)(int32)ColorBlindMode, (int32)ColorBlindStrength, true, false);
	}
}

void USaltSettingsShared::SetGamepadInputAPIOption(const ESaltGamepadInputAPIOption NewValue)
{
	const bool bWasValueChanged = ChangeValueAndDirty(GamepadInputAPIOptions, NewValue);

	// We dont have any other additional work to do if the value wasn't changed.
	if (!bWasValueChanged)
	{
		return;
	}

	// A comma-separated list of preferred gamepad APIs
	FString GamepadAPIOptions = TEXT("");

	switch (NewValue)
	{
	case ESaltGamepadInputAPIOption::Legacy:
		GamepadAPIOptions = TEXT("XInput,WinDualShock");
		break;
	case ESaltGamepadInputAPIOption::Modern:
		GamepadAPIOptions = TEXT("GameInput");
		break;
	default:
		checkNoEntry();
		break;
	}

	FGenericPlatformMisc::SetPreferredInputDevices(*GamepadAPIOptions);
}

int32 USaltSettingsShared::GetColorBlindStrength() const
{
	return ColorBlindStrength;
}

void USaltSettingsShared::SetColorBlindMode(EColorBlindMode InMode)
{
	if (ColorBlindMode != InMode)
	{
		ColorBlindMode = InMode;
		FSlateApplication::Get().GetRenderer()->SetColorVisionDeficiencyType(
			(EColorVisionDeficiency)(int32)ColorBlindMode, (int32)ColorBlindStrength, true, false);
	}
}

EColorBlindMode USaltSettingsShared::GetColorBlindMode() const
{
	return ColorBlindMode;
}

void USaltSettingsShared::ApplySubtitleOptions()
{
	if (USubtitleDisplaySubsystem* SubtitleSystem = USubtitleDisplaySubsystem::Get(OwningPlayer))
	{
		FSubtitleFormat SubtitleFormat;
		SubtitleFormat.SubtitleTextSize = SubtitleTextSize;
		SubtitleFormat.SubtitleTextColor = SubtitleTextColor;
		SubtitleFormat.SubtitleTextBorder = SubtitleTextBorder;
		SubtitleFormat.SubtitleBackgroundOpacity = SubtitleBackgroundOpacity;

		SubtitleSystem->SetSubtitleDisplayOptions(SubtitleFormat);
	}
}

//////////////////////////////////////////////////////////////////////

void USaltSettingsShared::SetAllowAudioInBackgroundSetting(ESaltAllowBackgroundAudioSetting NewValue)
{
	if (ChangeValueAndDirty(AllowAudioInBackground, NewValue))
	{
		ApplyBackgroundAudioSettings();
	}
}

void USaltSettingsShared::ApplyBackgroundAudioSettings()
{
	if (OwningPlayer && OwningPlayer->IsPrimaryPlayer())
	{
		FApp::SetUnfocusedVolumeMultiplier((AllowAudioInBackground != ESaltAllowBackgroundAudioSetting::Off) ? 1.0f : 0.0f);
	}
}

//////////////////////////////////////////////////////////////////////

void USaltSettingsShared::ApplyCultureSettings()
{
	if (bResetToDefaultCulture)
	{
		const FCulturePtr SystemDefaultCulture = FInternationalization::Get().GetDefaultCulture();
		check(SystemDefaultCulture.IsValid());

		const FString CultureToApply = SystemDefaultCulture->GetName();
		if (FInternationalization::Get().SetCurrentCulture(CultureToApply))
		{
			// Clear this string
			GConfig->RemoveKey(TEXT("Internationalization"), TEXT("Culture"), GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		bResetToDefaultCulture = false;
	}
	else if (!PendingCulture.IsEmpty())
	{
		// SetCurrentCulture may trigger PendingCulture to be cleared (if a culture change is broadcast) so we take a copy of it to work with
		const FString CultureToApply = PendingCulture;
		if (FInternationalization::Get().SetCurrentCulture(CultureToApply))
		{
			// Note: This is intentionally saved to the users config
			// We need to localize text before the player logs in and very early in the loading screen
			GConfig->SetString(TEXT("Internationalization"), TEXT("Culture"), *CultureToApply, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		ClearPendingCulture();
	}
}

void USaltSettingsShared::ResetCultureToCurrentSettings()
{
	ClearPendingCulture();
	bResetToDefaultCulture = false;
}

const FString& USaltSettingsShared::GetPendingCulture() const
{
	return PendingCulture;
}

void USaltSettingsShared::SetPendingCulture(const FString& NewCulture)
{
	PendingCulture = NewCulture;
	bResetToDefaultCulture = false;
	bIsDirty = true;
}

void USaltSettingsShared::OnCultureChanged()
{
	ClearPendingCulture();
	bResetToDefaultCulture = false;
}

void USaltSettingsShared::ClearPendingCulture()
{
	PendingCulture.Reset();
}

bool USaltSettingsShared::IsUsingDefaultCulture() const
{
	FString Culture;
	GConfig->GetString(TEXT("Internationalization"), TEXT("Culture"), Culture, GGameUserSettingsIni);

	return Culture.IsEmpty();
}

void USaltSettingsShared::ResetToDefaultCulture()
{
	ClearPendingCulture();
	bResetToDefaultCulture = true;
	bIsDirty = true;
}

//////////////////////////////////////////////////////////////////////

void USaltSettingsShared::ApplyInputSensitivity()
{
	
}

