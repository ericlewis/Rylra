#pragma once

#include "CoreMinimal.h"
#include "RylraFieldState.generated.h"

// Values are keyed by item ID. Display names and menu order can change without
// invalidating orders, site inventories, or a player's camp.
USTRUCT(BlueprintType)
struct FRylraOrder
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, SaveGame) FName Recipe;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Left = 0;
};

USTRUCT(BlueprintType)
struct FRylraSite
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, SaveGame) FGuid Id;
	UPROPERTY(BlueprintReadOnly, SaveGame) FName Kind;
	UPROPERTY(BlueprintReadOnly, SaveGame) FTransform Pose;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Fuel = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Progress = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 Stock = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) bool bActive = false;
	UPROPERTY(BlueprintReadOnly, SaveGame) bool bPowered = false;
	UPROPERTY(BlueprintReadOnly, SaveGame, NotReplicated) TMap<FName, int32> Contents;
	/** Overflow cargo in a broken crate remains here until the player has room. */
	UPROPERTY(BlueprintReadOnly, SaveGame, NotReplicated) TArray<int32> Cargo;
};

USTRUCT(BlueprintType)
struct FRylraFieldState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, SaveGame) float Food = 76;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Water = 68;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Warmth = 72;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Stamina = 100;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Wetness = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Bleeding = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Exposure = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Health = 100;
	UPROPERTY(BlueprintReadOnly, SaveGame) float ToolWear = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Armor = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) float Wading = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) float FishingTime = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) float ScavengeTime = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 Research = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 Deaths = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 Deliveries = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) bool bCoat = false;
	UPROPERTY(BlueprintReadOnly, SaveGame) bool bMask = false;
	UPROPERTY(BlueprintReadOnly, SaveGame) bool bRelay = false;
	UPROPERTY(BlueprintReadOnly, SaveGame) bool bRespawning = false;
	UPROPERTY(BlueprintReadOnly, SaveGame) FGuid Home;
	UPROPERTY(BlueprintReadOnly, SaveGame, NotReplicated) TArray<FRylraSite> Sites;
	UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FRylraOrder> Orders;
	UPROPERTY(BlueprintReadOnly, SaveGame, NotReplicated) TMap<FName, float> Regrowth;
	UPROPERTY(BlueprintReadOnly, SaveGame, NotReplicated) TMap<FGuid, float> Integrity;
	/** Only damaged authored parts are present. Zero means destroyed. */
	UPROPERTY(BlueprintReadOnly, SaveGame, NotReplicated) TMap<FName, float> Environment;
	UPROPERTY(BlueprintReadOnly, SaveGame, NotReplicated) TSet<FGuid> Reinforced;
	UPROPERTY(BlueprintReadOnly, SaveGame, NotReplicated) TSet<FGuid> Locked;
};
