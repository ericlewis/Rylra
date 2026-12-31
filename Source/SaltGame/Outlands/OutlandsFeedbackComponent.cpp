#include "Outlands/OutlandsFeedbackComponent.h"

#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/SaltHealthComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsFallingProp.h"
#include "Outlands/OutlandsFeedbackCameraModifier.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSoundscapeComponent.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Sound/SoundBase.h"
#include "UObject/UnrealType.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsFeedbackComponent)

namespace OutlandsFeedback
{
	static TAutoConsoleVariable<int32> CVarLocalSounds(TEXT("Outlands.Feedback.LocalSounds"), -1,
		TEXT("Feedback component sound fallback: -1 auto (off once the soundscape exposes a cue API), 0 off, 1 on."));
	static TAutoConsoleVariable<int32> CVarVfx(TEXT("Outlands.Feedback.Vfx"), 1,
		TEXT("Niagara bursts from the feedback component (0 disables)."));
	static TAutoConsoleVariable<float> CVarShakeScale(TEXT("Outlands.Feedback.ShakeScale"), 1.0f,
		TEXT("Multiplier on every feedback camera shake (0 disables)."));
	static TAutoConsoleVariable<int32> CVarFallingProps(TEXT("Outlands.Feedback.FallingProps"), 1,
		TEXT("Felled trunks and rock chunks on node depletion (0 disables)."));

	const FLinearColor Ready(0.48f, 0.87f, 0.69f);
	const FLinearColor Gold(0.95f, 0.64f, 0.23f);
	const FLinearColor Warning(1.0f, 0.53f, 0.36f);
	const FLinearColor Paper(0.94f, 0.95f, 0.90f);
	const FLinearColor Violet(0.62f, 0.50f, 1.0f);

	const TCHAR* GoodName(int32 GoodIndex)
	{
		switch (GoodIndex)
		{
		case 0: return TEXT("EMBER");
		case 1: return TEXT("GHOSTLEAF");
		case 2: return TEXT("SIGNAL");
		default: return TEXT("CARGO");
		}
	}

	float EaseOutCubic(float X)
	{
		X = FMath::Clamp(X, 0.0f, 1.0f);
		return 1.0f - FMath::Pow(1.0f - X, 3.0f);
	}

	const FName TrackedResources[] = { FName(TEXT("Timber")), FName(TEXT("Stone")), FName(TEXT("Scrap")), FName(TEXT("Components")) };

	// Every asset this layer touches is requested once, asynchronously, from BeginPlay. Nothing is loaded at
	// event time or per frame: a beat that lands before the batch resolves simply has no burst/shake.
	const TCHAR* const LightShakePath = TEXT("/Game/Feedback/CameraShakes/CS_Weapon_Fire_Rifle.CS_Weapon_Fire_Rifle_C");
	const TCHAR* const HeavyShakePath = TEXT("/Game/Feedback/CameraShakes/CS_Weapon_Fire_Shotgun.CS_Weapon_Fire_Shotgun_C");
	const TCHAR* const SoftShakePath = TEXT("/Game/Feedback/CameraShakes/CS_Character_Heal.CS_Character_Heal_C");
	const TCHAR* const ImpactConcretePath = TEXT("/Game/Effects/Particles/Impacts/NS_ImpactConcrete.NS_ImpactConcrete");
	const TCHAR* const ImpactSparksPath = TEXT("/Game/Effects/Particles/Impacts/NS_ImactSparksCharacter.NS_ImactSparksCharacter");
	const TCHAR* const HealBurstPath = TEXT("/Game/Effects/Particles/Item/NS_Heal.NS_Heal");
	const TCHAR* const SpawnInBurstPath = TEXT("/Game/Effects/Particles/Environmental/NS_CharacterSpawnIn.NS_CharacterSpawnIn");
	const TCHAR* const PickupBurstPath = TEXT("/Game/Effects/Particles/Item/NS_GunPad_Pickup.NS_GunPad_Pickup");
	const TCHAR* const ChunkRockPath = TEXT("/Game/Outlands/Art/Props/rock_07/rock_07_4k/StaticMeshes/rock_07_4k.rock_07_4k");

	template <typename T> T* Resolve(const FSoftObjectPath& Path)
	{
		return Cast<T>(Path.ResolveObject());
	}

	TSubclassOf<UCameraShakeBase> ResolveShake(const TCHAR* Path)
	{
		return TSubclassOf<UCameraShakeBase>(Resolve<UClass>(FSoftObjectPath(Path)));
	}

	/** A numbered Salt wave family: <Dir>/<Name>_01..<Name>_NN. */
	struct FSoundSet
	{
		const TCHAR* Dir;
		const TCHAR* Name;
		int32 Count;
	};
	const FSoundSet PlasterSet = { TEXT("/Game/Audio/Sounds/Impacts"), TEXT("Salt_ImpactPlaster"), 10 };
	const FSoundSet DebrisSet = { TEXT("/Game/Audio/Sounds/Impacts"), TEXT("Salt_ImpactPlasterDebris"), 7 };
	const FSoundSet MeleeSet = { TEXT("/Game/Audio/Sounds/SFX"), TEXT("Salt_MeleeImpact"), 3 };
	const FSoundSet WhooshSet = { TEXT("/Game/Audio/Sounds/SFX"), TEXT("Salt_MeleeWhoosh"), 4 };

	FString SoundPath(const FSoundSet& Set, int32 Index)
	{
		return FString::Printf(TEXT("%s/%s_%02d.%s_%02d"), Set.Dir, Set.Name, Index, Set.Name, Index);
	}

	void AppendSoundPaths(TArray<FSoftObjectPath>& Paths, const FSoundSet& Set)
	{
		for (int32 Index = 1; Index <= Set.Count; ++Index) Paths.Emplace(SoundPath(Set, Index));
	}

	void ResolveSounds(TArray<TObjectPtr<USoundBase>>& Sounds, const FSoundSet& Set)
	{
		Sounds.Reset();
		for (int32 Index = 1; Index <= Set.Count; ++Index)
			if (USoundBase* Sound = Resolve<USoundBase>(FSoftObjectPath(SoundPath(Set, Index)))) Sounds.Add(Sound);
	}
}

UOutlandsFeedbackComponent::UOutlandsFeedbackComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	for (const FName& Name : OutlandsFeedback::TrackedResources) Resources.Add(Name, FOutlandsCounterTween());
}

void UOutlandsFeedbackComponent::RequestAssets()
{
	if (bAssetsRequested) return;
	bAssetsRequested = true;
	TArray<FSoftObjectPath> Paths;
	for (const TCHAR* Path : { OutlandsFeedback::LightShakePath, OutlandsFeedback::HeavyShakePath, OutlandsFeedback::SoftShakePath,
		OutlandsFeedback::ImpactConcretePath, OutlandsFeedback::ImpactSparksPath, OutlandsFeedback::HealBurstPath,
		OutlandsFeedback::SpawnInBurstPath, OutlandsFeedback::PickupBurstPath, OutlandsFeedback::ChunkRockPath })
		Paths.Emplace(Path);
	AssetHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths),
		FStreamableDelegate::CreateUObject(this, &UOutlandsFeedbackComponent::OnAssetsLoaded),
		FStreamableManager::AsyncLoadHighPriority, false, false, TEXT("OutlandsFeedback"));
	if (!AssetHandle.IsValid()) OnAssetsLoaded();
}

void UOutlandsFeedbackComponent::OnAssetsLoaded()
{
	LightShake = OutlandsFeedback::ResolveShake(OutlandsFeedback::LightShakePath);
	HeavyShake = OutlandsFeedback::ResolveShake(OutlandsFeedback::HeavyShakePath);
	SoftShake = OutlandsFeedback::ResolveShake(OutlandsFeedback::SoftShakePath);
	ImpactConcrete = OutlandsFeedback::Resolve<UNiagaraSystem>(FSoftObjectPath(OutlandsFeedback::ImpactConcretePath));
	ImpactSparks = OutlandsFeedback::Resolve<UNiagaraSystem>(FSoftObjectPath(OutlandsFeedback::ImpactSparksPath));
	HealBurst = OutlandsFeedback::Resolve<UNiagaraSystem>(FSoftObjectPath(OutlandsFeedback::HealBurstPath));
	SpawnInBurst = OutlandsFeedback::Resolve<UNiagaraSystem>(FSoftObjectPath(OutlandsFeedback::SpawnInBurstPath));
	PickupBurst = OutlandsFeedback::Resolve<UNiagaraSystem>(FSoftObjectPath(OutlandsFeedback::PickupBurstPath));
	ChunkRock = OutlandsFeedback::Resolve<UStaticMesh>(FSoftObjectPath(OutlandsFeedback::ChunkRockPath));
	bAssetsReady = true;
	AssetHandle.Reset();
}

void UOutlandsFeedbackComponent::RequestSounds()
{
	if (bSoundsRequested) return;
	bSoundsRequested = true;
	TArray<FSoftObjectPath> Paths;
	OutlandsFeedback::AppendSoundPaths(Paths, OutlandsFeedback::PlasterSet);
	OutlandsFeedback::AppendSoundPaths(Paths, OutlandsFeedback::DebrisSet);
	OutlandsFeedback::AppendSoundPaths(Paths, OutlandsFeedback::MeleeSet);
	OutlandsFeedback::AppendSoundPaths(Paths, OutlandsFeedback::WhooshSet);
	SoundHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths),
		FStreamableDelegate::CreateUObject(this, &UOutlandsFeedbackComponent::OnSoundsLoaded),
		FStreamableManager::DefaultAsyncLoadPriority, false, false, TEXT("OutlandsFeedbackSounds"));
	if (!SoundHandle.IsValid()) OnSoundsLoaded();
}

void UOutlandsFeedbackComponent::OnSoundsLoaded()
{
	OutlandsFeedback::ResolveSounds(PlasterImpacts, OutlandsFeedback::PlasterSet);
	OutlandsFeedback::ResolveSounds(DebrisImpacts, OutlandsFeedback::DebrisSet);
	OutlandsFeedback::ResolveSounds(MeleeImpacts, OutlandsFeedback::MeleeSet);
	OutlandsFeedback::ResolveSounds(Whooshes, OutlandsFeedback::WhooshSet);
	bSoundsReady = true;
	SoundHandle.Reset();
}

bool UOutlandsFeedbackComponent::ShouldPlayLocalHarvestSounds() const
{
	const int32 Policy = OutlandsFeedback::CVarLocalSounds.GetValueOnGameThread();
	if (Policy == 0) return false;
	if (Policy > 0 || ShouldPlayLocalSounds()) return true;
	// The soundscape binds pitch-varied harvest variants but keeps them muted behind its own CVar until the
	// harvest component's fixed samples are gone (they are: OutlandsHarvestComponent plays nothing itself).
	// While that mute stands this layer carries the swing/impact/crack, and it goes quiet the moment the
	// soundscape's variants are unmuted, so the two never double.
	const IConsoleVariable* HarvestCues = IConsoleManager::Get().FindConsoleVariable(TEXT("Outlands.Audio.HarvestCues"));
	return HarvestCues != nullptr && HarvestCues->GetInt() == 0;
}

bool UOutlandsFeedbackComponent::ShouldPlayLocalSounds() const
{
	const int32 Policy = OutlandsFeedback::CVarLocalSounds.GetValueOnGameThread();
	if (Policy == 0) return false;
	if (Policy > 0) return true;
	if (!bLocalSoundsChecked)
	{
		// The soundscape (WS4) owns audio once it ships a cue table; its accessors carry "Cue" in the name.
		bool bSoundscapeOwnsCues = false;
		for (TFieldIterator<UFunction> It(UOutlandsSoundscapeComponent::StaticClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
			if (It->GetName().Contains(TEXT("Cue"))) { bSoundscapeOwnsCues = true; break; }
		bLocalSoundsDecision = !bSoundscapeOwnsCues;
		bLocalSoundsChecked = true;
	}
	return bLocalSoundsDecision;
}

void UOutlandsFeedbackComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!CastChecked<APlayerController>(GetOwner())->IsLocalController())
	{
		SetComponentTickEnabled(false);
		return;
	}
	RequestAssets();
	if (ShouldPlayLocalSounds() || ShouldPlayLocalHarvestSounds()) RequestSounds();
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this))
	{
		Bus->OnHarvestImpact.AddUObject(this, &UOutlandsFeedbackComponent::HandleHarvestImpact);
		Bus->OnHarvestWrongTool.AddUObject(this, &UOutlandsFeedbackComponent::HandleHarvestWrongTool);
		Bus->OnSwingStarted.AddUObject(this, &UOutlandsFeedbackComponent::HandleSwingStarted);
		Bus->OnNodeDepleting.AddUObject(this, &UOutlandsFeedbackComponent::HandleNodeDepleting);
		Bus->OnToolChanged.AddUObject(this, &UOutlandsFeedbackComponent::HandleToolChanged);
		Bus->OnTradeCommitted.AddUObject(this, &UOutlandsFeedbackComponent::HandleTradeCommitted);
		Bus->OnTradeRejected.AddUObject(this, &UOutlandsFeedbackComponent::HandleTradeRejected);
		Bus->OnCacheLooted.AddUObject(this, &UOutlandsFeedbackComponent::HandleCacheLooted);
		Bus->OnExtractionStarted.AddUObject(this, &UOutlandsFeedbackComponent::HandleExtractionStarted);
		Bus->OnExtractionCancelled.AddUObject(this, &UOutlandsFeedbackComponent::HandleExtractionCancelled);
		Bus->OnRunEnded.AddUObject(this, &UOutlandsFeedbackComponent::HandleRunEnded);
		Bus->OnPiecePlaced.AddUObject(this, &UOutlandsFeedbackComponent::HandlePiecePlaced);
		Bus->OnPlacementRejected.AddUObject(this, &UOutlandsFeedbackComponent::HandlePlacementRejected);
		Bus->OnPieceDismantled.AddUObject(this, &UOutlandsFeedbackComponent::HandlePieceDismantled);
		Bus->OnDrugConsumed.AddUObject(this, &UOutlandsFeedbackComponent::HandleDrugConsumed);
		Bus->OnDrugWoreOff.AddUObject(this, &UOutlandsFeedbackComponent::HandleDrugWoreOff);
		Bus->OnRecoveryFinished.AddUObject(this, &UOutlandsFeedbackComponent::HandleRecoveryFinished);
		Bus->OnPlayerDamaged.AddUObject(this, &UOutlandsFeedbackComponent::HandlePlayerDamaged);
		Bus->OnRaiderKilled.AddUObject(this, &UOutlandsFeedbackComponent::HandleRaiderKilled);
	}
}

void UOutlandsFeedbackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this))
	{
		Bus->OnHarvestImpact.RemoveAll(this);
		Bus->OnHarvestWrongTool.RemoveAll(this);
		Bus->OnSwingStarted.RemoveAll(this);
		Bus->OnNodeDepleting.RemoveAll(this);
		Bus->OnToolChanged.RemoveAll(this);
		Bus->OnTradeCommitted.RemoveAll(this);
		Bus->OnTradeRejected.RemoveAll(this);
		Bus->OnCacheLooted.RemoveAll(this);
		Bus->OnExtractionStarted.RemoveAll(this);
		Bus->OnExtractionCancelled.RemoveAll(this);
		Bus->OnRunEnded.RemoveAll(this);
		Bus->OnPiecePlaced.RemoveAll(this);
		Bus->OnPlacementRejected.RemoveAll(this);
		Bus->OnPieceDismantled.RemoveAll(this);
		Bus->OnDrugConsumed.RemoveAll(this);
		Bus->OnDrugWoreOff.RemoveAll(this);
		Bus->OnRecoveryFinished.RemoveAll(this);
		Bus->OnPlayerDamaged.RemoveAll(this);
		Bus->OnRaiderKilled.RemoveAll(this);
	}
	if (ACharacter* Character = HitStopCharacter.Get()) Character->CustomTimeDilation = HitStopRestoreDilation;
	HitStopCharacter.Reset();
	HitStopUntilReal = -1.0;
	if (CameraModifier)
	{
		CameraModifier->DisableModifier(true);
		if (APlayerCameraManager* Manager = ModifierCameraManager.Get()) Manager->RemoveCameraModifier(CameraModifier);
	}
	CameraModifier = nullptr;
	ModifierCameraManager.Reset();
	if (AssetHandle.IsValid()) AssetHandle->CancelHandle();
	if (SoundHandle.IsValid()) SoundHandle->CancelHandle();
	AssetHandle.Reset();
	SoundHandle.Reset();
	for (UNiagaraComponent* Burst : TripBursts) if (IsValid(Burst)) Burst->Deactivate();
	TripBursts.Reset();
	TripBurstStartedAt.Reset();
	Popups.Reset();
	Super::EndPlay(EndPlayReason);
}

ACharacter* UOutlandsFeedbackComponent::GetPawnCharacter() const
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	ACharacter* Character = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	return IsValid(Character) ? Character : nullptr;
}

APlayerCameraManager* UOutlandsFeedbackComponent::GetCameraManager() const
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	return Controller ? Controller->PlayerCameraManager : nullptr;
}

void UOutlandsFeedbackComponent::EnsureCameraModifier()
{
	APlayerCameraManager* Manager = GetCameraManager();
	if (!Manager) return;
	if (CameraModifier && ModifierCameraManager.Get() == Manager) return;
	if (CameraModifier)
	{
		CameraModifier->DisableModifier(true);
		if (APlayerCameraManager* Old = ModifierCameraManager.Get()) Old->RemoveCameraModifier(CameraModifier);
		CameraModifier = nullptr;
	}
	CameraModifier = Cast<UOutlandsFeedbackCameraModifier>(Manager->AddNewCameraModifier(UOutlandsFeedbackCameraModifier::StaticClass()));
	ModifierCameraManager = Manager;
}

bool UOutlandsFeedbackComponent::IsCameraModifierActive() const
{
	return CameraModifier && !CameraModifier->IsDisabled() && CameraModifier->HasEffect();
}

// --- Primitives ---

void UOutlandsFeedbackComponent::PlayShake(EOutlandsShake Shake, float Scale)
{
	const float Multiplier = OutlandsFeedback::CVarShakeScale.GetValueOnGameThread();
	APlayerCameraManager* Manager = GetCameraManager();
	const TSubclassOf<UCameraShakeBase> Class = Shake == EOutlandsShake::Heavy ? HeavyShake : Shake == EOutlandsShake::Soft ? SoftShake : LightShake;
	if (!Manager || !Class || Scale * Multiplier <= 0.0f) return;
	Manager->StartCameraShake(Class, Scale * Multiplier);
	++ShakeCount;
	LastShakeScale = Scale * Multiplier;
}

void UOutlandsFeedbackComponent::KickFov(float Degrees)
{
	FovKick = FMath::Clamp(FovKick + Degrees, -12.0f, 12.0f);
}

void UOutlandsFeedbackComponent::HitStop(ACharacter* Character, float RealSeconds)
{
	if (!IsValid(Character) || !GetWorld() || RealSeconds <= 0.0f) return;
	if (ACharacter* Previous = HitStopCharacter.Get())
	{
		if (Previous != Character) Previous->CustomTimeDilation = HitStopRestoreDilation;
	}
	if (HitStopCharacter.Get() != Character || HitStopUntilReal < 0.0)
		HitStopRestoreDilation = FMath::IsNearlyEqual(Character->CustomTimeDilation, HitStopDilation) ? 1.0f : Character->CustomTimeDilation;
	HitStopCharacter = Character;
	Character->CustomTimeDilation = HitStopDilation;
	HitStopUntilReal = GetWorld()->GetRealTimeSeconds() + RealSeconds;
	++HitStopCount;
}

bool UOutlandsFeedbackComponent::IsHitStopActive() const
{
	return HitStopUntilReal >= 0.0 && HitStopCharacter.IsValid() && GetWorld() && GetWorld()->GetRealTimeSeconds() < HitStopUntilReal;
}

void UOutlandsFeedbackComponent::AddWorldPopup(FVector Location, const FString& Text, FLinearColor Color, float Duration, float Scale)
{
	if (Text.IsEmpty() || !GetWorld()) return;
	FOutlandsWorldPopup& Popup = Popups.AddDefaulted_GetRef();
	Popup.Loc = Location;
	Popup.Text = Text;
	Popup.Color = Color;
	Popup.ShownAt = GetWorld()->GetTimeSeconds();
	Popup.Duration = FMath::Max(0.1f, Duration);
	Popup.Scale = Scale;
	while (Popups.Num() > 16) Popups.RemoveAt(0);
}

void UOutlandsFeedbackComponent::FlashDamage(float Strength)
{
	DamageFlash = FMath::Clamp(FMath::Max(DamageFlash, Strength), 0.0f, 1.0f);
}

void UOutlandsFeedbackComponent::PulseHeal(float Strength)
{
	HealPulse = FMath::Clamp(FMath::Max(HealPulse, Strength), 0.0f, 1.0f);
}

UNiagaraComponent* UOutlandsFeedbackComponent::SpawnBurst(UNiagaraSystem* System, FVector Location, FRotator Rotation, float Scale)
{
	if (!System || !GetWorld() || OutlandsFeedback::CVarVfx.GetValueOnGameThread() <= 0) return nullptr;
	++BurstRequestCount;
	UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System, Location, Rotation, FVector(Scale), true, true, ENCPoolMethod::AutoRelease);
	if (Component) ++BurstCount;
	return Component;
}

USoundBase* UOutlandsFeedbackComponent::RandomSound(const TArray<TObjectPtr<USoundBase>>& Sounds) const
{
	return Sounds.IsEmpty() ? nullptr : Sounds[FMath::RandRange(0, Sounds.Num() - 1)].Get();
}

void UOutlandsFeedbackComponent::PlayAt(USoundBase* Sound, FVector Location, float Volume, float PitchMin, float PitchMax, bool bHarvestLayer)
{
	const bool bPolicy = bHarvestLayer ? ShouldPlayLocalHarvestSounds() : ShouldPlayLocalSounds();
	if (!bPolicy || !GetWorld() || !GEngine || !GEngine->UseSound()) return;
	// A policy that flipped on after BeginPlay gets one deferred request; this beat stays silent.
	if (!bSoundsRequested) RequestSounds();
	if (!Sound) return;
	UGameplayStatics::PlaySoundAtLocation(this, Sound, Location, Volume, FMath::FRandRange(PitchMin, PitchMax));
	++LocalSoundCount;
}

void UOutlandsFeedbackComponent::AttachTripBurst(UNiagaraSystem* System, float Scale, const FLinearColor* BodyColor)
{
	ACharacter* Character = GetPawnCharacter();
	if (!System || !Character || !GetWorld() || OutlandsFeedback::CVarVfx.GetValueOnGameThread() <= 0) return;
	++BurstRequestCount;
	UNiagaraComponent* Burst = UNiagaraFunctionLibrary::SpawnSystemAttached(System, Character->GetRootComponent(), NAME_None,
		FVector(0.0f, 0.0f, -10.0f), FRotator::ZeroRotator, FVector(Scale), EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None, true, true);
	if (!Burst) return;
	if (BodyColor) Burst->SetVariableLinearColor(FName(TEXT("User.BodyColor")), *BodyColor);
	TripBursts.Add(Burst);
	TripBurstStartedAt.Add(GetWorld()->GetTimeSeconds());
	++BurstCount;
}

// --- Counters ---

void UOutlandsFeedbackComponent::UpdateCounter(FOutlandsCounterTween& Counter, int32 Value, double Now, bool bSnap)
{
	if (!Counter.bInitialised || bSnap)
	{
		if (Counter.Target != Value || !Counter.bInitialised)
		{
			Counter.Target = Value;
			Counter.Displayed = static_cast<float>(Value);
			Counter.From = Counter.Displayed;
			Counter.bInitialised = true;
		}
		return;
	}
	if (Value != Counter.Target)
	{
		Counter.Delta = Value - Counter.Target;
		Counter.From = Counter.Displayed;
		Counter.Target = Value;
		Counter.ChangedAt = Now;
	}
	const float T = CounterTweenSeconds > 0.0f ? static_cast<float>((Now - Counter.ChangedAt) / CounterTweenSeconds) : 1.0f;
	Counter.Displayed = FMath::Lerp(Counter.From, static_cast<float>(Counter.Target), OutlandsFeedback::EaseOutCubic(T));
	if (T >= 1.0f) Counter.Displayed = static_cast<float>(Counter.Target);
}

void UOutlandsFeedbackComponent::UpdateCounters(double Now, bool bSnap)
{
	const AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
	const UOutlandsSurvivalComponent* Survival = GetOwner() ? GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>() : nullptr;
	if (Mode) UpdateCounter(Credits, Mode->GetCredits(), Now, bSnap);
	if (Survival)
		for (TPair<FName, FOutlandsCounterTween>& Entry : Resources)
			UpdateCounter(Entry.Value, Survival->GetItemCount(Entry.Key), Now, bSnap);
}

float UOutlandsFeedbackComponent::FlashOf(const FOutlandsCounterTween& Counter) const
{
	if (!GetWorld() || Counter.ChangedAt < 0.0) return 0.0f;
	const float Alpha = 1.0f - FMath::Clamp(static_cast<float>((GetWorld()->GetTimeSeconds() - Counter.ChangedAt) / CounterFlashSeconds), 0.0f, 1.0f);
	return Counter.Delta < 0 ? -Alpha : Alpha;
}

int32 UOutlandsFeedbackComponent::DisplayedOf(const FOutlandsCounterTween& Counter) const
{
	return Counter.bInitialised ? FMath::RoundToInt(Counter.Displayed) : Counter.Target;
}

int32 UOutlandsFeedbackComponent::GetDisplayedCredits() const
{
	if (!Credits.bInitialised)
		if (const AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this))) return Mode->GetCredits();
	return DisplayedOf(Credits);
}

float UOutlandsFeedbackComponent::GetCreditsFlash() const
{
	return FlashOf(Credits);
}

int32 UOutlandsFeedbackComponent::GetDisplayedResource(FName Resource) const
{
	if (const FOutlandsCounterTween* Counter = Resources.Find(Resource))
		if (Counter->bInitialised) return DisplayedOf(*Counter);
	const UOutlandsSurvivalComponent* Survival = GetOwner() ? GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>() : nullptr;
	return Survival ? Survival->GetItemCount(Resource) : 0;
}

float UOutlandsFeedbackComponent::GetResourceFlash(FName Resource) const
{
	const FOutlandsCounterTween* Counter = Resources.Find(Resource);
	return Counter ? FlashOf(*Counter) : 0.0f;
}

int32 UOutlandsFeedbackComponent::GetResourceDelta(FName Resource) const
{
	const FOutlandsCounterTween* Counter = Resources.Find(Resource);
	return Counter ? Counter->Delta : 0;
}

float UOutlandsFeedbackComponent::GetSecondsSinceImpact() const
{
	return GetWorld() && LastImpactTime > -99.0 ? static_cast<float>(GetWorld()->GetTimeSeconds() - LastImpactTime) : 1000.0f;
}

float UOutlandsFeedbackComponent::GetExtractionDesaturation() const
{
	return 0.45f * ExtractionBlend * (0.35f + 0.65f * ExtractionProgressSeen);
}

float UOutlandsFeedbackComponent::GetExtractionFlashAlpha() const
{
	if (!GetWorld() || !bRunEndExtracted || RunEndedAt < 0.0) return 0.0f;
	const float T = static_cast<float>(GetWorld()->GetTimeSeconds() - RunEndedAt);
	if (T < 0.2f) return FMath::Clamp(T / 0.2f, 0.0f, 1.0f);
	return FMath::Clamp(1.0f - (T - 0.2f) / 0.7f, 0.0f, 1.0f);
}

float UOutlandsFeedbackComponent::GetRunEndFadeAlpha() const
{
	if (!GetWorld() || bRunEndExtracted || RunEndedAt < 0.0) return 0.0f;
	const float T = static_cast<float>(GetWorld()->GetTimeSeconds() - RunEndedAt);
	if (T < 0.25f) return 0.85f * FMath::Clamp(T / 0.25f, 0.0f, 1.0f);
	return 0.85f * FMath::Clamp(1.0f - (T - 0.25f) / 1.2f, 0.0f, 1.0f);
}

bool UOutlandsFeedbackComponent::IsRunEndPresenting() const
{
	return GetWorld() && RunEndedAt >= 0.0 && GetWorld()->GetTimeSeconds() - RunEndedAt < 2.0;
}

// --- Tick ---

void UOutlandsFeedbackComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UWorld* World = GetWorld();
	if (!World) return;
	const double Now = World->GetTimeSeconds();
	const double RealNow = World->GetRealTimeSeconds();
	const float Dt = FMath::Max(DeltaTime, 0.0f);

	// Hit-stop restore runs on real time so the dip never outlives its budget.
	if (HitStopUntilReal >= 0.0)
	{
		ACharacter* Character = HitStopCharacter.Get();
		if (!Character || RealNow >= HitStopUntilReal)
		{
			if (Character) Character->CustomTimeDilation = HitStopRestoreDilation;
			HitStopCharacter.Reset();
			HitStopUntilReal = -1.0;
		}
	}

	// Decays.
	if (!FMath::IsNearlyZero(FovKick))
	{
		const float Step = FovKickDecayPerSecond * Dt;
		FovKick = FovKick > 0.0f ? FMath::Max(0.0f, FovKick - Step) : FMath::Min(0.0f, FovKick + Step);
	}
	DamageFlash = FMath::Max(0.0f, DamageFlash - Dt / DamageFlashSeconds);
	HealPulse = FMath::Max(0.0f, HealPulse - Dt / HealPulseSeconds);

	// Health poll: Salt's health-set delegate only fires from gameplay-effect execution, so direct attribute
	// writes (test pokes, respawn refills) would otherwise never reach the flash. The bus handler updates
	// LastHealthSeen too, so a real hit is never counted twice.
	if (ACharacter* Character = GetPawnCharacter())
	{
		if (const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(Character))
		{
			const float Current = Health->GetHealth();
			if (HealthPawn.Get() != Character || LastHealthSeen < 0.0f)
			{
				HealthPawn = Character;
				LastHealthSeen = Current;
			}
			else if (Current < LastHealthSeen - KINDA_SMALL_NUMBER)
			{
				FlashDamage(FMath::Clamp((LastHealthSeen - Current) / FMath::Max(1.0f, Health->GetMaxHealth()) * 3.0f, 0.0f, 1.0f));
				LastHealthSeen = Current;
			}
			else if (Current > LastHealthSeen + KINDA_SMALL_NUMBER)
			{
				PulseHeal(1.0f);
				LastHealthSeen = Current;
			}
		}
	}
	else
	{
		HealthPawn.Reset();
		LastHealthSeen = -1.0f;
	}
	Popups.RemoveAll([Now](const FOutlandsWorldPopup& Popup) { return Now - Popup.ShownAt > Popup.Duration; });
	for (int32 Index = TripBursts.Num() - 1; Index >= 0; --Index)
	{
		UNiagaraComponent* Burst = TripBursts[Index];
		if (!IsValid(Burst) || Now - TripBurstStartedAt[Index] > 2.0)
		{
			if (IsValid(Burst)) Burst->Deactivate();
			TripBursts.RemoveAt(Index);
			TripBurstStartedAt.RemoveAt(Index);
		}
	}

	// Counters (snap until the world is ready plus a short grace so the starter grant does not roll).
	const AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner());
	const UOutlandsSurvivalComponent* Survival = GetOwner() ? GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>() : nullptr;
	const bool bWorldReady = Survival && Survival->IsWorldReady() && Player && Player->GetWorldReadyAt() >= 0.0;
	UpdateCounters(Now, !bWorldReady || Now < (Player ? Player->GetWorldReadyAt() : 0.0) + WorldReadyGraceSeconds);

	// Extraction hold blend.
	const AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
	const bool bHolding = Mode && Mode->IsExtractionHolding();
	if (bHolding)
	{
		bExtracting = true;
		ExtractionProgressSeen = FMath::Clamp(Mode->GetExtractionProgress(), 0.0f, 1.0f);
		ExtractionBlend = FMath::Min(1.0f, ExtractionBlend + Dt / ExtractionBlendInSeconds);
	}
	else
	{
		bExtracting = false;
		ExtractionBlend = FMath::Max(0.0f, ExtractionBlend - Dt / ExtractionEaseOutSeconds);
		if (ExtractionBlend <= 0.0f) ExtractionProgressSeen = 0.0f;
	}

	// Run-end timeline: second half of the camera fade and the saturation dip.
	float RunEndSaturation = 1.0f;
	if (RunEndedAt >= 0.0)
	{
		const float T = static_cast<float>(Now - RunEndedAt);
		APlayerCameraManager* Manager = GetCameraManager();
		if (bRunEndExtracted)
		{
			if (!bRunEndSecondFadeStarted && T >= 0.2f)
			{
				bRunEndSecondFadeStarted = true;
				if (Manager) Manager->StartCameraFade(1.0f, 0.0f, 0.7f, FLinearColor::White);
			}
		}
		else
		{
			if (!bRunEndSecondFadeStarted && T >= 0.25f)
			{
				bRunEndSecondFadeStarted = true;
				if (Manager) Manager->StartCameraFade(0.85f, 0.0f, 1.2f, FLinearColor::Red);
			}
			RunEndSaturation = T < 1.5f ? 0.5f : FMath::Lerp(0.5f, 1.0f, FMath::Clamp((T - 1.5f) / 0.5f, 0.0f, 1.0f));
		}
		if (T > 2.5f) RunEndedAt = -100.0;
	}

	// Feed the camera grade.
	EnsureCameraModifier();
	if (CameraModifier)
	{
		CameraModifier->ViewedPawn = GetPawnCharacter();
		CameraModifier->Saturation = (1.0f - GetExtractionDesaturation()) * RunEndSaturation;
		CameraModifier->Vignette = ExtractionBlend * (0.2f + 0.35f * ExtractionProgressSeen);
		CameraModifier->ColorGain = FLinearColor(1.0f + 0.45f * DamageFlash - 0.05f * HealPulse, 1.0f - 0.35f * DamageFlash + 0.08f * HealPulse, 1.0f - 0.35f * DamageFlash - 0.05f * HealPulse);
		CameraModifier->FovOffset = FovKick;
		CameraModifier->Fringe = GetExtractionFlashAlpha() * 2.0f;
	}
}

// --- Bus handlers ---

void UOutlandsFeedbackComponent::HandleHarvestImpact(const FHitResult& Hit, AOutlandsResourceSite* Node, int32 Yield, bool bTimber)
{
	if (!GetWorld()) return;
	LastImpactTime = GetWorld()->GetTimeSeconds();
	LastImpactPoint = Hit.ImpactPoint;
	LastImpactYield = Yield;
	bLastImpactTimber = bTimber;
	HitStop(GetPawnCharacter(), 0.07f);
	PlayShake(EOutlandsShake::Light, bTimber ? 0.8f : 1.1f);
	KickFov(-2.5f);
	const FVector Normal = Hit.ImpactNormal.IsNearlyZero() ? FVector::UpVector : Hit.ImpactNormal;
	const FRotator Facing = Normal.Rotation();
	const FVector Origin = Hit.ImpactPoint + Normal * 2.0f;
	if (bTimber)
	{
		// No tintable user parameter on NS_ImpactConcrete: timber uses the same chip burst at a smaller scale.
		SpawnBurst(ImpactConcrete, Origin, Facing, 0.45f);
	}
	else
	{
		SpawnBurst(ImpactSparks, Origin, Facing, 0.6f);
		SpawnBurst(ImpactConcrete, Origin, Facing, 0.35f);
	}
	const FString Resource = Node ? Node->ResourceType.ToString().ToUpper() : TEXT("");
	AddWorldPopup(Hit.ImpactPoint + Normal * 8.0f, FString::Printf(TEXT("+%d %s"), Yield, *Resource), OutlandsFeedback::Ready);
	if (bTimber)
	{
		PlayAt(RandomSound(MeleeImpacts), Hit.ImpactPoint, 0.9f, 0.9f, 1.1f, true);
		PlayAt(RandomSound(DebrisImpacts), Hit.ImpactPoint, 0.35f, 0.8f, 1.0f, true);
	}
	else
	{
		PlayAt(RandomSound(PlasterImpacts), Hit.ImpactPoint, 0.9f, 0.9f, 1.1f, true);
		PlayAt(RandomSound(DebrisImpacts), Hit.ImpactPoint, 0.5f, 0.9f, 1.1f, true);
	}
}

void UOutlandsFeedbackComponent::HandleHarvestWrongTool(AOutlandsResourceSite* Node)
{
	KickFov(-1.0f);
	if (!IsValid(Node)) return;
	const FVector Where = Node->HarvestCollider ? Node->HarvestCollider->GetComponentLocation() : Node->GetActorLocation();
	AddWorldPopup(Where + FVector(0.0f, 0.0f, 40.0f), FString::Printf(TEXT("USE %s"), *Node->GetRequiredTool().ToString().ToUpper()), OutlandsFeedback::Warning, 1.1f);
}

void UOutlandsFeedbackComponent::HandleSwingStarted(FVector ToolLocation)
{
	PlayShake(EOutlandsShake::Light, 0.25f);
	PlayAt(RandomSound(Whooshes), ToolLocation, 0.7f, 0.85f, 1.15f, true);
}

void UOutlandsFeedbackComponent::HandleNodeDepleting(AOutlandsResourceSite* Node, FVector FromLocation)
{
	if (OutlandsFeedback::CVarFallingProps.GetValueOnGameThread() <= 0) return;
	if (AOutlandsFallingProp::SpawnForNode(Node, FromLocation, this, ChunkRock)) ++FallingPropsSpawned;
}

void UOutlandsFeedbackComponent::OnFallingPropSpawned(AOutlandsFallingProp* Prop, FVector LabelLocation, const FString& Label)
{
	AddWorldPopup(LabelLocation, Label, OutlandsFeedback::Gold, 1.4f, 1.3f);
	if (Prop && Prop->GetMode() == EOutlandsFallingPropMode::Timber)
	{
		// Salt ships no wood crack; a low melee thud layered with a slowed plaster hit is the honest substitute.
		PlayAt(MeleeImpacts.IsValidIndex(2) ? MeleeImpacts[2].Get() : RandomSound(MeleeImpacts), LabelLocation, 1.0f, 0.65f, 0.75f, true);
		PlayAt(PlasterImpacts.IsValidIndex(6) ? PlasterImpacts[6].Get() : RandomSound(PlasterImpacts), LabelLocation, 0.8f, 0.45f, 0.55f, true);
	}
}

void UOutlandsFeedbackComponent::OnFallingPropCrashed(AOutlandsFallingProp* Prop, FVector Point, FVector Away, bool bChunks)
{
	const ACharacter* Character = GetPawnCharacter();
	const float Distance = Character ? FVector::Dist(Character->GetActorLocation(), Point) : 0.0f;
	const float Falloff = FMath::Clamp(1.0f - Distance / AOutlandsFallingProp::ShakeFalloffDistance, 0.15f, 1.0f);
	if (bChunks)
	{
		SpawnBurst(ImpactConcrete, Point, FRotator(90.0f, 0.0f, 0.0f), 1.0f);
		SpawnBurst(ImpactConcrete, Point + FVector(0.0f, 0.0f, 25.0f) + Away * 30.0f, FRotator(60.0f, 0.0f, 0.0f), 1.4f);
		PlayShake(EOutlandsShake::Heavy, 1.0f * Falloff);
		PlayAt(RandomSound(DebrisImpacts), Point, 1.0f, 0.9f, 1.0f);
		PlayAt(RandomSound(DebrisImpacts), Point, 0.8f, 0.7f, 0.85f);
	}
	else
	{
		// The crown landing 1.6 s after depletion has no soundscape cue of its own: it rides the harvest layer.
		SpawnBurst(ImpactConcrete, Point, FRotator(90.0f, 0.0f, 0.0f), 1.2f);
		PlayShake(EOutlandsShake::Heavy, 1.3f * Falloff);
		PlayAt(RandomSound(DebrisImpacts), Point, 1.0f, 0.8f, 0.95f, true);
		PlayAt(RandomSound(PlasterImpacts), Point, 0.8f, 0.6f, 0.75f, true);
	}
}

void UOutlandsFeedbackComponent::HandleToolChanged(uint8 Tool)
{
	if (GetWorld()) LastToolChangedAt = GetWorld()->GetTimeSeconds();
	PlayShake(EOutlandsShake::Light, 0.15f);
}

void UOutlandsFeedbackComponent::HandleTradeCommitted(bool bBuy, int32 Units, int32 TotalPrice, int32 GoodIndex, AOutlandsTraderSite* Trader)
{
	if (!bBuy) PlayShake(EOutlandsShake::Soft, 0.3f);
	if (IsValid(Trader))
		AddWorldPopup(Trader->GetActorLocation() + FVector(0.0f, 0.0f, 190.0f), FString::Printf(TEXT("%s%d CR"), bBuy ? TEXT("-") : TEXT("+"), TotalPrice),
			bBuy ? OutlandsFeedback::Paper : OutlandsFeedback::Gold, 1.1f);
}

void UOutlandsFeedbackComponent::HandleTradeRejected()
{
	KickFov(-0.8f);
}

void UOutlandsFeedbackComponent::HandleCacheLooted(AOutlandsLootSite* Cache, int32 Taken, bool bEmptied)
{
	FVector Where = FVector::ZeroVector;
	bool bHaveLocation = false;
	if (IsValid(Cache))
	{
		Where = Cache->GetActorLocation();
		bHaveLocation = true;
	}
	else if (const ACharacter* Character = GetPawnCharacter())
	{
		Where = Character->GetActorLocation() + Character->GetActorForwardVector() * 80.0f - FVector(0.0f, 0.0f, 60.0f);
		bHaveLocation = true;
	}
	if (bHaveLocation && Taken > 0)
	{
		SpawnBurst(PickupBurst, Where + FVector(0.0f, 0.0f, 60.0f), FRotator::ZeroRotator, 1.0f);
		const int32 GoodIndex = IsValid(Cache) ? Cache->GetGoodIndex() : INDEX_NONE;
		AddWorldPopup(Where + FVector(0.0f, 0.0f, 120.0f), FString::Printf(TEXT("+%d %s"), Taken, OutlandsFeedback::GoodName(GoodIndex)), OutlandsFeedback::Gold, 1.1f);
	}
	if (bEmptied) PlayShake(EOutlandsShake::Soft, 0.6f);
}

void UOutlandsFeedbackComponent::HandleExtractionStarted()
{
	bExtracting = true;
	PlayShake(EOutlandsShake::Soft, 0.4f);
}

void UOutlandsFeedbackComponent::HandleExtractionCancelled()
{
	bExtracting = false;
	KickFov(-1.5f);
}

void UOutlandsFeedbackComponent::HandleRunEnded(const FOutlandsRunSummary& Summary)
{
	if (!GetWorld()) return;
	RunEndedAt = GetWorld()->GetTimeSeconds();
	bRunEndExtracted = Summary.bExtracted;
	bRunEndSecondFadeStarted = false;
	bExtracting = false;
	APlayerCameraManager* Manager = GetCameraManager();
	ACharacter* Character = GetPawnCharacter();
	const FVector Where = Character ? Character->GetActorLocation() : FVector::ZeroVector;
	if (Summary.bExtracted)
	{
		if (Manager) Manager->StartCameraFade(0.0f, 1.0f, 0.2f, FLinearColor::White);
		PlayShake(EOutlandsShake::Heavy, 1.0f);
		KickFov(3.0f);
		if (Character) SpawnBurst(SpawnInBurst, Where - FVector(0.0f, 0.0f, 80.0f), FRotator::ZeroRotator, 1.0f);
		if (Character) AddWorldPopup(Where + FVector(0.0f, 0.0f, 150.0f), TEXT("EXTRACTED"), OutlandsFeedback::Gold, 2.0f, 1.5f);
	}
	else
	{
		if (Manager) Manager->StartCameraFade(0.0f, 0.85f, 0.25f, FLinearColor::Red);
		PlayShake(EOutlandsShake::Soft, 0.8f);
		KickFov(-4.0f);
		if (Character) AddWorldPopup(Where + FVector(0.0f, 0.0f, 150.0f), TEXT("RUN LOST"), OutlandsFeedback::Warning, 2.0f, 1.5f);
	}
}

void UOutlandsFeedbackComponent::HandlePiecePlaced(AOutlandsBuilding* Building, uint8 Piece, FTransform Transform)
{
	SpawnBurst(ImpactConcrete, Transform.GetLocation() + FVector(0.0f, 0.0f, 6.0f), FRotator(90.0f, 0.0f, 0.0f), 0.55f);
	PlayShake(EOutlandsShake::Light, 0.6f);
	PlayAt(RandomSound(PlasterImpacts), Transform.GetLocation(), 0.8f, 0.9f, 1.0f);
}

void UOutlandsFeedbackComponent::HandlePlacementRejected()
{
	KickFov(-1.0f);
}

void UOutlandsFeedbackComponent::HandlePieceDismantled(FVector Center, bool bMetal)
{
	// The flying chunks are WS3's piece-aware AOutlandsBuildDebris (planks/plates sized to the piece); this layer
	// only answers with the dust, the light shake and a thud, so a dismantle never throws debris twice.
	SpawnBurst(ImpactConcrete, Center, FRotator(90.0f, 0.0f, 0.0f), 0.9f);
	PlayShake(EOutlandsShake::Light, 0.5f);
	PlayAt(RandomSound(DebrisImpacts), Center, 1.0f, bMetal ? 0.7f : 0.85f, bMetal ? 0.85f : 1.0f);
}

void UOutlandsFeedbackComponent::HandleDrugConsumed(int32 GoodIndex)
{
	KickFov(6.0f);
	switch (GoodIndex)
	{
	case 0: // Ember: a warm spark puff on the body.
		PlayShake(EOutlandsShake::Soft, 1.0f);
		AttachTripBurst(ImpactSparks, 0.5f, nullptr);
		break;
	case 1: // Ghostleaf: the drug component fires GameplayCue.Character.Heal (NS_Heal + CS_Character_Heal + heal sound).
		break;
	case 2: // Signal: a violet spawn-in shimmer.
		PlayShake(EOutlandsShake::Soft, 1.0f);
		AttachTripBurst(SpawnInBurst, 0.6f, &OutlandsFeedback::Violet);
		break;
	default:
		break;
	}
}

void UOutlandsFeedbackComponent::HandleDrugWoreOff(int32 GoodIndex)
{
	PlayShake(EOutlandsShake::Soft, 0.5f);
	KickFov(-3.0f);
}

void UOutlandsFeedbackComponent::HandleRecoveryFinished()
{
	PulseHeal(1.0f);
	KickFov(2.0f);
}

void UOutlandsFeedbackComponent::HandlePlayerDamaged(float OldHealth, float NewHealth)
{
	if (NewHealth < OldHealth)
	{
		float MaxHealth = 100.0f;
		if (const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(GetPawnCharacter()))
			MaxHealth = FMath::Max(1.0f, Health->GetMaxHealth());
		FlashDamage(FMath::Clamp((OldHealth - NewHealth) / MaxHealth * 3.0f, 0.0f, 1.0f));
	}
	else if (NewHealth > OldHealth)
	{
		PulseHeal(1.0f);
	}
	if (HealthPawn.IsValid()) LastHealthSeen = NewHealth;
}

void UOutlandsFeedbackComponent::HandleRaiderKilled(FVector Where)
{
	int32 Bounty = 15;
	if (const AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this))) Bounty = Mode->RaiderBountyCredits;
	AddWorldPopup(Where + FVector(0.0f, 0.0f, 120.0f), FString::Printf(TEXT("+%d CR BOUNTY"), Bounty), OutlandsFeedback::Gold, 1.3f, 1.2f);
	PlayShake(EOutlandsShake::Light, 0.5f);
}
