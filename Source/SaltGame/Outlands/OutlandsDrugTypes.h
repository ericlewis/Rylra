#pragma once

#include "CoreMinimal.h"
#include "OutlandsDrugTypes.generated.h"

/** Remaining game time, rather than wall-clock timestamps, survives a local save. */
USTRUCT(BlueprintType)
struct FOutlandsDrugState
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) int32 GoodIndex = INDEX_NONE;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) float EffectSecondsRemaining = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) float RecoverySecondsRemaining = 0.0f;
};
