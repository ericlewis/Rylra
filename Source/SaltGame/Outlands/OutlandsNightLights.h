#pragma once

// Owned by WS1 (Atmosphere). Night-light registry used by AOutlandsSkyDirector: the map's tagged lights
// ("OutlandsNightLight:<Kind>" actor tags written by Tools/Outlands/dress_atmosphere.py) and the stall lanterns
// the director attaches at runtime. Holds per-kind full-night intensities, flicker and the extraction beacon pulse.

#include "Components/ActorComponent.h"
#include "OutlandsNightLights.generated.h"

class ULightComponent;

UENUM(BlueprintType)
enum class EOutlandsNightLightKind : uint8
{
	Beacon = 0,      // BrokerBeacon: warm, steady
	Extraction = 1,  // ExtractionBeacon: teal 1 Hz pulse (2.5 Hz while a hold is running)
	Flood = 2,       // YardFloodlight x3: cool, steady
	Fire = 3,        // fire barrel: strong Perlin flicker
	Lantern = 4,     // stall / counter lanterns: gentle flicker
	Other = 5
};

USTRUCT(BlueprintType)
struct FOutlandsNightLight
{
	GENERATED_BODY()

	UPROPERTY() TWeakObjectPtr<ULightComponent> Light;
	UPROPERTY(BlueprintReadOnly, Category = "Outlands|Atmosphere") EOutlandsNightLightKind Kind = EOutlandsNightLightKind::Other;
	UPROPERTY(BlueprintReadOnly, Category = "Outlands|Atmosphere") float Phase = 0.0f;
	/** Intensity applied on the last Update (0 by day). */
	UPROPERTY(BlueprintReadOnly, Category = "Outlands|Atmosphere") float Intensity = 0.0f;
	/** Intensity the light had when registered (restored by the legacy look). */
	UPROPERTY(BlueprintReadOnly, Category = "Outlands|Atmosphere") float Baseline = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Outlands|Atmosphere") FVector Location = FVector::ZeroVector;
};

UCLASS(ClassGroup = (Outlands), NotBlueprintable)
class SALTGAME_API UOutlandsNightLights : public UActorComponent
{
	GENERATED_BODY()

public:
	UOutlandsNightLights();

	static const FString& TagPrefix();
	static bool KindFromTag(FName Tag, EOutlandsNightLightKind& OutKind);
	static FName KindName(EOutlandsNightLightKind Kind);

	/** Registers one light (null and duplicates ignored). Returns its index or INDEX_NONE. */
	int32 RegisterLight(ULightComponent* Light, EOutlandsNightLightKind Kind);
	/** Registers every light component of an actor carrying an "OutlandsNightLight:<Kind>" tag. Returns how many were added. */
	int32 RegisterTaggedActor(AActor* Actor);

	/**
	 * Applies this frame's intensities. Level is the night alpha (0 day .. 1 night), Scale a global multiplier
	 * (CVar Outlands.Atmosphere.NightLightScale), bExtractionHolding speeds the beacon pulse and gives it a daytime floor.
	 */
	void Update(float Level, float TimeSeconds, float Scale, bool bExtractionHolding);
	/** Puts every registered light back to the intensity it was found with (legacy static look). */
	void RestoreBaseline();

	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") int32 GetCount() const { return Lights.Num(); }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetIntensity(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") EOutlandsNightLightKind GetKind(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") FName GetKindName(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") FVector GetLocation(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") int32 CountOfKind(EOutlandsNightLightKind Kind) const;
	/** True when a light of Kind is registered within Radius of Location (used to skip stall lanterns the map already has). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool HasKindWithin(EOutlandsNightLightKind Kind, FVector Location, float Radius) const;
	/** 0..1 extraction beacon pulse of the last Update. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetExtractionPulse() const { return ExtractionPulse; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetFullNightIntensity(EOutlandsNightLightKind Kind) const;

	// Full-night point light intensities (map light units) before the NightLightScale CVar.
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Atmosphere") float BeaconIntensity = 7.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Atmosphere") float ExtractionIntensity = 6.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Atmosphere") float FloodIntensity = 22.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Atmosphere") float FireIntensity = 4.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Atmosphere") float LanternIntensity = 2.25f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Atmosphere") float FireFlicker = 0.65f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Atmosphere") float LanternFlicker = 0.32f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Atmosphere") float ExtractionPulseHz = 1.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Atmosphere") float HoldingPulseHz = 2.5f;
	/** Fraction of the full beacon the extraction light keeps by day while a hold runs. */
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Atmosphere") float HoldingDayFloor = 0.35f;

private:
	UPROPERTY(Transient) TArray<FOutlandsNightLight> Lights;
	float ExtractionPulse = 0.0f;
};
