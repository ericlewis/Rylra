#pragma once

#include "Components/ActorComponent.h"
#include "Camera/CameraModifier.h"
#include "Outlands/OutlandsDrugTypes.h"
#include "OutlandsDrugComponent.generated.h"

class ACharacter;
class APlayerCameraManager;
class UCharacterMovementComponent;

/** The full-screen grade of a trip (or its comedown). All fields are neutral at rest. */
USTRUCT(BlueprintType)
struct FOutlandsTripLook
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) float Saturation = 1.0f;
	UPROPERTY(BlueprintReadOnly) float Vignette = 0.0f;
	UPROPERTY(BlueprintReadOnly) float FovOffset = 0.0f;
	/** Chromatic fringe (SceneFringeIntensity). */
	UPROPERTY(BlueprintReadOnly) float Fringe = 0.0f;
	/** Absolute BloomIntensity override; < 0 leaves the project bloom alone. */
	UPROPERTY(BlueprintReadOnly) float Bloom = -1.0f;
	UPROPERTY(BlueprintReadOnly) float Grain = 0.0f;
	/** Peak camera roll sway in degrees (roll only; yaw/pitch would move the aim ray). */
	UPROPERTY(BlueprintReadOnly) float RollSway = 0.0f;
	/** Peak FOV breathing amplitude in degrees at BreathHz. */
	UPROPERTY(BlueprintReadOnly) float FovBreath = 0.0f;
	UPROPERTY(BlueprintReadOnly) float BreathHz = 0.0f;
	UPROPERTY(BlueprintReadOnly) FLinearColor Gain = FLinearColor::White;
	bool IsNeutral() const;
};

/** A separate camera layer leaves the Salt modes and their post processing intact. */
UCLASS()
class SALTGAME_API UOutlandsDrugCameraModifier : public UCameraModifier
{
	GENERATED_BODY()
public:
	UOutlandsDrugCameraModifier(const FObjectInitializer& ObjectInitializer);
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
	UPROPERTY(Transient) TWeakObjectPtr<ACharacter> ViewedPawn;
	/** Current grade; the drug component rewrites it every tick. */
	FOutlandsTripLook Look;
	/** Seconds the modifier has been driving sway/breathing (accumulated from ModifyCamera). */
	float TripTime = 0.0f;
	float GetBlendAlpha() const { return Alpha; }
	// Legacy aliases kept for readers of the old fields.
	float GetFovOffset() const { return Look.FovOffset; }
	float GetSaturation() const { return Look.Saturation; }
	float GetVignette() const { return Look.Vignette; }
};

/** Fictional contraband effects share the carried trade inventory and cannot stack. */
UCLASS(BlueprintType, meta=(BlueprintSpawnableComponent))
class SALTGAME_API UOutlandsDrugComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UOutlandsDrugComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UFUNCTION(BlueprintCallable) bool TryConsume(int32 GoodIndex);
	UFUNCTION(BlueprintPure) int32 GetActiveGoodIndex() const { return State.GoodIndex; }
	UFUNCTION(BlueprintPure) float GetEffectRemainingSeconds() const { return State.EffectSecondsRemaining; }
	UFUNCTION(BlueprintPure) float GetRecoveryRemainingSeconds() const { return State.RecoverySecondsRemaining; }
	UFUNCTION(BlueprintPure) float GetMovementMultiplier() const;
	UFUNCTION(BlueprintPure) FString GetStatusText() const;
	UFUNCTION(BlueprintPure) static FString GetEffectDescription(int32 GoodIndex);
	UFUNCTION(BlueprintPure) FOutlandsDrugState CaptureState() const { return State; }
	UFUNCTION(BlueprintCallable) void RestoreState(const FOutlandsDrugState& SavedState);
	/** The grade currently driven into the trip camera modifier (neutral when no modifier is live). */
	UFUNCTION(BlueprintPure) FOutlandsTripLook GetTripLook() const;
	/** True while the trip camera modifier is attached and not disabled. */
	UFUNCTION(BlueprintPure) bool IsTripModifierActive() const;
	/** The modifier's blend alpha (0..1), 0 when none. */
	UFUNCTION(BlueprintPure) float GetTripAlpha() const;
	/** Static per-drug grade table (active phase), for reviews and tests. GoodIndex -1 = recovery grade. */
	UFUNCTION(BlueprintPure) static FOutlandsTripLook GetLookForGood(int32 GoodIndex, bool bActive);

private:
	ACharacter* GetLivingCharacter() const;
	void UpdatePresentation();
	void RestorePresentation();
	void ApplyHealing(float Amount);
	void MarkDirty();
	void ShowToast(const FString& Message) const;

	UPROPERTY(Transient) FOutlandsDrugState State;
	UPROPERTY(Transient) TWeakObjectPtr<ACharacter> EffectPawn;
	UPROPERTY(Transient) TWeakObjectPtr<UCharacterMovementComponent> EffectMovement;
	UPROPERTY(Transient) TWeakObjectPtr<APlayerCameraManager> EffectCameraManager;
	UPROPERTY(Transient) TObjectPtr<UOutlandsDrugCameraModifier> CameraModifier;
	float OriginalWalkSpeed = 0.0f;
	float OriginalCrouchSpeed = 0.0f;
	float AppliedWalkSpeed = 0.0f;
	float AppliedCrouchSpeed = 0.0f;
};
