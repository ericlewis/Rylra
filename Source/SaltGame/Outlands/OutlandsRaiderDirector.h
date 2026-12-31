#pragma once

// The threat director manages coastal patrols (ShooterCore bot
// pawns on a hostile Salt team, native steering via AOutlandsRaiderController), heat, camp
// raids, stash drops and bounties. Active by default. Added to GameState by
// AOutlandsGameMode::BeginPlay through AddComponentByClass (a UGameStateComponent).

#include "GameModes/SaltBotCreationComponent.h"
#include "Templates/SubclassOf.h"
#include "UObject/SoftObjectPath.h"
#include "OutlandsRaiderDirector.generated.h"

class AOutlandsDropSite;
class AOutlandsGameMode;
class AOutlandsRaiderController;
class ASaltPlayerState;
class APawn;
class USaltInventoryItemDefinition;
struct FOutlandsRunSummary;
struct FStreamableHandle;
class USoundBase;

UCLASS(BlueprintType)
class SALTGAME_API UOutlandsRaiderDirector : public USaltBotCreationComponent
{
	GENERATED_BODY()

public:
	UOutlandsRaiderDirector(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// --- Kill switch (false by default; every existing suite sees zero raiders) ---
	/** True when -OutlandsThreat=1 was on the command line, CVar Outlands.Threat > 0, or SetThreatEnabled(true) was called. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") bool IsThreatEnabled() const;
	/** Enables/disables raiders at runtime; disabling despawns every raider immediately. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Threat") void SetThreatEnabled(bool bEnabled);
	/** Pauses the automatic patrol/raid scheduler (explicit spawns still work); the harness uses this for deterministic phases. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Threat") void SetPatrolsPaused(bool bPaused);
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") bool ArePatrolsPaused() const { return bPatrolsPaused; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") bool IsExperienceReady() const { return bExperienceReady; }
	/** True once the pistol/rifle item definitions and the raid alarm finished their async preload (requested when threat turns on). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") bool IsThreatAssetsLoaded() const { return bAssetsLoaded; }
	/** Class name of the weapon a raider spawned now would carry (ID_Pistol, ID_OutlandsRifle from RifleFromRun), empty until loaded. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") FString GetWeaponClassNameForRun() const;
	/** Last non-zero threat level pushed to the soundscape music director this run (0 before any raider got close). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") float GetMusicThreatLevel() const { return LastMusicThreat; }
	/** Pushes a threat level to the soundscape immediately (raiders call it on sight acquisition and every trigger pull; 1 = combat). */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Threat") void NotifyRaiderContact(float Level);

	// --- Spawning ---
	/** Spawns Count (1..3) raiders on clear ground around Location. Returns how many spawned (0 while threat is off). */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Threat") int32 SpawnPatrolAt(FVector Location, int32 Count);
	/** Spawns a patrol 3500-5500 cm from the player, biased toward the stall the player is heading to. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Threat") int32 SpawnPatrolNearPlayer(int32 Count);
	/** Forces a camp raid (2-3 raiders inland of the nearest Storage, RAID warning). Returns how many spawned. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Threat") int32 ForceCampRaid();
	UFUNCTION(BlueprintCallable, Category = "Outlands|Threat") void DespawnAllRaiders();
	/** Adds to the decaying incident term of heat (kill +0.2, raid +0.15). */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Threat") void AddIncident(float Amount);
	/** Applies Salt set-by-caller damage to raider Index through the real damage execution (team check included). */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Threat") bool DamageRaider(int32 Index, float Amount, bool bFromPlayer);
	/** Harness hook: adds/removes the Gameplay.DamageImmunity loose tag on the player's ability system (raider fire tests). */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Threat") bool SetPlayerDamageImmune(bool bImmune);

	// --- Queries ---
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") int32 GetRaiderCount() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") TArray<APawn*> GetRaiderPawns() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") TArray<AOutlandsRaiderController*> GetRaiderControllers() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") AOutlandsRaiderController* GetRaider(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") APawn* GetRaiderPawn(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") float GetRaiderHealth(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") int32 GetRaiderTeam(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") FString GetRaiderName(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") FString GetRaiderWeaponName(int32 Index) const;
	/** The hostile team id raiders are forced onto (a registered team different from the player's). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") int32 GetRaiderTeamId() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") int32 GetPlayerTeamId() const;
	/** 2D distance to the nearest live raider pawn, or a huge number when there is none. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") float GetNearestRaiderDistance(FVector From) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") float GetIncidentHeat() const { return Incident; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") float GetSecondsToNextPatrol() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") int32 GetKills() const { return Kills; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") int32 GetDropsSpawned() const { return DropsSpawned; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") int32 GetCampRaids() const { return CampRaids; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") int32 GetRaidersSpawnedThisRun() const { return SpawnedThisRun; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") TArray<FVector> GetPatrolWaypoints() const { return Waypoints; }
	/** True when heat, cooldown and a nearby non-preview Storage piece would let the scheduler raid the camp right now. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Threat") bool IsCampRaidReady() const;

	/** Grounded, flat landscape spot in [MinRadius, MaxRadius] around Center, clear of stalls, extraction, the player and the test fixtures. */
	bool FindClearSpot(const FVector& Center, float MinRadius, float MaxRadius, const FVector& PreferredDirection, FVector& OutLocation) const;
	FVector GroundedLocation(const FVector& Candidate) const;

	// Tuning
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") int32 MaxLiveRaiders = 6;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float PatrolIntervalCalm = 150.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float PatrolIntervalHot = 45.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float FirstRunGraceSeconds = 300.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float CampRaidHeat = 0.6f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float CampRaidCooldown = 90.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float CampRaidRange = 2500.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float FinalMinutesFloor = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float FinalMinutesSeconds = 180.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float IncidentDecayPerSecond = 0.02f;
	/** Item definition raiders are armed with (ShooterCore pistol). */
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") FSoftClassPath RaiderWeaponDefinition = FSoftClassPath(TEXT("/ShooterCore/Weapons/Pistol/ID_Pistol.ID_Pistol_C"));
	/** From RifleFromRun on, raiders carry the Outlands rifle instead. */
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") FSoftClassPath RaiderRifleDefinition = FSoftClassPath(TEXT("/Game/Outlands/Weapons/ID_OutlandsRifle.ID_OutlandsRifle_C"));
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") int32 RifleFromRun = 3;
	/** Music: a raider that sees the player pushes this level to the soundscape (hold MusicThreatHoldSeconds); one merely nearby pushes MusicNearbyThreat. */
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float MusicNearbyRange = 2500.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float MusicNearbyThreat = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Threat") float MusicThreatHoldSeconds = 6.0f;

protected:
	virtual void ServerCreateBots_Implementation() override;

private:
	AOutlandsRaiderController* SpawnRaiderAt(const FVector& Location, float Yaw);
	int32 SpawnSquad(const FVector& Anchor, int32 Count, float MinRadius, float MaxRadius, const FVector& PreferredDirection);
	void StripAutoRespawn(ASaltPlayerState* PlayerState) const;
	void UpdateHeat(float DeltaTime, AOutlandsGameMode* Mode);
	void UpdateScheduler(AOutlandsGameMode* Mode);
	bool TryCampRaid(AOutlandsGameMode* Mode, bool bForce, int32& OutSpawned);
	AActor* FindCampStorageNear(const FVector& From, float Range) const;
	void BuildWaypoints();
	void PruneRaiders();
	void SpawnDrop(const FVector& Where, AOutlandsGameMode* Mode);
	APawn* GetPlayerPawn() const;
	AOutlandsGameMode* GetOutlandsGameMode() const;
	TSubclassOf<USaltInventoryItemDefinition> ChooseRaiderWeapon(const AOutlandsGameMode* Mode) const;
	void PreloadThreatAssets();
	void HandleThreatAssetsLoaded();
	void UpdateMusicThreat(const AOutlandsGameMode* Mode);
	class UOutlandsSoundscapeComponent* FindSoundscape();
	void HandleRunEnded(const FOutlandsRunSummary& Summary);
	UFUNCTION() void HandleRaiderDeathStarted(AActor* OwningActor);
	UFUNCTION() void HandleRaiderDeathFinished(AActor* OwningActor);

	UPROPERTY(Transient) TArray<TObjectPtr<AOutlandsRaiderController>> Raiders;
	UPROPERTY(Transient) TArray<TObjectPtr<AOutlandsRaiderController>> Dying;
	UPROPERTY(Transient) TSubclassOf<USaltInventoryItemDefinition> RaiderWeapon;
	UPROPERTY(Transient) TSubclassOf<USaltInventoryItemDefinition> RaiderRifle;
	UPROPERTY(Transient) TObjectPtr<UClass> AutoRespawnClass;
	UPROPERTY(Transient) TObjectPtr<UClass> CosmeticPickerClass;
	UPROPERTY(Transient) TObjectPtr<USoundBase> RaidAlarm;
	TSharedPtr<FStreamableHandle> PreloadHandle;
	TWeakObjectPtr<class UOutlandsSoundscapeComponent> CachedSoundscape;
	TArray<FVector> Waypoints;
	TArray<double> DyingSince;
	FDelegateHandle RunEndHandle;
	bool bThreatEnabled = true;
	bool bPatrolsPaused = false;
	bool bExperienceReady = false;
	bool bIncidentSeeded = false;
	bool bAssetsRequested = false;
	bool bAssetsLoaded = false;
	float LastMusicThreat = 0.0f;
	float Incident = 0.0f;
	double NextPatrolAt = -1.0;
	double LastCampRaidAt = -1000.0;
	int32 Kills = 0;
	int32 DropsSpawned = 0;
	int32 CampRaids = 0;
	int32 SpawnedThisRun = 0;
};
