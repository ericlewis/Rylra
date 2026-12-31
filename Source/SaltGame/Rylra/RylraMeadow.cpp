#include "Rylra/RylraMeadow.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Outlands/OutlandsCoast.h"
#include "Outlands/OutlandsGameMode.h"
#include "Rylra/RylraGameState.h"
#include "Outlands/OutlandsSite.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraMeadow)

const ARylraMeadow* ARylraMeadow::Find(const UWorld* World)
{
	const AOutlandsGameMode* Mode = World ? World->GetAuthGameMode<AOutlandsGameMode>() : nullptr;
	if (Mode) return Mode->GetMeadow();
	const auto* State = World ? World->GetGameState<ARylraGameState>() : nullptr;
	return State ? State->GetMeadow() : nullptr;
}

float OutlandsCoast::WaterLevel(const UWorld* World)
{
	return ARylraMeadow::Find(World) ? ARylraMeadow::Water : SeaLevelZ;
}

bool OutlandsCoast::IsWater(const UWorld* World, const FVector& Point)
{
	if (const ARylraMeadow* Land = ARylraMeadow::Find(World)) return Land->Height(Point.X,Point.Y)<Land->Water;
	return IsSeaward(Point);
}

FVector OutlandsCoast::NearestBank(const UWorld* World, const FVector& Point)
{
	if (const ARylraMeadow* Land = ARylraMeadow::Find(World)) return Land->Bank(Point);
	return NearestShorePoint(Point);
}

float OutlandsCoast::DistanceToBank(const UWorld* World, const FVector& Point)
{
	return FVector::Dist2D(Point,NearestBank(World,Point));
}

#if WITH_EDITOR
bool ARylraMeadow::Bake(TArray<int16>&& Samples)
{
	if (Samples.Num()!=Side*Side) return false;
	Elevations = MoveTemp(Samples);
	for (int16& H : Elevations) H += static_cast<int16>(Offset().Z);
	Edge.Reset();
	// Linear interpolation across each wet/dry cell edge gives sub-metre bank positions.
	for (int32 Y=0; Y<Side-1; ++Y)
	{
		for (int32 X=0; X<Side-1; ++X)
		{
			const int32 I = Y*Side + X;
			const float A = Elevations[I];
			for (int32 Step : {1,Side})
			{
				const float B = Elevations[I+Step];
				if ((A < Water) == (B < Water)) continue;
				const float T = (Water-A)/(B-A);
				Edge.Emplace(Offset().X+(X+(Step==1 ? T : 0.f))*Cell-Width*.5,
					Offset().Y+(Y+(Step==Side ? T : 0.f))*Cell-Width*.5);
			}
		}
	}
	MarkPackageDirty();
	UE_LOG(LogTemp,Display,TEXT("[Meadow] %d terrain samples, %d bank crossings"),Elevations.Num(),Edge.Num());
	return !Edge.IsEmpty();
}
#endif

float ARylraMeadow::Height(double X, double Y) const
{
	const double U = FMath::Clamp((X-Offset().X + Width*.5)/Cell,0.,double(Side-1));
	const double V = FMath::Clamp((Y-Offset().Y + Width*.5)/Cell,0.,double(Side-1));
	const int32 I = FMath::Min(int32(U),Side-2), J = FMath::Min(int32(V),Side-2);
	const int32 K = J*Side+I;
	return FMath::BiLerp(float(Elevations[K]),float(Elevations[K+1]),float(Elevations[K+Side]),float(Elevations[K+Side+1]),float(U-I),float(V-J));
}

FVector ARylraMeadow::Bank(const FVector& From) const
{
	if (FVector2D::DistSquared(LastQuery,FVector2D(From)) < 25.*25.) return Nearest;
	LastQuery = FVector2D(From);
	const FVector2f XY(From.X,From.Y);
	float Best = TNumericLimits<float>::Max();
	for (const FVector2f& Point : Edge)
	{
		const float Candidate = FVector2f::DistSquared(Point,XY);
		if (Candidate < Best)
		{
			Best = Candidate;
			Nearest = FVector(Point.X,Point.Y,Water);
		}
	}
	return Nearest;
}

void ARylraMeadow::PrepareHarvest(const FVector& Here)
{
	if (FVector::DistSquared2D(LastSearch,Here)<FMath::Square(100.)) return;
	LastSearch = Here;
	PromoteNearby(Here);
}

AOutlandsResourceSite* ARylraMeadow::ResolveFoliageHit(const FHitResult& Hit)
{
	auto* Instance = Cast<UInstancedStaticMeshComponent>(Hit.GetComponent());
	if (!IsValid(Instance) || !Stands.Contains(Instance)) return nullptr;
	FTransform Pose;
	if (!Instance->GetInstanceTransform(Hit.Item,Pose,true)) return nullptr;
	const FVector P=Pose.GetLocation();
	const FName Key(*FString::Printf(TEXT("MF_%d_%d"),FMath::RoundToInt32(P.X),FMath::RoundToInt32(P.Y)));
	PromoteNearby(P,Key);
	return FindObjectFast<AOutlandsResourceSite>(GetLevel(),Key);
}

void ARylraMeadow::PrepareBlast(const FVector& At, float Radius)
{
	if (HasAuthority()) PromoteNearby(At,NAME_None,Radius);
}

void ARylraMeadow::PromoteNearby(const FVector& At, FName Exact, float ExtraRange)
{
	// Keep the forest instanced until a player walks into tool range. Only the MAWI
	// tree and boulder sets qualify. Small ground cover and background art stay put.
	if (Stands.IsEmpty())
	{
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->GetLevel()==GetLevel()) continue;
			TInlineComponentArray<UInstancedStaticMeshComponent*> Components(*It);
			for (auto* C : Components)
			{
				if (!C->GetStaticMesh() || !C->GetInstanceCount()) continue;
				const FString Asset = C->GetStaticMesh()->GetPathName();
				if (Asset.StartsWith(TEXT("/Game/MWMeadowForest/Meshes/Trees/")) ||
					Asset.StartsWith(TEXT("/Game/MWMeadowForest/Meshes/Rocks/SM_MF_Rocks_"))) Stands.Add(C);
			}
		}
		UE_LOG(LogTemp,Display,TEXT("[Meadow] %d harvestable forest mesh groups"),Stands.Num());
	}
	for (auto& Weak : Stands)
	{
		auto* C = Weak.Get();
		if (!C) continue;
		const bool bTree=C->GetStaticMesh()->GetName().StartsWith(TEXT("SM_MF_Trees"));
		const double Radius=(bTree ? 425. : 580.)+ExtraRange;
		auto Nearby=C->GetInstancesOverlappingSphere(At,Radius,true);
		// Removing an instance swaps the last index into the gap.
		Nearby.Sort(TGreater<int32>());
		for (int32 Index : Nearby)
		{
			FTransform Pose;
			if (!C->GetInstanceTransform(Index,Pose,true)) continue;
			const FVector P=Pose.GetLocation();
			if (FVector::DistSquared2D(At,P)>Radius*Radius) continue;
			// Names depend on the original world position, never an unstable instance index.
			const FName Key(*FString::Printf(TEXT("MF_%d_%d"),FMath::RoundToInt32(P.X),FMath::RoundToInt32(P.Y)));
			if (!Exact.IsNone() && Key!=Exact) continue;
			FActorSpawnParameters Spawn;
			Spawn.Name = Key;
			Spawn.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Spawn.ObjectFlags |= RF_Transient;
			auto* Site=GetWorld()->SpawnActor<AOutlandsResourceSite>(AOutlandsResourceSite::StaticClass(),Pose,Spawn);
			if (!Site) continue;
			if (Site->GetFName()!=Key || !C->RemoveInstance(Index))
			{
				Site->Destroy();
				continue;
			}
			Site->SetActorTransform(Pose);
			Site->VisualMesh=C->GetStaticMesh();
			Site->Mesh->SetStaticMesh(Site->VisualMesh);
			Site->Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Site->SetMarkerHiddenInGame(true);
			Site->Tags.Add(TEXT("MeadowHarvest"));
			Site->ResourceType=bTree ? TEXT("Timber") : TEXT("Stone");
			Site->RequiredTool=bTree ? TEXT("Axe") : TEXT("Pickaxe");
			Site->UnitsPerHarvest=bTree ? 11 : 8;
			const FBoxSphereBounds Bounds=Site->VisualMesh->GetBounds();
			Site->HarvestCollisionOffset=bTree ? FVector(0,0,166) : Bounds.Origin;
			Site->HarvestCollisionRadius=bTree ? 25.f : .74f*FMath::Min(Bounds.BoxExtent.X,Bounds.BoxExtent.Y);
			Site->HarvestCollisionHalfHeight=bTree ? 178.f : FMath::Max(double(Site->HarvestCollisionRadius),Bounds.BoxExtent.Z);
			Site->RestoreUnits(4*Site->UnitsPerHarvest);
			if (!Exact.IsNone()) return;
		}
	}
}

void ARylraMeadow::RestoreHarvest(const TMap<FName,int32>& ResourceUnits)
{
	// Rebuild only changed stands before the normal resource-restore pass. On a
	// quickload, intact nodes the player approached after saving start full again.
	TSet<FName> Live;
	for (TActorIterator<AOutlandsResourceSite> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("MeadowHarvest"))) continue;
		Live.Add(It->GetFName());
		if (!ResourceUnits.Contains(It->GetFName())) It->RestoreUnits(4*It->UnitsPerHarvest);
	}
	for (const auto& Entry : ResourceUnits)
	{
		if (Live.Contains(Entry.Key)) continue;
		FString Name = Entry.Key.ToString(), X, Y;
		if (!Name.RemoveFromStart(TEXT("MF_")) || !Name.Split(TEXT("_"),&X,&Y)) continue;
		const FVector2D P(FCString::Atoi(*X),FCString::Atoi(*Y));
		PromoteNearby(FVector(P,Height(P.X,P.Y)),Entry.Key);
	}
}
