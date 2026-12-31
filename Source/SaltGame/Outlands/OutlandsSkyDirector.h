#pragma once

// Owned by WS1 (Atmosphere). Spawned transient by AOutlandsGameMode::BeginPlay (name Outlands_SkyDirector); never
// placed or saved. Finds the coastal map's sun / sky light / sky atmosphere / height fog / unbound post-process volume /
// volumetric cloud / wind source / local fog volumes by class (robust to any of them missing), listens to
// UOutlandsEventBus::OnTimeOfDayChanged and polls AOutlandsGameMode::GetTimeOfDayHours(), then drives: sun pitch, yaw,
// intensity and colour temperature; a transient moon directional light (atmosphere light 1, shadows only after dusk so
// exactly one directional light ever casts shadows); sky light intensity; fog density, colour and scattering; the three
// local fog volumes; auto-exposure bias; cloud coverage; MPC_OutlandsWeather (NightAlpha, WindStrength, CloudCoverage);
// and the tagged night lights plus runtime stall lanterns through UOutlandsNightLights.
// CVars: Outlands.Atmosphere (1 default, 0 = legacy static look restored), Outlands.Atmosphere.NightLightScale,
// Outlands.Atmosphere.WindScale, Outlands.Atmosphere.MoonShadows, Outlands.Atmosphere.CloudQuality (multiplies the
// cloud component's view / shadow sample count scales; 0.5 halves the ray-march cost), Outlands.Atmosphere.CloudCoverage
// and Outlands.Atmosphere.CloudDensity (Cloud_GlobalCoverage / Cloud_GlobalDensity of the cloud material; < 0 = map value).

#include "GameFramework/Actor.h"
#include "OutlandsSkyDirector.generated.h"

class ADirectionalLight;
class AExponentialHeightFog;
class ALocalFogVolume;
class AOutlandsGameMode;
class APostProcessVolume;
class ASkyAtmosphere;
class ASkyLight;
class AVolumetricCloud;
class AWindDirectionalSource;
class UMaterialInstanceDynamic;
class UMaterialParameterCollection;
class UOutlandsNightLights;
class UStaticMesh;

/** Drives the day-to-night sun/moon/fog/post from AOutlandsGameMode::GetTimeOfDayHours(). */
UCLASS(NotPlaceable)
class SALTGAME_API AOutlandsSkyDirector : public AActor
{
	GENERATED_BODY()
public:
	AOutlandsSkyDirector();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** True while Outlands.Atmosphere > 0 (the director is driving the scene). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool IsAtmosphereEnabled() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetTimeOfDayHours() const { return Hours; }
	/** Night alpha (0 day .. 1 night) the lights, fog and exposure currently follow. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetNightLightLevel() const { return NightAlpha; }
	/** Sun light pitch in degrees: negative while the sun is up (-90 zenith), >= 0 once it has set. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetSunPitch() const { return SunPitch; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetSunYaw() const { return SunYaw; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetSunElevation() const { return -SunPitch; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetSunIntensity() const { return SunIntensity; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetSunTemperature() const { return SunTemperature; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetMoonIntensity() const { return MoonIntensity; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool IsMoonCastingShadows() const { return bMoonShadows; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool IsSunCastingShadows() const { return bSunShadows; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetSkyLightIntensity() const { return SkyLightIntensity; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetFogDensity() const { return FogDensity; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetLocalFogScale() const { return LocalFogScale; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetExposureBias() const { return ExposureBias; }
	/** Current wind strength written to MPC_OutlandsWeather.WindStrength (base + Perlin gusts). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetGustStrength() const { return GustStrength; }
	/** Alias of GetGustStrength (0..1); the soundscape's wind bed resolves this name by reflection. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Sky") float GetGust() const { return GustStrength; }
	/** Cloud_GlobalCoverage bias written to the cloud material / MPC (engine material: -0.2 scattered, 0 overcast). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetCloudCoverage() const { return CloudCoverage; }
	/** Cloud sample-count multiplier currently applied (CVar Outlands.Atmosphere.CloudQuality). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetCloudQuality() const { return AppliedCloudQuality; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") int32 GetNightLightCount() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetNightLightIntensity(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") FName GetNightLightKind(int32 Index) const;
	/** 0..1 pulse of the extraction beacon (1 Hz, 2.5 Hz during a hold). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") float GetExtractionPulse() const;
	/** Stall lanterns the director attached to runtime dealer stalls this session. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") int32 GetStallLanternCount() const { return StallLanternCount; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") UOutlandsNightLights* GetNightLights() const { return NightLights; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool HasSun() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool HasMoon() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool HasSkyLight() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool HasFog() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool HasPostProcess() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool HasClouds() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool HasWind() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") bool HasWeatherCollection() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") int32 GetLocalFogVolumeCount() const;
	/** Re-reads the game-mode clock and applies everything immediately (tests call this after SetTimeOfDayHours). */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Atmosphere") void RefreshNow();
	/** The pure sun curves: pitch (negative = above horizon) and yaw for a clock hour, no scene access. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") static float SunPitchForHour(float InHours);
	UFUNCTION(BlueprintPure, Category = "Outlands|Atmosphere") static float SunYawForHour(float InHours);

	// --- Tunables -------------------------------------------------------------------------------------------------
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Sun") float DaySunIntensity = 4.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Sun") float SunsetSunIntensity = 1.8f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Sun") float NoonTemperature = 5800.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Sun") float HorizonTemperature = 3750.f;
	/** The sun only re-rotates once it has moved this far (limits virtual shadow map invalidations). */
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Sun") float SunRotationStepDegrees = 0.35f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Moon") float MoonNightIntensity = .32f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Moon") FLinearColor MoonColor = FLinearColor(0.62f, 0.72f, 1.0f, 1.0f);
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Moon") float MoonPitch = -38.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Moon") float MoonYaw = 117.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Sky") float DaySkyLightIntensity = 0.9f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Sky") float NightSkyLightIntensity = .35f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Fog") float DayFogDensity = 0.018f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Fog") float LowSunFogDensity = 0.046f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Fog") float NightFogDensity = 0.021f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Fog") float DayScatteringDistribution = 0.45f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Fog") float LowSunScatteringDistribution = 0.7f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Fog") float DawnLocalFogScale = 3.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Fog") float NightLocalFogScale = 2.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Fog") FLinearColor NightFogTint = FLinearColor(0.10f, 0.13f, 0.22f, 1.0f);
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Exposure") float DayExposureBias = -0.35f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Exposure") float NightExposureBias = -.78f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Wind") float BaseWindStrength = 0.35f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Wind") float GustAmplitude = 0.25f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Wind") float GustFrequency = 0.15f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Clouds") float BaseCloudCoverage = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Clouds") float CloudCoverageDrift = 0.08f;
	/** Cloud view/shadow sample scale multiplier reached at full night (the layer is barely visible against a dark sky; the night
	 * view measured 1.4 ms clouds + 1.4 ms cloud shadows at full quality on Metal SM5). Blends with NightAlpha. */
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Clouds") float NightCloudQualityScale = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Lanterns") float StallLanternHeight = 42.0f;
	/** Lantern base on the stall counter, relative to the trader site root (plank top is at -10). */
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Lanterns") FVector StallLanternOffset = FVector(128.0f, -8.0f, -10.0f);
	/** A trader that already has a map-placed lantern light within this radius gets no runtime lantern. */
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Lanterns") float StallLanternSearchRadius = 500.0f;

private:
	struct FBaseline
	{
		bool bCaptured = false;
		FRotator SunRotation = FRotator::ZeroRotator;
		float SunIntensity = 4.5f;
		float SunTemperature = 6500.0f;
		bool bSunUseTemperature = false;
		bool bSunCastShadows = true;
		bool bSunCloudShadows = true;
		float SkyLightIntensity = 0.9f;
		float FogDensity = 0.004f;
		FLinearColor FogInscattering = FLinearColor::White;
		FLinearColor FogDirectional = FLinearColor::White;
		float FogScattering = 0.45f;
		bool bExposureOverride = false;
		float ExposureBias = 0.0f;
		TArray<float> LocalRadial;
		TArray<float> LocalHeight;
		float CloudCoverage = 0.5f;
		bool bCloudParameter = false;
		float CloudViewSampleScale = 1.0f;
		float CloudShadowSampleScale = 1.0f;
	};

	void FindSceneActors();
	void SpawnMoon();
	void CaptureBaseline();
	void RestoreBaseline();
	void RegisterNightLights();
	void AttachStallLanterns();
	void HandleTimeOfDay(float InHours, float InNightAlpha);
	void ReadClock();
	void ApplyTimeOfDay(bool bForce);
	void ApplyPerFrame(float DeltaSeconds, bool bSlowTick);
	void UpdateStationMotion(float Storm);
	enum class EStationPart : uint8 { Rotor, Surveyor, ValleyLine, RidgeLine };
	struct FStationMotion
	{
		TWeakObjectPtr<AActor> Actor;
		FTransform Rest;
		EStationPart Part;
	};
	TArray<FStationMotion> StationMotion;
	void ApplyCloudQuality(float Quality);
	AOutlandsGameMode* GetMode() const;

	UPROPERTY(VisibleAnywhere, Category = "Outlands|Atmosphere") TObjectPtr<UOutlandsNightLights> NightLights;
	UPROPERTY(Transient) TObjectPtr<ADirectionalLight> Moon;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> Weather;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> LanternBodyMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> LanternGlassMesh;
	TWeakObjectPtr<ADirectionalLight> Sun;
	TWeakObjectPtr<ASkyLight> SkyLight;
	TWeakObjectPtr<ASkyAtmosphere> Atmosphere;
	TWeakObjectPtr<AExponentialHeightFog> Fog;
	TWeakObjectPtr<APostProcessVolume> PostProcess;
	TWeakObjectPtr<AVolumetricCloud> Clouds;
	TWeakObjectPtr<AWindDirectionalSource> Wind;
	TArray<TWeakObjectPtr<ALocalFogVolume>> LocalFog;
	mutable TWeakObjectPtr<AOutlandsGameMode> Mode;
	FDelegateHandle TimeHandle;
	FBaseline Baseline;

	float Hours = 8.0f;
	float NightAlpha = 0.0f;
	float SunPitch = -15.0f;
	float SunYaw = -38.0f;
	float AppliedSunPitch = 1000.0f;
	float AppliedSunYaw = 1000.0f;
	float SunIntensity = 0.0f;
	float SunTemperature = 5800.0f;
	bool bSunShadows = true;
	float MoonIntensity = 0.0f;
	bool bMoonShadows = false;
	float SkyLightIntensity = 0.9f;
	float FogDensity = 0.004f;
	float LocalFogScale = 1.0f;
	float ExposureBias = -0.35f;
	float GustStrength = 0.35f;
	float CloudCoverage = 0.5f;
	float AppliedCloudQuality = -1.0f;
	float AppliedCloudDensity = -1.0f;
	float Clock = 0.0f;
	float SlowAccumulator = 1.0f;
	float SurfaceWetness = 0.f;
	float LastAppliedHours = -100.0f;
	int32 StallLanternCount = 0;
	bool bApplied = false;
	bool bPendingApply = true;
};
