#include "Rylra/RylraCampActor.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraCampActor)

namespace
{
	const TCHAR* Model(FName Kind)
	{
		if (Kind == "Fire") return TEXT("stone_fire_pit");
		if (Kind == "Still") return TEXT("barrel_stove");
		if (Kind == "Catchment") return TEXT("barrel_03");
		if (Kind == "Locker") return TEXT("metal_tool_chest");
		if (Kind == "Planter") return TEXT("planter_box_01");
		if (Kind == "Generator") return TEXT("portable_generator");
		if (Kind == "Repeater") return TEXT("power_box_01");
		if (Kind == "Lamp") return TEXT("industrial_caged_sconce");
		if (Kind == "Receiver") return TEXT("vintage_radio_transceiver");
		if (Kind == "Basket") return TEXT("wooden_bucket_01");
		if (Kind == "Recovery") return TEXT("industrial_pastic_container");
		if (Kind == "Salvage") return TEXT("metal_toolbox");
		if (Kind == "Breaker") return TEXT("utility_box_01");
		return nullptr;
	}
}

ARylraCampActor::ARylraCampActor()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Footprint"));
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Equipment"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Crop = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Growth"));
	Crop->SetupAttachment(RootComponent);
	Crop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Crop->SetVisibility(false);
	Embers = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Embers"));
	Embers->SetupAttachment(RootComponent);
	Embers->SetCastShadow(false);
	Embers->SetForceDisableNanite(true);
	Embers->SetVisibility(false);
	Embers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Practical"));
	Glow->SetupAttachment(RootComponent);
	Glow->SetCastShadows(false);
	Glow->SetAttenuationRadius(730.f);
	Glow->SetVisibility(false);
}

bool ARylraCampActor::HasModel(FName Kind)
{
	return Model(Kind) != nullptr;
}

bool ARylraCampActor::Configure(FName Kind, bool bGhost)
{
	const TCHAR* Id = Model(Kind);
	if (!Id) return false;
	const FString Path = FString::Printf(TEXT("/Game/Rylra/Scans/%s/SM_%s/StaticMeshes/SM_%s.SM_%s"), Id, Id, Id, Id);
	UStaticMesh* Asset = LoadObject<UStaticMesh>(nullptr, *Path);
	if (!Asset) return false;
	Mesh->SetForceDisableNanite(bGhost);
	Mesh->SetStaticMesh(Asset);
	// Scan origins vary. Keep the saved pose at the actual point of support.
	const FBox Box = Asset->GetBoundingBox();
	const float Scale = Kind == "Lamp" ? .46f : Kind == "Receiver" ? 1.45f : Kind=="Breaker" ? 38.f/Box.GetSize().Z : 1.f;
	Mesh->SetRelativeScale3D(FVector(Scale));
	Mesh->SetRelativeLocation(-FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z) * Scale);
	const float Top = Box.GetSize().Z * Scale;
	Glow->SetRelativeLocation(FVector(0,0,Top+17));
	if (bGhost)
	{
		SetActorEnableCollision(false);
		Mesh->SetCastShadow(false);
		UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Outlands/Art/Materials/M_BuildGhost.M_BuildGhost"));
		if (!Material) return false;
		Ghost = UMaterialInstanceDynamic::Create(Material, this);
		for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i) Mesh->SetMaterial(i, Ghost);
		Ghost->SetScalarParameterValue(TEXT("Pulse"), .58f);
		return true;
	}
	if (Kind == "Fire")
	{
		AddFirewood();
		Embers->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Rylra/Weather/SM_Embers/StaticMeshes/SM_Embers.SM_Embers")));
		Embers->SetRelativeLocation(FVector(0,0,8));
		Glow->SetRelativeLocation(FVector(0,0,34));
		Crackle = NewObject<UAudioComponent>(this);
		Crackle->SetAutoActivate(false);
		Crackle->SetupAttachment(RootComponent);
		Crackle->SetRelativeLocation(FVector(0,0,20));
		Crackle->SetSound(LoadObject<USoundWave>(nullptr, TEXT("/Game/Rylra/Audio/SW_Kindling.SW_Kindling")));
		FSoundAttenuationSettings Radius;
		Radius.AttenuationShapeExtents = FVector(165,0,0);
		Radius.FalloffDistance = 790;
		Crackle->AdjustAttenuation(Radius);
		Crackle->RegisterComponent();
	}
	if (Kind == "Planter")
	{
		Crop->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Rylra/Scans/nettle_plant/SM_nettle_plant/StaticMeshes/SM_nettle_plant_00.SM_nettle_plant_00")));
		Crop->SetRelativeLocation(FVector(0,0,Top-7.f));
	}
	Glow->SetLightColor(Kind == "Lamp" ? FLinearColor(1,.84f,.61f) : Kind == "Receiver" ? FLinearColor(.22f,.85f,.66f) : FLinearColor(1,.29f,.065f));
	Glow->SetIntensity(Kind == "Lamp" ? 14.f : Kind == "Receiver" ? .75f : 3.5f);
	return true;
}

void ARylraCampActor::AddFirewood()
{
	// The scanned stone rim is 39 cm tall. The ash bed inside sits 2-4 cm above ground.
	const auto Place = [this](UStaticMesh* Wood, FVector Base, float Yaw, float Scale)
	{
		if (!Wood) return;
		auto* Piece = NewObject<UStaticMeshComponent>(this);
		Piece->SetupAttachment(RootComponent);
		Piece->SetStaticMesh(Wood);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		const FBox Bounds = Wood->GetBoundingBox();
		const FRotator Rotation(0, Yaw, 0);
		const FVector Foot(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z);
		Piece->SetRelativeTransform(FTransform(Rotation, Base - Rotation.RotateVector(Foot * Scale), FVector(Scale)));
		Piece->RegisterComponent();
	};
	auto* Log = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Rylra/Scans/dead_tree_trunk_02/SM_dead_tree_trunk_02/StaticMeshes/SM_dead_tree_trunk_02.SM_dead_tree_trunk_02"));
	Place(Log, FVector(1,-10,2), 14.f, .156f);
	Place(Log, FVector(-1,12,2), 173.f, .139f);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FString Id = FString::Printf(TEXT("SM_dry_branches_medium_01_%02d"), Index);
		const FString Asset = TEXT("/Game/Rylra/Scans/dry_branches_medium_01/SM_dry_branches_medium_01/StaticMeshes/") + Id + TEXT(".") + Id;
		Place(LoadObject<UStaticMesh>(nullptr, *Asset), FVector(-14+14*Index, 0, 9+Index), 31.f-Index*34.f, .79f-.16f*Index);
	}
}

void ARylraCampActor::Flicker()
{
	const float T = GetWorld()->GetTimeSeconds() + GetActorLocation().X * .101f;
	Glow->SetIntensity(4.3f + .9f*FMath::Sin(8.7f*T) + .55f*FMath::Sin(22.3f*T) + .4f*FMath::Sin(31.7f*T));
}

void ARylraCampActor::SetPreview(bool bValid)
{
	if (Ghost) Ghost->SetScalarParameterValue(TEXT("Invalid"), bValid ? 0.f : 1.f);
}

void ARylraCampActor::ShowState(const FRylraSite& Site)
{
	if (Site.Kind=="Breaker")
	{
		Glow->SetVisibility(Site.bActive);
		Glow->SetLightColor(FLinearColor(1.f,.055f,.009f));
		Glow->SetIntensity(1.8f+6.f*FMath::Square(FMath::Sin(Site.Fuel*8.f)));
		Glow->SetAttenuationRadius(236.f);
		return;
	}
	const bool bLit = ((Site.Kind == "Fire" || Site.Kind == "Still") && Site.Fuel > 0)
		|| ((Site.Kind == "Lamp" || Site.Kind == "Receiver") && Site.bPowered && Site.bActive);
	Glow->SetVisibility(bLit);
	Embers->SetVisibility(bLit && Site.Kind=="Fire");
	if (Site.Kind == "Fire")
	{
		auto& Timers = GetWorldTimerManager();
		if (bLit && !Timers.IsTimerActive(FlickerTimer))
		{
			Timers.SetTimer(FlickerTimer, this, &ThisClass::Flicker, .065f, true);
			if (Crackle) Crackle->FadeIn(.42f, .7f);
		}
		else if (!bLit && FlickerTimer.IsValid())
		{
			Timers.ClearTimer(FlickerTimer);
			if (Crackle) Crackle->FadeOut(.55f, 0.f);
		}
	}
	if (Site.Kind == "Planter")
	{
		Crop->SetVisibility(Site.bActive);
		Crop->SetRelativeScale3D(FVector(.75f + 2.8f * Site.Progress));
	}
}
