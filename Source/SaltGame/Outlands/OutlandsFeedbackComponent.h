#pragma once

// Owned by WS2 (Feedback). Controller subobject "Feedback": subscribes to the
// UOutlandsEventBus and turns every gameplay beat into camera shakes, FOV kicks,
// a pawn-local hit-stop (CustomTimeDilation only; never global time dilation),
// Niagara bursts, world popups, counter tweens and the feedback camera grade.
// The HUD (WS5) reads the BlueprintPure accessors; audio normally belongs to the
// soundscape (WS4) and the local sound fallback switches itself off once that
// component exposes a cue API (see ShouldPlayLocalSounds).

#include "Components/ActorComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StreamableManager.h"
#include "Outlands/OutlandsRunTypes.h"
#include "OutlandsFeedbackComponent.generated.h"

class ACharacter;
class AOutlandsBuilding;
class AOutlandsFallingProp;
class AOutlandsLootSite;
class AOutlandsResourceSite;
class AOutlandsTraderSite;
class APlayerCameraManager;
class UCameraShakeBase;
class UNiagaraComponent;
class UNiagaraSystem;
class UOutlandsFeedbackCameraModifier;
class USoundBase;
class UStaticMesh;

UENUM(BlueprintType)
enum class EOutlandsShake : uint8
{
	Light,
	Heavy,
	Soft
};

/** A short label that rises from a world location (drawn by the HUD). */
USTRUCT(BlueprintType)
struct FOutlandsWorldPopup
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FVector Loc = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly) FString Text;
	UPROPERTY(BlueprintReadOnly) FLinearColor Color = FLinearColor::White;
	/** World GetTimeSeconds when it appeared. */
	UPROPERTY(BlueprintReadOnly) double ShownAt = 0.0;
	UPROPERTY(BlueprintReadOnly) float Duration = 0.9f;
	/** Suggested rise in screen pixels over Duration. */
	UPROPERTY(BlueprintReadOnly) float Rise = 60.0f;
	UPROPERTY(BlueprintReadOnly) float Scale = 1.0f;
};

/** A displayed counter easing toward its real value. */
USTRUCT(BlueprintType)
struct FOutlandsCounterTween
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) float Displayed = 0.0f;
	UPROPERTY(BlueprintReadOnly) int32 Target = 0;
	UPROPERTY(BlueprintReadOnly) double ChangedAt = -100.0;
	UPROPERTY(BlueprintReadOnly) int32 Delta = 0;
	float From = 0.0f;
	bool bInitialised = false;
};

UCLASS(BlueprintType)
class SALTGAME_API UOutlandsFeedbackComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UOutlandsFeedbackComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// --- Primitives ---
	UFUNCTION(BlueprintCallable, Category="Outlands|Feedback") void PlayShake(EOutlandsShake Shake, float Scale = 1.0f);
	/** Degrees added to the FOV, decaying back to zero at FovKickDecayPerSecond. Negative = punch in. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Feedback") void KickFov(float Degrees);
	/** Pawn-local hit-stop: CustomTimeDilation dips for RealSeconds of real time. Global time dilation is never touched. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Feedback") void HitStop(ACharacter* Character, float RealSeconds = 0.07f);
	UFUNCTION(BlueprintCallable, Category="Outlands|Feedback") void AddWorldPopup(FVector Location, const FString& Text, FLinearColor Color, float Duration = 0.9f, float Scale = 1.0f);
	UFUNCTION(BlueprintCallable, Category="Outlands|Feedback") void FlashDamage(float Strength);
	UFUNCTION(BlueprintCallable, Category="Outlands|Feedback") void PulseHeal(float Strength = 1.0f);
	/** Niagara burst at a location (respects the Outlands.Feedback.Vfx CVar). Returns the component or null. */
	UNiagaraComponent* SpawnBurst(UNiagaraSystem* System, FVector Location, FRotator Rotation, float Scale);
	/** Positional sound with random pitch; plays only under the matching local policy (general or harvest layer). */
	void PlayAt(USoundBase* Sound, FVector Location, float Volume, float PitchMin = 0.95f, float PitchMax = 1.05f, bool bHarvestLayer = false);
	/** True while no soundscape cue API exists (or CVar Outlands.Feedback.LocalSounds = 1). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") bool ShouldPlayLocalSounds() const;
	/** Harvest layer (swing whoosh, impacts, felling crack/crash): local while ShouldPlayLocalSounds() or while the
	 *  soundscape mutes its own harvest variants (CVar Outlands.Audio.HarvestCues = 0). Flipping that CVar to 1 silences this layer. */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") bool ShouldPlayLocalHarvestSounds() const;
	/** Shake classes, Niagara systems and the chunk rock resolved (requested asynchronously from BeginPlay). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") bool AreAssetsReady() const { return bAssetsReady; }
	/** Local sound variants resolved (requested only while a local policy is on). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") bool AreSoundsReady() const { return bSoundsReady; }

	// --- Falling prop callbacks ---
	void OnFallingPropSpawned(AOutlandsFallingProp* Prop, FVector LabelLocation, const FString& Label);
	void OnFallingPropCrashed(AOutlandsFallingProp* Prop, FVector Point, FVector Away, bool bChunks);

	// --- HUD accessors (WS5) ---
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") TArray<FOutlandsWorldPopup> GetPopups() const { return Popups; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") TArray<FOutlandsWorldPopup> GetWorldPopups() const { return Popups; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetPopupCount() const { return Popups.Num(); }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetDisplayedCredits() const;
	/** 1 right after a change, 0 after CounterFlashSeconds. Positive for gains, negative for spends. */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetCreditsFlash() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetCreditsDelta() const { return Credits.Delta; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetDisplayedResource(FName Resource) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetResourceFlash(FName Resource) const;
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetResourceDelta(FName Resource) const;
	/** World time of the last authoritative harvest impact (-100 before any). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") double GetLastImpactTime() const { return LastImpactTime; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetSecondsSinceImpact() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") FVector GetLastImpactPoint() const { return LastImpactPoint; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetLastImpactYield() const { return LastImpactYield; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") bool WasLastImpactTimber() const { return bLastImpactTimber; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") double GetLastToolChangedAt() const { return LastToolChangedAt; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetDamageFlash() const { return DamageFlash; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetHealPulse() const { return HealPulse; }
	/** Health the component last observed on the pawn (bus event or per-tick poll); -1 before any pawn. */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetLastHealthSeen() const { return LastHealthSeen; }
	/** 0..1 while the extraction hold is active (eases out over ExtractionEaseOutSeconds on cancel). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetLetterboxAlpha() const { return ExtractionBlend; }
	/** Alias probed by the HUD (same value as GetLetterboxAlpha). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetLetterbox() const { return ExtractionBlend; }
	/** Alias probed by the HUD (same value as GetExtractionFlashAlpha). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetWhiteFlash() const { return GetExtractionFlashAlpha(); }
	/** 0 (idle) .. 0.45 at the end of the hold. */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetExtractionDesaturation() const;
	/** White flash after a successful extraction (peaks at 1 for 0.2 s, gone 0.9 s after the run ends). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetExtractionFlashAlpha() const;
	/** Red loss fade after a lost run (peaks at 0.85 after 0.25 s, gone after 1.45 s). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetRunEndFadeAlpha() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") bool IsRunEndPresenting() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") bool WasLastRunExtracted() const { return bRunEndExtracted; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetFovKick() const { return FovKick; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") bool IsHitStopActive() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetHitStopCount() const { return HitStopCount; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetShakeCount() const { return ShakeCount; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetLastShakeScale() const { return LastShakeScale; }
	/** Niagara components actually spawned (0 under -nullrhi, where systems are invalid). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetBurstCount() const { return BurstCount; }
	/** Bursts requested with a loaded system and VFX enabled; the headless suites assert on this. */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetBurstRequestCount() const { return BurstRequestCount; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetLocalSoundCount() const { return LocalSoundCount; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetFallingPropsSpawned() const { return FallingPropsSpawned; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") UOutlandsFeedbackCameraModifier* GetCameraModifier() const { return CameraModifier; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") bool IsCameraModifierActive() const;

	static constexpr float FovKickDecayPerSecond = 12.0f;
	static constexpr float HitStopDilation = 0.08f;
	static constexpr float CounterTweenSeconds = 0.5f;
	static constexpr float CounterFlashSeconds = 0.5f;
	static constexpr float DamageFlashSeconds = 0.6f;
	static constexpr float HealPulseSeconds = 0.4f;
	static constexpr float ExtractionEaseOutSeconds = 0.3f;
	static constexpr float ExtractionBlendInSeconds = 0.4f;
	static constexpr float WorldReadyGraceSeconds = 1.0f;

private:
	// Bus handlers
	void HandleHarvestImpact(const FHitResult& Hit, AOutlandsResourceSite* Node, int32 Yield, bool bTimber);
	void HandleHarvestWrongTool(AOutlandsResourceSite* Node);
	void HandleSwingStarted(FVector ToolLocation);
	void HandleNodeDepleting(AOutlandsResourceSite* Node, FVector FromLocation);
	void HandleToolChanged(uint8 Tool);
	void HandleTradeCommitted(bool bBuy, int32 Units, int32 TotalPrice, int32 GoodIndex, AOutlandsTraderSite* Trader);
	void HandleTradeRejected();
	void HandleCacheLooted(AOutlandsLootSite* Cache, int32 Taken, bool bEmptied);
	void HandleExtractionStarted();
	void HandleExtractionCancelled();
	void HandleRunEnded(const FOutlandsRunSummary& Summary);
	void HandlePiecePlaced(AOutlandsBuilding* Building, uint8 Piece, FTransform Transform);
	void HandlePlacementRejected();
	void HandlePieceDismantled(FVector Center, bool bMetal);
	void HandleDrugConsumed(int32 GoodIndex);
	void HandleDrugWoreOff(int32 GoodIndex);
	void HandleRecoveryFinished();
	void HandlePlayerDamaged(float OldHealth, float NewHealth);
	void HandleRaiderKilled(FVector Where);

	ACharacter* GetPawnCharacter() const;
	APlayerCameraManager* GetCameraManager() const;
	void EnsureCameraModifier();
	void UpdateCounters(double Now, bool bSnap);
	void UpdateCounter(FOutlandsCounterTween& Counter, int32 Value, double Now, bool bSnap);
	float FlashOf(const FOutlandsCounterTween& Counter) const;
	int32 DisplayedOf(const FOutlandsCounterTween& Counter) const;
	void RequestAssets();
	void OnAssetsLoaded();
	void RequestSounds();
	void OnSoundsLoaded();
	USoundBase* RandomSound(const TArray<TObjectPtr<USoundBase>>& Sounds) const;
	void AttachTripBurst(UNiagaraSystem* System, float Scale, const FLinearColor* BodyColor);

	UPROPERTY(Transient) TSubclassOf<UCameraShakeBase> LightShake;
	UPROPERTY(Transient) TSubclassOf<UCameraShakeBase> HeavyShake;
	UPROPERTY(Transient) TSubclassOf<UCameraShakeBase> SoftShake;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> ImpactConcrete;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> ImpactSparks;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> HealBurst;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> SpawnInBurst;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> PickupBurst;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> ChunkRock;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> PlasterImpacts;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> DebrisImpacts;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> MeleeImpacts;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> Whooshes;
	UPROPERTY(Transient) TObjectPtr<UOutlandsFeedbackCameraModifier> CameraModifier;
	UPROPERTY(Transient) TWeakObjectPtr<APlayerCameraManager> ModifierCameraManager;
	UPROPERTY(Transient) TArray<TObjectPtr<UNiagaraComponent>> TripBursts;
	UPROPERTY(Transient) TArray<FOutlandsWorldPopup> Popups;
	UPROPERTY(Transient) TWeakObjectPtr<ACharacter> HitStopCharacter;
	UPROPERTY(Transient) TWeakObjectPtr<ACharacter> HealthPawn;
	float LastHealthSeen = -1.0f;
	UPROPERTY(Transient) FOutlandsCounterTween Credits;
	TMap<FName, FOutlandsCounterTween> Resources;
	TArray<double> TripBurstStartedAt;
	TSharedPtr<FStreamableHandle> AssetHandle;
	TSharedPtr<FStreamableHandle> SoundHandle;
	bool bAssetsRequested = false;
	bool bAssetsReady = false;
	bool bSoundsRequested = false;
	bool bSoundsReady = false;
	mutable bool bLocalSoundsChecked = false;
	mutable bool bLocalSoundsDecision = true;
	double HitStopUntilReal = -1.0;
	float HitStopRestoreDilation = 1.0f;
	float FovKick = 0.0f;
	float DamageFlash = 0.0f;
	float HealPulse = 0.0f;
	float ExtractionBlend = 0.0f;
	float ExtractionProgressSeen = 0.0f;
	bool bExtracting = false;
	double RunEndedAt = -100.0;
	bool bRunEndExtracted = false;
	bool bRunEndSecondFadeStarted = false;
	double LastImpactTime = -100.0;
	FVector LastImpactPoint = FVector::ZeroVector;
	int32 LastImpactYield = 0;
	bool bLastImpactTimber = false;
	double LastToolChangedAt = -100.0;
	int32 HitStopCount = 0;
	int32 ShakeCount = 0;
	float LastShakeScale = 0.0f;
	int32 BurstCount = 0;
	int32 BurstRequestCount = 0;
	int32 LocalSoundCount = 0;
	int32 FallingPropsSpawned = 0;
};
