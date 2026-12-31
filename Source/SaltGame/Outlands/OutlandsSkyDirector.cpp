#include "Outlands/OutlandsSkyDirector.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/WindDirectionalSourceComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/LocalFogVolume.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/WindDirectionalSource.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsGameMode.h"
#include "Rylra/RylraFieldComponent.h"
#include "Outlands/OutlandsNightLights.h"
#include "Outlands/OutlandsSite.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsSkyDirector)

static TAutoConsoleVariable<int32> CVarOutlandsAtmosphere(
	TEXT("Outlands.Atmosphere"), 1,
	TEXT("1 = AOutlandsSkyDirector drives sun, moon, sky light, fog, exposure, clouds, wind and night lights from the run clock; 0 = legacy static coastal look."));

static TAutoConsoleVariable<float> CVarOutlandsNightLightScale(
	TEXT("Outlands.Atmosphere.NightLightScale"), 1.0f,
	TEXT("Multiplier on every night light intensity (beacons, floodlights, fire barrel, lanterns)."));

static TAutoConsoleVariable<float> CVarOutlandsWindScale(
	TEXT("Outlands.Atmosphere.WindScale"), 1.0f,
	TEXT("Multiplier on MPC_OutlandsWeather.WindStrength (foliage world position offset); 0 freezes the foliage."));

static TAutoConsoleVariable<int32> CVarOutlandsMoonShadows(
	TEXT("Outlands.Atmosphere.MoonShadows"), 1,
	TEXT("1 = the moon casts the night's shadows once the sun is down (the sun stops); 0 = no shadow caster at night."));

static TAutoConsoleVariable<float> CVarOutlandsCloudCoverage(
	TEXT("Outlands.Atmosphere.CloudCoverage"), -1.0f,
	TEXT("Base bias written to the cloud material's Cloud_GlobalCoverage (engine default -0.2 = scattered, 0 = overcast; slow drift of +/- CloudCoverageDrift is added); -1 keeps the value found in the map."));

static TAutoConsoleVariable<float> CVarOutlandsCloudDensity(
	TEXT("Outlands.Atmosphere.CloudDensity"), -1.0f,
	TEXT("Value written to the cloud material's Cloud_GlobalDensity; < 0 keeps the material default."));

static TAutoConsoleVariable<float> CVarOutlandsCloudQuality(
	TEXT("Outlands.Atmosphere.CloudQuality"), 1.0f,
	TEXT("Multiplier on the volumetric cloud view / shadow sample count scales saved in the map (0.5 halves the cloud ray-march cost, 0 disables the cloud layer)."));

namespace
{
	const TCHAR* WeatherCollectionPath = TEXT("/Game/Outlands/Presentation/Atmosphere/MPC_OutlandsWeather.MPC_OutlandsWeather");
	const FName WindParameter(TEXT("WindStrength"));
	const FName NightParameter(TEXT("NightAlpha"));
	const FName CoverageParameter(TEXT("CloudCoverage"));
	const FName CloudMaterialCoverage(TEXT("Cloud_GlobalCoverage"));
	const FName CloudMaterialDensity(TEXT("Cloud_GlobalDensity"));
	const FString LanternMeshTag(TEXT("OutlandsLanternMesh:"));

	// Clock hour -> sun pitch (negative = above the horizon). 08:00 low golden morning, 13:30 high, 19:20 sunset.
	const float SunKeys[][2] = {
		{0.0f, 28.0f}, {4.5f, 14.0f}, {6.0f, 2.0f}, {8.0f, -15.0f}, {10.5f, -42.0f}, {13.5f, -62.0f},
		{16.0f, -44.0f}, {18.0f, -17.0f}, {19.33f, 0.0f}, {20.5f, 9.0f}, {22.0f, 20.0f}, {24.0f, 28.0f}
	};

	bool AtmosphereCVarEnabled()
	{
		return CVarOutlandsAtmosphere.GetValueOnGameThread() > 0;
	}
}

AOutlandsSkyDirector::AOutlandsSkyDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	bNetLoadOnClient = false;
	NightLights = CreateDefaultSubobject<UOutlandsNightLights>(TEXT("NightLights"));
}

float AOutlandsSkyDirector::SunPitchForHour(float InHours)
{
	const float Wrapped = FMath::Fmod(FMath::Max(0.0f, InHours), 24.0f);
	constexpr int32 KeyCount = UE_ARRAY_COUNT(SunKeys);
	for (int32 Index = 1; Index < KeyCount; ++Index)
	{
		if (Wrapped <= SunKeys[Index][0])
		{
			const float Span = SunKeys[Index][0] - SunKeys[Index - 1][0];
			const float Alpha = Span > KINDA_SMALL_NUMBER ? (Wrapped - SunKeys[Index - 1][0]) / Span : 0.0f;
			return FMath::Lerp(SunKeys[Index - 1][1], SunKeys[Index][1], FMath::Clamp(Alpha, 0.0f, 1.0f));
		}
	}
	return SunKeys[KeyCount - 1][1];
}

float AOutlandsSkyDirector::SunYawForHour(float InHours)
{
	// Sweeps -98 (06:00) .. +22 (19:20) around the map's authored -38 and keeps turning at the same rate after dark.
	const float Wrapped = FMath::Fmod(FMath::Max(0.0f, InHours), 24.0f);
	return -98.0f + (Wrapped - 6.0f) * (120.0f / 13.33f);
}

void AOutlandsSkyDirector::BeginPlay()
{
	Super::BeginPlay();
	FindSceneActors();
	Weather = LoadObject<UMaterialParameterCollection>(nullptr, WeatherCollectionPath);
	CaptureBaseline();
	SpawnMoon();
	RegisterNightLights();
	AttachStallLanterns();
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this))
	{
		TimeHandle = Bus->OnTimeOfDayChanged.AddUObject(this, &AOutlandsSkyDirector::HandleTimeOfDay);
	}
	ReadClock();
	if (AtmosphereCVarEnabled())
	{
		ApplyTimeOfDay(true);
		ApplyPerFrame(0.0f, true);
	}
	UE_LOG(LogTemp, Display, TEXT("[Outlands sky] director ready: sun=%d moon=%d skylight=%d fog=%d post=%d clouds=%d wind=%d localfog=%d weather=%d nightlights=%d stall_lanterns=%d enabled=%d"),
		HasSun(), HasMoon(), HasSkyLight(), HasFog(), HasPostProcess(), HasClouds(), HasWind(), GetLocalFogVolumeCount(),
		HasWeatherCollection(), GetNightLightCount(), StallLanternCount, AtmosphereCVarEnabled());
}

void AOutlandsSkyDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this))
	{
		Bus->OnTimeOfDayChanged.Remove(TimeHandle);
	}
	TimeHandle.Reset();
	if (IsValid(Moon))
	{
		Moon->Destroy();
		Moon = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

AOutlandsGameMode* AOutlandsSkyDirector::GetMode() const
{
	if (!Mode.IsValid())
	{
		Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
	}
	return Mode.Get();
}

void AOutlandsSkyDirector::FindSceneActors()
{
	UWorld* World = GetWorld();
	if (!World) return;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (*It == Moon) continue;
		UDirectionalLightComponent* Component = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (!Component) continue;
		// Prefer the atmosphere's primary light; otherwise the first directional light is the sun.
		if (!Sun.IsValid() || (Component->bAtmosphereSunLight && Component->AtmosphereSunLightIndex == 0))
		{
			Sun = *It;
		}
	}
	if (TActorIterator<ASkyLight> It(World); It) { SkyLight = *It; }
	if (TActorIterator<ASkyAtmosphere> It(World); It) { Atmosphere = *It; }
	if (TActorIterator<AExponentialHeightFog> It(World); It) { Fog = *It; }
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (!It->bUnbound) continue;
		if (!PostProcess.IsValid() || It->Priority > PostProcess->Priority) PostProcess = *It;
	}
	if (TActorIterator<AVolumetricCloud> It(World); It) { Clouds = *It; }
	if (TActorIterator<AWindDirectionalSource> It(World); It) { Wind = *It; }
	for (TActorIterator<ALocalFogVolume> It(World); It; ++It) { LocalFog.Add(*It); }
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		const auto Register=[&](EStationPart Part){ StationMotion.Add(FStationMotion{*It,It->GetActorTransform(),Part}); };
		if (It->ActorHasTag(TEXT("HorizonRotor"))) Register(EStationPart::Rotor);
		else if (It->ActorHasTag(TEXT("HorizonSurveyor"))) Register(EStationPart::Surveyor);
		else if (It->ActorHasTag(TEXT("ValleyLine"))) Register(EStationPart::ValleyLine);
		else if (It->ActorHasTag(TEXT("RidgeLine"))) Register(EStationPart::RidgeLine);
		for (const FName& Tag : It->Tags)
		{
			const FString Text = Tag.ToString();
			if (!Text.StartsWith(LanternMeshTag)) continue;
			UStaticMeshComponent* MeshComponent = It->FindComponentByClass<UStaticMeshComponent>();
			UStaticMesh* Mesh = MeshComponent ? MeshComponent->GetStaticMesh() : nullptr;
			if (!Mesh) continue;
			if (Text.EndsWith(TEXT("Glass"))) LanternGlassMesh = Mesh;
			else LanternBodyMesh = Mesh;
		}
	}
	if (Clouds.IsValid())
	{
		if (UVolumetricCloudComponent* Component = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
		{
			if (UMaterialInterface* Material = Component->GetMaterial())
			{
				CloudMaterial = UMaterialInstanceDynamic::Create(Material, this);
				if (CloudMaterial)
				{
					Component->SetMaterial(CloudMaterial);
				}
			}
		}
	}
}

void AOutlandsSkyDirector::CaptureBaseline()
{
	Baseline = FBaseline();
	if (Sun.IsValid())
	{
		Baseline.SunRotation = Sun->GetActorRotation();
		if (UDirectionalLightComponent* Component = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			Baseline.SunIntensity = Component->Intensity;
			Baseline.SunTemperature = Component->Temperature;
			Baseline.bSunUseTemperature = Component->bUseTemperature;
			Baseline.bSunCastShadows = Component->CastShadows;
			Baseline.bSunCloudShadows = Component->bCastCloudShadows;
		}
	}
	if (SkyLight.IsValid() && SkyLight->GetLightComponent())
	{
		Baseline.SkyLightIntensity = SkyLight->GetLightComponent()->Intensity;
	}
	if (Fog.IsValid() && Fog->GetComponent())
	{
		const UExponentialHeightFogComponent* Component = Fog->GetComponent();
		Baseline.FogDensity = Component->FogDensity;
		Baseline.FogInscattering = Component->FogInscatteringLuminance;
		Baseline.FogDirectional = Component->DirectionalInscatteringLuminance;
		Baseline.FogScattering = Component->VolumetricFogScatteringDistribution;
	}
	if (PostProcess.IsValid())
	{
		Baseline.bExposureOverride = PostProcess->Settings.bOverride_AutoExposureBias;
		Baseline.ExposureBias = PostProcess->Settings.AutoExposureBias;
	}
	for (const TWeakObjectPtr<ALocalFogVolume>& Volume : LocalFog)
	{
		const ULocalFogVolumeComponent* Component = Volume.IsValid() ? Volume->GetComponent() : nullptr;
		Baseline.LocalRadial.Add(Component ? Component->RadialFogExtinction : 0.0f);
		Baseline.LocalHeight.Add(Component ? Component->HeightFogExtinction : 0.0f);
	}
	if (CloudMaterial)
	{
		float Coverage = 0.0f;
		if (CloudMaterial->GetScalarParameterValue(CloudMaterialCoverage, Coverage))
		{
			Baseline.bCloudParameter = true;
			Baseline.CloudCoverage = Coverage;
			BaseCloudCoverage = Coverage;
		}
	}
	if (Clouds.IsValid())
	{
		if (const UVolumetricCloudComponent* Component = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
		{
			Baseline.CloudViewSampleScale = Component->ViewSampleCountScale;
			Baseline.CloudShadowSampleScale = Component->ShadowViewSampleCountScale;
		}
	}
	Baseline.bCaptured = true;
	CloudCoverage = BaseCloudCoverage;
	GustStrength = BaseWindStrength;
}

void AOutlandsSkyDirector::SpawnMoon()
{
	UWorld* World = GetWorld();
	if (!World || IsValid(Moon)) return;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Moon = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(),
		FTransform(FRotator(MoonPitch, MoonYaw, 0.0f), FVector(0.0f, 0.0f, 2200.0f)), Params);
	if (!Moon) return;
#if WITH_EDITOR
	Moon->SetActorLabel(TEXT("Outlands_Moon"));
#endif
	UDirectionalLightComponent* Component = Cast<UDirectionalLightComponent>(Moon->GetLightComponent());
	if (!Component) return;
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetIntensity(0.0f);
	Component->SetUseTemperature(false);
	Component->SetLightColor(MoonColor);
	Component->SetCastShadows(false);
	Component->SetAtmosphereSunLight(true);
	Component->SetAtmosphereSunLightIndex(1);
	Component->SetLightSourceAngle(0.53f);
	Component->SetEnableLightShaftBloom(false);
	Component->SetEnableLightShaftOcclusion(false);
	Component->SetVolumetricScatteringIntensity(0.4f);
	Component->bCastCloudShadows = false;
	Component->bCastShadowsOnClouds = false;
	Component->MarkRenderStateDirty();
}

void AOutlandsSkyDirector::RegisterNightLights()
{
	UWorld* World = GetWorld();
	if (!World || !NightLights) return;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		NightLights->RegisterTaggedActor(*It);
	}
}

void AOutlandsSkyDirector::AttachStallLanterns()
{
	UWorld* World = GetWorld();
	if (!World || !NightLights) return;
	UStaticMesh* Body = LanternBodyMesh;
	UStaticMesh* Glass = LanternGlassMesh;
	float Scale = 1.0f;
	FVector BodyMin = FVector::ZeroVector;
	FVector BodyCentre = FVector::ZeroVector;
	if (Body)
	{
		const FBox Bounds = Body->GetBoundingBox();
		Scale = StallLanternHeight / FMath::Max(1.0f, static_cast<float>(Bounds.GetSize().Z));
		BodyMin = Bounds.Min;
		BodyCentre = Bounds.GetCenter();
	}
	for (TActorIterator<AOutlandsTraderSite> It(World); It; ++It)
	{
		AOutlandsTraderSite* Trader = *It;
		USceneComponent* Root = Trader->GetRootComponent();
		if (!Root) continue;
		if (NightLights->HasKindWithin(EOutlandsNightLightKind::Lantern, Trader->GetActorLocation(), StallLanternSearchRadius)) continue;
		const FVector LampLocation = StallLanternOffset + FVector(0.0f, 0.0f, StallLanternHeight * 0.55f);
		UPointLightComponent* Lamp = NewObject<UPointLightComponent>(Trader, UPointLightComponent::StaticClass(),
			MakeUniqueObjectName(Trader, UPointLightComponent::StaticClass(), TEXT("StallLantern")));
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetupAttachment(Root);
		Lamp->SetRelativeLocation(LampLocation);
		Lamp->SetIntensity(0.0f);
		Lamp->SetAttenuationRadius(900.0f);
		Lamp->SetCastShadows(false);
		Lamp->SetUseTemperature(true);
		Lamp->SetTemperature(2700.0f);
		Lamp->RegisterComponent();
		Trader->AddInstanceComponent(Lamp);
		NightLights->RegisterLight(Lamp, EOutlandsNightLightKind::Lantern);
		const auto AddMesh = [&](UStaticMesh* Mesh, const TCHAR* Name)
		{
			if (!Mesh) return;
			UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Trader, UStaticMeshComponent::StaticClass(),
				MakeUniqueObjectName(Trader, UStaticMeshComponent::StaticClass(), Name));
			Part->SetMobility(EComponentMobility::Movable);
			Part->SetupAttachment(Root);
			Part->SetStaticMesh(Mesh);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetRelativeScale3D(FVector(Scale));
			Part->SetRelativeLocation(StallLanternOffset - FVector(BodyCentre.X, BodyCentre.Y, BodyMin.Z) * Scale);
			Part->RegisterComponent();
			Trader->AddInstanceComponent(Part);
		};
		AddMesh(Body, TEXT("StallLanternBody"));
		AddMesh(Glass, TEXT("StallLanternGlass"));
		++StallLanternCount;
	}
}

void AOutlandsSkyDirector::HandleTimeOfDay(float InHours, float InNightAlpha)
{
	const bool bJump = FMath::Abs(InHours - Hours) > 0.05f;
	Hours = InHours;
	NightAlpha = FMath::Clamp(InNightAlpha, 0.0f, 1.0f);
	bPendingApply = true;
	if (bJump && AtmosphereCVarEnabled())
	{
		// A pinned clock (review views, tests) takes effect on the same frame.
		ApplyTimeOfDay(true);
		ApplyPerFrame(0.0f, true);
	}
}

void AOutlandsSkyDirector::ReadClock()
{
	if (const AOutlandsGameMode* GameMode = GetMode())
	{
		Hours = GameMode->GetTimeOfDayHours();
		NightAlpha = FMath::Clamp(GameMode->GetNightAlpha(), 0.0f, 1.0f);
	}
}

void AOutlandsSkyDirector::RefreshNow()
{
	ReadClock();
	if (AtmosphereCVarEnabled())
	{
		ApplyTimeOfDay(true);
		ApplyPerFrame(0.0f, true);
	}
}

bool AOutlandsSkyDirector::IsAtmosphereEnabled() const
{
	return AtmosphereCVarEnabled();
}

void AOutlandsSkyDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!AtmosphereCVarEnabled())
	{
		if (bApplied)
		{
			RestoreBaseline();
		}
		return;
	}
	Clock += DeltaSeconds;
	SlowAccumulator += DeltaSeconds;
	const bool bSlowTick = SlowAccumulator >= 0.1f;
	if (bSlowTick) SlowAccumulator = 0.0f;
	// Poll as well as listen: the clock also moves while nothing broadcasts (restored saves, paused ticks).
	ReadClock();
	if (bPendingApply || bSlowTick || !bApplied)
	{
		ApplyTimeOfDay(!bApplied);
	}
	ApplyPerFrame(DeltaSeconds, bSlowTick);
}

void AOutlandsSkyDirector::ApplyTimeOfDay(bool bForce)
{
	bPendingApply = false;
	LastAppliedHours = Hours;
	SunPitch = SunPitchForHour(Hours);
	SunYaw = SunYawForHour(Hours);
	const float Elevation = -SunPitch;
	const float Storm = GetMode() ? URylraFieldComponent::Weather(Hours, GetMode()->GetDayNumber()) : 0.f;
	const float AboveHorizon = FMath::SmoothStep(-3.0f, 4.0f, Elevation);
	const float HighSun = FMath::SmoothStep(0.0f, 25.0f, Elevation);
	SunIntensity = (1.f-.82f*Storm)*AboveHorizon * FMath::Lerp(SunsetSunIntensity, DaySunIntensity, HighSun);
	SunTemperature = FMath::Lerp(HorizonTemperature, NoonTemperature, FMath::SmoothStep(-2.0f, 30.0f, Elevation));
	MoonIntensity = MoonNightIntensity * NightAlpha;
	bMoonShadows = IsValid(Moon) && CVarOutlandsMoonShadows.GetValueOnGameThread() > 0 && NightAlpha > 0.5f;
	bSunShadows = SunIntensity > 0.01f && !bMoonShadows;
	SkyLightIntensity = (1.f-.27f*Storm)*FMath::Lerp(DaySkyLightIntensity, NightSkyLightIntensity, NightAlpha);
	// Low sun (dawn, dusk) thickens the sea mist; deep night settles to a thinner, bluer fog.
	const float LowSun = (1.0f - FMath::SmoothStep(2.0f, 20.0f, Elevation)) * FMath::SmoothStep(-9.0f, -2.0f, Elevation);
	FogDensity = .092f*Storm + FMath::Lerp(DayFogDensity, NightFogDensity, NightAlpha) + (LowSunFogDensity - DayFogDensity) * LowSun * (1.0f - 0.6f * NightAlpha);
	const float Scattering = FMath::Lerp(DayScatteringDistribution, LowSunScatteringDistribution, LowSun);
	LocalFogScale = FMath::Max(1.0f, 1.0f + (DawnLocalFogScale - 1.0f) * LowSun + (NightLocalFogScale - 1.0f) * NightAlpha);
	const float DayBias = Baseline.bExposureOverride ? Baseline.ExposureBias : DayExposureBias;
	ExposureBias = FMath::Lerp(DayBias, NightExposureBias, NightAlpha);

	if (Sun.IsValid())
	{
		if (bForce || FMath::Abs(SunPitch - AppliedSunPitch) >= SunRotationStepDegrees || FMath::Abs(SunYaw - AppliedSunYaw) >= SunRotationStepDegrees)
		{
			Sun->SetActorRotation(FRotator(SunPitch, SunYaw, 0.0f));
			AppliedSunPitch = SunPitch;
			AppliedSunYaw = SunYaw;
		}
		if (UDirectionalLightComponent* Component = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			if (bForce || !FMath::IsNearlyEqual(Component->Intensity, SunIntensity, 0.02f)) Component->SetIntensity(SunIntensity);
			if (!Component->bUseTemperature) Component->SetUseTemperature(true);
			if (bForce || !FMath::IsNearlyEqual(Component->Temperature, SunTemperature, 20.0f)) Component->SetTemperature(SunTemperature);
			if (Component->CastShadows != bSunShadows) Component->SetCastShadows(bSunShadows);
			// Night fallback (WS7 perf pass): the cloud shadow map (~1.6 ms on Metal SM5) buys nothing once the sun is down.
			const bool bWantCloudShadows = Baseline.bSunCloudShadows && NightAlpha < 0.99f;
			if (Component->bCastCloudShadows != bWantCloudShadows)
			{
				Component->bCastCloudShadows = bWantCloudShadows;
				Component->MarkRenderStateDirty();
			}
		}
	}
	if (IsValid(Moon))
	{
		if (UDirectionalLightComponent* Component = Cast<UDirectionalLightComponent>(Moon->GetLightComponent()))
		{
			if (bForce || !FMath::IsNearlyEqual(Component->Intensity, MoonIntensity, 0.002f)) Component->SetIntensity(MoonIntensity);
			if (Component->CastShadows != bMoonShadows) Component->SetCastShadows(bMoonShadows);
		}
	}
	if (SkyLight.IsValid() && SkyLight->GetLightComponent())
	{
		USkyLightComponent* Component = SkyLight->GetLightComponent();
		if (bForce || !FMath::IsNearlyEqual(Component->Intensity, SkyLightIntensity, 0.005f)) Component->SetIntensity(SkyLightIntensity);
	}
	if (Fog.IsValid() && Fog->GetComponent())
	{
		UExponentialHeightFogComponent* Component = Fog->GetComponent();
		Component->SetFogDensity(FogDensity);
		Component->SetVolumetricFogScatteringDistribution(Scattering);
		const FLinearColor NightInscattering = Baseline.FogInscattering * NightFogTint;
		Component->SetFogInscatteringColor(FMath::Lerp(Baseline.FogInscattering, NightInscattering, NightAlpha));
		const float SunFactor = DaySunIntensity > KINDA_SMALL_NUMBER ? SunIntensity / DaySunIntensity : 0.0f;
		Component->SetDirectionalInscatteringColor(Baseline.FogDirectional * FMath::Clamp(SunFactor, 0.0f, 1.0f));
	}
	for (int32 Index = 0; Index < LocalFog.Num(); ++Index)
	{
		ULocalFogVolumeComponent* Component = LocalFog[Index].IsValid() ? LocalFog[Index]->GetComponent() : nullptr;
		if (!Component || !Baseline.LocalRadial.IsValidIndex(Index)) continue;
		Component->SetRadialFogExtinction(Baseline.LocalRadial[Index] * LocalFogScale);
		Component->SetHeightFogExtinction(Baseline.LocalHeight[Index] * LocalFogScale);
	}
	if (PostProcess.IsValid())
	{
		PostProcess->Settings.bOverride_AutoExposureBias = true;
		PostProcess->Settings.AutoExposureBias = ExposureBias;
		FPostProcessSettings& Grade = PostProcess->Settings;
		Grade.bOverride_ColorSaturation = Grade.bOverride_ColorContrast = Grade.bOverride_ColorGain = true;
		Grade.bOverride_SceneFringeIntensity = Grade.bOverride_FilmGrainIntensity = Grade.bOverride_VignetteIntensity = true;
		Grade.bOverride_BloomIntensity = Grade.bOverride_BloomThreshold = true;
		Grade.BloomIntensity = .49f+.12f*Storm;
		Grade.BloomThreshold = .84f;
		Grade.SceneFringeIntensity = 0;
		Grade.FilmGrainIntensity = .025f;
		Grade.VignetteIntensity = .31f;
		Grade.ColorSaturation = FVector4(.97f,.99f,1.f,.98f - .13f*Storm);
		Grade.ColorContrast = FVector4(1.f,1.f,1.f,1.01f);
		Grade.ColorGain = FVector4(.955f-.12f*Storm,1.f,1.08f+.04f*Storm,1.f);
		Grade.bOverride_ColorSaturationHighlights = Grade.bOverride_ColorGainShadows = true;
		Grade.ColorSaturationHighlights = FVector4(1,1,1,.86f);
		Grade.ColorGainShadows = FVector4(.78f,1.06f,1.20f,1.f);
	}
	if (Weather)
	{
		UKismetMaterialLibrary::SetScalarParameterValue(this, Weather, NightParameter, NightAlpha);
	}
	bApplied = true;
}

void AOutlandsSkyDirector::UpdateStationMotion(float Storm)
{
	// Absolute transforms keep the ring aligned to its housing. The camera, pause
	// and weather use the same simulation clock as the machines.
	for (const FStationMotion& Unit : StationMotion)
	{
		AActor* Actor = Unit.Actor.Get();
		if (!Actor) continue;
		const FQuat Base = Unit.Rest.GetRotation();
		if (Unit.Part==EStationPart::Rotor)
		{
			Actor->SetActorRotation(Base*FQuat(FVector::ForwardVector,Clock*.070));
			continue;
		}
		const FVector Anchor = Unit.Rest.GetLocation();
		if (Unit.Part==EStationPart::ValleyLine || Unit.Part==EStationPart::RidgeLine)
		{
			// The two double-ended carriages slow to a stop under the shelters,
			// dwell for four seconds and reverse along the local track axis.
			const bool bValley=Unit.Part==EStationPart::ValleyLine;
			const double HalfDistance=bValley ? 24000. : 12000.;
			const double Leg=bValley ? 38. : 26.;
			const double T=FMath::Fmod(double(Clock)+(bValley ? 7. : 22.),2.*Leg);
			const double Stop=FMath::Min(T,2.*Leg-T);
			const double Along=HalfDistance*(2.*FMath::SmoothStep(2.,Leg-2.,Stop)-1.);
			Actor->SetActorLocation(Anchor+Base.RotateVector(FVector(Along,0,0)));
			continue;
		}
		const double Phase = Clock*.41 + Anchor.Y*.001;
		const double Travel = FMath::Sin(Phase);
		const FVector Path(86*FMath::Sin(2*Phase),442*Travel,36*FMath::Cos(2*Phase)+7*FMath::Sin(2.5*Clock)-Storm*42);
		const FRotator Bank(3*FMath::Sin(2*Phase),18*Travel,-5*Travel+Storm*1.5*FMath::Sin(3.7*Clock));
		Actor->SetActorLocationAndRotation(Anchor+Base.RotateVector(Path),Base*Bank.Quaternion());
	}
}

void AOutlandsSkyDirector::ApplyPerFrame(float DeltaSeconds, bool bSlowTick)
{
	const float Storm = GetMode() ? URylraFieldComponent::Weather(Hours,GetMode()->GetDayNumber()) : 0.f;
	UpdateStationMotion(Storm);
	const float WindScale = FMath::Max(0.0f, CVarOutlandsWindScale.GetValueOnGameThread());
	GustStrength = FMath::Clamp((.34f*Storm + BaseWindStrength + GustAmplitude * FMath::PerlinNoise1D(Clock * GustFrequency)) * WindScale, 0.0f, 1.0f);
	// Cloud_GlobalCoverage is a bias on the engine material (m_SimpleVolumetricCloud default -0.2; 0 is already a heavy
	// overcast), so the drift is applied around the captured value and clamped as a bias, never to [0, 1].
	const float CoverageOverride = CVarOutlandsCloudCoverage.GetValueOnGameThread();
	const float CoverageBase = CoverageOverride > -0.999f ? CoverageOverride : BaseCloudCoverage;
	CloudCoverage = FMath::Clamp(CoverageBase + Storm*.32f + CloudCoverageDrift * FMath::PerlinNoise1D(Clock * 0.011f + 7.3f), -1.0f, 1.0f);
	const bool bHolding = GetMode() ? GetMode()->IsExtractionHolding() : false;
	if (NightLights)
	{
		NightLights->Update(NightAlpha, Clock, CVarOutlandsNightLightScale.GetValueOnGameThread(), bHolding);
	}
	if (!bSlowTick) return;
	if (Weather)
	{
		UKismetMaterialLibrary::SetScalarParameterValue(this, Weather, WindParameter, GustStrength);
		UKismetMaterialLibrary::SetScalarParameterValue(this, Weather, CoverageParameter, CloudCoverage);
		UKismetMaterialLibrary::SetScalarParameterValue(this,Weather,TEXT("Squall"),Storm);
		SurfaceWetness = FMath::FInterpConstantTo(SurfaceWetness,Storm,.1f,Storm>SurfaceWetness ? .25f : .012f);
		UKismetMaterialLibrary::SetScalarParameterValue(this,Weather,TEXT("SurfaceWetness"),SurfaceWetness);
	}
	if (Wind.IsValid() && Wind->GetComponent())
	{
		Wind->GetComponent()->SetStrength(FMath::Lerp(0.2f, 1.1f, GustStrength));
	}
	if (CloudMaterial && Baseline.bCloudParameter)
	{
		CloudMaterial->SetScalarParameterValue(CloudMaterialCoverage, CloudCoverage);
	}
	if (CloudMaterial)
	{
		const float Density = CVarOutlandsCloudDensity.GetValueOnGameThread();
		if (Density >= 0.0f && !FMath::IsNearlyEqual(Density, AppliedCloudDensity, 0.001f))
		{
			CloudMaterial->SetScalarParameterValue(CloudMaterialDensity, Density);
			AppliedCloudDensity = Density;
		}
	}
	// Night fallback (WS7 perf pass): fewer cloud samples once the sky is dark; the CVar still scales everything.
	ApplyCloudQuality(FMath::Max(0.0f, CVarOutlandsCloudQuality.GetValueOnGameThread()) * FMath::Lerp(1.0f, FMath::Clamp(NightCloudQualityScale, 0.05f, 1.0f), NightAlpha));
}

void AOutlandsSkyDirector::ApplyCloudQuality(float Quality)
{
	if (FMath::IsNearlyEqual(Quality, AppliedCloudQuality, 0.001f) || !Clouds.IsValid()) return;
	UVolumetricCloudComponent* Component = Clouds->FindComponentByClass<UVolumetricCloudComponent>();
	if (!Component) return;
	AppliedCloudQuality = Quality;
	Component->SetVisibility(Quality > 0.0f);
	Component->SetViewSampleCountScale(Baseline.CloudViewSampleScale * FMath::Max(Quality, 0.05f));
	Component->SetShadowViewSampleCountScale(Baseline.CloudShadowSampleScale * FMath::Max(Quality, 0.05f));
}

void AOutlandsSkyDirector::RestoreBaseline()
{
	if (!Baseline.bCaptured) return;
	if (Sun.IsValid())
	{
		Sun->SetActorRotation(Baseline.SunRotation);
		AppliedSunPitch = Baseline.SunRotation.Pitch;
		AppliedSunYaw = Baseline.SunRotation.Yaw;
		if (UDirectionalLightComponent* Component = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			Component->SetIntensity(Baseline.SunIntensity);
			Component->SetUseTemperature(Baseline.bSunUseTemperature);
			Component->SetTemperature(Baseline.SunTemperature);
			Component->SetCastShadows(Baseline.bSunCastShadows);
			if (Component->bCastCloudShadows != Baseline.bSunCloudShadows) { Component->bCastCloudShadows = Baseline.bSunCloudShadows; Component->MarkRenderStateDirty(); }
		}
	}
	if (IsValid(Moon))
	{
		if (UDirectionalLightComponent* Component = Cast<UDirectionalLightComponent>(Moon->GetLightComponent()))
		{
			Component->SetIntensity(0.0f);
			Component->SetCastShadows(false);
		}
	}
	if (SkyLight.IsValid() && SkyLight->GetLightComponent())
	{
		SkyLight->GetLightComponent()->SetIntensity(Baseline.SkyLightIntensity);
	}
	if (Fog.IsValid() && Fog->GetComponent())
	{
		UExponentialHeightFogComponent* Component = Fog->GetComponent();
		Component->SetFogDensity(Baseline.FogDensity);
		Component->SetVolumetricFogScatteringDistribution(Baseline.FogScattering);
		Component->SetFogInscatteringColor(Baseline.FogInscattering);
		Component->SetDirectionalInscatteringColor(Baseline.FogDirectional);
	}
	for (int32 Index = 0; Index < LocalFog.Num(); ++Index)
	{
		ULocalFogVolumeComponent* Component = LocalFog[Index].IsValid() ? LocalFog[Index]->GetComponent() : nullptr;
		if (!Component || !Baseline.LocalRadial.IsValidIndex(Index)) continue;
		Component->SetRadialFogExtinction(Baseline.LocalRadial[Index]);
		Component->SetHeightFogExtinction(Baseline.LocalHeight[Index]);
	}
	if (PostProcess.IsValid())
	{
		PostProcess->Settings.bOverride_AutoExposureBias = Baseline.bExposureOverride;
		PostProcess->Settings.AutoExposureBias = Baseline.ExposureBias;
	}
	if (Weather)
	{
		UKismetMaterialLibrary::SetScalarParameterValue(this, Weather, NightParameter, 0.0f);
		UKismetMaterialLibrary::SetScalarParameterValue(this, Weather, WindParameter, BaseWindStrength);
		UKismetMaterialLibrary::SetScalarParameterValue(this, Weather, CoverageParameter, Baseline.CloudCoverage);
	}
	if (CloudMaterial && Baseline.bCloudParameter)
	{
		CloudMaterial->SetScalarParameterValue(CloudMaterialCoverage, Baseline.CloudCoverage);
	}
	ApplyCloudQuality(1.0f);
	if (NightLights)
	{
		NightLights->RestoreBaseline();
	}
	SunIntensity = Baseline.SunIntensity;
	SunPitch = Baseline.SunRotation.Pitch;
	SunYaw = Baseline.SunRotation.Yaw;
	MoonIntensity = 0.0f;
	bMoonShadows = false;
	bSunShadows = Baseline.bSunCastShadows;
	SkyLightIntensity = Baseline.SkyLightIntensity;
	FogDensity = Baseline.FogDensity;
	LocalFogScale = 1.0f;
	ExposureBias = Baseline.ExposureBias;
	GustStrength = BaseWindStrength;
	CloudCoverage = Baseline.CloudCoverage;
	bApplied = false;
	bPendingApply = true;
}

int32 AOutlandsSkyDirector::GetNightLightCount() const
{
	return NightLights ? NightLights->GetCount() : 0;
}

float AOutlandsSkyDirector::GetNightLightIntensity(int32 Index) const
{
	return NightLights ? NightLights->GetIntensity(Index) : 0.0f;
}

FName AOutlandsSkyDirector::GetNightLightKind(int32 Index) const
{
	return NightLights ? NightLights->GetKindName(Index) : NAME_None;
}

float AOutlandsSkyDirector::GetExtractionPulse() const
{
	return NightLights ? NightLights->GetExtractionPulse() : 0.0f;
}

bool AOutlandsSkyDirector::HasSun() const { return Sun.IsValid(); }
bool AOutlandsSkyDirector::HasMoon() const { return IsValid(Moon); }
bool AOutlandsSkyDirector::HasSkyLight() const { return SkyLight.IsValid(); }
bool AOutlandsSkyDirector::HasFog() const { return Fog.IsValid(); }
bool AOutlandsSkyDirector::HasPostProcess() const { return PostProcess.IsValid(); }
bool AOutlandsSkyDirector::HasClouds() const { return Clouds.IsValid(); }
bool AOutlandsSkyDirector::HasWind() const { return Wind.IsValid(); }
bool AOutlandsSkyDirector::HasWeatherCollection() const { return Weather != nullptr; }

int32 AOutlandsSkyDirector::GetLocalFogVolumeCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<ALocalFogVolume>& Volume : LocalFog)
	{
		if (Volume.IsValid()) ++Count;
	}
	return Count;
}
