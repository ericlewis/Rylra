#pragma once

// Owned by WS4 (Soundscape). Adaptive music on Salt's mx_System MetaSound:
// adopts the experience's B_MusicManagerComponent audio component (or creates
// its own mx_System instance), drives Intensity from cargo, clock, damage and
// heat with asymmetric smoothing, ducks Menu Gain while a panel is open and
// fires OnStingerPositive on extraction, big sales and emptied caches.

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "OutlandsMusicDirector.generated.h"

class UActorComponent;
class UAudioComponent;
class USoundBase;

UCLASS(BlueprintType)
class SALTGAME_API UOutlandsMusicDirector : public UObject
{
	GENERATED_BODY()
public:
	/** Owner is the soundscape component; the director lives as long as it does. */
	void Initialize(UActorComponent* InOwner);
	void Shutdown();
	/** Call every soundscape tick once the world is ready and audio is enabled. */
	void Tick(float DeltaSeconds, bool bPanelOpen);
	/** Damage spike: Target goes to 1.0 for HoldSeconds. */
	void NotifyDamage(float HoldSeconds = 8.0f);
	/** Fires a MetaSound trigger (e.g. "OnStingerPositive") and records it. */
	void FireStinger(FName Trigger);
	/** External threat 0..1 held for HoldSeconds (raiders, wildlife). */
	UFUNCTION(BlueprintCallable) void SetThreatLevel(float Level, float HoldSeconds);
	/** The game mode heat (0..1) as broadcast by OnThreatChanged; contributes 0.6 x heat to the target. */
	UFUNCTION(BlueprintCallable) void SetHeatLevel(float Heat);
	UFUNCTION(BlueprintPure) float GetHeatLevel() const { return HeatLevel; }

	UFUNCTION(BlueprintPure) float GetIntensity() const { return Current; }
	UFUNCTION(BlueprintPure) float GetTargetIntensity() const { return Target; }
	/** Explore / Cargo / FinalMinutes / Combat / Menu. */
	UFUNCTION(BlueprintPure) FName GetPhase() const { return Phase; }
	UFUNCTION(BlueprintPure) bool IsAdopted() const { return bAdopted; }
	UFUNCTION(BlueprintPure) bool IsFallback() const { return bFallback; }
	UFUNCTION(BlueprintPure) bool IsRunning() const;
	UFUNCTION(BlueprintPure) FName GetLastStingerName() const { return LastStinger; }
	UFUNCTION(BlueprintPure) float GetMenuGain() const { return MenuGain; }
	UFUNCTION(BlueprintPure) int32 GetStingerCount() const { return StingerCount; }
	UFUNCTION(BlueprintPure) float GetThreatLevel() const;
	UFUNCTION(BlueprintPure) bool IsDamageSpikeActive() const;
	UAudioComponent* GetAudioComponent() const { return Music; }

	virtual UWorld* GetWorld() const override;

	/** Seconds to wait for the experience's music manager before creating our own mx_System. */
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Music") float AdoptTimeoutSeconds = 5.0f;
	/** Non-damage tension never exceeds this (combat stems at 1.0 are loud). */
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Music") float TensionCeiling = 0.75f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Music") float RiseRate = 0.35f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Music") float FallRate = 0.10f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Music") float MenuDuckGain = 0.35f;

private:
	bool TryAdopt();
	void CreateFallback();
	float ComputeTarget(double Now) const;
	void ApplyParameters(bool bForce);

	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Music;
	UPROPERTY(Transient) TObjectPtr<USoundBase> MusicSystem;
	TWeakObjectPtr<UActorComponent> Owner;
	TWeakObjectPtr<UActorComponent> AdoptedManager;
	double StartedAt = -1.0;
	bool bAdopted = false;
	bool bFallback = false;
	bool bInitialized = false;
	float Current = 0.0f;
	float Target = 0.0f;
	float MenuGain = 1.0f;
	float LastSentIntensity = -1.0f;
	float LastSentMenuGain = -1.0f;
	double DamageSpikeUntil = -1.0;
	float Threat = 0.0f;
	double ThreatHoldUntil = -1.0;
	float HeatLevel = 0.0f;
	double NextAttemptAt = -1.0;
	bool bGaveUp = false;
	FName LastStinger;
	FName Phase = TEXT("Explore");
	int32 StingerCount = 0;
};
