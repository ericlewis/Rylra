#include "Outlands/OutlandsSoundscapeComponent.h"

#include "Character/SaltHealthComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsCoast.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Outlands/OutlandsMusicDirector.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSkyDirector.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsSoundscapeComponent)

static TAutoConsoleVariable<int32> CVarOutlandsAudioBeds(
	TEXT("Outlands.Audio.Beds"), 1,
	TEXT("1 builds the ambience beds and positional world sources at world-ready; 0 leaves only cues and music."));
static TAutoConsoleVariable<float> CVarOutlandsAudioMaster(
	TEXT("Outlands.Audio.Master"), 1.0f,
	TEXT("Multiplier on every soundscape bed and positional source (not cues or music)."));
static TAutoConsoleVariable<float> CVarOutlandsAudioCues(
	TEXT("Outlands.Audio.Cues"), 1.0f,
	TEXT("Multiplier on every one-shot cue played by the soundscape."));
static TAutoConsoleVariable<int32> CVarOutlandsHarvestCues(
	TEXT("Outlands.Audio.HarvestCues"), 1,
	TEXT("1 (default) lets the soundscape play its randomized swing/impact variants; 0 mutes them and the feedback component's local pitch-varied layer carries the harvest verb instead (never both)."));
static TAutoConsoleVariable<int32> CVarOutlandsAudioDebug(
	TEXT("Outlands.Audio.Debug"), 0,
	TEXT("1 logs every cue the soundscape plays."));

namespace OutlandsAudio
{
	constexpr const TCHAR* WindMeta = TEXT("/Game/Audio/MetaSounds/sfx_Amb_Wind_lp_meta.sfx_Amb_Wind_lp_meta");
	constexpr const TCHAR* ProgressMeta = TEXT("/Game/Audio/MetaSounds/sfx_CapturePoint_Progress_meta.sfx_CapturePoint_Progress_meta");
	constexpr const TCHAR* RoomTone01 = TEXT("/Game/Audio/Sounds/Ambience/Salt_RoomTone_01.Salt_RoomTone_01");
	constexpr const TCHAR* RoomTone02 = TEXT("/Game/Audio/Sounds/Ambience/Salt_RoomTone_02.Salt_RoomTone_02");
	constexpr const TCHAR* RoomTone03 = TEXT("/Game/Audio/Sounds/Ambience/Salt_RoomTone_03.Salt_RoomTone_03");
	constexpr const TCHAR* RadioStems[3] = {
		TEXT("/Game/Audio/Sounds/Music/mx_menu_short-pad_01.mx_menu_short-pad_01"),
		TEXT("/Game/Audio/Sounds/Music/mx_menu_wet-lead-a_01.mx_menu_wet-lead-a_01"),
		TEXT("/Game/Audio/Sounds/Music/mx_menu_plips_01.mx_menu_plips_01") };
	const FName BedWind(TEXT("Wind"));
	const FName BedSurf(TEXT("Surf"));
	const FName BedForest(TEXT("ForestHush"));
	const FName SourceBeacon(TEXT("Beacon"));
	const FName SourceGenerator(TEXT("Generator"));
	const FName ParamWind(TEXT("Wind"));
	const FName ParamPawnSpeed(TEXT("PawnSpeed"));
	const FName ParamCutoff(TEXT("Cutoff Frequency"));
	const FName ParamProgress(TEXT("Progress"));
	const FName TriggerCaptured(TEXT("Captured"));
	const FName TriggerStop(TEXT("Stop"));
	const FName StingerPositive(TEXT("OnStingerPositive"));
	constexpr float MinVolume = 0.01f;
	constexpr float OpenRadioLowPass = 12000.0f;
	constexpr double SameSampleWindow = 0.08;

	FName RadioName(int32 DealerIndex) { return FName(*FString::Printf(TEXT("Radio_%d"), DealerIndex)); }
}

UOutlandsSoundscapeComponent::UOutlandsSoundscapeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickInterval = 0.1f;
}

// ---------------------------------------------------------------------------------------------
// Lifetime

void UOutlandsSoundscapeComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!CastChecked<APlayerController>(GetOwner())->IsLocalController())
	{
		SetComponentTickEnabled(false);
		return;
	}
	CueTable = NewObject<UOutlandsCueTable>(this, NAME_None, RF_Transient);
	CueTable->Build();
	MusicDirector = NewObject<UOutlandsMusicDirector>(this, NAME_None, RF_Transient);
	MusicDirector->Initialize(this);
	NoiseSeed = FMath::FRandRange(0.0f, 1000.0f);
	SwellPeriod = FMath::FRandRange(8.5f, 11.5f);
	BindBus();
}

void UOutlandsSoundscapeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindBus();
	if (GetWorld()) GetWorld()->GetTimerManager().ClearAllTimersForObject(this);
	TearDown();
	if (MusicDirector) MusicDirector->Shutdown();
	Super::EndPlay(EndPlayReason);
}

AOutlandsPlayerController* UOutlandsSoundscapeComponent::GetController() const
{
	return Cast<AOutlandsPlayerController>(GetOwner());
}

AOutlandsGameMode* UOutlandsSoundscapeComponent::GetMode() const
{
	return Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
}

APawn* UOutlandsSoundscapeComponent::GetPawn() const
{
	const AOutlandsPlayerController* Controller = GetController();
	return Controller ? Controller->GetPawn() : nullptr;
}

bool UOutlandsSoundscapeComponent::IsAudioEnabled() const
{
	return GEngine && GEngine->UseSound() && GetWorld() && GetWorld()->GetAudioDeviceRaw() != nullptr;
}

void UOutlandsSoundscapeComponent::BindBus()
{
	UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	if (!Bus) return;
	HarvestImpactHandle = Bus->OnHarvestImpact.AddUObject(this, &ThisClass::HandleHarvestImpact);
	WrongToolHandle = Bus->OnHarvestWrongTool.AddUObject(this, &ThisClass::HandleHarvestWrongTool);
	SwingHandle = Bus->OnSwingStarted.AddUObject(this, &ThisClass::HandleSwingStarted);
	DepletingHandle = Bus->OnNodeDepleting.AddUObject(this, &ThisClass::HandleNodeDepleting);
	ToolHandle = Bus->OnToolChanged.AddUObject(this, &ThisClass::HandleToolChanged);
	TradeHandle = Bus->OnTradeCommitted.AddUObject(this, &ThisClass::HandleTradeCommitted);
	TradeRejectedHandle = Bus->OnTradeRejected.AddUObject(this, &ThisClass::HandleTradeRejected);
	CacheHandle = Bus->OnCacheLooted.AddUObject(this, &ThisClass::HandleCacheLooted);
	MarketHandle = Bus->OnMarketShift.AddUObject(this, &ThisClass::HandleMarketShift);
	ExtractStartHandle = Bus->OnExtractionStarted.AddUObject(this, &ThisClass::HandleExtractionStarted);
	ExtractCancelHandle = Bus->OnExtractionCancelled.AddUObject(this, &ThisClass::HandleExtractionCancelled);
	RunEndedHandle = Bus->OnRunEnded.AddUObject(this, &ThisClass::HandleRunEnded);
	PlacedHandle = Bus->OnPiecePlaced.AddUObject(this, &ThisClass::HandlePiecePlaced);
	RejectedHandle = Bus->OnPlacementRejected.AddUObject(this, &ThisClass::HandlePlacementRejected);
	DismantledHandle = Bus->OnPieceDismantled.AddUObject(this, &ThisClass::HandlePieceDismantled);
	DoorHandle = Bus->OnDoorToggled.AddUObject(this, &ThisClass::HandleDoorToggled);
	PartHandle = Bus->OnWeaponPartChanged.AddUObject(this, &ThisClass::HandleWeaponPartChanged);
	ConsumedHandle = Bus->OnDrugConsumed.AddUObject(this, &ThisClass::HandleDrugConsumed);
	WoreOffHandle = Bus->OnDrugWoreOff.AddUObject(this, &ThisClass::HandleDrugWoreOff);
	RecoveryHandle = Bus->OnRecoveryFinished.AddUObject(this, &ThisClass::HandleRecoveryFinished);
	ResourceHandle = Bus->OnResourceChanged.AddUObject(this, &ThisClass::HandleResourceChanged);
	NoticeHandle = Bus->OnNoticeShown.AddUObject(this, &ThisClass::HandleNoticeShown);
	ThreatHandle = Bus->OnThreatChanged.AddUObject(this, &ThisClass::HandleThreatChanged);
	RaiderHandle = Bus->OnRaiderKilled.AddUObject(this, &ThisClass::HandleRaiderKilled);
	DamagedHandle = Bus->OnPlayerDamaged.AddUObject(this, &ThisClass::HandlePlayerDamaged);
	SaveHandle = Bus->OnSaveCompleted.AddUObject(this, &ThisClass::HandleSaveCompleted);
}

void UOutlandsSoundscapeComponent::UnbindBus()
{
	UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	if (!Bus) return;
	Bus->OnHarvestImpact.Remove(HarvestImpactHandle);
	Bus->OnHarvestWrongTool.Remove(WrongToolHandle);
	Bus->OnSwingStarted.Remove(SwingHandle);
	Bus->OnNodeDepleting.Remove(DepletingHandle);
	Bus->OnToolChanged.Remove(ToolHandle);
	Bus->OnTradeCommitted.Remove(TradeHandle);
	Bus->OnTradeRejected.Remove(TradeRejectedHandle);
	Bus->OnCacheLooted.Remove(CacheHandle);
	Bus->OnMarketShift.Remove(MarketHandle);
	Bus->OnExtractionStarted.Remove(ExtractStartHandle);
	Bus->OnExtractionCancelled.Remove(ExtractCancelHandle);
	Bus->OnRunEnded.Remove(RunEndedHandle);
	Bus->OnPiecePlaced.Remove(PlacedHandle);
	Bus->OnPlacementRejected.Remove(RejectedHandle);
	Bus->OnPieceDismantled.Remove(DismantledHandle);
	Bus->OnDoorToggled.Remove(DoorHandle);
	Bus->OnWeaponPartChanged.Remove(PartHandle);
	Bus->OnDrugConsumed.Remove(ConsumedHandle);
	Bus->OnDrugWoreOff.Remove(WoreOffHandle);
	Bus->OnRecoveryFinished.Remove(RecoveryHandle);
	Bus->OnResourceChanged.Remove(ResourceHandle);
	Bus->OnNoticeShown.Remove(NoticeHandle);
	Bus->OnThreatChanged.Remove(ThreatHandle);
	Bus->OnRaiderKilled.Remove(RaiderHandle);
	Bus->OnPlayerDamaged.Remove(DamagedHandle);
	Bus->OnSaveCompleted.Remove(SaveHandle);
}

// ---------------------------------------------------------------------------------------------
// Building beds and world sources

USoundBase* UOutlandsSoundscapeComponent::LoadSound(const TCHAR* Path)
{
	USoundBase* Sound = LoadObject<USoundBase>(nullptr, Path);
	if (Sound) LoadedSounds.AddUnique(Sound);
	else UE_LOG(LogTemp, Warning, TEXT("[Outlands audio] Missing sound %s"), Path);
	return Sound;
}

USoundAttenuation* UOutlandsSoundscapeComponent::MakeAttenuation(float Falloff, float Inner, float LPFMin, float LPFMax, float LPFAtMax)
{
	USoundAttenuation* Asset = NewObject<USoundAttenuation>(this, NAME_None, RF_Transient);
	FSoundAttenuationSettings& Settings = Asset->Attenuation;
	Settings.bAttenuate = true;
	Settings.bSpatialize = true;
	Settings.AttenuationShape = EAttenuationShape::Sphere;
	Settings.AttenuationShapeExtents = FVector(Inner, 0.0f, 0.0f);
	Settings.FalloffDistance = Falloff;
	Settings.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	Settings.bAttenuateWithLPF = true;
	Settings.LPFRadiusMin = LPFMin;
	Settings.LPFRadiusMax = LPFMax;
	Settings.LPFFrequencyAtMin = 20000.0f;
	Settings.LPFFrequencyAtMax = LPFAtMax;
	Settings.StereoSpread = 450.0f;
	Settings.bEnableListenerFocus = false;
	Settings.bEnableOcclusion = false;
	Attenuations.Add(Asset);
	return Asset;
}

FOutlandsAudioSource* UOutlandsSoundscapeComponent::AddSource(TArray<FOutlandsAudioSource>& List, FName Name, USoundBase* Sound, float Volume, float Pitch, float LowPass, const FVector* Location, USoundAttenuation* Attenuation)
{
	if (!Sound) return nullptr;
	// Beds and positional sources are looping Salt waves/MetaSounds whose asset default (VirtualizationMode Disabled) makes the
	// mixer STOP them, not virtualize them, the moment they are inaudible: at the 0.01 fade-in floor, or once the listener
	// leaves a radio's range. Ambient loops are meant to play-when-silent; set it on the loaded object (runtime only).
	if (Sound->VirtualizationMode != EVirtualizationMode::PlayWhenSilent) Sound->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
	UAudioComponent* Component = nullptr;
	if (Location)
	{
		Component = UGameplayStatics::SpawnSoundAtLocation(this, Sound, *Location, FRotator::ZeroRotator, OutlandsAudio::MinVolume, Pitch, 0.0f, Attenuation, nullptr, false);
	}
	else
	{
		Component = UGameplayStatics::CreateSound2D(this, Sound, OutlandsAudio::MinVolume, Pitch, 0.0f, nullptr, false, false);
		if (Component)
		{
			Component->bEnableLowPassFilter = true;
			Component->LowPassFilterFrequency = LowPass;
			Component->Play();
		}
	}
	if (!Component) return nullptr;
	Component->SetLowPassFilterEnabled(true);
	Component->SetLowPassFilterFrequency(LowPass);
	FOutlandsAudioSource& Source = List.AddDefaulted_GetRef();
	Source.Name = Name;
	Source.Component = Component;
	Source.BaseVolume = Volume;
	Source.Volume = Volume;
	Source.BaseLowPass = LowPass;
	Source.LowPass = LowPass;
	Source.LowPassTarget = LowPass;
	Source.Location = Location ? *Location : FVector::ZeroVector;
	if (Attenuation)
	{
		Source.FalloffDistance = Attenuation->Attenuation.FalloffDistance;
		Source.InnerRadius = static_cast<float>(Attenuation->Attenuation.AttenuationShapeExtents.X);
	}
	Source.StartedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	return &Source;
}

void UOutlandsSoundscapeComponent::BuildAll()
{
	bBuilt = true;
	ActivatedAt = GetWorld()->GetTimeSeconds();
	USoundBase* Wind = LoadSound(OutlandsAudio::WindMeta);

	// Beds: wind (2D), surf (the same procedural wind at the nearest shore point, shaped by a swell
	// envelope and low-passed), forest hush (room tone, volume by timber density).
	if (FOutlandsAudioSource* Bed = AddSource(Beds, OutlandsAudio::BedWind, Wind, WindBedVolume, 1.0f, 12000.0f, nullptr, nullptr))
	{
		Bed->Component->SetFloatParameter(OutlandsAudio::ParamWind, WindExposure);
		Bed->Component->SetFloatParameter(OutlandsAudio::ParamPawnSpeed, 0.0f);
	}
	SurfLocation = OutlandsCoast::NearestBank(GetWorld(), GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector);
	if (FOutlandsAudioSource* Bed = AddSource(Beds, OutlandsAudio::BedSurf, Wind, SurfBedVolume, 0.9f, 12000.0f, &SurfLocation,
		MakeAttenuation(9000.0f, 1500.0f, 2500.0f, 9000.0f, 1800.0f)))
	{
		Bed->Component->SetFloatParameter(OutlandsAudio::ParamWind, 0.4f);
		Bed->Component->SetFloatParameter(OutlandsAudio::ParamPawnSpeed, 0.0f);
		Bed->Component->SetFloatParameter(OutlandsAudio::ParamCutoff, 2400.0f);
	}
	if (FOutlandsAudioSource* Bed = AddSource(Beds, OutlandsAudio::BedForest, LoadSound(OutlandsAudio::RoomTone02), ForestHushVolume, 0.9f, 1200.0f, nullptr, nullptr))
	{
		Bed->Volume = OutlandsAudio::MinVolume;
	}

	// Positional sources: a different tinny menu stem per dealer stall, a low transformer hum at the
	// extraction beacon and a generator drone beside the yard stall.
	TArray<AOutlandsTraderSite*> Traders;
	for (TActorIterator<AOutlandsTraderSite> It(GetWorld()); It; ++It) Traders.Add(*It);
	Traders.Sort([](const AOutlandsTraderSite& A, const AOutlandsTraderSite& B) { return A.DealerIndex < B.DealerIndex; });
	DealerLeftAt.Init(-1000.0, 3);
	DealerNear.Init(false, 3);
	for (AOutlandsTraderSite* Trader : Traders)
	{
		const int32 Index = FMath::Clamp(Trader->DealerIndex, 0, 2);
		const FVector Location = Trader->GetActorLocation() + FVector(0.0f, 0.0f, 140.0f);
		if (FOutlandsAudioSource* Source = AddSource(WorldSources, OutlandsAudio::RadioName(Index), LoadSound(OutlandsAudio::RadioStems[Index]), RadioVolume, 1.0f, RadioLowPass, &Location,
			MakeAttenuation(2200.0f, 250.0f, 400.0f, 2200.0f, 2500.0f)))
		{
			Source->DealerIndex = Index;
		}
		if (Index == 0)
		{
			const FVector GeneratorLocation = Trader->GetActorLocation() + FVector(330.0f, -240.0f, 40.0f);
			AddSource(WorldSources, OutlandsAudio::SourceGenerator, LoadSound(OutlandsAudio::RoomTone01), GeneratorVolume, 0.4f, 500.0f, &GeneratorLocation,
				MakeAttenuation(1800.0f, 150.0f, 300.0f, 1800.0f, 900.0f));
		}
	}
	if (TActorIterator<AOutlandsExtractionSite> It(GetWorld()); It)
	{
		const FVector Location = It->GetActorLocation() + FVector(0.0f, 0.0f, 80.0f);
		AddSource(WorldSources, OutlandsAudio::SourceBeacon, LoadSound(OutlandsAudio::RoomTone03), BeaconVolume, 0.5f, 900.0f, &Location,
			MakeAttenuation(2600.0f, 200.0f, 400.0f, 2600.0f, 1200.0f));
	}
	ExtractionToneSound = LoadSound(OutlandsAudio::ProgressMeta);
	UE_LOG(LogTemp, Display, TEXT("[Outlands audio] Soundscape built: %d beds, %d world sources, %d timber nodes, gust from %s"),
		Beds.Num(), WorldSources.Num(), TimberNodes.Num(), *GustSource.ToString());
}

void UOutlandsSoundscapeComponent::TearDown()
{
	auto StopAll = [](TArray<FOutlandsAudioSource>& List)
	{
		for (FOutlandsAudioSource& Source : List)
		{
			if (IsValid(Source.Component))
			{
				Source.Component->Stop();
				Source.Component->DestroyComponent();
			}
			Source.Component = nullptr;
		}
		List.Reset();
	};
	StopAll(Beds);
	StopAll(WorldSources);
	if (IsValid(ExtractionTone))
	{
		ExtractionTone->Stop();
		ExtractionTone->DestroyComponent();
	}
	ExtractionTone = nullptr;
	bBuilt = false;
}

FOutlandsAudioSource* UOutlandsSoundscapeComponent::FindSource(FName Name)
{
	for (FOutlandsAudioSource& Source : Beds) if (Source.Name == Name) return &Source;
	for (FOutlandsAudioSource& Source : WorldSources) if (Source.Name == Name) return &Source;
	return nullptr;
}

const FOutlandsAudioSource* UOutlandsSoundscapeComponent::FindSource(FName Name) const
{
	for (const FOutlandsAudioSource& Source : Beds) if (Source.Name == Name) return &Source;
	for (const FOutlandsAudioSource& Source : WorldSources) if (Source.Name == Name) return &Source;
	return nullptr;
}

// ---------------------------------------------------------------------------------------------
// Tick

void UOutlandsSoundscapeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AOutlandsPlayerController* Controller = GetController();
	UWorld* World = GetWorld();
	if (!Controller || !World || !Controller->Survival || !Controller->Survival->IsWorldReady() || !GetPawn()) return;
	const double Now = World->GetTimeSeconds();
	const float Dt = FMath::Clamp(DeltaTime, 0.001f, 0.5f);
	if (StartedTickingAt < 0.0)
	{
		StartedTickingAt = Now;
		for (TActorIterator<AOutlandsResourceSite> It(World); It; ++It)
		{
			if (It->ResourceType == TEXT("Timber") && !It->GetRequiredTool().IsNone())
				TimberNodes.Add(It->HarvestCollider ? It->HarvestCollider->GetComponentLocation() : It->GetActorLocation());
		}
		if (MusicDirector)
		{
			if (const AOutlandsGameMode* Mode = GetMode()) MusicDirector->SetHeatLevel(Mode->GetHeat());
		}
	}
	UpdateEnvironment(Dt, Now);
	UpdatePanels(Dt);
	const bool bAudio = IsAudioEnabled();
	if (!bBuilt && bAudio && CVarOutlandsAudioBeds.GetValueOnGameThread() != 0) BuildAll();
	if (bBuilt)
	{
		UpdateBeds(Dt, Now);
		UpdateWorldSources(Dt, Now);
		UpdateDealerPresence(Now);
	}
	UpdateRunClock(Now);
	UpdateExtractionTone();
	// The director keeps computing the intensity target without an audio device so headless asserts hold.
	if (MusicDirector) MusicDirector->Tick(Dt, Controller->IsAnyPanelOpen());
}

void UOutlandsSoundscapeComponent::ResolveGustAccessor()
{
	bGustResolved = true;
	GustFunction = nullptr;
	GustProperty = nullptr;
	GustSource = TEXT("Noise");
	const AOutlandsGameMode* Mode = GetMode();
	AActor* Sky = Mode ? Mode->GetSkyDirector() : nullptr;
	GustActor = Sky;
	if (!Sky) return;
	for (const TCHAR* Name : { TEXT("GetGust"), TEXT("GetGustStrength"), TEXT("GetWindGust"), TEXT("GetGustAlpha"), TEXT("GetWindStrength") })
	{
		UFunction* Function = Sky->FindFunction(FName(Name));
		if (!Function || Function->NumParms != 1) continue;
		const FProperty* Return = Function->GetReturnProperty();
		if (Return && (CastField<FFloatProperty>(Return) || CastField<FDoubleProperty>(Return)))
		{
			GustFunction = Function;
			GustSource = TEXT("SkyDirector");
			return;
		}
	}
	for (const TCHAR* Name : { TEXT("Gust"), TEXT("GustStrength"), TEXT("WindGust"), TEXT("GustAlpha") })
	{
		FProperty* Property = Sky->GetClass()->FindPropertyByName(FName(Name));
		if (Property && (CastField<FFloatProperty>(Property) || CastField<FDoubleProperty>(Property)))
		{
			GustProperty = Property;
			GustSource = TEXT("SkyDirector");
			return;
		}
	}
}

float UOutlandsSoundscapeComponent::ReadGust(double Now)
{
	if (!bGustResolved || (GustSource != TEXT("SkyDirector") && FMath::Fmod(static_cast<float>(Now - StartedTickingAt), 15.0f) < 0.11f))
	{
		ResolveGustAccessor();
	}
	if (GustActor.IsValid())
	{
		if (GustFunction)
		{
			uint8* Parms = static_cast<uint8*>(FMemory_Alloca(FMath::Max<int32>(GustFunction->ParmsSize, 16)));
			FMemory::Memzero(Parms, FMath::Max<int32>(GustFunction->ParmsSize, 16));
			GustActor->ProcessEvent(GustFunction, Parms);
			const FProperty* Return = GustFunction->GetReturnProperty();
			if (const FFloatProperty* Float = CastField<FFloatProperty>(Return)) return FMath::Clamp(Float->GetPropertyValue_InContainer(Parms), 0.0f, 1.0f);
			if (const FDoubleProperty* Double = CastField<FDoubleProperty>(Return)) return FMath::Clamp(static_cast<float>(Double->GetPropertyValue_InContainer(Parms)), 0.0f, 1.0f);
		}
		if (GustProperty)
		{
			if (const FFloatProperty* Float = CastField<FFloatProperty>(GustProperty)) return FMath::Clamp(Float->GetPropertyValue_InContainer(GustActor.Get()), 0.0f, 1.0f);
			if (const FDoubleProperty* Double = CastField<FDoubleProperty>(GustProperty)) return FMath::Clamp(static_cast<float>(Double->GetPropertyValue_InContainer(GustActor.Get())), 0.0f, 1.0f);
		}
	}
	// Slow noise: a gust every half minute or so with a faster flutter on top.
	const float T = static_cast<float>(Now) + NoiseSeed;
	return FMath::Clamp(0.5f + 0.55f * FMath::PerlinNoise1D(T * 0.05f) + 0.25f * FMath::PerlinNoise1D(T * 0.23f + 37.0f), 0.0f, 1.0f);
}

void UOutlandsSoundscapeComponent::UpdateEnvironment(float DeltaTime, double Now)
{
	const APawn* Pawn = GetPawn();
	const FVector PawnLocation = Pawn->GetActorLocation();
	// Shoreline and surf position.
	SurfLocation = OutlandsCoast::NearestBank(GetWorld(), PawnLocation);
	const float Distance2D = static_cast<float>(FVector::Dist2D(PawnLocation, SurfLocation));
	ShorelineDistance = OutlandsCoast::IsWater(GetWorld(), PawnLocation) ? -Distance2D : Distance2D;
	// Forest density: timber nodes within ForestRadius, recounted twice a second.
	if (Now >= NextForestCountAt)
	{
		NextForestCountAt = Now + 0.5;
		int32 Count = 0;
		const float RadiusSquared = FMath::Square(ForestRadius);
		for (const FVector& Node : TimberNodes)
		{
			if (FVector::DistSquared2D(Node, PawnLocation) < RadiusSquared) ++Count;
		}
		NearbyTimber = Count;
		ForestTarget = FMath::Clamp(static_cast<float>(Count) / FMath::Max(1, ForestSaturation), 0.0f, 1.0f);
	}
	ForestFactor = FMath::FInterpTo(ForestFactor, ForestTarget, DeltaTime, 0.8f);
	// Gust, exposure and pawn speed for the wind MetaSound.
	Gust = ReadGust(Now);
	const float Height01 = FMath::Clamp((static_cast<float>(PawnLocation.Z) - OutlandsCoast::WaterLevel(GetWorld())) / 900.0f, 0.0f, 1.0f);
	WindExposure = FMath::Clamp(0.35f + 0.4f * Height01 - 0.5f * ForestFactor + 0.3f * (2.0f * Gust - 1.0f), 0.05f, 1.0f);
	PawnSpeed = FMath::Clamp(static_cast<float>(Pawn->GetVelocity().Size()) / 600.0f, 0.0f, 1.0f);
	// Surf swell: a slow asymmetric envelope (attack 1.4 s, exponential release) with a little noise.
	float Phase = static_cast<float>(Now - SwellStartedAt);
	if (Phase > SwellPeriod || SwellStartedAt <= 0.0)
	{
		SwellStartedAt = Now;
		SwellPeriod = FMath::FRandRange(8.5f, 11.5f);
		Phase = 0.0f;
	}
	const float Envelope = Phase < 1.4f
		? FMath::Lerp(0.25f, 0.95f, FMath::SmoothStep(0.0f, 1.0f, Phase / 1.4f))
		: 0.25f + 0.7f * FMath::Exp(-(Phase - 1.4f) / 2.6f);
	SurfSwell = FMath::Clamp(Envelope + 0.05f * FMath::PerlinNoise1D(static_cast<float>(Now) * 1.3f + NoiseSeed), 0.0f, 1.0f);
}

void UOutlandsSoundscapeComponent::UpdatePanels(float DeltaTime)
{
	const AOutlandsPlayerController* Controller = GetController();
	const bool bOpen = Controller && Controller->IsAnyPanelOpen();
	if (bOpen != bPanelWasOpen)
	{
		bPanelWasOpen = bOpen;
		PlayCue(bOpen ? EOutlandsCue::MenuOpen : EOutlandsCue::MenuClose, FVector::ZeroVector);
	}
	Duck = FMath::FInterpTo(Duck, bOpen ? MenuDuck : 1.0f, DeltaTime, 8.0f);
}

void UOutlandsSoundscapeComponent::ApplySource(FOutlandsAudioSource& Source, float DeltaTime, double Now)
{
	if (!IsValid(Source.Component)) return;
	const float Fade = BedFadeSeconds > 0.0f ? FMath::Clamp(static_cast<float>(Now - Source.StartedAt) / BedFadeSeconds, 0.0f, 1.0f) : 1.0f;
	const float Boost = Now < Source.BoostUntil ? Source.BoostVolume : 0.0f;
	const float Muted = Now < Source.MutedUntil ? 0.0f : 1.0f;
	const float Master = FMath::Max(0.0f, CVarOutlandsAudioMaster.GetValueOnGameThread());
	const float Target = FMath::Max(OutlandsAudio::MinVolume, (Source.Volume + Boost) * Fade * Duck * Muted * Master);
	const float Applied = Muted <= 0.0f ? Target : FMath::FInterpTo(Source.Applied, Target, DeltaTime, 6.0f);
	if (!FMath::IsNearlyEqual(Applied, Source.Applied, 0.002f))
	{
		Source.Applied = Applied;
		Source.Component->SetVolumeMultiplier(Applied);
	}
	const float LowPass = FMath::FInterpTo(Source.LowPass, Source.LowPassTarget, DeltaTime, 7.0f);
	if (!FMath::IsNearlyEqual(LowPass, Source.LowPass, 5.0f))
	{
		Source.LowPass = LowPass;
		Source.Component->SetLowPassFilterFrequency(LowPass);
	}
}

void UOutlandsSoundscapeComponent::UpdateBeds(float DeltaTime, double Now)
{
	for (FOutlandsAudioSource& Bed : Beds)
	{
		if (!IsValid(Bed.Component)) continue;
		if (Bed.Name == OutlandsAudio::BedWind)
		{
			Bed.Component->SetFloatParameter(OutlandsAudio::ParamWind, WindExposure);
			Bed.Component->SetFloatParameter(OutlandsAudio::ParamPawnSpeed, PawnSpeed);
			Bed.Volume = WindBedVolume;
			Bed.LowPassTarget = 12000.0f - 9800.0f * ForestFactor;
		}
		else if (Bed.Name == OutlandsAudio::BedSurf)
		{
			Bed.Component->SetWorldLocation(SurfLocation);
			Bed.Location = SurfLocation;
			Bed.Component->SetFloatParameter(OutlandsAudio::ParamWind, SurfSwell);
			Bed.Component->SetFloatParameter(OutlandsAudio::ParamCutoff, 1600.0f + 1600.0f * SurfSwell);
			Bed.Volume = SurfBedVolume * (1.0f - 0.35f * ForestFactor);
			Bed.LowPassTarget = 12000.0f - 8500.0f * ForestFactor;
		}
		else if (Bed.Name == OutlandsAudio::BedForest)
		{
			Bed.Volume = ForestHushVolume * ForestFactor;
		}
		ApplySource(Bed, DeltaTime, Now);
	}
}

void UOutlandsSoundscapeComponent::UpdateWorldSources(float DeltaTime, double Now)
{
	const AOutlandsPlayerController* Controller = GetController();
	const AOutlandsTraderSite* OpenTrader = Controller && Controller->IsMarketOpen() ? Cast<AOutlandsTraderSite>(Controller->GetNearbySite()) : nullptr;
	for (FOutlandsAudioSource& Source : WorldSources)
	{
		if (Source.DealerIndex != INDEX_NONE)
		{
			const bool bOpenHere = OpenTrader && OpenTrader->DealerIndex == Source.DealerIndex;
			// Walking up to the counter lifts the radio out of its tinny band; the forest muffles it again.
			Source.Volume = bOpenHere ? RadioOpenVolume : RadioVolume;
			const float Occlusion = 12000.0f - 8500.0f * ForestFactor;
			Source.LowPassTarget = FMath::Min(bOpenHere ? OutlandsAudio::OpenRadioLowPass : RadioLowPass, Occlusion);
		}
		ApplySource(Source, DeltaTime, Now);
		// Salt's stems and room tones do not virtualize: once the listener leaves a positional source's range the mixer
		// stops its component for good. Resume it when the player is back within range (plus a margin), at most every 2 s.
		if (IsValid(Source.Component) && !Source.Component->IsPlaying() && Now - Source.StartedAt > 1.0 && Now >= Source.MutedUntil && Now - Source.ResumedAt > 2.0)
		{
			const APawn* Pawn = GetPawn();
			const float Range = (Source.FalloffDistance + Source.InnerRadius) * 1.1f;
			if (Pawn && Range > 0.0f && FVector::Dist(Pawn->GetActorLocation(), Source.Location) < Range)
			{
				Source.ResumedAt = Now;
				Source.Component->Play();
			}
		}
	}
}

void UOutlandsSoundscapeComponent::UpdateDealerPresence(double Now)
{
	const APawn* Pawn = GetPawn();
	if (!Pawn || DealerLeftAt.Num() < 3) return;
	for (TActorIterator<AOutlandsTraderSite> It(GetWorld()); It; ++It)
	{
		const int32 Index = FMath::Clamp(It->DealerIndex, 0, 2);
		const AActor* Character = It->GetDealerCharacter();
		const FVector Anchor = Character ? Character->GetActorLocation() : It->GetActorLocation();
		const float Distance = static_cast<float>(FVector::Dist2D(Pawn->GetActorLocation(), Anchor));
		if (!DealerNear[Index] && Distance < DealerGreetRadius)
		{
			DealerNear[Index] = true;
			if (Now - DealerLeftAt[Index] > DealerGreetCooldown)
			{
				++DealerGreetings;
				PlayCue(EOutlandsCue::DealerGreeting, Anchor + FVector(0.0f, 0.0f, 160.0f));
				if (FOutlandsAudioSource* Radio = FindSource(OutlandsAudio::RadioName(Index)))
				{
					Radio->BoostUntil = Now + 6.0;
					Radio->BoostVolume = 0.2f;
				}
			}
		}
		else if (DealerNear[Index] && Distance > DealerGreetRadius + 150.0f)
		{
			DealerNear[Index] = false;
			DealerLeftAt[Index] = Now;
		}
	}
}

void UOutlandsSoundscapeComponent::UpdateRunClock(double Now)
{
	const AOutlandsGameMode* Mode = GetMode();
	if (!Mode) return;
	const float Remaining = Mode->GetRemainingRunSeconds();
	if (Remaining > 30.0f || Remaining <= 0.0f)
	{
		LastTickSlot = -1;
		return;
	}
	const bool bFast = Remaining < 10.0f;
	const int32 Slot = bFast ? FMath::FloorToInt(Remaining * 2.0f) : FMath::FloorToInt(Remaining);
	if (Slot == LastTickSlot) return;
	LastTickSlot = Slot;
	LastTickSecond = FMath::FloorToInt(Remaining);
	++RunTickCount;
	PlayCue(bFast ? EOutlandsCue::RunTickFast : EOutlandsCue::RunTick, FVector::ZeroVector);
}

void UOutlandsSoundscapeComponent::UpdateExtractionTone()
{
	const AOutlandsGameMode* Mode = GetMode();
	if (!IsValid(ExtractionTone) || !Mode) return;
	if (Mode->IsExtractionHolding())
	{
		ExtractionToneProgress = Mode->GetExtractionProgress();
		ExtractionTone->SetFloatParameter(OutlandsAudio::ParamProgress, ExtractionToneProgress);
	}
}

bool UOutlandsSoundscapeComponent::IsExtractionToneActive() const
{
	return IsValid(ExtractionTone) && ExtractionTone->IsPlaying();
}

void UOutlandsSoundscapeComponent::StopExtractionTone(bool bCaptured)
{
	ExtractionToneProgress = -1.0f;
	if (!IsValid(ExtractionTone)) return;
	UAudioComponent* Tone = ExtractionTone;
	ExtractionTone = nullptr;
	Tone->SetTriggerParameter(bCaptured ? OutlandsAudio::TriggerCaptured : OutlandsAudio::TriggerStop);
	const float Hold = bCaptured ? 1.5f : 0.0f;
	TWeakObjectPtr<UAudioComponent> Weak(Tone);
	FTimerHandle FadeHandle, DestroyHandle;
	GetWorld()->GetTimerManager().SetTimer(FadeHandle, FTimerDelegate::CreateWeakLambda(this, [Weak]()
	{
		if (Weak.IsValid()) Weak->FadeOut(0.4f, 0.0f);
	}), Hold + 0.01f, false);
	GetWorld()->GetTimerManager().SetTimer(DestroyHandle, FTimerDelegate::CreateWeakLambda(this, [Weak]()
	{
		if (Weak.IsValid())
		{
			Weak->Stop();
			Weak->DestroyComponent();
		}
	}), Hold + 0.6f, false);
}

// ---------------------------------------------------------------------------------------------
// Cues

void UOutlandsSoundscapeComponent::PlayCue(EOutlandsCue Cue, FVector Location)
{
	if (Cue == EOutlandsCue::None || Cue == EOutlandsCue::Count || !CueTable) return;
	CueTable->Build();
	FOutlandsCueSet* Set = CueTable->Find(Cue);
	if (!Set) return;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	// Counting reflects gameplay events; cooldowns and mutes only gate the audio.
	++CueCounts.FindOrAdd(Cue);
	++TotalCuePlays;
	LastCue = Cue;
	RecentCues.Add(UOutlandsCueTable::CueName(Cue));
	if (RecentCues.Num() > RecentCueCapacity) RecentCues.RemoveAt(0, RecentCues.Num() - RecentCueCapacity);
	if (Set->Cooldown > 0.0f && Now - Set->LastPlayedAt < Set->Cooldown) return;
	if (!IsAudioEnabled()) return;
	const bool bHarvestCue = Cue == EOutlandsCue::SwingWhoosh || Cue == EOutlandsCue::HarvestImpactTimber || Cue == EOutlandsCue::HarvestImpactStone;
	if (bHarvestCue && CVarOutlandsHarvestCues.GetValueOnGameThread() == 0) return;
	float Pitch = 1.0f;
	USoundBase* Sound = CueTable->PickVariant(Cue, Pitch);
	if (!Sound) return;
	Set->LastPlayedAt = Now;
	const float Scale = FMath::Max(0.0f, CVarOutlandsAudioCues.GetValueOnGameThread()) * CueTable->GetCategoryMaster(Set->Category);
	const bool b2D = Set->b2D || Location.IsNearlyZero();
	const bool bUI = Set->Category == EOutlandsCueCategory::UI;
	auto PlayOne = [&](USoundBase* Asset, float Volume, float PitchMultiplier)
	{
		if (!Asset) return;
		// The same sample twice within a few ms (warning notice + rejection) just gets louder; skip the echo.
		const double* LastAt = LastSamplePlayedAt.Find(Asset);
		if (LastAt && Now - *LastAt < OutlandsAudio::SameSampleWindow) return;
		LastSamplePlayedAt.Add(Asset, Now);
		if (b2D) UGameplayStatics::PlaySound2D(this, Asset, Volume, PitchMultiplier, 0.0f, nullptr, nullptr, bUI);
		else UGameplayStatics::PlaySoundAtLocation(this, Asset, Location, Volume, PitchMultiplier);
	};
	PlayOne(Sound, Set->Volume * Scale, Pitch);
	PlayOne(CueTable->GetLayer(Cue), Set->LayerVolume * Scale, Set->LayerPitch);
	if (CVarOutlandsAudioDebug.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogTemp, Display, TEXT("[Outlands audio] cue %s -> %s (%.2f x%.2f %s)"), *UOutlandsCueTable::CueName(Cue).ToString(), *Sound->GetName(), Set->Volume * Scale, Pitch, b2D ? TEXT("2D") : TEXT("at location"));
	}
}

bool UOutlandsSoundscapeComponent::PlayCueByName(FName CueName, FVector Location)
{
	const EOutlandsCue Cue = UOutlandsCueTable::CueFromName(CueName);
	if (Cue == EOutlandsCue::None) return false;
	PlayCue(Cue, Location);
	return true;
}

void UOutlandsSoundscapeComponent::PlayCueLater(EOutlandsCue Cue, FVector Location, float Delay)
{
	if (!GetWorld()) return;
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Cue, Location]()
	{
		PlayCue(Cue, Location);
	}), FMath::Max(0.01f, Delay), false);
}

int32 UOutlandsSoundscapeComponent::GetCuePlayCount(EOutlandsCue Cue) const
{
	const int32* Count = CueCounts.Find(Cue);
	return Count ? *Count : 0;
}

int32 UOutlandsSoundscapeComponent::GetCueCount(FName CueName) const
{
	return GetCuePlayCount(UOutlandsCueTable::CueFromName(CueName));
}

FName UOutlandsSoundscapeComponent::GetLastCueName() const
{
	return LastCue == EOutlandsCue::None ? NAME_None : UOutlandsCueTable::CueName(LastCue);
}

int32 UOutlandsSoundscapeComponent::CountMissingCueAssets()
{
	return CueTable ? CueTable->CountMissingAssets() : -1;
}

// ---------------------------------------------------------------------------------------------
// Getters

bool UOutlandsSoundscapeComponent::IsBedPlaying(FName Bed) const
{
	const FOutlandsAudioSource* Source = FindSource(Bed);
	return Source && IsValid(Source->Component) && Source->Component->IsPlaying();
}

float UOutlandsSoundscapeComponent::GetBedVolume(FName Bed) const
{
	const FOutlandsAudioSource* Source = FindSource(Bed);
	return Source ? Source->Applied : 0.0f;
}

float UOutlandsSoundscapeComponent::GetBedLowPass(FName Bed) const
{
	const FOutlandsAudioSource* Source = FindSource(Bed);
	return Source ? Source->LowPass : 0.0f;
}

TArray<FName> UOutlandsSoundscapeComponent::GetBedNames() const
{
	TArray<FName> Names;
	for (const FOutlandsAudioSource& Bed : Beds) Names.Add(Bed.Name);
	return Names;
}

float UOutlandsSoundscapeComponent::EstimateLoudness(const FOutlandsAudioSource& Source) const
{
	const APawn* Pawn = GetPawn();
	if (!Pawn || Source.FalloffDistance <= 0.0f) return Source.Applied;
	const float Distance = static_cast<float>(FVector::Dist(Pawn->GetActorLocation(), Source.Location));
	const float Falloff = FMath::Clamp(1.0f - (Distance - Source.InnerRadius) / Source.FalloffDistance, 0.0f, 1.0f);
	return Source.Applied * Falloff;
}

float UOutlandsSoundscapeComponent::GetSurfLoudness() const
{
	const FOutlandsAudioSource* Source = FindSource(OutlandsAudio::BedSurf);
	return Source ? EstimateLoudness(*Source) : 0.0f;
}

TArray<FName> UOutlandsSoundscapeComponent::GetWorldSourceNames() const
{
	TArray<FName> Names;
	for (const FOutlandsAudioSource& Source : WorldSources) Names.Add(Source.Name);
	return Names;
}

bool UOutlandsSoundscapeComponent::IsWorldSourcePlaying(FName Name) const
{
	const FOutlandsAudioSource* Source = FindSource(Name);
	return Source && IsValid(Source->Component) && Source->Component->IsPlaying();
}

float UOutlandsSoundscapeComponent::GetWorldSourceVolume(FName Name) const
{
	const FOutlandsAudioSource* Source = FindSource(Name);
	return Source ? Source->Applied : 0.0f;
}

float UOutlandsSoundscapeComponent::GetWorldSourceLPF(FName Name) const
{
	const FOutlandsAudioSource* Source = FindSource(Name);
	return Source ? Source->LowPass : 0.0f;
}

FVector UOutlandsSoundscapeComponent::GetWorldSourceLocation(FName Name) const
{
	const FOutlandsAudioSource* Source = FindSource(Name);
	return Source ? Source->Location : FVector::ZeroVector;
}

float UOutlandsSoundscapeComponent::GetWorldSourceLoudness(FName Name) const
{
	const FOutlandsAudioSource* Source = FindSource(Name);
	return Source ? EstimateLoudness(*Source) : 0.0f;
}

float UOutlandsSoundscapeComponent::GetMusicIntensity() const { return MusicDirector ? MusicDirector->GetIntensity() : 0.0f; }
float UOutlandsSoundscapeComponent::GetMusicTargetIntensity() const { return MusicDirector ? MusicDirector->GetTargetIntensity() : 0.0f; }
FName UOutlandsSoundscapeComponent::GetMusicPhase() const { return MusicDirector ? MusicDirector->GetPhase() : NAME_None; }
bool UOutlandsSoundscapeComponent::IsMusicAdopted() const { return MusicDirector && MusicDirector->IsAdopted(); }
bool UOutlandsSoundscapeComponent::IsMusicRunning() const { return MusicDirector && MusicDirector->IsRunning(); }
FName UOutlandsSoundscapeComponent::GetLastStingerName() const { return MusicDirector ? MusicDirector->GetLastStingerName() : NAME_None; }
int32 UOutlandsSoundscapeComponent::GetStingerCount() const { return MusicDirector ? MusicDirector->GetStingerCount() : 0; }
float UOutlandsSoundscapeComponent::GetMusicMenuGain() const { return MusicDirector ? MusicDirector->GetMenuGain() : 1.0f; }

void UOutlandsSoundscapeComponent::SetThreatLevel(float Level, float HoldSeconds)
{
	if (MusicDirector) MusicDirector->SetThreatLevel(Level, HoldSeconds);
}

// ---------------------------------------------------------------------------------------------
// Bus handlers

void UOutlandsSoundscapeComponent::HandleHarvestImpact(const FHitResult& Hit, AOutlandsResourceSite* Node, int32 Yield, bool bTimber)
{
	PlayCue(bTimber ? EOutlandsCue::HarvestImpactTimber : EOutlandsCue::HarvestImpactStone, Hit.ImpactPoint);
}

void UOutlandsSoundscapeComponent::HandleHarvestWrongTool(AOutlandsResourceSite* Node)
{
	PlayCue(EOutlandsCue::WrongTool, FVector::ZeroVector);
}

void UOutlandsSoundscapeComponent::HandleSwingStarted(FVector ToolLocation)
{
	PlayCue(EOutlandsCue::SwingWhoosh, ToolLocation);
}

void UOutlandsSoundscapeComponent::HandleNodeDepleting(AOutlandsResourceSite* Node, FVector FromLocation)
{
	FVector Where = FromLocation;
	if (Node && Node->HarvestCollider) Where = Node->HarvestCollider->GetComponentLocation();
	else if (Node) Where = Node->GetActorLocation();
	PlayCue(EOutlandsCue::NodeDepleted, Where);
}

void UOutlandsSoundscapeComponent::HandleToolChanged(uint8 Tool)
{
	PlayCue(EOutlandsCue::ToolSwap, FVector::ZeroVector);
}

void UOutlandsSoundscapeComponent::HandleTradeCommitted(bool bBuy, int32 Units, int32 TotalPrice, int32 GoodIndex, AOutlandsTraderSite* Trader)
{
	PlayCue(bBuy ? EOutlandsCue::TradeBuy : EOutlandsCue::TradeSell, FVector::ZeroVector);
	if (!bBuy && TotalPrice >= 300 && MusicDirector) MusicDirector->FireStinger(OutlandsAudio::StingerPositive);
}

void UOutlandsSoundscapeComponent::HandleTradeRejected()
{
	PlayCue(EOutlandsCue::TradeFail, FVector::ZeroVector);
}

void UOutlandsSoundscapeComponent::HandleCacheLooted(AOutlandsLootSite* Cache, int32 Taken, bool bEmptied)
{
	const FVector Where = Cache ? Cache->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f) : FVector::ZeroVector;
	if (Taken > 0) PlayCue(EOutlandsCue::CacheLoot, Where);
	if (bEmptied)
	{
		PlayCue(EOutlandsCue::CacheEmptied, FVector::ZeroVector);
		if (MusicDirector) MusicDirector->FireStinger(OutlandsAudio::StingerPositive);
	}
}

void UOutlandsSoundscapeComponent::HandleMarketShift(int32 EventDealerIndex, int32 EventGoodIndex, bool bShortage)
{
	PlayCue(EOutlandsCue::MarketShift, FVector::ZeroVector);
	// The stall with the news turns its radio up for a few seconds.
	if (FOutlandsAudioSource* Radio = FindSource(OutlandsAudio::RadioName(EventDealerIndex)))
	{
		Radio->BoostUntil = GetWorld()->GetTimeSeconds() + 5.0;
		Radio->BoostVolume = 0.2f;
	}
}

void UOutlandsSoundscapeComponent::HandleExtractionStarted()
{
	PlayCue(EOutlandsCue::ExtractStart, FVector::ZeroVector);
	if (!IsAudioEnabled() || !ExtractionToneSound) return;
	if (IsValid(ExtractionTone)) StopExtractionTone(false);
	ExtractionTone = UGameplayStatics::CreateSound2D(this, ExtractionToneSound, 0.8f, 1.0f, 0.0f, nullptr, false, false);
	if (!ExtractionTone) return;
	ExtractionTone->Play();
	ExtractionToneProgress = 0.0f;
	ExtractionTone->SetFloatParameter(OutlandsAudio::ParamProgress, 0.0f);
}

void UOutlandsSoundscapeComponent::HandleExtractionCancelled()
{
	PlayCue(EOutlandsCue::ExtractCancel, FVector::ZeroVector);
	StopExtractionTone(false);
}

void UOutlandsSoundscapeComponent::HandleRunEnded(const FOutlandsRunSummary& Summary)
{
	LastTickSlot = -1;
	if (Summary.bExtracted)
	{
		StopExtractionTone(true);
		PlayCue(EOutlandsCue::ExtractVictory, FVector::ZeroVector);
		PlayCueLater(EOutlandsCue::ExtractCapture, FVector::ZeroVector, 0.35f);
		if (Summary.bContractComplete) PlayCueLater(EOutlandsCue::ContractComplete, FVector::ZeroVector, 0.9f);
		if (MusicDirector) MusicDirector->FireStinger(OutlandsAudio::StingerPositive);
		// The beacon cuts out as the cargo banks and hums back up a few seconds later.
		if (FOutlandsAudioSource* Beacon = FindSource(OutlandsAudio::SourceBeacon))
		{
			Beacon->MutedUntil = GetWorld()->GetTimeSeconds() + 4.0;
			Beacon->StartedAt = Beacon->MutedUntil;
		}
	}
	else
	{
		const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(GetPawn());
		// Death already plays Salt's own sting; only a timeout gets the defeat cue.
		if (!Health || !Health->IsDeadOrDying()) PlayCue(EOutlandsCue::RunLost, FVector::ZeroVector);
	}
}

void UOutlandsSoundscapeComponent::HandlePiecePlaced(AOutlandsBuilding* Building, uint8 Piece, FTransform Transform)
{
	PlayCue(EOutlandsCue::BuildPlace, Transform.GetLocation() + FVector(0.0f, 0.0f, 60.0f));
}

void UOutlandsSoundscapeComponent::HandlePlacementRejected()
{
	PlayCue(EOutlandsCue::BuildInvalid, FVector::ZeroVector);
}

void UOutlandsSoundscapeComponent::HandlePieceDismantled(FVector Center, bool bMetal)
{
	PlayCue(bMetal ? EOutlandsCue::DismantleMetal : EOutlandsCue::Dismantle, Center);
}

void UOutlandsSoundscapeComponent::HandleWeaponPartChanged(int32 /*Slot*/, bool bInstalled)
{
	PlayCue(bInstalled ? EOutlandsCue::PartFitted : EOutlandsCue::PartRemoved, FVector::ZeroVector);
}

void UOutlandsSoundscapeComponent::HandleDoorToggled(AOutlandsBuilding* Door, bool bOpen)
{
	const FVector Hinge = Door ? Door->GetActorLocation() + FVector(0.0f, 0.0f, 120.0f) : FVector::ZeroVector;
	PlayCue(EOutlandsCue::DoorStart, Hinge);
	PlayCueLater(EOutlandsCue::DoorEnd, Hinge, 0.45f);
}

void UOutlandsSoundscapeComponent::HandleDrugConsumed(int32 GoodIndex)
{
	PlayCue(GoodIndex == 0 ? EOutlandsCue::ConsumeEmber : GoodIndex == 1 ? EOutlandsCue::ConsumeGhostleaf : EOutlandsCue::ConsumeSignal, FVector::ZeroVector);
}

void UOutlandsSoundscapeComponent::HandleDrugWoreOff(int32 GoodIndex)
{
	PlayCue(EOutlandsCue::WoreOff, FVector::ZeroVector);
}

void UOutlandsSoundscapeComponent::HandleRecoveryFinished()
{
	PlayCue(EOutlandsCue::RecoveryDone, FVector::ZeroVector);
}

void UOutlandsSoundscapeComponent::HandleResourceChanged(FName Item, int32 Delta)
{
	if (Delta > 0)
	{
		// Axe and pickaxe gains already land with the impact sample; the UI tick is for salvage and loot.
		const AOutlandsPlayerController* Controller = GetController();
		if (Controller && Controller->Harvesting && Controller->Harvesting->IsSwinging()) return;
		PlayCue(EOutlandsCue::ResourceGain, FVector::ZeroVector);
	}
	else if (Delta < 0)
	{
		PlayCue(EOutlandsCue::ResourceSpend, FVector::ZeroVector);
	}
}

void UOutlandsSoundscapeComponent::HandleNoticeShown(const FOutlandsNotice& Notice)
{
	switch (Notice.Kind)
	{
	case EOutlandsNoticeKind::Info: PlayCue(EOutlandsCue::NoticeInfo, FVector::ZeroVector); break;
	case EOutlandsNoticeKind::Success: PlayCue(EOutlandsCue::NoticeSuccess, FVector::ZeroVector); break;
	case EOutlandsNoticeKind::Warning: PlayCue(EOutlandsCue::NoticeWarning, FVector::ZeroVector); break;
	default: break; // Gain rides on ResourceGain/CacheLoot, Market on MarketShift.
	}
}

void UOutlandsSoundscapeComponent::HandleThreatChanged(float Heat)
{
	if (MusicDirector) MusicDirector->SetHeatLevel(Heat);
}

void UOutlandsSoundscapeComponent::HandleRaiderKilled(FVector Where)
{
	PlayCue(EOutlandsCue::RaiderKilled, Where);
}

void UOutlandsSoundscapeComponent::HandlePlayerDamaged(float OldHealth, float NewHealth)
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (NewHealth < OldHealth - 0.5f)
	{
		if (MusicDirector) MusicDirector->NotifyDamage(8.0f);
		if (Now - LastDamageCueAt >= 0.25)
		{
			LastDamageCueAt = Now;
			PlayCue(EOutlandsCue::PlayerHit, FVector::ZeroVector);
		}
	}
	else if (NewHealth > OldHealth + 4.0f && Now - LastHealCueAt >= 2.0)
	{
		LastHealCueAt = Now;
		PlayCue(EOutlandsCue::PlayerHealed, FVector::ZeroVector);
	}
}

void UOutlandsSoundscapeComponent::HandleSaveCompleted()
{
	PlayCue(EOutlandsCue::Save, FVector::ZeroVector);
}
