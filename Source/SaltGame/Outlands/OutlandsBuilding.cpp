#include "Outlands/OutlandsBuilding.h"

#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "Misc/PackageName.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsBuilding)

namespace
{
	constexpr int32 MaxParts = 12;
	constexpr int32 WallBays = 5;

	// Scale from imported mesh bounds, preserving off-centre pivots such as
	// the shack door hinge. Size is specified in the local axes of the mesh.
	void FitPart(UInstancedStaticMeshComponent* Batch, FVector Center, FVector Size, const FQuat& Rotation)
	{
		const UStaticMesh* Mesh = Batch->GetStaticMesh();
		if (!Mesh) return;
		const FBox Box = Mesh->GetBoundingBox();
		const FVector Scale = Size / Box.GetSize();
		Batch->AddInstance(FTransform(Rotation, Center - Rotation.RotateVector(Scale * Box.GetCenter()), Scale));
	}

	const TCHAR* GhostMaterialPackage = TEXT("/Game/Outlands/Art/Materials/M_BuildGhost");
	const TCHAR* GhostMaterialPath = TEXT("/Game/Outlands/Art/Materials/M_BuildGhost.M_BuildGhost");
	const TCHAR* PlacementShakePath = TEXT("/Game/Feedback/CameraShakes/CS_Weapon_Fire_Pistol.CS_Weapon_Fire_Pistol_C");

	/** WS3: direct sound/VFX/shake fallbacks from the building and construction code. The feedback (WS2) and
	 *  soundscape (WS4) components answer OnPiecePlaced/OnPieceDismantled/OnDoorToggled on the event bus; in
	 *  auto mode a building only plays a beat itself while nothing is bound to that delegate (stub builds). */
	TAutoConsoleVariable<int32> CVarOutlandsConstructionLocalFeedback(
		TEXT("Outlands.Construction.LocalFeedback"), -1,
		TEXT("-1: auto (play placement thunk/dust/shake, door creak/latch, dismantle sound and workbench clank only while no bus listener covers the beat). 0: never. 1: always."),
		ECVF_Default);

	/** WS3: physics chunks thrown on dismantle (0 disables). */
	TAutoConsoleVariable<int32> CVarOutlandsConstructionDebrisCount(
		TEXT("Outlands.Construction.DebrisCount"), 8,
		TEXT("Number of timber/metal chunks thrown when a building piece is dismantled (0-10, 0 disables)."),
		ECVF_Default);

	/** Ease-out with a back overshoot tuned so the peak lands at SettleOvershoot above 1. */
	float EaseOutBack(float Alpha)
	{
		constexpr float S = 1.285f; // 4 s^3 / (27 (s+1)^2) = 0.06
		const float U = Alpha - 1.0f;
		return 1.0f + (S + 1.0f) * U * U * U + S * U * U;
	}

	float DustScaleForPiece(EOutlandsBuildPiece Piece)
	{
		switch (Piece)
		{
		case EOutlandsBuildPiece::Foundation: return 0.75f;
		case EOutlandsBuildPiece::Floor: return 0.6f;
		case EOutlandsBuildPiece::Wall:
		case EOutlandsBuildPiece::Doorway: return 0.55f;
		case EOutlandsBuildPiece::Stairs: return 0.6f;
		case EOutlandsBuildPiece::Door: return 0.3f;
		default: return 0.45f;
		}
	}

	void DustPointsForPiece(EOutlandsBuildPiece Piece, TArray<FVector>& OutLocal)
	{
		switch (Piece)
		{
		case EOutlandsBuildPiece::Foundation:
		case EOutlandsBuildPiece::Floor:
			for (float X : {-105.0f, 105.0f}) for (float Y : {-105.0f, 105.0f}) OutLocal.Add(FVector(X, Y, 0));
			break;
		case EOutlandsBuildPiece::Wall:
		case EOutlandsBuildPiece::Doorway:
			OutLocal.Add(FVector(-110, 0, 0)); OutLocal.Add(FVector(110, 0, 0));
			break;
		case EOutlandsBuildPiece::Stairs:
			OutLocal.Add(FVector(-100, 0, 0)); OutLocal.Add(FVector(90, 0, 0));
			break;
		case EOutlandsBuildPiece::Door:
			OutLocal.Add(FVector(0, 0, 0));
			break;
		default:
			OutLocal.Add(FVector(0, 0, 0));
			break;
		}
	}
}

AOutlandsBuilding::AOutlandsBuilding()
{
	// Tick only while a settle or door swing is in flight (see UpdateTickEnabled).
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("BuildingRoot"));
	SetRootComponent(Root);
	DoorPivot = CreateDefaultSubobject<USceneComponent>(TEXT("DoorHinge"));
	DoorPivot->SetupAttachment(Root);
	DoorVisualPivot = CreateDefaultSubobject<USceneComponent>(TEXT("DoorHingeVisual"));
	DoorVisualPivot->SetupAttachment(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Timber(TEXT("/Game/Outlands/Art/Materials/M_DockPlanks.M_DockPlanks"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Scrap(TEXT("/Game/Outlands/Art/Materials/M_RustyMetal.M_RustyMetal"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ValidPreview(TEXT("/Game/Outlands/Art/Materials/M_ExtractionTeal.M_ExtractionTeal"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> InvalidPreview(TEXT("/Game/Outlands/Art/Materials/M_MarketAmber.M_MarketAmber"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Crate(TEXT("/Game/Outlands/Art/Props/wooden_crate_02/wooden_crate_02_4k/StaticMeshes/wooden_crate_02_crate.wooden_crate_02_crate"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Dust(TEXT("/Game/Effects/Particles/Impacts/NS_ImpactConcrete.NS_ImpactConcrete"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Thunk(TEXT("/Game/Audio/Sounds/Impacts/Salt_ImpactPlaster_03.Salt_ImpactPlaster_03"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Thud(TEXT("/Game/Audio/Sounds/SFX/Salt_MeleeImpact_02.Salt_MeleeImpact_02"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Debris(TEXT("/Game/Audio/Sounds/Impacts/Salt_ImpactPlasterDebris_02.Salt_ImpactPlasterDebris_02"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Creak(TEXT("/Game/Audio/Sounds/Foley_Misc/Salt_WeaponSwap_02.Salt_WeaponSwap_02"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Latch(TEXT("/Game/Audio/Sounds/Foley_Misc/Salt_FoleyStep_05.Salt_FoleyStep_05"));
	CubeMesh = Cube.Object;
	TimberMaterial = Timber.Object;
	ScrapMaterial = Scrap.Object;
	ValidPreviewMaterial = ValidPreview.Object;
	InvalidPreviewMaterial = InvalidPreview.Object;
	DustEffect = Dust.Object;
	ThunkSound = Thunk.Object;
	ThudSound = Thud.Object;
	DebrisSound = Debris.Object;
	CreakSound = Creak.Object;
	LatchSound = Latch.Object;
	WeatheredTimberMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Outlands/Art/Materials/M_BuildTimber.M_BuildTimber"));
	// The ghost material is recipe-generated (create_feedback_art.py); the opaque teal/amber fallback stays when it is missing.
	static const bool bGhostPackageExists = FPackageName::DoesPackageExist(GhostMaterialPackage);
	if (bGhostPackageExists)
	{
		GhostMaterial = LoadObject<UMaterialInterface>(nullptr, GhostMaterialPath);
	}

	auto MakeVisual = [this](const FName Name, USceneComponent* Parent)
	{
		UInstancedStaticMeshComponent* Visual = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Visual->SetupAttachment(Parent);
		Visual->bForceMipStreaming = true;
		Visual->SetStaticMesh(CubeMesh);
		Visual->SetMobility(EComponentMobility::Movable);
		Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Visual->SetCanEverAffectNavigation(false);
		return Visual;
	};
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlankA(TEXT("/Game/ModularWoodenBuildings/StaticMeshes/WoodPlanks/SM_Plank3m_03.SM_Plank3m_03"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlankB(TEXT("/Game/ModularWoodenBuildings/StaticMeshes/WoodPlanks/SM_Plank3m_04.SM_Plank3m_04"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Leaf(TEXT("/Game/ModularWoodenBuildings/StaticMeshes/WoodenShacks/SM_DoorShack_01.SM_DoorShack_01"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Table(TEXT("/Game/ModularWoodenBuildings/StaticMeshes/Props/SM_TableWood_01.SM_TableWood_01"));
	TimberVisual = MakeVisual(TEXT("WeatheredTimber"), Root);
	TimberVisual->SetStaticMesh(PlankA.Object);
	AlternateTimber = MakeVisual(TEXT("SplitTimber"), Root);
	AlternateTimber->SetStaticMesh(PlankB.Object);
	BenchArt = MakeVisual(TEXT("Joinery"), Root);
	BenchArt->SetStaticMesh(Table.Object);
	MetalVisual = MakeVisual(TEXT("RustyMetal"), Root);
	DoorTimberVisual = MakeVisual(TEXT("DoorTimber"), DoorVisualPivot);
	DoorTimberVisual->SetStaticMesh(Leaf.Object);
	DoorMetalVisual = MakeVisual(TEXT("DoorMetal"), DoorVisualPivot);
	StorageCrateVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StorageCrateArt"));
	StorageCrateVisual->SetupAttachment(Root);
	StorageCrateVisual->SetStaticMesh(Crate.Object);
	StorageCrateVisual->SetMobility(EComponentMobility::Movable);
	StorageCrateVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StorageCrateVisual->SetCanEverAffectNavigation(false);
	StorageCrateVisual->SetHiddenInGame(true);

	for (int32 Index = 0; Index < MaxParts; ++Index)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(FName(*FString::Printf(TEXT("PiecePart_%02d"), Index)));
		Part->SetupAttachment(Index <= 1 ? DoorPivot : Root);
		Part->SetStaticMesh(CubeMesh);
		Part->SetCollisionProfileName(TEXT("BlockAll"));
		Part->SetCanEverAffectNavigation(true);
		Part->SetHiddenInGame(true);
		Part->SetVisibility(false);
		Part->SetCastShadow(false);
		Parts.Add(Part);
	}
}

void AOutlandsBuilding::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	bVisualsInitialized = false;
	ApplyVisuals();
}

void AOutlandsBuilding::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, Record);
	DOREPLIFETIME(ThisClass, bLocked);
	DOREPLIFETIME(ThisClass, bReinforced);
	DOREPLIFETIME(ThisClass, Condition);
}

void AOutlandsBuilding::OnRep_Building()
{
	if (!Record.Id.IsValid()) return;
	const bool bSwing = bVisualsInitialized && LastVisualPiece == EOutlandsBuildPiece::Door &&
		Record.Piece == EOutlandsBuildPiece::Door && bLastVisualDoorOpen != Record.bDoorOpen;
	const float FromYaw = DoorVisualPivot->GetRelativeRotation().Yaw;
	bVisualsInitialized = false;
	SetActorTransform(Record.Transform);
	ApplyVisuals();
	if (bSwing) PlayDoorSwing(FromYaw);
	UpdateTickEnabled();
}

void AOutlandsBuilding::ConfigureFromRecord(const FOutlandsBuildingRecord& InRecord)
{
	Record = InRecord;
	// The preview uses the same class. Only committed pieces have server IDs.
	if (Record.Id.IsValid() && !bIsPreview && HasAuthority() && GetNetMode()!=NM_Standalone && !GetIsReplicated())
	{
		bAlwaysRelevant = true;
		SetNetUpdateFrequency(5.f);
		SetReplicates(true);
	}
	SetActorTransform(Record.Transform);
	// A loaded or re-configured door rests at its saved state; no swing.
	DoorAnimStartedAt = -1.0;
	ApplyVisuals();
	UpdateTickEnabled();
}

void AOutlandsBuilding::SetPreviewState(bool bPreview, bool bValid)
{
	bIsPreview = bPreview;
	bPreviewValid = bValid;
	if (bIsPreview)
	{
		Record.Id.Invalidate();
		Tags.AddUnique(TEXT("OutlandsPreview"));
	}
	else
	{
		Tags.Remove(TEXT("OutlandsPreview"));
	}
	ApplyVisuals();
}

void AOutlandsBuilding::SetProtection(bool bPlated, bool bSecured)
{
	if (bIsPreview || (bPlated == bReinforced && bSecured == bLocked)) return;
	bReinforced = bPlated;
	bLocked = bSecured;
	if (GetIsReplicated()) ForceNetUpdate();
	bVisualsInitialized = false;
	ApplyVisuals();
}

void AOutlandsBuilding::SetWallDamage(float FractionLost, const FVector& Contact, bool bRepair)
{
	if (bIsPreview || Record.Piece != EOutlandsBuildPiece::Wall) return;
	const int32 Count = FMath::Clamp(FMath::FloorToInt(FractionLost * WallBays), 0, WallBays - 1);
	uint8 Missing = Record.BreachMask;
	const float X = GetActorTransform().InverseTransformPosition(Contact).X;
	while (true)
	{
		const int32 Open = FPlatformMath::CountBits64(uint64(Missing));
		if (bRepair ? Open <= Count : Open >= Count) break;
		int32 Best = INDEX_NONE;
		float Closest = BIG_NUMBER;
		for (int32 Bay = 0; Bay < WallBays; ++Bay)
		{
			if (bool(Missing & (1 << Bay)) != bRepair) continue;
			const float Distance = FMath::Abs(X - (Bay - 2) * 60.f);
			if (Distance < Closest) { Best = Bay; Closest = Distance; }
		}
		if (Best == INDEX_NONE) break;
		Missing ^= 1 << Best;
	}
	if (Missing != Record.BreachMask)
	{
		Record.BreachMask = Missing;
		if (GetIsReplicated()) ForceNetUpdate();
		bVisualsInitialized = false;
		ApplyVisuals();
	}
}

bool AOutlandsBuilding::ToggleDoor()
{
	if (!HasAuthority() || bIsPreview || bLocked || Record.Piece != EOutlandsBuildPiece::Door)
	{
		return false;
	}
	// The visible leaf continues from wherever it is; a re-toggle mid-swing turns back smoothly.
	const float FromYaw = DoorVisualPivot ? DoorVisualPivot->GetRelativeRotation().Yaw : (Record.bDoorOpen ? DoorOpenYaw : 0.0f);
	Record.bDoorOpen = !Record.bDoorOpen;
	ApplyVisuals(); // Final hinge yaw on both pivots and the instant collision switch.
	PlayDoorSwing(FromYaw);
	if (GetIsReplicated()) ForceNetUpdate();
	MarkWorldDirty();
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnDoorToggled.Broadcast(this, Record.bDoorOpen);
	return true;
}

void AOutlandsBuilding::PlayDoorSwing(float FromYaw)
{
	if (DoorVisualPivot && GetWorld() && GetWorld()->IsGameWorld())
	{
		DoorAnimFromYaw = FromYaw;
		DoorAnimToYaw = Record.bDoorOpen ? DoorOpenYaw : 0.0f;
		DoorAnimStartedAt = Now();
		DoorVisualPivot->SetRelativeRotation(FRotator(0, FromYaw, 0));
		UpdateTickEnabled();
		bDoorSoundsLocal = DoorSoundsAreLocal();
		PlayDoorSound(false);
	}
}

float AOutlandsBuilding::GetSurfaceOffset(EOutlandsBuildPiece Piece)
{
	return Piece == EOutlandsBuildPiece::Foundation ? 30.0f :
		Piece == EOutlandsBuildPiece::Floor ? 12.0f : 0.0f;
}

bool AOutlandsBuilding::IsLocalFeedbackEnabled()
{
	return CVarOutlandsConstructionLocalFeedback.GetValueOnGameThread() != 0;
}

bool AOutlandsBuilding::ShouldPlayLocally(bool bEventHasListeners)
{
	const int32 Policy = CVarOutlandsConstructionLocalFeedback.GetValueOnGameThread();
	if (Policy == 0) return false;
	if (Policy > 0) return true;
	return !bEventHasListeners;
}

bool AOutlandsBuilding::DoorSoundsAreLocal() const
{
	const UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	return ShouldPlayLocally(Bus && Bus->OnDoorToggled.IsBound());
}

int32 AOutlandsBuilding::GetDebrisCount()
{
	return FMath::Clamp(CVarOutlandsConstructionDebrisCount.GetValueOnGameThread(), 0, AOutlandsBuildDebris::MaxChunks);
}

double AOutlandsBuilding::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

void AOutlandsBuilding::UpdateTickEnabled()
{
	SetActorTickEnabled(SettleStartedAt >= 0.0 || DoorAnimStartedAt >= 0.0);
}

void AOutlandsBuilding::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Time = Now();
	if (SettleStartedAt >= 0.0)
	{
		const float Alpha = static_cast<float>((Time - SettleStartedAt) / SettleSeconds);
		if (Alpha >= 1.0f)
		{
			ApplySettle(1.0f);
			SettleStartedAt = -1.0;
		}
		else
		{
			ApplySettle(EaseOutBack(FMath::Max(0.0f, Alpha)));
		}
	}
	if (DoorAnimStartedAt >= 0.0 && DoorVisualPivot)
	{
		const float Alpha = static_cast<float>((Time - DoorAnimStartedAt) / DoorSwingSeconds);
		if (Alpha >= 1.0f)
		{
			DoorVisualPivot->SetRelativeRotation(FRotator(0, DoorAnimToYaw, 0));
			DoorAnimStartedAt = -1.0;
			PlayDoorSound(true);
		}
		else
		{
			const float Eased = FMath::SmoothStep(0.0f, 1.0f, FMath::Max(0.0f, Alpha));
			DoorVisualPivot->SetRelativeRotation(FRotator(0, FMath::Lerp(DoorAnimFromYaw, DoorAnimToYaw, Eased), 0));
		}
	}
	UpdateTickEnabled();
}

// --- Placement settle ---------------------------------------------------------

void AOutlandsBuilding::PlayPlacementSettle()
{
	if (bIsPreview)
	{
		return;
	}
	SettleStartedAt = Now();
	LastSettleStartedAt = SettleStartedAt;
	ApplySettle(0.0f);
	UpdateTickEnabled();
	PlayPlacementFeedback();
}

float AOutlandsBuilding::GetSettleAlpha() const
{
	if (SettleStartedAt < 0.0)
	{
		return 1.0f;
	}
	return FMath::Clamp(static_cast<float>((Now() - SettleStartedAt) / SettleSeconds), 0.0f, 1.0f);
}

void AOutlandsBuilding::ApplySettle(float Eased)
{
	// Only the art moves: the PiecePart colliders keep their exact placement transforms.
	const float ZOffset = -SettleDropCentimeters * (1.0f - Eased);
	const float Scale = SettleStartScale + (1.0f - SettleStartScale) * Eased;
	UInstancedStaticMeshComponent* Batches[] = {TimberVisual.Get(), AlternateTimber.Get(), BenchArt.Get(), MetalVisual.Get(), DoorTimberVisual.Get(), DoorMetalVisual.Get()};
	for (UInstancedStaticMeshComponent* Batch : Batches)
	{
		if (Batch)
		{
			Batch->SetRelativeLocation(FVector(0, 0, ZOffset));
			Batch->SetRelativeScale3D(FVector(Scale));
		}
	}
	if (StorageCrateVisual)
	{
		StorageCrateVisual->SetRelativeLocation(CrateBaseLocation * Scale + FVector(0, 0, ZOffset));
		StorageCrateVisual->SetRelativeScale3D(CrateBaseScale * Scale);
	}
}

void AOutlandsBuilding::PlayLocalShake(float Scale) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	APlayerController* Controller = World->GetFirstPlayerController();
	if (!Controller || !Controller->PlayerCameraManager)
	{
		return;
	}
	static TWeakObjectPtr<UClass> CachedShakeClass;
	if (!CachedShakeClass.IsValid())
	{
		CachedShakeClass = LoadClass<UCameraShakeBase>(nullptr, PlacementShakePath);
	}
	if (!CachedShakeClass.IsValid())
	{
		return;
	}
	const float Distance = FVector::Dist(Controller->PlayerCameraManager->GetCameraLocation(), GetActorLocation());
	const float Falloff = FMath::Clamp(1.0f - Distance / 2500.0f, 0.15f, 1.0f);
	Controller->PlayerCameraManager->StartCameraShake(TSubclassOf<UCameraShakeBase>(CachedShakeClass.Get()), Scale * Falloff);
}

void AOutlandsBuilding::PlayPlacementFeedback() const
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	// The feedback/soundscape components answer OnPiecePlaced themselves when present.
	const UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	if (!ShouldPlayLocally(Bus && Bus->OnPiecePlaced.IsBound()))
	{
		return;
	}
	const FTransform& Transform = GetActorTransform();
	const float Lift = GetSurfaceOffset(Record.Piece) + 3.0f;
	if (DustEffect)
	{
		TArray<FVector> Points;
		DustPointsForPiece(Record.Piece, Points);
		const FVector Scale(DustScaleForPiece(Record.Piece));
		for (const FVector& Local : Points)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, DustEffect, Transform.TransformPosition(Local + FVector(0, 0, Lift)),
				FVector::UpVector.Rotation(), Scale, true, true, ENCPoolMethod::AutoRelease);
		}
	}
	const FVector Base = Transform.TransformPosition(FVector(0, 0, Lift));
	if (ThunkSound) UGameplayStatics::PlaySoundAtLocation(World, ThunkSound, Base, 0.85f, 0.9f);
	if (ThudSound) UGameplayStatics::PlaySoundAtLocation(World, ThudSound, Base, 0.5f, 0.8f);
	PlayLocalShake(0.6f);
}

// --- Ghost preview --------------------------------------------------------------

bool AOutlandsBuilding::IsInvalidFlashActive() const
{
	return InvalidFlashUntil > Now();
}

bool AOutlandsBuilding::IsEffectivePreviewValid() const
{
	return bPreviewValid && !IsInvalidFlashActive();
}

void AOutlandsBuilding::UpdateGhostParameters()
{
	if (GhostInstance)
	{
		GhostInstance->SetScalarParameterValue(TEXT("Pulse"), PreviewPulse);
		GhostInstance->SetScalarParameterValue(TEXT("Invalid"), IsEffectivePreviewValid() ? 0.0f : 1.0f);
	}
}

UMaterialInterface* AOutlandsBuilding::GetPreviewMaterial()
{
	if (GhostMaterial)
	{
		if (!GhostInstance)
		{
			GhostInstance = UMaterialInstanceDynamic::Create(GhostMaterial, this);
		}
		UpdateGhostParameters();
		return GhostInstance;
	}
	return IsEffectivePreviewValid() ? ValidPreviewMaterial.Get() : InvalidPreviewMaterial.Get();
}

void AOutlandsBuilding::SetPreviewPulse(float Pulse, bool bValid)
{
	PreviewPulse = FMath::Clamp(Pulse, 0.0f, 1.0f);
	bPreviewValid = bValid;
	if (!bIsPreview)
	{
		return;
	}
	if (GhostMaterial)
	{
		if (!GhostInstance) ApplyVisuals();
		UpdateGhostParameters();
	}
	else if (bLastVisualPreviewValid != IsEffectivePreviewValid())
	{
		ApplyVisuals(); // Opaque fallback: swap teal/amber.
	}
}

void AOutlandsBuilding::FlashInvalid(float Seconds)
{
	if (!bIsPreview)
	{
		return;
	}
	InvalidFlashUntil = Now() + FMath::Max(0.0f, Seconds);
	if (GhostMaterial)
	{
		UpdateGhostParameters();
	}
	else
	{
		ApplyVisuals();
	}
}

// --- Door swing -----------------------------------------------------------------

float AOutlandsBuilding::GetDoorAnimAlpha() const
{
	if (DoorAnimStartedAt < 0.0)
	{
		return 1.0f;
	}
	return FMath::Clamp(static_cast<float>((Now() - DoorAnimStartedAt) / DoorSwingSeconds), 0.0f, 1.0f);
}

float AOutlandsBuilding::GetDoorVisualYaw() const
{
	return DoorVisualPivot ? DoorVisualPivot->GetRelativeRotation().Yaw : 0.0f;
}

void AOutlandsBuilding::PlayDoorSound(bool bLatch) const
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !bDoorSoundsLocal)
	{
		return;
	}
	const FVector Hinge = GetActorTransform().TransformPosition(FVector(-79, 0, 110));
	if (bLatch)
	{
		// Salt has no door creak; the foley step pitched down reads as the leaf meeting its stop.
		if (LatchSound) UGameplayStatics::PlaySoundAtLocation(World, LatchSound, Hinge, Record.bDoorOpen ? 0.35f : 0.55f, 0.6f);
	}
	else if (CreakSound)
	{
		UGameplayStatics::PlaySoundAtLocation(World, CreakSound, Hinge, 0.5f, Record.bDoorOpen ? 0.75f : 0.7f);
	}
}

// --- Dismantle ------------------------------------------------------------------

void AOutlandsBuilding::PlayDismantleDebris()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || bIsPreview)
	{
		return;
	}
	FVector Center, Extent;
	GetActorBounds(false, Center, Extent);
	const bool bMetal = Record.Piece == EOutlandsBuildPiece::Storage || Record.Piece == EOutlandsBuildPiece::Workbench;
	const int32 Count = GetDebrisCount();
	if (Count > 0 && CubeMesh)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		if (AOutlandsBuildDebris* Debris = World->SpawnActor<AOutlandsBuildDebris>(AOutlandsBuildDebris::StaticClass(), FTransform(Center), Params))
		{
			Debris->Launch(Center, Extent, bMetal, Count, CubeMesh,
				WeatheredTimberMaterial ? WeatheredTimberMaterial.Get() : TimberMaterial.Get(), ScrapMaterial.Get());
		}
	}
	// Dust, sound and shake are answered by the bus listeners when present; the chunks above are WS3's own.
	const UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	if (!ShouldPlayLocally(Bus && Bus->OnPieceDismantled.IsBound()))
	{
		return;
	}
	if (DustEffect)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, DustEffect, Center, FVector::UpVector.Rotation(),
			FVector(FMath::Clamp(Extent.GetMax() / 200.0f, 0.5f, 1.0f)), true, true, ENCPoolMethod::AutoRelease);
	}
	if (DebrisSound) UGameplayStatics::PlaySoundAtLocation(World, DebrisSound, Center, 1.0f, bMetal ? 1.05f : 0.95f);
	if (ThudSound) UGameplayStatics::PlaySoundAtLocation(World, ThudSound, Center, 0.6f, 0.7f);
	PlayLocalShake(0.5f);
}

// --- Geometry -------------------------------------------------------------------

void AOutlandsBuilding::SetCollider(int32 Index, const FVector& Location, const FVector& Size)
{
	if (!Parts.IsValidIndex(Index))
	{
		return;
	}
	UStaticMeshComponent* Part = Parts[Index];
	Part->SetRelativeLocation(Location);
	Part->SetRelativeRotation(FRotator::ZeroRotator);
	Part->SetRelativeScale3D(Size / 100.0f);
	Part->SetCollisionEnabled(bIsPreview ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
}

void AOutlandsBuilding::AddBox(bool bMetal, const FVector& Location, const FVector& Size, const FRotator& Rotation, bool bDoorPart)
{
	if (bMetal)
	{
		auto* Batch = bDoorPart ? DoorMetalVisual.Get() : MetalVisual.Get();
		Batch->AddInstance(FTransform(Rotation, Location, Size / 100.0f));
		return;
	}
	// Hivemind planks run along local Y. Always align the grain with the
	// longest dimension, including the two inclined stair stringers.
	const FVector Axes[] = {FVector::ForwardVector, FVector::RightVector, FVector::UpVector};
	const int32 Length = Size.X >= Size.Y && Size.X >= Size.Z ? 0 : Size.Y >= Size.Z ? 1 : 2;
	const int32 A = (Length + 1) % 3, B = (Length + 2) % 3;
	const int32 Width = Size[A] >= Size[B] ? A : B;
	const FQuat Basis = FRotationMatrix::MakeFromXY(Axes[Width], Axes[Length]).ToQuat();
	const int32 Sequence = TimberVisual->GetInstanceCount() + AlternateTimber->GetInstanceCount();
	auto* Batch = Sequence % 2 ? AlternateTimber.Get() : TimberVisual.Get();
	const FQuat Flip(FVector::UpVector, Sequence % 4 < 2 ? 0.f : PI);
	FitPart(Batch, Location, FVector(Size[Width],Size[Length],Size[3-Width-Length]), Rotation.Quaternion() * Basis * Flip);
}

void AOutlandsBuilding::AddBeam(bool bMetal, const FVector& Start, const FVector& End, float Width, float Depth, bool bDoorPart)
{
	const FVector Span = End - Start;
	AddBox(bMetal, (Start + End) * 0.5f, FVector(Span.Size(), Width, Depth), Span.Rotation(), bDoorPart);
}

void AOutlandsBuilding::ApplyVisuals()
{
	// With the ghost material, validity is a scalar parameter and never needs a rebuild.
	const bool bValidityMatters = !(bIsPreview && GhostMaterial);
	const bool bEffectiveValid = IsEffectivePreviewValid();
	if (bVisualsInitialized && LastVisualPiece == Record.Piece &&
		bLastVisualDoorOpen == Record.bDoorOpen && bLastVisualPreview == bIsPreview &&
		(!bValidityMatters || bLastVisualPreviewValid == bEffectiveValid))
	{
		if (bIsPreview) UpdateGhostParameters();
		return; // The placement ghost usually changes transform only.
	}
	bVisualsInitialized = true;
	LastVisualPiece = Record.Piece;
	bLastVisualDoorOpen = Record.bDoorOpen;
	bLastVisualPreview = bIsPreview;
	bLastVisualPreviewValid = bEffectiveValid;

	for (UStaticMeshComponent* Part : Parts)
	{
		Part->SetHiddenInGame(true);
		Part->SetVisibility(false);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	UInstancedStaticMeshComponent* Batches[] =
		{TimberVisual.Get(), AlternateTimber.Get(), BenchArt.Get(), MetalVisual.Get(), DoorTimberVisual.Get(), DoorMetalVisual.Get()};
	UMaterialInterface* PreviewMaterial = bIsPreview ? GetPreviewMaterial() : nullptr;
	for (UInstancedStaticMeshComponent* Batch : Batches)
	{
		Batch->ClearInstances();
		Batch->SetForceDisableNanite(bIsPreview);
		const bool bSteel = Batch == MetalVisual || Batch == DoorMetalVisual;
		for (int32 Slot = 0; Slot < Batch->GetNumMaterials(); ++Slot)
			Batch->SetMaterial(Slot, bIsPreview ? PreviewMaterial : bSteel ? ScrapMaterial.Get() : nullptr);
	}
	StorageCrateVisual->SetHiddenInGame(true);
	StorageCrateVisual->SetVisibility(false);
	StorageCrateVisual->SetForceDisableNanite(bIsPreview);
	StorageCrateVisual->SetMaterial(0, bIsPreview ? PreviewMaterial : nullptr);
	CrateBaseLocation = FVector::ZeroVector;
	CrateBaseScale = FVector::OneVector;
	DoorPivot->SetRelativeLocation(FVector::ZeroVector);
	DoorPivot->SetRelativeRotation(FRotator::ZeroRotator);
	DoorVisualPivot->SetRelativeLocation(FVector::ZeroVector);
	DoorVisualPivot->SetRelativeRotation(FRotator::ZeroRotator);
	SetActorEnableCollision(!bIsPreview);

	switch (Record.Piece)
	{
	case EOutlandsBuildPiece::Foundation:
		SetCollider(0, FVector(0, 0, 15), FVector(300, 300, 30));
		for (int32 I = 0; I < 10; ++I)
			AddBox(false, FVector(0, -135 + I * 30, 25), FVector(298, 30, 10));
		if (bReinforced) for (float Y : {-148.f,148.f})
			AddBox(true, FVector(0, Y, 14), FVector(298, 4, 27));
		for (float X : {-126.0f, 0.0f, 126.0f}) AddBox(false, FVector(X, 0, 10), FVector(18, 288, 19));
		for (float Edge : {-145.0f, 145.0f})
		{
			AddBox(true, FVector(0, Edge, 25), FVector(295, 7, 8));
			AddBox(true, FVector(Edge, 0, 25), FVector(7, 295, 8));
		}
		for (float X : {-129.0f, 129.0f}) for (float Y : {-129.0f, 129.0f})
		{
			AddBox(true, FVector(X, Y, 31), FVector(17, 17, 4));
			AddBox(true, FVector(X, Y, 34), FVector(5, 5, 3));
		}
		break;
	case EOutlandsBuildPiece::Wall:
		// A destroyed bay is a real opening for movement, sight, tools and shots.
		// Only the sill and header survive across the opening.
		for (int32 Bay = 0; Bay < WallBays; ++Bay)
		{
			if (Record.BreachMask & (1 << Bay)) continue;
			const float X = (Bay - 2) * 60.f;
			SetCollider(Bay, FVector(X,0,150), FVector(60,24,300));
			for (float Side : {-1.f,1.f})
				AddBox(false, FVector(X+Side*15, Side, 150), FVector(30, 12, 298));
			for (const float Z : {39.f,245.f})
			{
				AddBox(false, FVector(X, -9, Z), FVector(60, 6, 16));
				AddBox(true, FVector(X-17, -13, Z), FVector(3, 2, 3));
				AddBox(true, FVector(X+17, -13, Z), FVector(3, 2, 3));
			}
			if (bReinforced)
			{
				for (float Z : {58.f,150.f,242.f})
					AddBox(true, FVector(X,-14,Z), FVector(59,3,90));
				for (int32 I=0; I<6; ++I)
					AddBox(true,FVector(X-25+I*10,-16,150),FVector(4,4,272));
			}
		}
		AddBox(false, FVector(0, 0, 6), FVector(300, 24, 12));
		AddBox(false, FVector(0, 0, 290), FVector(300, 24, 20));
		SetCollider(5, FVector(0,0,6), FVector(300,24,12));
		SetCollider(6, FVector(0,0,290), FVector(300,24,20));
		break;
	case EOutlandsBuildPiece::Doorway:
		// 160 cm clear opening, 235 cm high: no invisible full-wall collision.
		SetCollider(0, FVector(-115, 0, 125), FVector(70, 26, 250));
		SetCollider(1, FVector(115, 0, 125), FVector(70, 26, 250));
		SetCollider(2, FVector(0, 0, 275), FVector(300, 30, 50));
		SetCollider(3, FVector(-80, 0, 123), FVector(10, 32, 246));
		SetCollider(4, FVector(80, 0, 123), FVector(10, 32, 246));
		for (float Sign : {-1.0f, 1.0f})
		{
			for (int32 I = 0; I < 3; ++I)
				AddBox(false, FVector(Sign * (91 + I * 24), 0, 121), FVector(21, 14, 240));
			AddBox(false, FVector(Sign * 80, -4, 121), FVector(13, 27, 242));
			AddBox(true, FVector(Sign * 80, -19, 122), FVector(7, 5, 244));
			for (float Z : {25.0f, 222.0f}) AddBox(true, FVector(Sign * 80, -23, Z), FVector(5, 5, 5));
		}
		for (int32 I = 0; I < 4; ++I)
			AddBox(false, FVector(0, 0, 250 + I * 13), FVector(296, 15, 11));
		if (bReinforced) for (float X : {-115.f,115.f})
			AddBox(true,FVector(X,-12,130),FVector(55,4,223));
		AddBox(true, FVector(0, -15, 248), FVector(168, 8, 10));
		AddBox(true, FVector(0, -15, 295), FVector(296, 8, 7));
		break;
	case EOutlandsBuildPiece::Door:
	{
		// Colliders ride DoorPivot (instant); art rides DoorVisualPivot (swings in Tick).
		const FRotator HingeYaw(0, Record.bDoorOpen ? DoorOpenYaw : 0.0f, 0);
		DoorPivot->SetRelativeLocation(FVector(-79, 0, 0));
		DoorPivot->SetRelativeRotation(HingeYaw);
		DoorVisualPivot->SetRelativeLocation(FVector(-79, 0, 0));
		DoorVisualPivot->SetRelativeRotation(HingeYaw);
		SetCollider(0, FVector(79, 0, 113), FVector(156, 12, 226));
		SetCollider(1, FVector(137, -9, 112), FVector(12, 8, 15));
		FitPart(DoorTimberVisual, FVector(79,0,113), FVector(150,11,224), FQuat::Identity);
		if (bReinforced)
		{
			for (float Z : {68.f,154.f})
				AddBox(true,FVector(79,-7,Z),FVector(143,3,80),FRotator::ZeroRotator,true);
			for (int32 I=0;I<12;++I)
				AddBox(true,FVector(13+I*12,-9,111),FVector(6,3,158),FRotator::ZeroRotator,true);
		}
		for (float Z : {29.0f, 111.0f, 195.0f})
			AddBox(true, FVector(79, -8, Z), FVector(154, 6, 11), FRotator::ZeroRotator, true);
		AddBeam(true, FVector(15, -12, 35), FVector(142, -12, 188), 7, 4, true);
		for (float Z : {42.0f, 181.0f})
		{
			AddBox(true, FVector(8, -12, Z), FVector(17, 7, 22), FRotator::ZeroRotator, true);
			AddBox(true, FVector(8, -17, Z), FVector(5, 4, 5), FRotator::ZeroRotator, true);
		}
		AddBox(true, FVector(137, -13, 112), FVector(24, 5, 24), FRotator::ZeroRotator, true);
		AddBox(true, FVector(142, -20, 112), FVector(20, 9, 5), FRotator::ZeroRotator, true);
		if (bLocked)
		{
			AddBox(true,FVector(137,-24,101),13*FVector(1,.65f,1.35f), FRotator::ZeroRotator, true);
			AddBox(true,FVector(137,-24,112),FVector(7,4,12), FRotator::ZeroRotator, true);
		}
		if (Record.bDoorOpen && !bIsPreview)
		{
			Parts[0]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Parts[1]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		break;
	}
	case EOutlandsBuildPiece::Floor:
		SetCollider(0, FVector::ZeroVector, FVector(300, 300, 24));
		for (int32 I = 0; I < 7; ++I)
			AddBox(false, FVector(0, -127 + I * 42, 6), FVector(294, 39, 11));
		for (float X : {-125.0f, 0.0f, 125.0f}) AddBox(false, FVector(X, 0, -7), FVector(17, 288, 10));
		for (float Edge : {-145.0f, 145.0f}) AddBox(true, FVector(0, Edge, 0), FVector(295, 6, 18));
		if (bReinforced) for (float Edge : {-79.f,79.f})
			AddBox(true,FVector(0,Edge,-13),FVector(297,12,7));
		break;
	case EOutlandsBuildPiece::Stairs:
		for (int32 I = 0; I < 10; ++I)
		{
			const float X = -135.0f + I * 30.0f;
			const float Height = (I + 1) * 30.0f;
			SetCollider(I, FVector(X, 0, Height * 0.5f), FVector(30, 270, Height));
			AddBox(false, FVector(X, 0, Height - 5), FVector(29, 245, 9));
			AddBox(true, FVector(X + 13, 0, Height), FVector(4, 245, 3));
			for (float Y : {-110.0f, 110.0f}) AddBox(true, FVector(X, Y, Height - 13), FVector(17, 7, 7));
		}
		// Ten tread colliders provide the walkable rise; open stringers have no invisible side walls.
		if (bReinforced) for (int32 I=0; I<10; ++I)
			AddBox(true,FVector(-149+I*30,0,15+I*30),FVector(3,241,29));
		for (float Y : {-132.0f, 132.0f})
		{
			AddBeam(false, FVector(-147, Y, 4), FVector(147, Y, 298), 18, 22);
			AddBeam(true, FVector(-145, Y + (Y < 0 ? -9 : 9), 13), FVector(145, Y + (Y < 0 ? -9 : 9), 297), 5, 5);
		}
		break;
	case EOutlandsBuildPiece::Storage:
		SetCollider(0, FVector(0, 0, 48), FVector(120, 85, 96));
		if (UStaticMesh* CrateMesh = StorageCrateVisual->GetStaticMesh())
		{
			const FBoxSphereBounds Bounds = CrateMesh->GetBounds();
			const FVector Diameter = Bounds.BoxExtent * 2.0f;
			const FVector Scale(118.0f / FMath::Max(1.0f, Diameter.X),
				84.0f / FMath::Max(1.0f, Diameter.Y), 96.0f / FMath::Max(1.0f, Diameter.Z));
			CrateBaseScale = Scale;
			CrateBaseLocation = FVector(0, 0, 48) - Bounds.Origin * Scale;
			StorageCrateVisual->SetRelativeScale3D(CrateBaseScale);
			StorageCrateVisual->SetRelativeLocation(CrateBaseLocation);
			StorageCrateVisual->SetHiddenInGame(false);
			StorageCrateVisual->SetVisibility(true);
		}
		else
		{
			for (float Y : {-40.0f, 40.0f}) for (int32 I = 0; I < 5; ++I)
				AddBox(false, FVector(0, Y, 11 + I * 18), FVector(116, 7, 16));
			for (float X : {-56.0f, 56.0f}) for (int32 I = 0; I < 5; ++I)
				AddBox(false, FVector(X, 0, 11 + I * 18), FVector(7, 78, 16));
			for (int32 I = 0; I < 3; ++I) AddBox(false, FVector(0, -28 + I * 28, 96), FVector(120, 25, 8));
		}
		for (float X : {-45.0f, 45.0f})
		{
			AddBox(true, FVector(X, -44, 48), FVector(8, 5, 90));
			AddBox(true, FVector(X, 44, 48), FVector(8, 5, 90));
		}
		AddBox(true, FVector(0, -48, 57), FVector(39, 5, 28));
		AddBox(true, FVector(0, -52, 57), FVector(8, 4, 10));
		if (bLocked) AddBox(true,FVector(0,-54,49), FVector(15,8,15));
		if (bReinforced) for (float Edge : {-25.f,25.f}) AddBox(true,FVector(Edge,0,97),FVector(9,86,4));
		for (float X : {-15.0f, 15.0f}) AddBox(true, FVector(X, -52, 57), FVector(4, 4, 4));
		break;
	case EOutlandsBuildPiece::Workbench:
		SetCollider(0, FVector(0, 0, 91), FVector(200, 90, 18));
		for (int32 I = 0; I < 4; ++I)
		{
			const FVector Leg(I < 2 ? -82.0f : 82.0f, I % 2 == 0 ? -35.0f : 35.0f, 43);
			SetCollider(I + 1, Leg + FVector(0, 0, 2), FVector(16, 16, 90));
			if (bReinforced) AddBox(true, Leg, FVector(17, 17, 86));
		}
		SetCollider(5, FVector(0, 35, 125), FVector(190, 12, 70));
		FitPart(BenchArt, FVector(0,0,50), FVector(90,200,100), FRotator(0,90,0).Quaternion());
		for (float Y : {-40.0f, 40.0f}) AddBox(true, FVector(0, Y, 78), FVector(193, 8, 10));
		for (int32 I = 0; I < 4; ++I)
			AddBox(false, FVector(0, 38, 101 + I * 18), FVector(183, 8, 15));
		for (float X : {-94.0f, 94.0f}) AddBox(true, FVector(X, 38, 125), FVector(7, 12, 71));
		AddBox(true, FVector(-53, -28, 110), FVector(39, 26, 17));
		AddBox(true, FVector(-69, -28, 120), FVector(7, 26, 17));
		AddBox(true, FVector(-37, -28, 120), FVector(7, 26, 17));
		AddBox(true, FVector(33, 29, 135), FVector(35, 5, 22));
		AddBox(true, FVector(33, 24, 135), FVector(9, 5, 9));
		break;
	default:
		break;
	}
	// A rebuild mid-settle keeps the current settle pose on the fresh batches.
	if (SettleStartedAt >= 0.0)
	{
		ApplySettle(EaseOutBack(GetSettleAlpha()));
	}
}

void AOutlandsBuilding::MarkWorldDirty() const
{
	if (const UWorld* World = GetWorld())
	{
		if (AGameModeBase* Mode = World->GetAuthGameMode())
		{
			if (UOutlandsSurvivalComponent* Survival = Mode->FindComponentByClass<UOutlandsSurvivalComponent>())
			{
				Survival->MarkDirty();
				return;
			}
		}
		if (APlayerController* Controller = World->GetFirstPlayerController())
		{
			if (UOutlandsSurvivalComponent* Survival = Controller->FindComponentByClass<UOutlandsSurvivalComponent>())
			{
				Survival->MarkDirty();
			}
		}
	}
}

// --- Debris ---------------------------------------------------------------------

AOutlandsBuildDebris::AOutlandsBuildDebris()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	bNetLoadOnClient = false;
	SetCanBeDamaged(false);
	USceneComponent* DebrisRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DebrisRoot"));
	SetRootComponent(DebrisRoot);
	for (int32 Index = 0; Index < MaxChunks; ++Index)
	{
		UStaticMeshComponent* Chunk = CreateDefaultSubobject<UStaticMeshComponent>(FName(*FString::Printf(TEXT("Chunk_%02d"), Index)));
		Chunk->SetupAttachment(DebrisRoot);
		Chunk->SetMobility(EComponentMobility::Movable);
		Chunk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Chunk->SetCanEverAffectNavigation(false);
		Chunk->SetCastShadow(false);
		Chunk->SetHiddenInGame(true);
		Chunk->SetVisibility(false);
		Chunks.Add(Chunk);
	}
}

float AOutlandsBuildDebris::GetAge() const
{
	const UWorld* World = GetWorld();
	return (LaunchedAt < 0.0 || !World) ? -1.0f : static_cast<float>(World->GetTimeSeconds() - LaunchedAt);
}

void AOutlandsBuildDebris::Launch(const FVector& Center, const FVector& Extent, bool bMetal, int32 Count,
	UStaticMesh* Mesh, UMaterialInterface* Timber, UMaterialInterface* Metal)
{
	const UWorld* World = GetWorld();
	if (!World || !Mesh)
	{
		Destroy();
		return;
	}
	LaunchedAt = World->GetTimeSeconds();
	ActiveChunks = FMath::Clamp(Count, 0, MaxChunks);
	ChunkScales.SetNum(ActiveChunks);
	FRandomStream Rng(static_cast<int32>(FMath::Abs(Center.X * 7.0f + Center.Y * 13.0f + Center.Z * 3.0f)));
	const FVector Spread(FMath::Max(20.0f, Extent.X * 0.6f), FMath::Max(20.0f, Extent.Y * 0.6f), FMath::Max(10.0f, Extent.Z));
	for (int32 Index = 0; Index < ActiveChunks; ++Index)
	{
		UStaticMeshComponent* Chunk = Chunks[Index];
		// Furniture throws mostly scrap, structure mostly split timber; every piece mixes both.
		const bool bChunkMetal = bMetal ? (Index % 3 != 0) : (Index % 3 == 2);
		const FVector Size = bChunkMetal ?
			FVector(Rng.FRandRange(12.0f, 24.0f), Rng.FRandRange(9.0f, 18.0f), Rng.FRandRange(2.0f, 4.0f)) :
			FVector(Rng.FRandRange(28.0f, 56.0f), Rng.FRandRange(7.0f, 13.0f), Rng.FRandRange(4.0f, 7.0f));
		const FVector Source=Mesh->GetBoundingBox().GetSize();
		// The authored fragments run down local Y and the dismantling
		// collision proxies have equal axes. Preserve their actual dimensions.
		const FVector Shape=Source.Y>Source.X ? FVector(Size.Y,Size.X*1.65f,Size.Z) : Size;
		ChunkScales[Index] = Shape / Source;
		Chunk->SetStaticMesh(Mesh);
		Chunk->SetMaterial(0, bChunkMetal ? Metal : Timber);
		const FVector Offset(Rng.FRandRange(-1.0f, 1.0f) * Spread.X, Rng.FRandRange(-1.0f, 1.0f) * Spread.Y,
			Rng.FRandRange(-0.6f, 0.8f) * Spread.Z);
		Chunk->SetRelativeLocation(Offset);
		Chunk->SetRelativeRotation(FRotator(Rng.FRandRange(-30.0f, 30.0f), Rng.FRandRange(0.0f, 360.0f), Rng.FRandRange(-30.0f, 30.0f)));
		Chunk->SetRelativeScale3D(ChunkScales[Index]);
		Chunk->SetHiddenInGame(false);
		Chunk->SetVisibility(true);
		// Physics bodies: they bounce off the ground and structures but never block pawns, aim traces or placement overlaps.
		Chunk->SetCollisionObjectType(ECC_PhysicsBody);
		Chunk->SetCollisionResponseToAllChannels(ECR_Ignore);
		Chunk->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Chunk->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Chunk->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Chunk->SetNotifyRigidBodyCollision(false);
		Chunk->SetSimulatePhysics(true); // Detaches from the root with its world transform kept.
		Chunk->SetEnableGravity(true);
		Chunk->SetLinearDamping(0.35f);
		Chunk->SetAngularDamping(0.6f);
		FVector Away(Offset.X, Offset.Y, 0.0f);
		if (!Away.Normalize())
		{
			Away = FVector(Rng.FRandRange(-1.0f, 1.0f), Rng.FRandRange(-1.0f, 1.0f), 0.0f).GetSafeNormal();
		}
		Chunk->SetPhysicsLinearVelocity(Away * Rng.FRandRange(170.0f, 360.0f) + FVector(0, 0, Rng.FRandRange(220.0f, 430.0f)));
		Chunk->SetPhysicsAngularVelocityInDegrees(FVector(Rng.FRandRange(-360.0f, 360.0f), Rng.FRandRange(-360.0f, 360.0f), Rng.FRandRange(-360.0f, 360.0f)));
	}
}

void AOutlandsBuildDebris::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Age = GetAge();
	if (Age < 0.0f)
	{
		return;
	}
	if (Age >= DebrisSeconds + DebrisFadeSeconds)
	{
		Destroy();
		return;
	}
	if (Age >= DebrisSeconds)
	{
		const float Shrink = 1.0f - (Age - DebrisSeconds) / DebrisFadeSeconds;
		for (int32 Index = 0; Index < ActiveChunks; ++Index)
		{
			UStaticMeshComponent* Chunk = Chunks[Index];
			if (!bFrozen)
			{
				Chunk->SetSimulatePhysics(false);
				Chunk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
			Chunk->SetWorldScale3D(ChunkScales[Index] * FMath::Max(0.02f, Shrink));
		}
		bFrozen = true;
	}
	else
	{
		for (int32 Index = 0; Index < ActiveChunks; ++Index)
		{
			// A chunk that slipped through the terrain is pulled out of the simulation early.
			if (Chunks[Index]->GetComponentLocation().Z < GetActorLocation().Z - 3000.0f)
			{
				Chunks[Index]->SetSimulatePhysics(false);
				Chunks[Index]->SetHiddenInGame(true);
			}
		}
	}
}
