#include "Outlands/OutlandsFallingProp.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Outlands/OutlandsFeedbackComponent.h"
#include "Outlands/OutlandsSite.h"
#include "PhysicsEngine/BodyInstance.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsFallingProp)

namespace OutlandsFallingPropLocal
{
	FVector HorizontalAway(const FVector& From, const FVector& Center)
	{
		FVector Away = Center - From;
		Away.Z = 0.0f;
		if (From.IsNearlyZero() || !Away.Normalize(1.0f))
		{
			const float Yaw = FMath::FRandRange(0.0f, 2.0f * PI);
			Away = FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0f);
		}
		return Away;
	}

	void CopyMaterials(UStaticMeshComponent* Target, const TArray<UMaterialInterface*>& Materials)
	{
		if (!Target || Materials.IsEmpty()) return;
		const int32 Slots = Target->GetNumMaterials();
		for (int32 Index = 0; Index < Slots; ++Index)
			if (UMaterialInterface* Material = Materials.IsValidIndex(Index) ? Materials[Index] : Materials[0])
				Target->SetMaterial(Index, Material);
	}
}

AOutlandsFallingProp::AOutlandsFallingProp()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	bNetLoadOnClient = false;
	SetCanBeDamaged(false);
	Prop = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Prop"));
	SetRootComponent(Prop);
	Prop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Prop->SetGenerateOverlapEvents(false);
	Prop->SetCanEverAffectNavigation(false);
	Prop->bReceivesDecals = false;
}

float AOutlandsFallingProp::GetAgeSeconds() const
{
	return GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds() - SpawnedAt) : 0.0f;
}

int32 AOutlandsFallingProp::GetLiveCount(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World) return 0;
	int32 Count = 0;
	for (TActorIterator<AOutlandsFallingProp> It(World); It; ++It)
		if (IsValid(*It)) ++Count;
	return Count;
}

float AOutlandsFallingProp::ShakeScaleAtDistance(float Base) const
{
	const UOutlandsFeedbackComponent* Component = Feedback.Get();
	const APlayerController* Controller = Component ? Cast<APlayerController>(Component->GetOwner()) : nullptr;
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	const FVector Reference = Pawn ? Pawn->GetActorLocation() : (bCrashed ? CrashPoint : GetActorLocation());
	const float Distance = FVector::Dist(Reference, bCrashed ? CrashPoint : GetActorLocation());
	return Base * FMath::Clamp(1.0f - Distance / ShakeFalloffDistance, 0.15f, 1.0f);
}

FString AOutlandsFallingProp::GetChunkMeshName() const
{
	for (const UStaticMeshComponent* Chunk : Chunks)
		if (Chunk && Chunk->GetStaticMesh()) return Chunk->GetStaticMesh()->GetName();
	return FString();
}

AOutlandsFallingProp* AOutlandsFallingProp::SpawnForNode(AOutlandsResourceSite* Node, FVector FromLocation, UOutlandsFeedbackComponent* Feedback, UStaticMesh* ChunkMesh)
{
	UWorld* World = Node ? Node->GetWorld() : nullptr;
	if (!World || !IsValid(Node) || !Node->Mesh || !Node->Mesh->GetStaticMesh() || !Node->Mesh->IsVisible()) return nullptr;
	if (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE) return nullptr;
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.Name = MakeUniqueObjectName(World->PersistentLevel, StaticClass(), FName(*FString::Printf(TEXT("FallingProp_%s"), *Node->GetFName().ToString())));
	AOutlandsFallingProp* Actor = World->SpawnActor<AOutlandsFallingProp>(StaticClass(), Node->Mesh->GetComponentTransform(), Params);
	if (!Actor) return nullptr;
	Actor->Feedback = Feedback;
	Actor->SpawnedAt = World->GetTimeSeconds();
	if (Node->ResourceType == FName(TEXT("Timber")))
	{
		Actor->SetupTimber(Node, FromLocation);
	}
	else
	{
		TArray<UMaterialInterface*> Materials;
		for (int32 Index = 0; Index < Node->Mesh->GetNumMaterials(); ++Index)
			if (UMaterialInterface* Material = Node->Mesh->GetMaterial(Index)) Materials.Add(Material);
		// No load here: the rock arrives through the feedback component's BeginPlay stream; the node's own mesh is the fallback.
		UStaticMesh* Rock = ChunkMesh;
		if (!Rock) Rock = Node->Mesh->GetStaticMesh();
		const FBoxSphereBounds NodeBounds = Node->Mesh->Bounds;
		const float ChunkRadius = FMath::Clamp(NodeBounds.SphereRadius * 0.22f, 18.0f, 60.0f);
		Actor->SetupChunks(NodeBounds.Origin, FromLocation, Rock, Materials, ChunkRadius, 6, ChunkLifeSeconds);
	}
	return Actor;
}

AOutlandsFallingProp* AOutlandsFallingProp::SpawnChunks(UWorld* World, UOutlandsFeedbackComponent* Feedback, FVector Center, FVector FromLocation,
	UStaticMesh* ChunkMesh, const TArray<UMaterialInterface*>& Materials, float ChunkRadius, int32 Count, float LifeSeconds)
{
	if (!World || !ChunkMesh || Count <= 0) return nullptr;
	if (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE) return nullptr;
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AOutlandsFallingProp* Actor = World->SpawnActor<AOutlandsFallingProp>(StaticClass(), FTransform(Center), Params);
	if (!Actor) return nullptr;
	Actor->Feedback = Feedback;
	Actor->SpawnedAt = World->GetTimeSeconds();
	Actor->SetupChunks(Center, FromLocation, ChunkMesh, Materials, ChunkRadius, Count, LifeSeconds);
	return Actor;
}

void AOutlandsFallingProp::SetupTimber(AOutlandsResourceSite* Node, FVector FromLocation)
{
	Mode = EOutlandsFallingPropMode::Timber;
	const UStaticMeshComponent* Source = Node->Mesh;
	Prop->SetStaticMesh(Source->GetStaticMesh());
	TArray<UMaterialInterface*> Materials;
	for (int32 Index = 0; Index < Source->GetNumMaterials(); ++Index)
		if (UMaterialInterface* Material = Source->GetMaterial(Index)) Materials.Add(Material);
	OutlandsFallingPropLocal::CopyMaterials(Prop, Materials);
	// Inherit the node's LOD/culling so a felled jacaranda costs what the standing one did.
	Prop->SetForcedLodModel(Source->ForcedLodModel);
	Prop->SetCullDistance(Source->LDMaxDrawDistance);
	Prop->SetCastShadow(Source->CastShadow);
	Prop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BaseTransform = Source->GetComponentTransform();
	SetActorTransform(BaseTransform);
	const FBox Box = Source->GetStaticMesh()->GetBoundingBox();
	// Hinge at the trunk base even when the pivot is elsewhere.
	HingeWorld = BaseTransform.TransformPosition(FVector(0.0f, 0.0f, Box.Min.Z));
	CrownLocal = FVector(0.0f, 0.0f, Box.Max.Z);
	const FVector Away = OutlandsFallingPropLocal::HorizontalAway(FromLocation, HingeWorld);
	FallAxis = FVector::CrossProduct(FVector::UpVector, Away).GetSafeNormal();
	if (FallAxis.IsNearlyZero()) FallAxis = FVector::RightVector;
	LifeSeconds = FallSeconds + HoldSeconds + SinkSeconds;
	if (UOutlandsFeedbackComponent* Component = Feedback.Get())
	{
		Component->OnFallingPropSpawned(this, HingeWorld + FVector(0.0f, 0.0f, 220.0f), TEXT("FELLED"));
	}
}

void AOutlandsFallingProp::SetupChunks(FVector Center, FVector FromLocation, UStaticMesh* ChunkMesh, const TArray<UMaterialInterface*>& Materials,
	float ChunkRadius, int32 Count, float InLifeSeconds)
{
	Mode = EOutlandsFallingPropMode::Chunks;
	LifeSeconds = FMath::Max(1.0f, InLifeSeconds);
	Prop->SetVisibility(false);
	SetActorLocation(Center);
	BaseTransform = FTransform(Center);
	CrashPoint = Center;
	const FVector Away = OutlandsFallingPropLocal::HorizontalAway(FromLocation, Center);
	const float MeshRadius = FMath::Max(1.0f, ChunkMesh->GetBounds().SphereRadius);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		UStaticMeshComponent* Chunk = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Chunk->SetStaticMesh(ChunkMesh);
		OutlandsFallingPropLocal::CopyMaterials(Chunk, Materials);
		const float Scale = (ChunkRadius / MeshRadius) * FMath::FRandRange(0.8f, 1.25f);
		const FVector Offset = FVector(FMath::FRandRange(-0.5f, 0.5f), FMath::FRandRange(-0.5f, 0.5f), FMath::FRandRange(-0.2f, 0.6f)) * ChunkRadius * 2.0f;
		Chunk->SetupAttachment(Prop);
		Chunk->SetWorldTransform(FTransform(FRotator(FMath::FRandRange(0.0f, 360.0f), FMath::FRandRange(0.0f, 360.0f), 0.0f), Center + Offset, FVector(Scale)));
		Chunk->SetCanEverAffectNavigation(false);
		Chunk->SetGenerateOverlapEvents(false);
		Chunk->bReceivesDecals = false;
		Chunk->SetCastShadow(false);
		Chunk->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Chunk->SetCollisionObjectType(ECC_PhysicsBody);
		Chunk->SetCollisionResponseToAllChannels(ECR_Block);
		// Never block the player, aim traces, the camera or construction overlaps.
		Chunk->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Chunk->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		Chunk->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Chunk->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		Chunk->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
		Chunk->SetCollisionResponseToChannel(ECC_Destructible, ECR_Ignore);
		Chunk->RegisterComponent();
		Chunk->SetSimulatePhysics(true);
		Chunk->SetEnableGravity(true);
		Chunk->SetLinearDamping(0.6f);
		Chunk->SetAngularDamping(1.2f);
		const FVector Scatter = FVector(FMath::FRandRange(-0.6f, 0.6f), FMath::FRandRange(-0.6f, 0.6f), 0.0f);
		const FVector Velocity = (Away + Scatter).GetSafeNormal() * FMath::FRandRange(220.0f, 420.0f) + FVector(0.0f, 0.0f, FMath::FRandRange(260.0f, 460.0f));
		Chunk->AddImpulse(Velocity, NAME_None, true);
		Chunk->AddAngularImpulseInRadians(FVector(FMath::FRandRange(-6.0f, 6.0f), FMath::FRandRange(-6.0f, 6.0f), FMath::FRandRange(-6.0f, 6.0f)), NAME_None, true);
		Chunks.Add(Chunk);
		ChunkScales.Add(FVector(Scale));
	}
	bCrashed = true;
	CrashedAt = SpawnedAt;
	if (UOutlandsFeedbackComponent* Component = Feedback.Get())
	{
		// Just above the burst, not above the HUD compass: the chunks are the show, the label only names it.
		Component->OnFallingPropSpawned(this, Center + FVector(0.0f, 0.0f, ChunkRadius * 1.2f + 30.0f), TEXT("CRUMBLED"));
		Component->OnFallingPropCrashed(this, Center, Away, true);
	}
}

void AOutlandsFallingProp::Crash()
{
	if (bCrashed) return;
	bCrashed = true;
	CrashedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : SpawnedAt;
	CrashPoint = GetActorTransform().TransformPosition(CrownLocal);
	// The crown lands roughly at hinge height; clamp for meshes whose crown is far above the ground.
	CrashPoint.Z = FMath::Min(CrashPoint.Z, HingeWorld.Z + 60.0f);
	if (UOutlandsFeedbackComponent* Component = Feedback.Get())
	{
		const FVector Away = FVector::CrossProduct(FallAxis, FVector::UpVector).GetSafeNormal();
		Component->OnFallingPropCrashed(this, CrashPoint, Away, false);
	}
}

void AOutlandsFallingProp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Age = GetAgeSeconds();
	if (Mode == EOutlandsFallingPropMode::Timber)
	{
		const float T = FMath::Clamp(Age / FallSeconds, 0.0f, 1.0f);
		TipAngle = FMath::Min(92.0f * T * T, 88.0f);
		const FQuat Tip(FallAxis, FMath::DegreesToRadians(TipAngle));
		FTransform Current = BaseTransform;
		Current.SetRotation(Tip * BaseTransform.GetRotation());
		Current.SetLocation(HingeWorld + Tip.RotateVector(BaseTransform.GetLocation() - HingeWorld));
		if (TipAngle >= 85.0f) Crash();
		if (bCrashed)
		{
			const float SinkT = FMath::Clamp((Age - FallSeconds - HoldSeconds) / SinkSeconds, 0.0f, 1.0f);
			Current.AddToTranslation(FVector(0.0f, 0.0f, -140.0f * SinkT * SinkT));
		}
		SetActorTransform(Current);
	}
	else
	{
		const float FadeT = FMath::Clamp((Age - (LifeSeconds - 0.6f)) / 0.6f, 0.0f, 1.0f);
		if (FadeT > 0.0f)
		{
			const float Shrink = FMath::Max(0.02f, 1.0f - FadeT);
			for (int32 Index = 0; Index < Chunks.Num(); ++Index)
			{
				UStaticMeshComponent* Chunk = Chunks[Index];
				if (!Chunk) continue;
				if (Chunk->IsSimulatingPhysics()) Chunk->SetSimulatePhysics(false);
				Chunk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				if (ChunkScales.IsValidIndex(Index)) Chunk->SetWorldScale3D(ChunkScales[Index] * Shrink);
				Chunk->AddWorldOffset(FVector(0.0f, 0.0f, -40.0f * DeltaSeconds));
			}
		}
	}
	if (Age >= LifeSeconds) Destroy();
}

void AOutlandsFallingProp::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UStaticMeshComponent* Chunk : Chunks)
		if (Chunk && Chunk->IsSimulatingPhysics()) Chunk->SetSimulatePhysics(false);
	Chunks.Reset();
	Super::EndPlay(EndPlayReason);
}
