#include "Outlands/OutlandsDropSite.h"

#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsDropSite)

namespace OutlandsStash
{
	constexpr float CrateSizeCm = 70.0f;
	static const TCHAR* PickupSoundPath = TEXT("/Game/Audio/Sounds/SFX/Salt_BasePickup_01.Salt_BasePickup_01");
	static const TCHAR* PickupBurstPath = TEXT("/Game/Effects/Particles/Item/NS_GunPad_Pickup.NS_GunPad_Pickup");
}

AOutlandsDropSite::AOutlandsDropSite()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Crate(TEXT("/Game/Outlands/Presentation/SM_CoastalLootCrate.SM_CoastalLootCrate"));
	if (Crate.Succeeded())
	{
		VisualMesh = Crate.Object;
		Mesh->SetStaticMesh(VisualMesh);
	}
	Mesh->SetRelativeScale3D(FVector(0.6f));
	Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Mesh->SetCanEverAffectNavigation(false);
	MarkerText->SetTextRenderColor(FColor(255, 150, 90));
	MarkerText->SetRelativeLocation(FVector(0.0f, 0.0f, 140.0f));
	SetMarker(TEXT("RAIDER STASH"));
}

void AOutlandsDropSite::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority()) return;
	PlaceOnGround();
	PreloadPickupCues();
	if (LifetimeSeconds > 0.0f) SetLifeSpan(LifetimeSeconds);
}

void AOutlandsDropSite::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (PreloadHandle.IsValid())
	{
		PreloadHandle->ReleaseHandle();
		PreloadHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void AOutlandsDropSite::PreloadPickupCues()
{
	// The crate sits for up to two minutes before the player reaches it: plenty of time for an async load,
	// and SelfInteract never flushes the loader synchronously.
	if (PreloadHandle.IsValid() || ArePickupCuesLoaded() || !GetWorld() || !GetWorld()->IsGameWorld()) return;
	TArray<FSoftObjectPath> Paths;
	Paths.Add(FSoftObjectPath(OutlandsStash::PickupSoundPath));
	Paths.Add(FSoftObjectPath(OutlandsStash::PickupBurstPath));
	PreloadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandlePickupCuesLoaded), FStreamableManager::DefaultAsyncLoadPriority, false, false, TEXT("OutlandsStashCues"));
	if (!PreloadHandle.IsValid()) HandlePickupCuesLoaded();
}

void AOutlandsDropSite::HandlePickupCuesLoaded()
{
	PickupSound = Cast<USoundBase>(FSoftObjectPath(OutlandsStash::PickupSoundPath).ResolveObject());
	PickupBurst = Cast<UNiagaraSystem>(FSoftObjectPath(OutlandsStash::PickupBurstPath).ResolveObject());
}

void AOutlandsDropSite::PlaceOnGround()
{
	if (!VisualMesh || !GetWorld()) return;
	// Normalise whatever crate art the recipe produced to a stash-sized box sitting on the ground.
	const FBox Bounds = VisualMesh->GetBoundingBox();
	const float MaxDimension = Bounds.GetSize().GetMax();
	const float Scale = MaxDimension > 1.0f ? OutlandsStash::CrateSizeCm / MaxDimension : 0.6f;
	Mesh->SetWorldScale3D(FVector(Scale));
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OutlandsStashGround), false, this);
	FHitResult Hit;
	const FVector Start = GetActorLocation() + FVector(0, 0, 150);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start - FVector(0, 0, 900), ECC_Visibility, Query))
	{
		SetActorLocation(Hit.ImpactPoint + FVector(0, 0, -Bounds.Min.Z * Scale + 1.0f));
	}
	MarkerText->SetWorldScale3D(FVector(0.45f));
	MarkerText->SetWorldLocation(GetActorLocation() + FVector(0, 0, OutlandsStash::CrateSizeCm + 40.0f));
	MarkerText->SetWorldRotation(FRotator(0, -90, 0));
}

void AOutlandsDropSite::ConfigurePayload(int32 InScrap, int32 InComponents, int32 InCredits, int32 InGoodIndex, int32 InGoodUnits, const FString& InGoodName)
{
	Scrap = FMath::Max(0, InScrap);
	Components = FMath::Max(0, InComponents);
	Credits = FMath::Max(0, InCredits);
	GoodIndex = InGoodIndex >= 0 && InGoodUnits > 0 ? InGoodIndex : INDEX_NONE;
	GoodUnits = GoodIndex == INDEX_NONE ? 0 : InGoodUnits;
	GoodName = InGoodName;
}

FString AOutlandsDropSite::GetInteractLabel() const
{
	FString Extra;
	if (GoodUnits > 0) Extra = FString::Printf(TEXT(", %d %s"), GoodUnits, *GoodName);
	return FString::Printf(TEXT("Search raider stash (%d Scrap, %d CR%s)"), Scrap, Credits, *Extra);
}

void AOutlandsDropSite::SelfInteract(AOutlandsPlayerController* Player)
{
	if (bLooted || !Player || !HasAuthority()) return;
	AOutlandsGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AOutlandsGameMode>() : nullptr;
	UOutlandsSurvivalComponent* Survival = Player->FindComponentByClass<UOutlandsSurvivalComponent>();
	if (!Mode || !Survival) return;
	bLooted = true;

	TArray<FString> Parts;
	if (Scrap > 0)
	{
		Survival->AddItem(TEXT("Scrap"), Scrap);
		Parts.Add(FString::Printf(TEXT("+%d Scrap"), Scrap));
	}
	if (Components > 0)
	{
		Survival->AddItem(TEXT("Components"), Components);
		Parts.Add(FString::Printf(TEXT("+%d Components"), Components));
	}
	if (Credits > 0)
	{
		Mode->AddCredits(Credits);
		Parts.Add(FString::Printf(TEXT("+%d CR"), Credits));
	}
	int32 Taken = 0;
	if (GoodIndex != INDEX_NONE && GoodUnits > 0)
	{
		Taken = Mode->AddCargo(GoodIndex, GoodUnits);
		if (Taken > 0) Parts.Add(FString::Printf(TEXT("+%d %s"), Taken, *GoodName));
		else Parts.Add(TEXT("cargo full, contraband left behind"));
	}
	Survival->MarkDirty();
	Player->ShowNotice(FString::Printf(TEXT("Raider stash: %s."), *FString::Join(Parts, TEXT(", "))), EOutlandsNoticeKind::Gain, 5.0f);

	const FVector Where = GetActorLocation();
	if (PickupSound) UGameplayStatics::PlaySoundAtLocation(this, PickupSound, Where);
	if (PickupBurst) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, PickupBurst, Where + FVector(0, 0, 30), FRotator::ZeroRotator, FVector(0.6f), true, true);
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnCacheLooted.Broadcast(nullptr, Taken, true);
	UE_LOG(LogTemp, Display, TEXT("[Outlands threat] Raider stash looted at %s: %s"), *Where.ToCompactString(), *FString::Join(Parts, TEXT(", ")));
	Destroy();
}
