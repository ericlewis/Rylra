#pragma once

// Owned by WS6 (Living coast). Static per-dealer bark line tables: Mara (Yard, dry),
// Rook (Tide, loud), Vale (Grove, cryptic). AOutlandsTraderSite::BarkKind picks from
// these; the HUD (WS5) draws AOutlandsTraderSite::GetCurrentBark().

#include "Kismet/BlueprintFunctionLibrary.h"
#include "OutlandsDealerBarks.generated.h"

UENUM(BlueprintType)
enum class EOutlandsBarkKind : uint8
{
	Greeting = 0,
	MarketOpen,
	MarketClose,
	TradeBuy,
	TradeSell,
	TradeBig,
	Shortage,
	Surplus,
	RunEnd,
	Hot,
	Raiders
};

/** MetaHuman Crowd gesture clips played on the dealer's Body mesh, then the idle resumes. */
UENUM(BlueprintType)
enum class EOutlandsDealerGesture : uint8
{
	None = 0,
	ThumbsUp,
	TaDa
};

UCLASS()
class SALTGAME_API UOutlandsDealerBarks : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/** Number of authored lines for a dealer (0 Mara, 1 Rook, 2 Vale) and kind. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealers")
	static int32 GetBarkLineCount(int32 DealerIndex, EOutlandsBarkKind Kind);

	/** One authored line; {good} is replaced by GoodName. Variant wraps. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealers")
	static FString GetBarkLine(int32 DealerIndex, EOutlandsBarkKind Kind, int32 Variant, const FString& GoodName);

	/** Random line that avoids repeating InOutLastVariant when more than one exists. */
	static FString PickBarkLine(int32 DealerIndex, EOutlandsBarkKind Kind, int32& InOutLastVariant, const FString& GoodName = FString());

	/** Gesture paired with a bark kind (thumbs up on small trades, ta-da on big ones). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealers")
	static EOutlandsDealerGesture DefaultGestureForKind(EOutlandsBarkKind Kind);

	/** Object path of the MetaHuman Crowd clip for a gesture (empty for None). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealers")
	static FString GestureAnimationPath(EOutlandsDealerGesture Gesture);
};
