#include "Outlands/OutlandsConstructionComponent.h"

#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Rylra/RylraFieldComponent.h"
#include "Rylra/RylraMeadow.h"
#include "Rylra/RylraSupportProfile.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsConstructionComponent)

namespace
{
	constexpr float Grid = AOutlandsBuilding::GridSize;
	constexpr float PositionTolerance = 24.0f;

	bool IsSlab(EOutlandsBuildPiece Piece)
	{
		return Piece == EOutlandsBuildPiece::Foundation || Piece == EOutlandsBuildPiece::Floor;
	}

	bool IsWall(EOutlandsBuildPiece Piece)
	{
		return Piece == EOutlandsBuildPiece::Wall || Piece == EOutlandsBuildPiece::Doorway;
	}

	bool IsFurniture(EOutlandsBuildPiece Piece)
	{
		return Piece == EOutlandsBuildPiece::Storage || Piece == EOutlandsBuildPiece::Workbench || Piece == EOutlandsBuildPiece::Stairs;
	}

	float FlatDistance(const FVector& A, const FVector& B)
	{
		return FVector::Dist2D(A, B);
	}

	FVector SnappedXY(const FVector& Point)
	{
		return FVector(FMath::GridSnap(Point.X, Grid), FMath::GridSnap(Point.Y, Grid), Point.Z);
	}

	FVector EdgeFromPoint(const AOutlandsBuilding* Building, const FVector& Point)
	{
		FVector Local = Building->GetActorTransform().InverseTransformPosition(Point);
		if (FMath::Abs(Local.X) < 10.0f && FMath::Abs(Local.Y) < 10.0f)
		{
			Local.Y = 1.0f;
		}
		if (FMath::Abs(Local.X) > FMath::Abs(Local.Y))
		{
			return FVector(FMath::Sign(Local.X), 0, 0);
		}
		return FVector(0, FMath::Sign(Local.Y), 0);
	}

	FBox PieceBox(const FTransform& Transform, EOutlandsBuildPiece Piece)
	{
		FVector Center(0, 0, 65);
		FVector Extent(140, 140, 60);
		switch (Piece)
		{
		case EOutlandsBuildPiece::Wall:
		case EOutlandsBuildPiece::Doorway: Center.Z = 155; Extent = FVector(145, 17, 145); break;
		case EOutlandsBuildPiece::Door: Center.Z = 115; Extent = FVector(76, 7, 109); break;
		case EOutlandsBuildPiece::Stairs: Center.Z = 155; Extent = FVector(145, 135, 145); break;
		case EOutlandsBuildPiece::Storage: Center.Z = 55; Extent = FVector(58, 40, 50); break;
		case EOutlandsBuildPiece::Workbench: Center.Z = 55; Extent = FVector(95, 42, 50); break;
		default: break;
		}
		const FVector XAxis = Transform.GetUnitAxis(EAxis::X).GetAbs();
		const FVector YAxis = Transform.GetUnitAxis(EAxis::Y).GetAbs();
		const FVector RotatedExtent(XAxis.X * Extent.X + YAxis.X * Extent.Y,
			XAxis.Y * Extent.X + YAxis.Y * Extent.Y, Extent.Z);
		return FBox::BuildAABB(Transform.TransformPosition(Center), RotatedExtent);
	}

	bool IsAllowedJoint(const FTransform& A, EOutlandsBuildPiece APiece, const FTransform& B, EOutlandsBuildPiece BPiece)
	{
		const FVector APos = A.GetLocation();
		const FVector BPos = B.GetLocation();
		if ((APiece == EOutlandsBuildPiece::Door && BPiece == EOutlandsBuildPiece::Doorway) ||
			(APiece == EOutlandsBuildPiece::Doorway && BPiece == EOutlandsBuildPiece::Door))
		{
			return FlatDistance(APos, BPos) < PositionTolerance;
		}
		if (IsWall(APiece) && IsWall(BPiece) && FlatDistance(APos, BPos) > 150.0f)
		{
			return true; // Perpendicular walls meet at a corner.
		}
		// The top riser meets the outside face of a wall directly below the
		// landing. Their conservative overlap boxes intersect by a few cm.
		// Require the actual edge joint so a sideways or offset flight still fails.
		if ((APiece==EOutlandsBuildPiece::Stairs && BPiece==EOutlandsBuildPiece::Wall) ||
			(BPiece==EOutlandsBuildPiece::Stairs && APiece==EOutlandsBuildPiece::Wall))
		{
			const FTransform& Stair=APiece==EOutlandsBuildPiece::Stairs ? A : B;
			const FTransform& Wall=APiece==EOutlandsBuildPiece::Wall ? A : B;
			const FVector Top=Stair.TransformPosition(FVector(Grid*.5f,0,0));
			return Top.Equals(Wall.GetLocation(),1.f)
				&& FMath::Abs(FVector::DotProduct(Stair.GetUnitAxis(EAxis::X),Wall.GetUnitAxis(EAxis::Y)))>.999;
		}
		if (IsSlab(APiece) && (IsWall(BPiece) || IsFurniture(BPiece)) &&
			FMath::Abs(BPos.Z - APos.Z - AOutlandsBuilding::GetSurfaceOffset(APiece)) < PositionTolerance)
		{
			return true; // A wall, stair, or furnishing meets its supporting slab.
		}
		if (IsSlab(BPiece) && (IsWall(APiece) || IsFurniture(APiece)) &&
			FMath::Abs(APos.Z - BPos.Z - AOutlandsBuilding::GetSurfaceOffset(BPiece)) < PositionTolerance)
		{
			return true;
		}
		if (APiece == EOutlandsBuildPiece::Floor && IsWall(BPiece) &&
			FMath::Abs(APos.Z - BPos.Z - Grid) < PositionTolerance)
		{
			return true;
		}
		if (BPiece == EOutlandsBuildPiece::Floor && IsWall(APiece) &&
			FMath::Abs(BPos.Z - APos.Z - Grid) < PositionTolerance)
		{
			return true;
		}
		return false;
	}
}

UOutlandsConstructionComponent::UOutlandsConstructionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	StatusText = TEXT("Press F to build.");
}

void UOutlandsConstructionComponent::BeginPlay()
{
	Super::BeginPlay();
	if (TActorIterator<ARylraMeadow> Meadow(GetWorld()); Meadow)
	{
		SupportProfile=LoadObject<URylraSupportProfile>(nullptr,TEXT("/Game/Rylra/Horizon/Systems/DA_StationSupport.DA_StationSupport"));
		ensure(SupportProfile && SupportProfile->Colors && SupportProfile->JointLoss>0 && SupportProfile->BaseStrength>SupportProfile->JointLoss);
	}
}

void UOutlandsConstructionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(PreviewBuilding))
	{
		PreviewBuilding->Destroy();
	}
	Super::EndPlay(EndPlayReason);
}

void UOutlandsConstructionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdatePreview();
}

void UOutlandsConstructionComponent::ToggleBuildMode()
{
	bIsBuildMode = !bIsBuildMode;
	if (bIsBuildMode && !IsValid(PreviewBuilding) && GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		PreviewBuilding = GetWorld()->SpawnActor<AOutlandsBuilding>(AOutlandsBuilding::StaticClass(), FTransform::Identity, Params);
		if (PreviewBuilding)
		{
			PreviewBuilding->SetPreviewState(true, false);
			PreviewBuilding->SetActorHiddenInGame(true);
		}
	}
	if (PreviewBuilding)
	{
		PreviewBuilding->SetActorHiddenInGame(!bIsBuildMode);
	}
	StatusText = bIsBuildMode ? TEXT("Aim at terrain or a structure.") : TEXT("Press F to build.");
	UpdatePreview();
}

void UOutlandsConstructionComponent::CyclePiece()
{
	SelectPiece(static_cast<EOutlandsBuildPiece>((static_cast<int32>(SelectedPiece) + 1) % 8));
}

void UOutlandsConstructionComponent::SelectPiece(EOutlandsBuildPiece Piece)
{
	if (static_cast<uint8>(Piece) > static_cast<uint8>(EOutlandsBuildPiece::Workbench)) return;
	SelectedPiece = Piece;
	UpdatePreview();
}

void UOutlandsConstructionComponent::RotatePreview()
{
	RotationQuarterTurns = (RotationQuarterTurns + 1) % 4;
	UpdatePreview();
}

bool UOutlandsConstructionComponent::ConfirmPlacement()
{
	UpdatePreview();
	if (!bIsBuildMode || !bHasPreview)
	{
		StatusText = TEXT("Aim at a valid build surface.");
		NotifyPlacementRejected();
		return false;
	}
	return PlacePieceAtTransform(PreviewTransform, SelectedPiece);
}

bool UOutlandsConstructionComponent::PlacePieceAtTransform(const FTransform& Transform, EOutlandsBuildPiece Piece)
{
	UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	FString Reason;
	if (!ValidatePlacementInternal(Transform, Piece, &Reason))
	{
		StatusText = MoveTemp(Reason);
		NotifyPlacementRejected();
		return false;
	}
	UOutlandsSurvivalComponent* Survival = FindSurvival();
	const TMap<FName, int32> Cost = GetPieceCost(Piece);
	if (!Survival || !Survival->CanAfford(Cost))
	{
		StatusText = TEXT("Not enough building materials.");
		NotifyPlacementRejected();
		return false;
	}

	if (auto* Player = Cast<AOutlandsPlayerController>(GetOwner()))
	{
		if (!Player->HasAuthority())
		{
			const int32 Turn = FMath::RoundToInt(Transform.Rotator().Yaw / 90.f);
			Player->ServerBuild(Piece,Transform.GetLocation(),uint8((Turn+4)%4));
			StatusText = TEXT("Checking placement...");
			return true;
		}
		if (!Player->CanAct()) return false;
	}
	FOutlandsBuildingRecord NewRecord;
	NewRecord.Id = FGuid::NewGuid();
	NewRecord.Piece = Piece;
	NewRecord.Transform = Transform;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AOutlandsBuilding* Building = GetWorld()->SpawnActor<AOutlandsBuilding>(AOutlandsBuilding::StaticClass(), Transform, Params);
	if (!Building)
	{
		StatusText = TEXT("Could not place the piece.");
		NotifyPlacementRejected();
		return false;
	}
	Building->ConfigureFromRecord(NewRecord);
	if (!Survival->TrySpendItems(Cost))
	{
		Building->Destroy();
		StatusText = TEXT("Not enough building materials.");
		NotifyPlacementRejected();
		return false;
	}
	Survival->MarkDirty();
	StatusText = FString::Printf(TEXT("Built %s."), *GetPieceDisplayName(Piece));
	if (Bus) Bus->OnPiecePlaced.Broadcast(Building, static_cast<uint8>(Piece), Transform);
	// WS3: the art drops the last 22 cm into place; colliders already sit at Transform.
	Building->PlayPlacementSettle();
	LastPlacedAt = WorldTime();
	return true;
}

void UOutlandsConstructionComponent::NotifyPlacementRejected()
{
	LastRejectedAt = WorldTime();
	if (IsValid(PreviewBuilding)) PreviewBuilding->FlashInvalid(InvalidFlashSeconds);
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnPlacementRejected.Broadcast();
}

double UOutlandsConstructionComponent::WorldTime() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

bool UOutlandsConstructionComponent::DemolishTarget()
{
	FHitResult Hit;
	AOutlandsBuilding* Building = TraceView(Hit) && Hit.Distance <= InteractionRange ? Cast<AOutlandsBuilding>(Hit.GetActor()) : nullptr;
	return DemolishBuilding(Building);
}

void UOutlandsConstructionComponent::ReceiveBuildResult(bool bPlaced, bool bRemoved, const FString& Message)
{
	StatusText = Message;
	if (bPlaced) LastPlacedAt = WorldTime();
	else if (bRemoved) LastDismantledAt = WorldTime();
	else NotifyPlacementRejected();
}

void UOutlandsConstructionComponent::FindDependents(const AOutlandsBuilding* Lost, TArray<AOutlandsBuilding*>& Falling) const
{
	// Use the same load paths as placement, including alternate support from
	// a neighbour. Never remove unrelated structures on an uneven foundation.
	TMap<const AOutlandsBuilding*, int32> Before, After;
	for (TActorIterator<AOutlandsBuilding> It(GetWorld()); It; ++It)
	{
		if (*It == Lost || It->IsPreview()) continue;
		const auto Record = It->GetRecord();
		if (Record.Piece == EOutlandsBuildPiece::Foundation) continue;
		if (!FindSupport(Record.Transform, Record.Piece, Lost, After)
			&& FindSupport(Record.Transform, Record.Piece, nullptr, Before))
			Falling.Add(*It);
	}
}

bool UOutlandsConstructionComponent::DemolishBuilding(AOutlandsBuilding* Building)
{
	if (!IsValid(Building) || Building->IsPreview())
	{
		StatusText = TEXT("Aim at a nearby built piece to dismantle it.");
		return false;
	}
	if (const APlayerController* Controller = Cast<APlayerController>(GetOwner()))
	{
		if (!Controller->GetPawn() || FVector::Dist(Controller->GetPawn()->GetActorLocation(), Building->GetActorLocation()) > InteractionRange)
		{
			StatusText = TEXT("Move closer to dismantle the piece.");
			return false;
		}
	}
	if (auto* Player = Cast<AOutlandsPlayerController>(GetOwner()); Player && !Player->HasAuthority())
	{
		Player->ServerStructure(ERylraStructureAction::Dismantle,Building);
		StatusText = TEXT("Checking supports...");
		return true;
	}
	UOutlandsSurvivalComponent* Survival = FindSurvival();
	if (Building->IsSecured())
	{
		StatusText = TEXT("Remove the lock before dismantling.");
		return false;
	}
	if (Building->GetRecord().Piece == EOutlandsBuildPiece::Storage &&
		Survival && !Survival->IsStorageEmpty(Building->GetRecord().Id))
	{
		StatusText = TEXT("Empty storage before dismantling it.");
		return false;
	}
	TArray<AOutlandsBuilding*> Falling;
	FindDependents(Building, Falling);
	if (!Falling.IsEmpty())
	{
		StatusText = TEXT("Remove attached pieces before dismantling their support.");
		return false;
	}
	const FString Name = GetPieceDisplayName(Building->GetRecord().Piece);
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this))
	{
		const EOutlandsBuildPiece DismantledPiece = Building->GetRecord().Piece;
		FVector Center, Extent;
		Building->GetActorBounds(false, Center, Extent);
		Bus->OnPieceDismantled.Broadcast(Center, DismantledPiece == EOutlandsBuildPiece::Storage || DismantledPiece == EOutlandsBuildPiece::Workbench);
	}
	// WS3: timber/metal chunks, dust and the debris sound come from the piece itself (Outlands.Construction.DebrisCount / LocalFeedback).
	Building->PlayDismantleDebris();
	if (auto* Field = GetOwner()->FindComponentByClass<URylraFieldComponent>()) Field->ForgetBuilding(Building->GetRecord().Id);
	LastDismantledAt = WorldTime();
	Building->Destroy();
	TargetBuilding = nullptr;
	if (Survival)
	{
		Survival->MarkDirty();
	}
	StatusText = FString::Printf(TEXT("Dismantled %s."), *Name);
	return true;
}

bool UOutlandsConstructionComponent::ValidatePlacement(const FTransform& Transform, EOutlandsBuildPiece Piece) const
{
	return ValidatePlacementInternal(Transform, Piece, nullptr);
}

FString UOutlandsConstructionComponent::GetPieceDisplayName(EOutlandsBuildPiece Piece)
{
	switch (Piece)
	{
	case EOutlandsBuildPiece::Foundation: return TEXT("Foundation");
	case EOutlandsBuildPiece::Wall: return TEXT("Wall");
	case EOutlandsBuildPiece::Doorway: return TEXT("Doorway");
	case EOutlandsBuildPiece::Door: return TEXT("Door");
	case EOutlandsBuildPiece::Floor: return TEXT("Floor");
	case EOutlandsBuildPiece::Stairs: return TEXT("Stairs");
	case EOutlandsBuildPiece::Storage: return TEXT("Storage");
	case EOutlandsBuildPiece::Workbench: return TEXT("Workbench");
	default: return TEXT("Unknown piece");
	}
}

TMap<FName, int32> UOutlandsConstructionComponent::GetPieceCost(EOutlandsBuildPiece Piece)
{
	TMap<FName, int32> Cost;
	switch (Piece)
	{
	case EOutlandsBuildPiece::Foundation: Cost.Add(TEXT("Timber"), 8); Cost.Add(TEXT("Scrap"), 2); Cost.Add(TEXT("Stone"), 4); break;
	case EOutlandsBuildPiece::Wall: Cost.Add(TEXT("Timber"), 6); Cost.Add(TEXT("Scrap"), 1); break;
	case EOutlandsBuildPiece::Doorway: Cost.Add(TEXT("Timber"), 6); Cost.Add(TEXT("Scrap"), 2); break;
	case EOutlandsBuildPiece::Door: Cost.Add(TEXT("Timber"), 4); Cost.Add(TEXT("Scrap"), 2); Cost.Add(TEXT("Components"), 1); break;
	case EOutlandsBuildPiece::Floor: Cost.Add(TEXT("Timber"), 6); Cost.Add(TEXT("Scrap"), 1); break;
	case EOutlandsBuildPiece::Stairs: Cost.Add(TEXT("Timber"), 8); Cost.Add(TEXT("Scrap"), 3); break;
	case EOutlandsBuildPiece::Storage: Cost.Add(TEXT("Timber"), 5); Cost.Add(TEXT("Scrap"), 3); Cost.Add(TEXT("Components"), 1); break;
	case EOutlandsBuildPiece::Workbench: Cost.Add(TEXT("Timber"), 8); Cost.Add(TEXT("Scrap"), 4); Cost.Add(TEXT("Components"), 2); break;
	default: break;
	}
	return Cost;
}

bool UOutlandsConstructionComponent::TraceView(FHitResult& OutHit) const
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	if (!Controller || !GetWorld())
	{
		return false;
	}
	FVector Eye;
	FRotator View;
	Controller->GetPlayerViewPoint(Eye, View);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OutlandsConstructionView), false);
	if (Controller->GetPawn())
	{
		Query.AddIgnoredActor(Controller->GetPawn());
	}
	if (PreviewBuilding)
	{
		Query.AddIgnoredActor(PreviewBuilding);
	}
	return GetWorld()->LineTraceSingleByChannel(OutHit, Eye, Eye + View.Vector() * PlacementRange, ECC_Visibility, Query);
}

bool UOutlandsConstructionComponent::TraceGround(const FVector& Location, FHitResult& OutHit) const
{
	if (!GetWorld())
	{
		return false;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OutlandsConstructionGround), false);
	for (TActorIterator<AOutlandsBuilding> It(GetWorld()); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}
	if (const APlayerController* Controller = Cast<APlayerController>(GetOwner()))
	{
		if (Controller->GetPawn())
		{
			Query.AddIgnoredActor(Controller->GetPawn());
		}
	}
	return GetWorld()->LineTraceSingleByChannel(OutHit, Location + FVector(0, 0, 350),
		Location - FVector(0, 0, 1500), ECC_Visibility, Query);
}

FTransform UOutlandsConstructionComponent::SnapFromHit(const FHitResult& Hit, EOutlandsBuildPiece Piece) const
{
	const AOutlandsBuilding* HitBuilding = Cast<AOutlandsBuilding>(Hit.GetActor());
	if (HitBuilding && HitBuilding->IsPreview())
	{
		HitBuilding = nullptr;
	}
	const EOutlandsBuildPiece HitPiece = HitBuilding ? HitBuilding->GetRecord().Piece : EOutlandsBuildPiece::Foundation;
	FVector Location = SnappedXY(Hit.ImpactPoint);
	float Yaw = RotationQuarterTurns * 90.0f;

	if (Piece == EOutlandsBuildPiece::Foundation)
	{
		if (HitBuilding && IsSlab(HitPiece))
		{
			const FVector Edge = EdgeFromPoint(HitBuilding, Hit.ImpactPoint);
			Location = HitBuilding->GetActorTransform().TransformPosition(Edge * Grid);
		}
		FHitResult Ground;
		if (TraceGround(Location, Ground))
		{
			Location.Z = Ground.ImpactPoint.Z;
		}
	}
	else if (Piece == EOutlandsBuildPiece::Wall || Piece == EOutlandsBuildPiece::Doorway)
	{
		if (HitBuilding && IsSlab(HitPiece))
		{
			const FVector Edge = EdgeFromPoint(HitBuilding, Hit.ImpactPoint);
			Location = HitBuilding->GetActorTransform().TransformPosition(Edge * (Grid * 0.5f));
			Location.Z = HitBuilding->GetActorLocation().Z + AOutlandsBuilding::GetSurfaceOffset(HitPiece);
			Yaw = HitBuilding->GetActorRotation().Yaw +
				(FMath::Abs(Edge.X) > 0.5f ? 90.0f : 0.0f) + (RotationQuarterTurns % 2) * 180.0f;
		}
		else if (HitBuilding && IsWall(HitPiece))
		{
			const FVector Local = HitBuilding->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint);
			Location = HitBuilding->GetActorTransform().TransformPosition(FVector(FMath::Sign(Local.X) * Grid, 0, 0));
			Yaw = HitBuilding->GetActorRotation().Yaw + (RotationQuarterTurns % 2) * 180.0f;
		}
	}
	else if (Piece == EOutlandsBuildPiece::Door && HitBuilding && HitPiece == EOutlandsBuildPiece::Doorway)
	{
		Location = HitBuilding->GetActorLocation();
		Yaw = HitBuilding->GetActorRotation().Yaw + (RotationQuarterTurns % 2) * 180.0f;
	}
	else if (Piece == EOutlandsBuildPiece::Floor && HitBuilding && IsWall(HitPiece))
	{
		const FVector Local = HitBuilding->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint);
		const float Side = FMath::Abs(Local.Y) > 1.0f ? FMath::Sign(Local.Y) : 1.0f;
		Location = HitBuilding->GetActorTransform().TransformPosition(FVector(0, Side * Grid * 0.5f, Grid));
	}
	else if (HitBuilding && IsSlab(HitPiece) &&
		(Piece == EOutlandsBuildPiece::Stairs || Piece == EOutlandsBuildPiece::Storage || Piece == EOutlandsBuildPiece::Workbench))
	{
		Location = HitBuilding->GetActorLocation() + FVector(0, 0, AOutlandsBuilding::GetSurfaceOffset(HitPiece));
	}
	else if (Piece == EOutlandsBuildPiece::Storage || Piece == EOutlandsBuildPiece::Workbench)
	{
		FHitResult Ground;
		if (TraceGround(Location, Ground))
		{
			Location.Z = Ground.ImpactPoint.Z;
		}
	}
	return FTransform(FRotator(0, Yaw, 0), Location);
}

void UOutlandsConstructionComponent::UpdatePreview()
{
	bPreviewPlaceable = false;
	FHitResult Hit;
	const bool bHit = TraceView(Hit);
	TargetBuilding = bHit && Hit.Distance <= InteractionRange ? Cast<AOutlandsBuilding>(Hit.GetActor()) : nullptr;
	if (TargetBuilding && TargetBuilding->IsPreview())
	{
		TargetBuilding = nullptr;
	}
	if (!bIsBuildMode)
	{
		bHasPreview = false;
		LastSnapCell = FIntVector(MAX_int32, MAX_int32, MAX_int32);
		if (PreviewBuilding) PreviewBuilding->SetActorHiddenInGame(true);
		return;
	}
	bHasPreview = bHit;
	if (!bHit)
	{
		StatusText = TEXT("Aim at terrain or a structure.");
		LastSnapCell = FIntVector(MAX_int32, MAX_int32, MAX_int32);
		if (PreviewBuilding) PreviewBuilding->SetActorHiddenInGame(true);
		return;
	}
	PreviewTransform = SnapFromHit(Hit, SelectedPiece);
	FString Reason;
	const bool bValid = ValidatePlacementInternal(PreviewTransform, SelectedPiece, &Reason, &PreviewStrength);
	UOutlandsSurvivalComponent* Survival = FindSurvival();
	const bool bAffordable = Survival && Survival->CanAfford(GetPieceCost(SelectedPiece));
	bPreviewPlaceable = bValid && bAffordable;
	StatusText = !bValid ? Reason : !bAffordable ? TEXT("Need more building materials.") :
		TEXT("Ready to place");
	if (PreviewBuilding)
	{
		FOutlandsBuildingRecord PreviewRecord;
		PreviewRecord.Piece = SelectedPiece;
		PreviewRecord.Transform = PreviewTransform;
		PreviewBuilding->ConfigureFromRecord(PreviewRecord);
		PreviewBuilding->SetPreviewState(true, bValid && bAffordable);
		PreviewBuilding->SetActorHiddenInGame(false);
	}
	// WS3: the ghost breathes, and a snap to a new cell/turn/piece stamps the tick time.
	const double Now = WorldTime();
	PreviewPulse = 0.5f + 0.5f * static_cast<float>(FMath::Sin(Now * 2.0 * UE_DOUBLE_PI * PreviewPulseHertz));
	if (PreviewBuilding) PreviewBuilding->SetPreviewPulse(PreviewPulse, bValid && bAffordable);
	const FVector Snapped = PreviewTransform.GetLocation();
	const FIntVector Cell(FMath::RoundToInt(Snapped.X * 0.1), FMath::RoundToInt(Snapped.Y * 0.1), FMath::RoundToInt(Snapped.Z * 0.1));
	if (Cell != LastSnapCell || RotationQuarterTurns != LastSnapQuarterTurns || SelectedPiece != LastSnapPiece)
	{
		LastSnapCell = Cell;
		LastSnapQuarterTurns = RotationQuarterTurns;
		LastSnapPiece = SelectedPiece;
		LastSnapChangedAt = Now;
	}
}

UOutlandsSurvivalComponent* UOutlandsConstructionComponent::FindSurvival() const
{
	if (AActor* Owner = GetOwner())
	{
		if (UOutlandsSurvivalComponent* Survival = Owner->FindComponentByClass<UOutlandsSurvivalComponent>())
		{
			return Survival;
		}
	}
	if (UWorld* World = GetWorld())
	{
		if (AGameModeBase* Mode = World->GetAuthGameMode())
		{
			return Mode->FindComponentByClass<UOutlandsSurvivalComponent>();
		}
	}
	return nullptr;
}

bool UOutlandsConstructionComponent::ValidatePlacementInternal(const FTransform& Transform, EOutlandsBuildPiece Piece, FString* OutReason, int32* OutStrength) const
{
	if (OutStrength) *OutStrength=0;
	auto Fail = [OutReason](const TCHAR* Reason)
	{
		if (OutReason) *OutReason = Reason;
		return false;
	};
	if (!GetWorld() || static_cast<int32>(Piece) < 0 || static_cast<int32>(Piece) > 7 || Transform.ContainsNaN() ||
		!Transform.GetScale3D().Equals(FVector::OneVector, 0.01f))
	{
		return Fail(TEXT("Invalid piece or transform."));
	}
	const FVector Location = Transform.GetLocation();
	const FRotator Rotation = Transform.Rotator();
	const float Yaw = Rotation.Yaw;
	if (FMath::Abs(Rotation.Pitch) > 1.0f || FMath::Abs(Rotation.Roll) > 1.0f)
	{
		return Fail(TEXT("Building pieces must stay level."));
	}
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, FMath::RoundToInt(Yaw / 90.0f) * 90.0f)) > 1.0f)
	{
		return Fail(TEXT("Rotate onto the 90 degree grid."));
	}
	if (const APlayerController* Controller = Cast<APlayerController>(GetOwner()))
	{
		if (!Controller->GetPawn()) return Fail(TEXT("Wait for your character."));
		if (const APawn* Pawn = Controller->GetPawn())
		{
			if (FVector::Dist(Pawn->GetActorLocation(), Location) > PlacementRange)
			{
				return Fail(TEXT("Move closer to build here."));
			}
		}
	}
	const int32 Strength=GetSupportStrength(Transform,Piece);
	if (OutStrength) *OutStrength=Strength;
	if (!Strength)
	{
		return Fail(TEXT("No level ground or supporting structure."));
	}
	if (IsOccupied(Transform, Piece) || HasWorldObstacle(Transform, Piece))
	{
		return Fail(TEXT("Placement blocked."));
	}
	return true;
}

int32 UOutlandsConstructionComponent::GetBaseStrength() const
{
	return SupportProfile ? SupportProfile->BaseStrength : 0;
}

FLinearColor UOutlandsConstructionComponent::GetSupportColor() const
{
	return SupportProfile && SupportProfile->Colors ?
		SupportProfile->Colors->GetLinearColorValue(float(GetPreviewStrength())/GetBaseStrength()) : FLinearColor::White;
}

int32 UOutlandsConstructionComponent::GetSupportStrength(const FTransform& Transform,EOutlandsBuildPiece Piece) const
{
	TMap<const AOutlandsBuilding*,int32> Strengths;
	return FindSupport(Transform,Piece,nullptr,Strengths);
}

int32 UOutlandsConstructionComponent::FindSupport(const FTransform& Transform,EOutlandsBuildPiece Piece,
	const AOutlandsBuilding* Ignore,TMap<const AOutlandsBuilding*,int32>& Strengths) const
{
	const FVector Location = Transform.GetLocation();
	const float Yaw = Transform.Rotator().Yaw;
	if (Piece == EOutlandsBuildPiece::Foundation || Piece == EOutlandsBuildPiece::Storage || Piece == EOutlandsBuildPiece::Workbench)
	{
		if (Piece == EOutlandsBuildPiece::Foundation && FlatDistance(Location, SnappedXY(Location)) > 1.0f)
		{
			return 0;
		}
		FHitResult Ground;
		if (TraceGround(Location, Ground) && Ground.ImpactNormal.Z >= 0.90f &&
			FMath::Abs(Ground.ImpactPoint.Z - Location.Z) < PositionTolerance)
		{
			return SupportProfile ? GetBaseStrength() : 1;
		}
	}
	// STABUILD transmits the strongest connected support, dropping strength at
	// each joint. The original coast uses only the immediate snap relationship.
	int32 Best=0;
	const int32* Limit=SupportProfile ? SupportProfile->Limits.Find(Piece) : nullptr;
	const int32 Ceiling=Limit ? *Limit : GetBaseStrength();
	for (TActorIterator<AOutlandsBuilding> It(GetWorld()); It; ++It)
	{
		const AOutlandsBuilding* Other = *It;
		if (Other->IsPreview() || Other == Ignore) continue;
		const auto Record=Other->GetRecord();
		const EOutlandsBuildPiece OtherPiece = Record.Piece;
		const FVector OtherLocation = Other->GetActorLocation();
		bool bConnected=false;
		if (IsSlab(OtherPiece))
		{
			const float Top = OtherLocation.Z + AOutlandsBuilding::GetSurfaceOffset(OtherPiece);
			if ((Piece == EOutlandsBuildPiece::Storage || Piece == EOutlandsBuildPiece::Workbench || Piece == EOutlandsBuildPiece::Stairs) &&
				FlatDistance(Location, OtherLocation) < PositionTolerance && FMath::Abs(Location.Z - Top) < PositionTolerance)
			{
				bConnected=true;
			}
			if (IsWall(Piece) && FMath::Abs(Location.Z - Top) < PositionTolerance)
			{
				const FVector Local = Transform.InverseTransformPosition(OtherLocation);
				if (FMath::Abs(Local.X) < PositionTolerance &&
					FMath::Abs(FMath::Abs(Local.Y) - Grid * 0.5f) < PositionTolerance)
				{
					bConnected=true;
				}
			}
		}
		if (Piece == EOutlandsBuildPiece::Door && OtherPiece == EOutlandsBuildPiece::Doorway &&
			FlatDistance(Location, OtherLocation) < PositionTolerance && FMath::Abs(Location.Z - OtherLocation.Z) < PositionTolerance &&
			FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw * 2.0f, Other->GetActorRotation().Yaw * 2.0f)) < 1.0f)
		{
			bConnected=true;
		}
		if (Piece == EOutlandsBuildPiece::Floor && IsWall(OtherPiece) &&
			FMath::Abs(Location.Z - OtherLocation.Z - Grid) < PositionTolerance)
		{
			const FVector Local = Other->GetActorTransform().InverseTransformPosition(Location);
			if (FMath::Abs(Local.X) < PositionTolerance &&
				FMath::Abs(FMath::Abs(Local.Y) - Grid * 0.5f) < PositionTolerance)
			{
				bConnected=true;
			}
		}
		if (!bConnected) continue;
		if (!SupportProfile) return 1;
		if (!Strengths.Contains(Other))
		{
			// Slabs depend on lower walls and walls on lower slabs. A door only
			// depends on its frame. Cache shared branches during this validation.
			const int32 Upstream=FindSupport(Record.Transform,OtherPiece,Ignore,Strengths);
			Strengths.Add(Other,Upstream);
		}
		Best=FMath::Max(Best,Strengths.FindRef(Other)-SupportProfile->JointLoss);
		if (Best>=Ceiling) return Ceiling;
	}
	return Best;
}

bool UOutlandsConstructionComponent::IsOccupied(const FTransform& Transform, EOutlandsBuildPiece Piece) const
{
	const FVector Location = Transform.GetLocation();
	for (TActorIterator<AOutlandsBuilding> It(GetWorld()); It; ++It)
	{
		const AOutlandsBuilding* Other = *It;
		if (Other->IsPreview()) continue;
		const EOutlandsBuildPiece OtherPiece = Other->GetRecord().Piece;
		const FVector OtherLocation = Other->GetActorLocation();
		const float Distance = FlatDistance(Location, OtherLocation);
		const float Height = FMath::Abs(Location.Z - OtherLocation.Z);
		if (IsSlab(Piece) && IsSlab(OtherPiece) && Distance < Grid - PositionTolerance && Height < 70.0f) return true;
		if (IsWall(Piece) && IsWall(OtherPiece) && Distance < PositionTolerance * 2.0f && Height < 70.0f) return true;
		if (Piece == EOutlandsBuildPiece::Door && OtherPiece == EOutlandsBuildPiece::Door && Distance < PositionTolerance * 2.0f && Height < 70.0f) return true;
		if ((Piece == EOutlandsBuildPiece::Storage || Piece == EOutlandsBuildPiece::Workbench || Piece == EOutlandsBuildPiece::Stairs) &&
			(OtherPiece == EOutlandsBuildPiece::Storage || OtherPiece == EOutlandsBuildPiece::Workbench || OtherPiece == EOutlandsBuildPiece::Stairs) &&
			Distance < 180.0f && Height < 150.0f) return true;
		if (Piece == EOutlandsBuildPiece::Foundation &&
			(OtherPiece == EOutlandsBuildPiece::Storage || OtherPiece == EOutlandsBuildPiece::Workbench) &&
			Distance < 150.0f && Height < 100.0f) return true;
		if (PieceBox(Transform, Piece).Intersect(PieceBox(Other->GetActorTransform(), OtherPiece)) &&
			!IsAllowedJoint(Transform, Piece, Other->GetActorTransform(), OtherPiece)) return true;
	}
	return false;
}

bool UOutlandsConstructionComponent::HasWorldObstacle(const FTransform& Transform, EOutlandsBuildPiece Piece) const
{
	const FBox Bounds = PieceBox(Transform, Piece);
	const FVector Extent = Bounds.GetExtent();
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OutlandsConstructionOverlap), false);
	if (PreviewBuilding) Query.AddIgnoredActor(PreviewBuilding);
	// As with camp devices, test physical blockers. Object queries also hit the
	// meadow's map-wide foliage generation volumes even though they ignore pawns.
	GetWorld()->OverlapMultiByChannel(Overlaps, Bounds.GetCenter(), FQuat::Identity,
		ECC_Pawn, FCollisionShape::MakeBox(Extent), Query);
	for (const FOverlapResult& Hit : Overlaps)
	{
		if (Hit.bBlockingHit && Hit.GetActor() && !Hit.GetActor()->IsA<AOutlandsBuilding>())
		{
			return true;
		}
	}
	return false;
}
