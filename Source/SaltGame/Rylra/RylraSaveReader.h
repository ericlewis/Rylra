#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"

class FConfigCommandStream;
class FConfigFile;

namespace RylraSave
{
	// Read only the requested type. Loading a previous save never rewrites the slot.
	USaveGame* Read(const TArray<uint8>& Data, TSubclassOf<USaveGame> ExpectedClass);
	USaveGame* LoadSlot(const FString& Slot, int32 UserIndex, TSubclassOf<USaveGame> ExpectedClass);
	bool InheritLocalSettings(const FConfigCommandStream& Saved, FConfigFile& Active, const FString& Current);

	template<typename T>
	T* Load(const FString& Slot, int32 UserIndex = 0)
	{
		return Cast<T>(LoadSlot(Slot, UserIndex, T::StaticClass()));
	}
}
