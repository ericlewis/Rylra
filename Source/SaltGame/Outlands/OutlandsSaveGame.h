#pragma once

#include "GameFramework/SaveGame.h"
#include "Outlands/OutlandsSurvivalTypes.h"
#include "Outlands/OutlandsDrugTypes.h"
#include "Rylra/RylraFieldState.h"
#include "OutlandsSaveGame.generated.h"

USTRUCT()
struct FOutlandsStorageRecord
{
	GENERATED_BODY()
	UPROPERTY(SaveGame) FGuid BuildingId;
	UPROPERTY(SaveGame) TMap<FName, int32> Items;
	UPROPERTY(SaveGame) TArray<int32> TradeGoods;
};

UCLASS()
class SALTGAME_API UOutlandsSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY(SaveGame) int32 Version = 2;
	UPROPERTY(SaveGame) FRylraFieldState Field;
	UPROPERTY(SaveGame) FString MapName;
	UPROPERTY(SaveGame) TMap<FName, int32> Inventory;
	UPROPERTY(SaveGame) TArray<FOutlandsStorageRecord> Storage;
	UPROPERTY(SaveGame) FOutlandsWeaponConfig Weapon;
	UPROPERTY(SaveGame) int32 RifleLoadedAmmo = -1;
	UPROPERTY(SaveGame) int32 RifleSpareAmmo = -1;
	UPROPERTY(SaveGame) TArray<FOutlandsBuildingRecord> Buildings;
	UPROPERTY(SaveGame) FOutlandsEconomyRecord Economy;
	UPROPERTY(SaveGame) FOutlandsDrugState DrugState;
	UPROPERTY(SaveGame) TArray<FOutlandsCacheRecord> Caches;
	UPROPERTY(SaveGame) TMap<FName, int32> ResourceUnits;
	UPROPERTY(SaveGame) FTransform PlayerTransform;
	UPROPERTY(SaveGame) FRotator ViewRotation;
	UPROPERTY(SaveGame) FDateTime SavedAt;
};

/** A visitor carries their kit between visits to this settlement. No buildings,
 * storage or currency can be imported from the joining computer. */
USTRUCT()
struct FRylraGuestRecord
{
	GENERATED_BODY()
	UPROPERTY(SaveGame) TMap<FName, int32> Inventory;
	UPROPERTY(SaveGame) FRylraFieldState Field;
	UPROPERTY(SaveGame) FOutlandsWeaponConfig Weapon;
	UPROPERTY(SaveGame) FOutlandsDrugState DrugState;
	UPROPERTY(SaveGame) FTransform Pose;
	UPROPERTY(SaveGame) FRotator View = FRotator::ZeroRotator;
	UPROPERTY(SaveGame) int32 Loaded = -1;
	UPROPERTY(SaveGame) int32 Spare = -1;
};

/** Separate slots and type keep v2 solo worlds readable without conversion. */
UCLASS()
class SALTGAME_API URylraCoopSave final : public UOutlandsSaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY(SaveGame) FGuid SettlementId;
	UPROPERTY(SaveGame) int64 Generation = 0;
	UPROPERTY(SaveGame) TMap<FGuid, FRylraGuestRecord> Guests;
};

UCLASS()
class SALTGAME_API URylraGuestPass final : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY(SaveGame) FGuid MemberId;
};
