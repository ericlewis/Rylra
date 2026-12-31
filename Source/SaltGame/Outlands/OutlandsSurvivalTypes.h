#pragma once

#include "CoreMinimal.h"
#include "OutlandsSurvivalTypes.generated.h"

UENUM(BlueprintType)
enum class EOutlandsBuildPiece : uint8
{
	Foundation, Wall, Doorway, Door, Floor, Stairs, Storage, Workbench
};

USTRUCT(BlueprintType)
struct FOutlandsWeaponConfig
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) int32 Optic = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) int32 Muzzle = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) int32 Magazine = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) int32 Stock = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) int32 Barrel = 0;
};

USTRUCT(BlueprintType)
struct FOutlandsBuildingRecord
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) FGuid Id;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) EOutlandsBuildPiece Piece = EOutlandsBuildPiece::Foundation;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) FTransform Transform;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) bool bDoorOpen = false;
	/** Five 60 cm bays. A set bit removes that bay's timber, reinforcement and collision. */
	UPROPERTY(BlueprintReadOnly, SaveGame) uint8 BreachMask = 0;
};

/** Dealer indices and good indices are stable save identifiers. */
USTRUCT(BlueprintType)
struct FOutlandsDealerRecord
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 DealerIndex = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) TArray<int32> Stock;
	UPROPERTY(BlueprintReadOnly, SaveGame) TArray<int32> Prices;
};

USTRUCT(BlueprintType)
struct FOutlandsEconomyRecord
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 Credits = 100;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 RunNumber = 1;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 ExtractedRuns = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 CachesOpened = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) TArray<int32> Held;
	UPROPERTY(BlueprintReadOnly, SaveGame) TArray<int32> Prices;
	UPROPERTY(BlueprintReadOnly, SaveGame) float RemainingRunSeconds = 240.0f;
	UPROPERTY(BlueprintReadOnly, SaveGame) float RemainingMarketSeconds = 75.0f;
	// Additive fields: old saves retain their cargo/credits and initialize local markets.
	UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FOutlandsDealerRecord> Dealers;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 MarketRevision = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 EventDealerIndex = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 EventGoodIndex = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, SaveGame) bool bEventShortage = false;
	// Baller-pass additive fields (save Version stays 1). Legacy saves read -1/0 and
	// the game mode derives the clock from RemainingRunSeconds / the run number.
	UPROPERTY(BlueprintReadOnly, SaveGame) float TimeOfDayHours = -1.0f;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 DayNumber = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Heat = 0.0f;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 RaidersDowned = 0;
};

USTRUCT(BlueprintType)
struct FOutlandsCacheRecord
{
	GENERATED_BODY()
	UPROPERTY(SaveGame) FName Name;
	UPROPERTY(SaveGame) int32 GoodIndex = 0;
	UPROPERTY(SaveGame) int32 Units = 0;
};
