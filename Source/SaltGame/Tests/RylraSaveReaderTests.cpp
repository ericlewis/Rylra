#if WITH_DEV_AUTOMATION_TESTS

#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Outlands/OutlandsSaveGame.h"
#include "Rylra/RylraSaveReader.h"
#include "Serialization/MemoryReader.h"
#include "Settings/SaltSettingsLocal.h"
#include "Settings/SaltSettingsShared.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRylraSaveReaderTest, "Rylra.Saves.TypedReader",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FRylraSaveReaderTest::RunTest(const FString& Parameters)
{
	URylraCoopSave* Camp = NewObject<URylraCoopSave>();
	Camp->Version = 3;
	Camp->SettlementId = FGuid::NewGuid();
	Camp->Generation = 17;
	const FGuid Guest = FGuid::NewGuid();
	Camp->Guests.Add(Guest).Inventory.Add(TEXT("Timber"), 45);
	TArray<uint8> Data;
	if (!TestTrue(TEXT("Serialized a co-op save"), UGameplayStatics::SaveGameToMemory(Camp, Data))) return false;
	auto* Restored = Cast<URylraCoopSave>(RylraSave::Read(Data, URylraCoopSave::StaticClass()));
	if (!TestNotNull(TEXT("Loaded the current save"), Restored)) return false;
	TestEqual(TEXT("World identity"), Restored->SettlementId, Camp->SettlementId);
	TestEqual(TEXT("Save generation"), Restored->Generation, Camp->Generation);
	const auto* Kit = Restored->Guests.Find(Guest);
	if (!TestNotNull(TEXT("Recovered visitor"), Kit)) return false;
	TestEqual(TEXT("Inventory quantity"), Kit->Inventory.FindRef(TEXT("Timber")), 45);
	TestNull(TEXT("A co-op save cannot become a solo save"), RylraSave::Read(Data, UOutlandsSaveGame::StaticClass()));
	Data.Pop();
	TestNull(TEXT("Rejected an interrupted save"), RylraSave::Read(Data, URylraCoopSave::StaticClass()));

	// Optional file written by the previous executable. Never touch live user slots.
	FString Fixture;
	if (FParse::Value(FCommandLine::Get(), TEXT("RylraSettingsFixture="), Fixture))
	{
		if (!TestTrue(TEXT("Loaded the legacy fixture"), FFileHelper::LoadFileToArray(Data, *Fixture))) return false;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			auto* Settings = Cast<USaltSettingsShared>(RylraSave::Read(Data, USaltSettingsShared::StaticClass()));
			if (!TestNotNull(TEXT("Read shared settings"), Settings)) return false;
			TestEqual(TEXT("Mouse sensitivity"), Settings->GetMouseSensitivityX(), 1.625);
			TestTrue(TEXT("Inverted Y axis"), Settings->GetInvertVerticalAxis());
			TestFalse(TEXT("Subtitles"), Settings->GetSubtitlesEnabled());
			TestTrue(TEXT("Controller sensitivity"), Settings->GetGamepadLookSensitivityPreset() == ESaltGamepadSensitivity::Fast);
			TestTrue(TEXT("Background audio"), Settings->GetAllowAudioInBackgroundSetting() == ESaltAllowBackgroundAudioSetting::AllSounds);
			if (Pass == 0)
			{
				// Derive the historical settings section from the real fixture.
				FMemoryReader Header = UGameplayStatics::StripSaveGameHeader(Data);
				Header.Seek(Header.Tell() - Settings->GetClass()->GetPathName().Len() - 1 - sizeof(int32));
				FString Section;
				Header << Section;
				if (!TestTrue(TEXT("Expected a settings class"), Section.RemoveFromEnd(TEXT("Shared")))) return false;
				const FString Current = USaltSettingsLocal::StaticClass()->GetPathName();
				FConfigCommandStream Saved{};
				Saved.FindOrAdd(Section + TEXT("Local")).Add(TEXT("ResolutionSizeX"), FConfigValue(TEXT("1664"), FConfigValue::EValueType::Set));
				FConfigFile Active;
				Active.SetString(*Current, TEXT("ResolutionSizeX"), TEXT("1920"));
				TestTrue(TEXT("Inherited original display settings"), RylraSave::InheritLocalSettings(Saved, Active, Current));
				int32 Width = 0;
				TestTrue(TEXT("Recovered prior width"), Active.GetInt(*Current, TEXT("ResolutionSizeX"), Width) && Width == 1664);
				Saved.FindOrAdd(Current).Add(TEXT("ResolutionSizeX"), FConfigValue(TEXT("1728"), FConfigValue::EValueType::Set));
				Active.SetString(*Current, TEXT("ResolutionSizeX"), TEXT("1728"));
				TestFalse(TEXT("Newer preferences take priority"), RylraSave::InheritLocalSettings(Saved, Active, Current));
				TestTrue(TEXT("Kept current width"), Active.GetInt(*Current, TEXT("ResolutionSizeX"), Width) && Width == 1728);

				Data[Header.Tell() - Settings->GetClass()->GetPathName().Len() - 1 + 8] = 'X';
				TestNull(TEXT("Refused an unrelated same-width module"), RylraSave::Read(Data, USaltSettingsShared::StaticClass()));
				Data.Reset();
				if (!TestTrue(TEXT("Upgraded the settings in memory"), UGameplayStatics::SaveGameToMemory(Settings, Data))) return false;
			}
		}
	}
	return true;
}

#endif
