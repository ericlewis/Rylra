#include "Outlands/OutlandsMusicDirector.h"

#include "Components/ActorComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Outlands/OutlandsGameMode.h"
#include "Sound/SoundBase.h"
#include "UObject/UnrealType.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsMusicDirector)

namespace OutlandsMusic
{
	constexpr const TCHAR* SystemPath = TEXT("/Game/Audio/MetaSounds/mx_System.mx_System");
	constexpr const TCHAR* ManagerPrefix = TEXT("B_MusicManagerComponent");
	const FName IntensityParam(TEXT("Intensity"));
	const FName MenuGainParam(TEXT("Menu Gain"));
	const FName PlayAmbientTrigger(TEXT("Play Combat Ambient"));
}

UWorld* UOutlandsMusicDirector::GetWorld() const
{
	return Owner.IsValid() ? Owner->GetWorld() : nullptr;
}

void UOutlandsMusicDirector::Initialize(UActorComponent* InOwner)
{
	Owner = InOwner;
	bInitialized = true;
	// The adoption window opens on the first tick (world-ready), not at BeginPlay, so the
	// experience's own manager always gets its chance before we create a second mx_System.
	StartedAt = -1.0;
}

void UOutlandsMusicDirector::Shutdown()
{
	if (Music)
	{
		if (bFallback)
		{
			Music->Stop();
			Music->DestroyComponent();
		}
		else if (bAdopted && Music->IsPlaying())
		{
			// Hand the graph back where we found it; the world is tearing down anyway.
			Music->SetFloatParameter(OutlandsMusic::MenuGainParam, 1.0f);
		}
	}
	Music = nullptr;
	AdoptedManager.Reset();
	bInitialized = false;
}

bool UOutlandsMusicDirector::IsRunning() const
{
	return Music && Music->IsPlaying();
}

float UOutlandsMusicDirector::GetThreatLevel() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < ThreatHoldUntil ? Threat : 0.0f;
}

bool UOutlandsMusicDirector::IsDamageSpikeActive() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < DamageSpikeUntil;
}

bool UOutlandsMusicDirector::TryAdopt()
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState) return false;
	for (UActorComponent* Component : GameState->GetComponents())
	{
		if (!Component || !Component->GetClass()->GetName().StartsWith(OutlandsMusic::ManagerPrefix)) continue;
		const FObjectProperty* Property = FindFProperty<FObjectProperty>(Component->GetClass(), TEXT("AudioComponent"));
		UAudioComponent* Found = Property ? Cast<UAudioComponent>(Property->GetObjectPropertyValue_InContainer(Component)) : nullptr;
		if (!Found) continue;
		Music = Found;
		AdoptedManager = Component;
		bAdopted = true;
		// The stock manager writes Intensity every tick from kill/damage messages that never arrive here.
		Component->SetComponentTickEnabled(false);
		if (!Music->IsPlaying())
		{
			Music->Play();
			Music->SetTriggerParameter(OutlandsMusic::PlayAmbientTrigger);
		}
		UE_LOG(LogTemp, Display, TEXT("[Outlands music] Adopted %s audio component"), *Component->GetClass()->GetName());
		return true;
	}
	return false;
}

void UOutlandsMusicDirector::CreateFallback()
{
	if (!MusicSystem) MusicSystem = LoadObject<USoundBase>(nullptr, OutlandsMusic::SystemPath);
	if (!MusicSystem || !Owner.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[Outlands music] mx_System unavailable; music director idle"));
		return;
	}
	Music = UGameplayStatics::CreateSound2D(Owner.Get(), MusicSystem, 1.0f, 1.0f, 0.0f, nullptr, false, false);
	if (!Music)
	{
		// No audio device (-nosound): stay idle but keep computing intensity for the harness.
		bGaveUp = true;
		return;
	}
	Music->Play();
	Music->SetTriggerParameter(OutlandsMusic::PlayAmbientTrigger);
	bFallback = true;
	UE_LOG(LogTemp, Display, TEXT("[Outlands music] No experience music manager found; created an mx_System instance"));
}

float UOutlandsMusicDirector::ComputeTarget(double Now) const
{
	const AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(Owner.Get()));
	float Tension = 0.08f;
	if (Mode)
	{
		const float Remaining = Mode->GetRemainingRunSeconds();
		Tension += 0.22f * (Mode->GetCargoCount() > 0 ? 1.0f : 0.0f);
		Tension += 0.15f * (Mode->GetCargoValue() >= 600 ? 1.0f : 0.0f);
		Tension += 0.30f * (Remaining < 120.0f ? 1.0f : 0.0f);
		Tension += 0.15f * (Remaining < 30.0f ? 1.0f : 0.0f);
	}
	Tension += HeatLevel * 0.6f;
	if (Now < ThreatHoldUntil) Tension += Threat;
	Tension = FMath::Min(Tension, TensionCeiling);
	if (Now < DamageSpikeUntil) Tension = 1.0f;
	return FMath::Clamp(Tension, 0.0f, 1.0f);
}

void UOutlandsMusicDirector::ApplyParameters(bool bForce)
{
	if (!Music) return;
	if (bForce || !FMath::IsNearlyEqual(Current, LastSentIntensity, 0.002f))
	{
		Music->SetFloatParameter(OutlandsMusic::IntensityParam, Current);
		LastSentIntensity = Current;
	}
	if (bForce || !FMath::IsNearlyEqual(MenuGain, LastSentMenuGain, 0.002f))
	{
		Music->SetFloatParameter(OutlandsMusic::MenuGainParam, MenuGain);
		LastSentMenuGain = MenuGain;
	}
}

void UOutlandsMusicDirector::Tick(float DeltaSeconds, bool bPanelOpen)
{
	if (!bInitialized) return;
	const UWorld* World = GetWorld();
	if (!World) return;
	const double Now = World->GetTimeSeconds();
	if (StartedAt < 0.0) StartedAt = Now;
	if (!Music && !bGaveUp && Now >= NextAttemptAt)
	{
		NextAttemptAt = Now + 0.5;
		if (!TryAdopt() && Now - StartedAt >= AdoptTimeoutSeconds) CreateFallback();
		if (Music) ApplyParameters(true);
	}
	else if (bAdopted && AdoptedManager.IsValid() && AdoptedManager->IsComponentTickEnabled())
	{
		// Something re-enabled the stock manager; keep it quiet so our writes stay authoritative.
		AdoptedManager->SetComponentTickEnabled(false);
	}
	Target = ComputeTarget(Now);
	const float Rate = Target > Current ? RiseRate : FallRate;
	Current = FMath::FInterpConstantTo(Current, Target, DeltaSeconds, Rate);
	MenuGain = FMath::FInterpTo(MenuGain, bPanelOpen ? MenuDuckGain : 1.0f, DeltaSeconds, 6.0f);
	if (Now < DamageSpikeUntil) Phase = TEXT("Combat");
	else if (bPanelOpen) Phase = TEXT("Menu");
	else if (Target >= 0.45f) Phase = TEXT("FinalMinutes");
	else if (Target >= 0.25f) Phase = TEXT("Cargo");
	else Phase = TEXT("Explore");
	ApplyParameters(false);
}

void UOutlandsMusicDirector::NotifyDamage(float HoldSeconds)
{
	const UWorld* World = GetWorld();
	if (!World) return;
	DamageSpikeUntil = World->GetTimeSeconds() + FMath::Max(0.5f, HoldSeconds);
	// A hit lands immediately; the ramp only shapes the decay.
	Target = 1.0f;
	Current = 1.0f;
	Phase = TEXT("Combat");
	ApplyParameters(true);
}

void UOutlandsMusicDirector::FireStinger(FName Trigger)
{
	if (Trigger.IsNone()) return;
	LastStinger = Trigger;
	++StingerCount;
	if (Music) Music->SetTriggerParameter(Trigger);
}

void UOutlandsMusicDirector::SetHeatLevel(float Heat)
{
	HeatLevel = FMath::Clamp(FMath::IsFinite(Heat) ? Heat : 0.0f, 0.0f, 1.0f);
}

void UOutlandsMusicDirector::SetThreatLevel(float Level, float HoldSeconds)
{
	const UWorld* World = GetWorld();
	Threat = FMath::Clamp(FMath::IsFinite(Level) ? Level : 0.0f, 0.0f, 1.0f);
	ThreatHoldUntil = World ? World->GetTimeSeconds() + FMath::Max(0.0f, HoldSeconds) : -1.0;
}
