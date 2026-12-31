#pragma once

#include "GameModes/SaltGameMode.h"
#include "Outlands/OutlandsRunTypes.h"
#include "Outlands/OutlandsSurvivalTypes.h"

#include "OutlandsGameMode.generated.h"

class ACharacter;
class AOutlandsExtractionSite;
class AOutlandsPlayerController;
class AOutlandsSite;
class AOutlandsSkyDirector;
class AOutlandsTraderSite;
class USaltHealthComponent;
class UOutlandsRaiderDirector;
class UOutlandsSurvivalComponent;
class URylraFieldComponent;
class ARylraMeadow;

USTRUCT(BlueprintType)
struct FOutlandsGoodState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Outlands")
	FText Name;

	UPROPERTY(BlueprintReadOnly, Category = "Outlands")
	int32 BasePrice = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Outlands")
	int32 MarketPrice = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Outlands")
	int32 Held = 0;
};

/** The server owns the settlement and the crew economy. */
UCLASS(Blueprintable)
class SALTGAME_API AOutlandsGameMode : public ASaltGameMode
{
	GENERATED_BODY()

public:
	AOutlandsGameMode(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	const ARylraMeadow* GetMeadow() const { return Meadow; }
	ARylraMeadow* GetMeadow() { return Meadow; }

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual APlayerController* Login(UPlayer* NewPlayer, ENetRole RemoteRole, const FString& Portal, const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void Logout(AController* Exiting) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;
	FTransform ClearCrewStart(const ACharacter* Character, const FTransform& Start) const;
	AOutlandsPlayerController* GetHost() const { return Host.Get(); }
	bool IsHostedCamp() const { return bHostedCamp; }
	UOutlandsSurvivalComponent* GetCampBag() const;
	URylraFieldComponent* GetCampField() const;
	AOutlandsPlayerController* ActiveSurvivor() const;
	int32 CrewCount() const;
	const FString& GetInviteCode() const { return InviteCode; }
	void StopInvitations() { InviteCode.Reset(); }
	static constexpr int32 MaxCrew = 4;
	static float NightAt(float Hours);
	static int32 BuyAt(int32 SellPrice);
	static FString MarketHeadline(const AOutlandsTraderSite* Trader, const TArray<FOutlandsGoodState>& Board, int32 Dealer, int32 Good, bool bShortage);
	virtual void Tick(float DeltaSeconds) override;
	virtual void FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation) override;

	UFUNCTION(BlueprintCallable) void TryInteract(AOutlandsPlayerController* Player, AOutlandsSite* Site);
	UFUNCTION(BlueprintCallable) void TryTrade(AOutlandsPlayerController* Player, int32 GoodIndex, bool bBuy);
	/** Returns actual units traded. MAX_int32 buys all affordable or sells all held. */
	UFUNCTION(BlueprintCallable) int32 TradeQuantity(AOutlandsPlayerController* Player, int32 GoodIndex, bool bBuy, int32 Quantity);
	UFUNCTION(BlueprintPure) int32 GetBuyPrice(int32 GoodIndex, const AOutlandsTraderSite* Trader) const;
	UFUNCTION(BlueprintPure) int32 GetSellPrice(int32 GoodIndex, const AOutlandsTraderSite* Trader) const;
	UFUNCTION(BlueprintPure) int32 GetDealerStock(int32 GoodIndex, const AOutlandsTraderSite* Trader) const;
	UFUNCTION(BlueprintPure) FString GetMarketHeadline(const AOutlandsTraderSite* Trader) const;

	const TArray<FOutlandsGoodState>& GetGoods() const { return Goods; }
	UFUNCTION(BlueprintPure) int32 GetCredits() const { return Credits; }
	UFUNCTION(BlueprintPure) int32 GetGoalCredits() const { return GoalCredits; }
	UFUNCTION(BlueprintPure) int32 GetCargoCount() const;
	UFUNCTION(BlueprintPure) int32 GetCargoValue() const;
	UFUNCTION(BlueprintPure) int32 GetMaxCargoUnits() const { return MaxCargoUnits; }
	UFUNCTION(BlueprintPure) int32 GetRunNumber() const { return RunNumber; }
	UFUNCTION(BlueprintPure) int32 GetCachesOpened() const { return CachesOpened; }
	UFUNCTION(BlueprintPure) int32 GetExtractedRuns() const { return ExtractedRuns; }
	UFUNCTION(BlueprintPure) float GetRemainingRunSeconds() const;
	UFUNCTION(BlueprintPure) float GetRunDurationSeconds() const { return bFinishingEarlyCoastDay ? EarlyCoastDaySeconds : RunDurationSeconds; }
	UFUNCTION(BlueprintPure) float GetSecondsToMarketChange() const;

	// One minute per game hour. Restock at the beginning of each map's morning shift.
	UFUNCTION(BlueprintPure) float GetTimeOfDayHours() const { return TimeOfDayHours; }
	UFUNCTION(BlueprintPure) int32 GetDayNumber() const { return DayNumber; }
	/** Smoothstep 0 -> 1 between 19:00 and 20:30; 1 all night. */
	UFUNCTION(BlueprintPure) float GetNightAlpha() const;
	/** Pins the clock (review views). Hours < 0 unpins and resumes the run-driven clock. Broadcasts OnTimeOfDayChanged. */
	UFUNCTION(BlueprintCallable) void SetTimeOfDayHours(float Hours);
	UFUNCTION(BlueprintPure) bool IsTimeOfDayPinned() const { return PinnedTimeOfDayHours >= 0.0f; }

	// --- Threat / heat (WS6 writes, everyone reads). Clamped 0..1; OnThreatChanged on change. ---
	UFUNCTION(BlueprintPure) float GetHeat() const { return Heat; }
	UFUNCTION(BlueprintCallable) void AddHeat(float Delta);
	UFUNCTION(BlueprintCallable) void SetHeat(float NewHeat);
	UFUNCTION(BlueprintPure) int32 GetRaidersDowned() const { return RaidersDowned; }
	/** Counts a raider kill (+15 CR bounty paid at extraction) and broadcasts OnRaiderKilled(Where). */
	UFUNCTION(BlueprintCallable) void AddRaiderKill(FVector Where);
	/** Adds (or removes, negative) credits, clamped at zero; marks the economy dirty. Returns the new balance. */
	UFUNCTION(BlueprintCallable) int32 AddCredits(int32 Delta);

	// --- Extraction hold (CVar Outlands.ExtractionHoldSeconds, default 4; <= 0 extracts instantly). ---
	/** -1 while idle, else 0..1 hold progress. */
	UFUNCTION(BlueprintPure) float GetExtractionProgress() const;
	UFUNCTION(BlueprintPure) bool IsExtractionHolding() const { return HoldingSite.IsValid(); }
	UFUNCTION(BlueprintPure) float GetExtractionHoldSeconds() const;
	/** Cancels an in-progress hold (broadcasts OnExtractionCancelled). */
	UFUNCTION(BlueprintCallable) void CancelExtraction();

	// --- Run summary ---
	UFUNCTION(BlueprintPure) FOutlandsRunSummary GetLastRunSummary() const { return LastRunSummary; }
	/** True for Window seconds after a run ended in this world. */
	UFUNCTION(BlueprintPure) bool HasRecentRunSummary(float Window = 7.0f) const;

	// --- Market event ---
	UFUNCTION(BlueprintPure) int32 GetEventDealerIndex() const { return EventDealerIndex; }
	UFUNCTION(BlueprintPure) int32 GetEventGoodIndex() const { return EventGoodIndex; }
	UFUNCTION(BlueprintPure) bool IsEventShortage() const { return bEventShortage; }
	UFUNCTION(BlueprintPure) int32 GetMarketRevision() const { return MarketRevision; }
	/** The radio line for the current event, e.g. "RADIO: Rook at Tide Exchange is short on Signal, paying 45% over". */
	UFUNCTION(BlueprintPure) FString GetMarketRadioLine() const;
	/** Test/review only: force the market event, re-price dealers (stock untouched) and broadcast OnMarketShift. */
	UFUNCTION(BlueprintCallable) void SetMarketEvent(int32 DealerIndex, int32 GoodIndex, bool bShortage);

	// --- Per-run trade counters ---
	UFUNCTION(BlueprintPure) int32 GetUnitsSoldThisRun() const { return UnitsSoldThisRun; }
	UFUNCTION(BlueprintPure) int32 GetTradeProfitThisRun() const { return TradeProfitThisRun; }
	UFUNCTION(BlueprintPure) FString GetBestTradeThisRun() const { return BestTradeText; }

	// --- Stubs registered at BeginPlay ---
	UFUNCTION(BlueprintPure) AOutlandsSkyDirector* GetSkyDirector() const { return SkyDirector; }
	UFUNCTION(BlueprintPure) UOutlandsRaiderDirector* GetRaiderDirector() const { return RaiderDirector; }

	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Rules", meta = (ClampMin = "1"))
	int32 GoalCredits = 1200;

	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Rules", meta = (ClampMin = "1"))
	int32 MaxCargoUnits = 12;

	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Rules", meta = (ClampMin = "30"))
	float RunDurationSeconds = 1440.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Rules", meta = (ClampMin = "10"))
	float MarketRefreshSeconds = 75.0f;

	/** Credits paid per downed raider at extraction. */
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Rules", meta = (ClampMin = "0"))
	int32 RaiderBountyCredits = 15;

	UFUNCTION(BlueprintPure) FOutlandsEconomyRecord CaptureEconomy() const;
	UFUNCTION(BlueprintCallable) void RestoreEconomy(const FOutlandsEconomyRecord& Record);
	int32 TakeCargo(int32 GoodIndex, int32 Count);
	int32 AddCargo(int32 GoodIndex, int32 Count);

private:
	bool AcceptInvite(const FString& Options, FString& Error) const;
	bool bHostedCamp = false;
	float ServerCampTime = 0.f;
	// No player owns an online camp or inherits it when a visitor disconnects.
	UPROPERTY(Transient) TObjectPtr<UOutlandsSurvivalComponent> ServerBag;
	UPROPERTY(Transient) TObjectPtr<URylraFieldComponent> ServerField;
	TWeakObjectPtr<AOutlandsPlayerController> ServerConsole;
	TWeakObjectPtr<AOutlandsPlayerController> Host;
	TWeakObjectPtr<AOutlandsPlayerController> ExtractingPlayer;
	FString InviteCode;
	UPROPERTY(Transient) TObjectPtr<ARylraMeadow> Meadow;
	void FindOrSpawnSites();
	FVector GroundedLocation(const FVector& Candidate) const;
	bool FindDealerLocation(const FVector& Desired, FVector& OutLocation) const;
	void RestockCaches();
	void RerollMarket();
	void ApplyDealerPrices();
	void InitializeDealers();
	void MarkEconomyDirty();
	void EndRun(bool bExtracted);
	float ClockHoursFromRun() const;
	void UpdateClock(bool bForceBroadcast);

	UFUNCTION()
	void HandlePlayerDeath(AActor* OwningActor);
	UFUNCTION()
	void HandlePlayerHealthChanged(USaltHealthComponent* HealthComponent, float OldValue, float NewValue, AActor* DamageInstigator);

	UPROPERTY(Transient)
	TArray<FOutlandsGoodState> Goods;
	UPROPERTY(Transient) TArray<FOutlandsDealerRecord> Dealers;
	UPROPERTY(Transient) TObjectPtr<AOutlandsSkyDirector> SkyDirector;
	UPROPERTY(Transient) TObjectPtr<UOutlandsRaiderDirector> RaiderDirector;
	int32 MarketRevision = 0;
	int32 EventDealerIndex = INDEX_NONE;
	int32 EventGoodIndex = INDEX_NONE;
	bool bEventShortage = false;

	int32 Credits = 100;
	int32 RunNumber = 1;
	int32 CachesOpened = 0;
	int32 ExtractedRuns = 0;
	float RunEndsAt = 0.0f;
	float MarketChangesAt = 0.0f;
	static constexpr float EarlyCoastDaySeconds = 15.f * 60.f;
	bool bFinishingEarlyCoastDay = false;

	float TimeOfDayHours = 8.0f;
	float PinnedTimeOfDayHours = -1.0f;
	int32 DayNumber = 1;
	float Heat = 0.0f;
	int32 RaidersDowned = 0;
	TWeakObjectPtr<AOutlandsExtractionSite> HoldingSite;
	double HoldStartedAt = -1.0;
	FOutlandsRunSummary LastRunSummary;
	int32 UnitsSoldThisRun = 0;
	int32 TradeProfitThisRun = 0;
	int32 BestTradeValue = 0;
	FString BestTradeText;
};
