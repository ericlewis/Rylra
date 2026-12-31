#pragma once

// Owned by WS4 (Soundscape). Controller subobject "Soundscape": the coast is
// never silent and every beat has a sound. Ambience beds (wind, surf at the
// nearest shore point, forest hush by timber density), the one-shot cue table
// bound to every event-bus delegate, the adaptive music director, run-clock
// audio (final-30-second ticks, extraction hold tone, victory/defeat stings)
// and positional world sources (stall radios, extraction beacon hum, yard
// generator, dealer greeting). Everything gates on Survival->IsWorldReady()
// and GEngine->UseSound(); under -nosound the component only counts cues.

#include "Components/ActorComponent.h"
#include "Outlands/OutlandsCueTable.h"
#include "Outlands/OutlandsRunTypes.h"
#include "OutlandsSoundscapeComponent.generated.h"

class AOutlandsBuilding;
class AOutlandsLootSite;
class AOutlandsPlayerController;
class AOutlandsGameMode;
class AOutlandsResourceSite;
class AOutlandsTraderSite;
class UAudioComponent;
class UOutlandsMusicDirector;
class USoundAttenuation;
class USoundBase;
struct FHitResult;

/** One looping bed or positional source the soundscape owns. */
USTRUCT()
struct FOutlandsAudioSource
{
	GENERATED_BODY()
	UPROPERTY() FName Name;
	UPROPERTY() TObjectPtr<UAudioComponent> Component = nullptr;
	/** Designed level before ducking and fades. */
	UPROPERTY() float BaseVolume = 1.0f;
	/** Desired level after per-source logic (before fade, duck and mute). */
	UPROPERTY() float Volume = 0.0f;
	/** Multiplier last pushed to the component. */
	UPROPERTY() float Applied = 0.0f;
	UPROPERTY() float BaseLowPass = 20000.0f;
	UPROPERTY() float LowPass = 20000.0f;
	UPROPERTY() float LowPassTarget = 20000.0f;
	UPROPERTY() int32 DealerIndex = -1;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() float FalloffDistance = 0.0f;
	UPROPERTY() float InnerRadius = 0.0f;
	/** Temporary lift (dealer greeting). */
	double BoostUntil = -1.0;
	float BoostVolume = 0.0f;
	/** World time the source started fading in (3 s ramp). */
	double StartedAt = 0.0;
	double MutedUntil = -1.0;
	/** Last time a culled positional source was restarted because the listener came back into range. */
	double ResumedAt = -1.0;
};

/** Ambience beds, action cues, adaptive music and positional sources for the coast. */
UCLASS(BlueprintType)
class SALTGAME_API UOutlandsSoundscapeComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UOutlandsSoundscapeComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// --- Cues ---------------------------------------------------------------------
	/** Plays a table cue (random variant, pitch jitter). A zero location (or a 2D cue) plays 2D. Counted even when muted. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Audio") void PlayCue(EOutlandsCue Cue, FVector Location);
	UFUNCTION(BlueprintCallable, Category="Outlands|Audio") bool PlayCueByName(FName CueName, FVector Location);
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") int32 GetCuePlayCount(EOutlandsCue Cue) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") int32 GetCueCount(FName CueName) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") FName GetLastCueName() const;
	/** The last 16 cue names, oldest first. */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") TArray<FName> GetRecentCueNames() const { return RecentCues; }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") int32 GetTotalCuePlays() const { return TotalCuePlays; }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") UOutlandsCueTable* GetCueTable() const { return CueTable; }
	/** Loads every cue asset and returns how many paths are missing on disk (0 expected). */
	UFUNCTION(BlueprintCallable, Category="Outlands|Audio") int32 CountMissingCueAssets();

	// --- State ---------------------------------------------------------------------
	/** GEngine->UseSound() and a live audio device (false under -nosound). */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") bool IsAudioEnabled() const;
	/** Beds and world sources have been built for this world. */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") bool IsSoundscapeActive() const { return bBuilt; }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") double GetActivatedAt() const { return ActivatedAt; }
	/** 1.0 normally, MenuDuck while a panel is open (applied to beds and world sources). */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetDuckLevel() const { return Duck; }

	// --- Beds (Wind, Surf, ForestHush) ------------------------------------------------
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") bool IsBedPlaying(FName Bed) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetBedVolume(FName Bed) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetBedLowPass(FName Bed) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") TArray<FName> GetBedNames() const;
	/** Surf swell envelope 0..1 driving the shore bed's Wind input. */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetSurfSwell() const { return SurfSwell; }
	/** Distance-corrected surf level estimate (bed volume x attenuation over FalloffDistance). */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetSurfLoudness() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetForestFactor() const { return ForestFactor; }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") int32 GetNearbyTimberCount() const { return NearbyTimber; }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") int32 GetTimberNodeCount() const { return TimberNodes.Num(); }
	/** Signed 2D distance from the pawn to the shoreline (positive inland). */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetShorelineDistance() const { return ShorelineDistance; }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") FVector GetSurfLocation() const { return SurfLocation; }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetWindExposure() const { return WindExposure; }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetGust() const { return Gust; }
	/** "SkyDirector" when WS1's accessor drives the gust, else "Noise". */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") FName GetGustSource() const { return GustSource; }

	// --- Positional world sources (Radio_0..2, Beacon, Generator) ---------------------
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") int32 GetWorldSourceCount() const { return WorldSources.Num(); }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") TArray<FName> GetWorldSourceNames() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") bool IsWorldSourcePlaying(FName Source) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetWorldSourceVolume(FName Source) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetWorldSourceLPF(FName Source) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") FVector GetWorldSourceLocation(FName Source) const;
	/** Distance-corrected level estimate at the pawn (volume x linear falloff). */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetWorldSourceLoudness(FName Source) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") int32 GetDealerGreetingCount() const { return DealerGreetings; }

	// --- Music ----------------------------------------------------------------------
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetMusicIntensity() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetMusicTargetIntensity() const;
	/** Explore / Cargo / FinalMinutes / Combat / Menu. */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") FName GetMusicPhase() const;
	/** True when the experience's B_MusicManagerComponent audio component was adopted (false for our own mx_System). */
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") bool IsMusicAdopted() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") bool IsMusicRunning() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") FName GetLastStingerName() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") int32 GetStingerCount() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetMusicMenuGain() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") UOutlandsMusicDirector* GetMusicDirector() const { return MusicDirector; }
	/** External threat 0..1 for the music (raiders, wildlife), held for HoldSeconds. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Audio") void SetThreatLevel(float Level, float HoldSeconds);

	// --- Run clock -------------------------------------------------------------------
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") int32 GetLastTickSecond() const { return LastTickSecond; }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") int32 GetRunTickCount() const { return RunTickCount; }
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") bool IsExtractionToneActive() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Audio") float GetExtractionToneProgress() const { return ExtractionToneProgress; }

	// --- Tunables --------------------------------------------------------------------
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float WindBedVolume = 0.55f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float SurfBedVolume = 0.6f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float ForestHushVolume = 0.25f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float RadioVolume = 0.35f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float RadioOpenVolume = 0.45f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float RadioLowPass = 1400.0f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float BeaconVolume = 0.45f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float GeneratorVolume = 0.35f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float MenuDuck = 0.4f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float ForestRadius = 1500.0f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") int32 ForestSaturation = 12;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float BedFadeSeconds = 3.0f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float DealerGreetRadius = 750.0f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float DealerGreetCooldown = 20.0f;

	static constexpr int32 RecentCueCapacity = 16;

private:
	AOutlandsPlayerController* GetController() const;
	AOutlandsGameMode* GetMode() const;
	APawn* GetPawn() const;
	void BindBus();
	void UnbindBus();
	void BuildAll();
	void TearDown();
	USoundBase* LoadSound(const TCHAR* Path);
	USoundAttenuation* MakeAttenuation(float Falloff, float Inner, float LPFMin, float LPFMax, float LPFAtMax);
	FOutlandsAudioSource* AddSource(TArray<FOutlandsAudioSource>& List, FName Name, USoundBase* Sound, float Volume, float Pitch, float LowPass, const FVector* Location, USoundAttenuation* Attenuation);
	FOutlandsAudioSource* FindSource(FName Name);
	const FOutlandsAudioSource* FindSource(FName Name) const;
	void ApplySource(FOutlandsAudioSource& Source, float DeltaTime, double Now);
	void UpdateEnvironment(float DeltaTime, double Now);
	void UpdateBeds(float DeltaTime, double Now);
	void UpdateWorldSources(float DeltaTime, double Now);
	void UpdateDealerPresence(double Now);
	void UpdatePanels(float DeltaTime);
	void UpdateRunClock(double Now);
	void UpdateExtractionTone();
	void StopExtractionTone(bool bCaptured);
	void ResolveGustAccessor();
	float ReadGust(double Now);
	void PlayCueLater(EOutlandsCue Cue, FVector Location, float Delay);
	float EstimateLoudness(const FOutlandsAudioSource& Source) const;

	// Bus handlers
	void HandleHarvestImpact(const FHitResult& Hit, AOutlandsResourceSite* Node, int32 Yield, bool bTimber);
	void HandleHarvestWrongTool(AOutlandsResourceSite* Node);
	void HandleSwingStarted(FVector ToolLocation);
	void HandleNodeDepleting(AOutlandsResourceSite* Node, FVector FromLocation);
	void HandleToolChanged(uint8 Tool);
	void HandleTradeCommitted(bool bBuy, int32 Units, int32 TotalPrice, int32 GoodIndex, AOutlandsTraderSite* Trader);
	void HandleTradeRejected();
	void HandleCacheLooted(AOutlandsLootSite* Cache, int32 Taken, bool bEmptied);
	void HandleMarketShift(int32 EventDealerIndex, int32 EventGoodIndex, bool bShortage);
	void HandleExtractionStarted();
	void HandleExtractionCancelled();
	void HandleRunEnded(const FOutlandsRunSummary& Summary);
	void HandlePiecePlaced(AOutlandsBuilding* Building, uint8 Piece, FTransform Transform);
	void HandlePlacementRejected();
	void HandlePieceDismantled(FVector Center, bool bMetal);
	void HandleDoorToggled(AOutlandsBuilding* Door, bool bOpen);
	void HandleWeaponPartChanged(int32 Slot, bool bInstalled);
	void HandleDrugConsumed(int32 GoodIndex);
	void HandleDrugWoreOff(int32 GoodIndex);
	void HandleRecoveryFinished();
	void HandleResourceChanged(FName Item, int32 Delta);
	void HandleNoticeShown(const FOutlandsNotice& Notice);
	void HandleThreatChanged(float Heat);
	void HandleRaiderKilled(FVector Where);
	void HandlePlayerDamaged(float OldHealth, float NewHealth);
	void HandleSaveCompleted();

	UPROPERTY(Transient) TObjectPtr<UOutlandsCueTable> CueTable;
	UPROPERTY(Transient) TObjectPtr<UOutlandsMusicDirector> MusicDirector;
	UPROPERTY(Transient) TArray<FOutlandsAudioSource> Beds;
	UPROPERTY(Transient) TArray<FOutlandsAudioSource> WorldSources;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundAttenuation>> Attenuations;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> LoadedSounds;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> ExtractionTone;
	UPROPERTY(Transient) TObjectPtr<USoundBase> ExtractionToneSound;
	UPROPERTY(Transient) TArray<FName> RecentCues;
	TMap<EOutlandsCue, int32> CueCounts;
	TMap<TObjectKey<USoundBase>, double> LastSamplePlayedAt;
	int32 TotalCuePlays = 0;
	EOutlandsCue LastCue = EOutlandsCue::None;

	// Environment
	TArray<FVector> TimberNodes;
	float ForestFactor = 0.0f;
	float ForestTarget = 0.0f;
	double NextForestCountAt = 0.0;
	int32 NearbyTimber = 0;
	float SurfSwell = 0.0f;
	double SwellStartedAt = 0.0;
	float SwellPeriod = 10.0f;
	float ShorelineDistance = 0.0f;
	FVector SurfLocation = FVector::ZeroVector;
	float WindExposure = 0.35f;
	float PawnSpeed = 0.0f;
	float Gust = 0.0f;
	FName GustSource = TEXT("Noise");
	float NoiseSeed = 0.0f;
	TWeakObjectPtr<AActor> GustActor;
	UFunction* GustFunction = nullptr;
	FProperty* GustProperty = nullptr;
	bool bGustResolved = false;
	float Duck = 1.0f;

	// Panels, dealers, run clock
	bool bPanelWasOpen = false;
	TArray<double> DealerLeftAt;
	TArray<bool> DealerNear;
	int32 DealerGreetings = 0;
	int32 LastTickSlot = -1;
	int32 LastTickSecond = -1;
	int32 RunTickCount = 0;
	float ExtractionToneProgress = -1.0f;
	double LastHealCueAt = -1000.0;
	double LastDamageCueAt = -1000.0;
	bool bBuilt = false;
	double ActivatedAt = -1.0;
	double StartedTickingAt = -1.0;

	// Delegate handles
	FDelegateHandle HarvestImpactHandle, WrongToolHandle, SwingHandle, DepletingHandle, ToolHandle;
	FDelegateHandle TradeHandle, TradeRejectedHandle, CacheHandle, MarketHandle;
	FDelegateHandle ExtractStartHandle, ExtractCancelHandle, RunEndedHandle;
	FDelegateHandle PlacedHandle, RejectedHandle, DismantledHandle, DoorHandle, PartHandle;
	FDelegateHandle ConsumedHandle, WoreOffHandle, RecoveryHandle;
	FDelegateHandle ResourceHandle, NoticeHandle, ThreatHandle, RaiderHandle, DamagedHandle, SaveHandle;
};
