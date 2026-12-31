#pragma once

// Owned by WS0 (frozen after the foundation pass). Shared value types for the
// run summary and the controller notice queue. Readers include this header only.

#include "CoreMinimal.h"
#include "OutlandsRunTypes.generated.h"

/** Everything a result card, stinger or log line needs about the run that just ended. */
USTRUCT(BlueprintType)
struct FOutlandsRunSummary
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) bool bExtracted = false;
	/** The run number that just ended (before the increment). */
	UPROPERTY(BlueprintReadOnly) int32 RunNumber = 0;
	UPROPERTY(BlueprintReadOnly) int32 CargoPayout = 0;
	UPROPERTY(BlueprintReadOnly) int32 CacheBonus = 0;
	/** RaidersDowned * 15, paid only on extraction. */
	UPROPERTY(BlueprintReadOnly) int32 RaiderBounty = 0;
	UPROPERTY(BlueprintReadOnly) int32 CreditsBefore = 0;
	UPROPERTY(BlueprintReadOnly) int32 CreditsAfter = 0;
	UPROPERTY(BlueprintReadOnly) int32 CachesOpened = 0;
	UPROPERTY(BlueprintReadOnly) int32 UnitsSold = 0;
	/** Sell revenue minus purchase spend during the run. */
	UPROPERTY(BlueprintReadOnly) int32 TradeProfit = 0;
	UPROPERTY(BlueprintReadOnly) int32 RaidersDowned = 0;
	/** Largest single sale, e.g. "5 Signal for 1020 CR at Tide Exchange"; empty if none. */
	UPROPERTY(BlueprintReadOnly) FString BestTrade;
	UPROPERTY(BlueprintReadOnly) float SecondsOnCoast = 0.0f;
	UPROPERTY(BlueprintReadOnly) bool bContractComplete = false;
	/** World time (GetTimeSeconds) when the run ended; < 0 means no run has ended yet. */
	UPROPERTY(BlueprintReadOnly) double EndedAt = -1.0;
};

UENUM(BlueprintType)
enum class EOutlandsNoticeKind : uint8
{
	Info,
	Gain,
	Success,
	Market,
	Warning
};

/** One entry of the controller notice queue (max 3 live, newest last). */
USTRUCT(BlueprintType)
struct FOutlandsNotice
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Text;
	UPROPERTY(BlueprintReadOnly) EOutlandsNoticeKind Kind = EOutlandsNoticeKind::Info;
	/** World time (GetTimeSeconds) the notice was shown or last refreshed. */
	UPROPERTY(BlueprintReadOnly) double ShownAt = 0.0;
	UPROPERTY(BlueprintReadOnly) float Duration = 5.0f;
	/** Gain notices only: the aggregated resource and total amount. */
	UPROPERTY(BlueprintReadOnly) FName Resource;
	UPROPERTY(BlueprintReadOnly) int32 Amount = 0;
};
