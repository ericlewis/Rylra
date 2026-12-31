#include "Rylra/RylraSaveReader.h"

#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Crc.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/Package.h"

namespace
{
	// CRC32 of the 16 ANSI bytes of the script package in 0.1.0 and 0.2.0
	// GVAS headers. A format discriminator, never used to authenticate a save.
	constexpr uint32 PreviousModuleCrc = 0x6e8a275d;

	bool IsPreviousModule(const FString& Package)
	{
		return Package.Len() == 16 && Package.StartsWith(TEXT("/Script/")) && Package.EndsWith(TEXT("Game")) &&
			FCrc::MemCrc32(TCHAR_TO_UTF8(*Package), Package.Len()) == PreviousModuleCrc;
	}

	class FPreviousSaveReader final : public FObjectAndNameAsStringProxyArchive
	{
	public:
		FPreviousSaveReader(FArchive& Input, const FString& Previous, FName Current, bool bSettings)
			: FObjectAndNameAsStringProxyArchive(Input, true), Source(*Previous), Destination(Current)
		{
			if (bSettings)
			{
				// Enum tags and values are separate names, e.g. Type and Type::Fast.
				OldEnumPrefix = TEXT("E") + Previous.Mid(8, 4);
			}
		}

		using FObjectAndNameAsStringProxyArchive::operator<<;
		virtual FArchive& operator<<(FName& Name) override
		{
			FNameAsStringProxyArchive::operator<<(Name);
			if (Name == Source)
			{
				Name = Destination;
			}
			else if (!OldEnumPrefix.IsEmpty())
			{
				FString Suffix = Name.ToString();
				if (Suffix.RemoveFromStart(OldEnumPrefix, ESearchCase::CaseSensitive))
				{
					for (const FString& Type : {FString(TEXT("GamepadSensitivity")), FString(TEXT("GamepadInputAPIOption")), FString(TEXT("AllowBackgroundAudioSetting"))})
					{
						if (Suffix == Type || Suffix.StartsWith(Type + TEXT("::")))
						{
							Name = FName(*(TEXT("ESalt") + Suffix));
							break;
						}
					}
				}
			}
			return *this;
		}

	private:
		FName Source;
		FName Destination;
		FString OldEnumPrefix;
	};
}

USaveGame* RylraSave::Read(const TArray<uint8>& Data, TSubclassOf<USaveGame> ExpectedClass)
{
	if (!ExpectedClass || Data.Num() < 4 || FMemory::Memcmp(Data.GetData(), "GVAS", 4) != 0) return nullptr;

	// Unreal reads the variable-length version fields. Its last header field is
	// the ANSI class path. The migration preserved its byte count for all slots.
	FMemoryReader Reader = UGameplayStatics::StripSaveGameHeader(Data);
	const FString Path = ExpectedClass->GetPathName();
	const int32 Size = Path.Len() + 1;
	const int64 Body = Reader.Tell();
	const int64 Offset = Body - Size - sizeof(int32);
	if (Reader.IsError() || Offset < 4 || Body >= Data.Num()) return nullptr;
	int32 StoredSize = 0;
	FMemory::Memcpy(&StoredSize, Data.GetData() + Offset, sizeof(StoredSize));
	if (StoredSize != Size || Data[Body - 1] != 0) return nullptr;

	Reader.Seek(Offset);
	FString Stored;
	Reader << Stored;
	if (Reader.IsError() || Reader.Tell() != Body || Stored.Len() != Path.Len()) return nullptr;

	const bool bPrevious = !Stored.Equals(Path, ESearchCase::CaseSensitive);
	FString Package;
	const bool bSettings = ExpectedClass->GetName() == TEXT("SaltSettingsShared");
	if (bPrevious)
	{
		FString ClassName;
		if (!Stored.Split(TEXT("."), &Package, &ClassName) || !IsPreviousModule(Package)) return nullptr;
		const FString PreviousClass = bSettings ? Package.Mid(8, 4) + TEXT("SettingsShared") : ExpectedClass->GetName();
		if (!ClassName.Equals(PreviousClass, ESearchCase::CaseSensitive)) return nullptr;
	}

	// Construct a known class and require complete deserialization. A partial
	// high-generation snapshot must not displace the last intact one.
	USaveGame* Save = NewObject<USaveGame>(GetTransientPackage(), ExpectedClass);
	if (bPrevious)
	{
		FPreviousSaveReader Archive(Reader, Package, ExpectedClass->GetOutermost()->GetFName(), bSettings);
		Save->Serialize(Archive);
		if (Archive.IsError()) return nullptr;
	}
	else
	{
		FObjectAndNameAsStringProxyArchive Archive(Reader, true);
		Save->Serialize(Archive);
		if (Archive.IsError()) return nullptr;
	}
	if (Reader.IsError() || !Reader.AtEnd()) return nullptr;
	if (bPrevious) UE_LOG(LogTemp, Display, TEXT("[Rylra save] Imported previous %s"), *ExpectedClass->GetName());
	return Save;
}

USaveGame* RylraSave::LoadSlot(const FString& Slot, int32 UserIndex, TSubclassOf<USaveGame> ExpectedClass)
{
	TArray<uint8> Data;
	return UGameplayStatics::LoadDataFromSlot(Data, Slot, UserIndex) ? Read(Data, ExpectedClass) : nullptr;
}

bool RylraSave::InheritLocalSettings(const FConfigCommandStream& Saved, FConfigFile& Active, const FString& Current)
{
	// The default .ini already contains resolution values. Only a section in
	// the user's own saved layer takes precedence over the previous preferences.
	if (Saved.Contains(Current)) return false;
	for (const auto& Pair : Saved)
	{
		FString Package, ClassName;
		if (Pair.Key.Split(TEXT("."), &Package, &ClassName) && IsPreviousModule(Package) &&
			ClassName == Package.Mid(8, 4) + TEXT("SettingsLocal"))
		{
			FConfigCommandStream Imported{};
			Imported.bIsSavedConfigFile = true;
			Imported.Add(Current, Pair.Value);
			return Active.ApplyFile(&Imported);
		}
	}
	return false;
}
