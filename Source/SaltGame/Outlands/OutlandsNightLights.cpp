#include "Outlands/OutlandsNightLights.h"

#include "Components/LightComponent.h"
#include "GameFramework/Actor.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsNightLights)

UOutlandsNightLights::UOutlandsNightLights()
{
	PrimaryComponentTick.bCanEverTick = false;
}

const FString& UOutlandsNightLights::TagPrefix()
{
	static const FString Prefix(TEXT("OutlandsNightLight:"));
	return Prefix;
}

bool UOutlandsNightLights::KindFromTag(FName Tag, EOutlandsNightLightKind& OutKind)
{
	const FString Text = Tag.ToString();
	if (!Text.StartsWith(TagPrefix())) return false;
	const FString Kind = Text.Mid(TagPrefix().Len());
	if (Kind == TEXT("Beacon")) OutKind = EOutlandsNightLightKind::Beacon;
	else if (Kind == TEXT("Extraction")) OutKind = EOutlandsNightLightKind::Extraction;
	else if (Kind == TEXT("Flood")) OutKind = EOutlandsNightLightKind::Flood;
	else if (Kind == TEXT("Fire")) OutKind = EOutlandsNightLightKind::Fire;
	else if (Kind == TEXT("Lantern")) OutKind = EOutlandsNightLightKind::Lantern;
	else OutKind = EOutlandsNightLightKind::Other;
	return true;
}

FName UOutlandsNightLights::KindName(EOutlandsNightLightKind Kind)
{
	switch (Kind)
	{
	case EOutlandsNightLightKind::Beacon: return TEXT("Beacon");
	case EOutlandsNightLightKind::Extraction: return TEXT("Extraction");
	case EOutlandsNightLightKind::Flood: return TEXT("Flood");
	case EOutlandsNightLightKind::Fire: return TEXT("Fire");
	case EOutlandsNightLightKind::Lantern: return TEXT("Lantern");
	default: return TEXT("Other");
	}
}

int32 UOutlandsNightLights::RegisterLight(ULightComponent* Light, EOutlandsNightLightKind Kind)
{
	if (!IsValid(Light)) return INDEX_NONE;
	for (int32 Index = 0; Index < Lights.Num(); ++Index)
	{
		if (Lights[Index].Light.Get() == Light) return Index;
	}
	FOutlandsNightLight Entry;
	Entry.Light = Light;
	Entry.Kind = Kind;
	Entry.Baseline = Light->Intensity;
	Entry.Intensity = Light->Intensity;
	Entry.Location = Light->GetComponentLocation();
	// A stable per-light phase keeps flicker unsynchronised without any random state.
	Entry.Phase = static_cast<float>(GetTypeHash(Light->GetFName()) % 1000) * 0.37f;
	return Lights.Add(Entry);
}

int32 UOutlandsNightLights::RegisterTaggedActor(AActor* Actor)
{
	if (!IsValid(Actor)) return 0;
	EOutlandsNightLightKind Kind = EOutlandsNightLightKind::Other;
	bool bTagged = false;
	for (const FName& Tag : Actor->Tags)
	{
		if (KindFromTag(Tag, Kind)) { bTagged = true; break; }
	}
	if (!bTagged) return 0;
	int32 Added = 0;
	TInlineComponentArray<ULightComponent*> Components;
	Actor->GetComponents<ULightComponent>(Components);
	for (ULightComponent* Component : Components)
	{
		const int32 Before = Lights.Num();
		if (RegisterLight(Component, Kind) != INDEX_NONE && Lights.Num() > Before) ++Added;
	}
	return Added;
}

void UOutlandsNightLights::Update(float Level, float TimeSeconds, float Scale, bool bExtractionHolding)
{
	Level = FMath::Clamp(Level, 0.0f, 1.0f);
	Scale = FMath::Max(0.0f, Scale);
	const float PulseHz = bExtractionHolding ? HoldingPulseHz : ExtractionPulseHz;
	ExtractionPulse = 0.5f + 0.5f * FMath::Sin(2.0f * UE_PI * PulseHz * TimeSeconds);
	const float ExtractionLevel = FMath::Max(Level, bExtractionHolding ? HoldingDayFloor : 0.0f);
	for (FOutlandsNightLight& Entry : Lights)
	{
		ULightComponent* Light = Entry.Light.Get();
		if (!IsValid(Light)) continue;
		float Target = 0.0f;
		switch (Entry.Kind)
		{
		case EOutlandsNightLightKind::Beacon:
			Target = BeaconIntensity * Level;
			break;
		case EOutlandsNightLightKind::Extraction:
			Target = ExtractionIntensity * (0.6f + 0.4f * (ExtractionPulse * 2.0f - 1.0f)) * ExtractionLevel;
			break;
		case EOutlandsNightLightKind::Flood:
			Target = FloodIntensity * Level;
			break;
		case EOutlandsNightLightKind::Fire:
			Target = (FireIntensity + FireFlicker * FMath::PerlinNoise1D(TimeSeconds * 7.0f + Entry.Phase)) * Level;
			break;
		case EOutlandsNightLightKind::Lantern:
			Target = (LanternIntensity + LanternFlicker * FMath::PerlinNoise1D(TimeSeconds * 4.0f + Entry.Phase)) * Level;
			break;
		default:
			Target = LanternIntensity * Level;
			break;
		}
		Target = FMath::Max(0.0f, Target * Scale);
		if (!FMath::IsNearlyEqual(Target, Entry.Intensity, 0.025f))
		{
			Light->SetIntensity(Target);
			Entry.Intensity = Target;
		}
	}
}

void UOutlandsNightLights::RestoreBaseline()
{
	for (FOutlandsNightLight& Entry : Lights)
	{
		if (ULightComponent* Light = Entry.Light.Get(); IsValid(Light))
		{
			Light->SetIntensity(Entry.Baseline);
			Entry.Intensity = Entry.Baseline;
		}
	}
	ExtractionPulse = 0.0f;
}

float UOutlandsNightLights::GetIntensity(int32 Index) const
{
	return Lights.IsValidIndex(Index) ? Lights[Index].Intensity : 0.0f;
}

EOutlandsNightLightKind UOutlandsNightLights::GetKind(int32 Index) const
{
	return Lights.IsValidIndex(Index) ? Lights[Index].Kind : EOutlandsNightLightKind::Other;
}

FName UOutlandsNightLights::GetKindName(int32 Index) const
{
	return KindName(GetKind(Index));
}

FVector UOutlandsNightLights::GetLocation(int32 Index) const
{
	return Lights.IsValidIndex(Index) ? Lights[Index].Location : FVector::ZeroVector;
}

int32 UOutlandsNightLights::CountOfKind(EOutlandsNightLightKind Kind) const
{
	int32 Count = 0;
	for (const FOutlandsNightLight& Entry : Lights)
	{
		if (Entry.Kind == Kind) ++Count;
	}
	return Count;
}

bool UOutlandsNightLights::HasKindWithin(EOutlandsNightLightKind Kind, FVector Location, float Radius) const
{
	const float RadiusSquared = FMath::Square(FMath::Max(0.0f, Radius));
	for (const FOutlandsNightLight& Entry : Lights)
	{
		if (Entry.Kind == Kind && FVector::DistSquared(Entry.Location, Location) <= RadiusSquared) return true;
	}
	return false;
}

float UOutlandsNightLights::GetFullNightIntensity(EOutlandsNightLightKind Kind) const
{
	switch (Kind)
	{
	case EOutlandsNightLightKind::Beacon: return BeaconIntensity;
	case EOutlandsNightLightKind::Extraction: return ExtractionIntensity;
	case EOutlandsNightLightKind::Flood: return FloodIntensity;
	case EOutlandsNightLightKind::Fire: return FireIntensity;
	default: return LanternIntensity;
	}
}
