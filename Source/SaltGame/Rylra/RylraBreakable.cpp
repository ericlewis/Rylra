#include "Rylra/RylraBreakable.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GeometryCollection/GeometryCollectionActor.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "PSOPrecache.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraBreakable)

ARylraBreakable::ARylraBreakable()
{
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cladding"));
	SetRootComponent(Mesh);
	Mesh->SetMobility(EComponentMobility::Static);
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
}

bool ARylraBreakable::HasSupport() const
{
	if (Supports.IsEmpty()) return true;
	for (const ARylraBreakable* Support : Supports)
		if (IsValid(Support) && !Support->IsBroken()) return true;
	return false;
}

void ARylraBreakable::PrecacheFractures(UWorld* World)
{
	if (!IsComponentPSOPrecachingEnabled()) return;
	TSet<UGeometryCollection*> Collections;
	for (TActorIterator<ARylraBreakable> Part(World); Part; ++Part)
	{
		if (Part->Fracture) Collections.Add(Part->Fracture.Get());
	}
	// SetRestCollection queues the actual geometry-collection vertex factory
	// and material permutations. Unregistered components never enter the
	// scene or the physics solver. Only one request per distinct collection.
	for (UGeometryCollection* Collection : Collections)
	{
		auto* Preview = NewObject<UGeometryCollectionComponent>();
		Preview->SetRestCollection(Collection);
	}
}

void ARylraBreakable::SetBroken(bool bBroken)
{
	// Keep the authored component so F9 can restore an earlier, intact copy
	// without respawning hundreds of actors or replaying any destruction effects.
	SetActorHiddenInGame(bBroken);
	SetActorEnableCollision(!bBroken);
}

bool ARylraBreakable::ReleaseFracture(const FVector& Contact)
{
	if (!Fracture || Fracture->IsEmpty()) return false;
	int32 Active = 0;
	for (TActorIterator<AGeometryCollectionActor> It(GetWorld()); It; ++It)
		if (It->ActorHasTag(TEXT("RylraFracture")) && ++Active >= 8) return false;
	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags |= RF_Transient;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Spawn.bDeferConstruction = true;
	auto* Rigid = GetWorld()->SpawnActor<AGeometryCollectionActor>(AGeometryCollectionActor::StaticClass(), GetActorTransform(), Spawn);
	if (!Rigid) return false;
	Rigid->Tags.Add(TEXT("RylraFracture"));
	UGeometryCollectionComponent* Body = Rigid->GetGeometryCollectionComponent();
	// The intact actor already provided the support and fracture threshold.
	// Only its detached rigid pieces should participate in the solver.
	Body->EnableClustering = false;
	Body->SetCanEverAffectNavigation(false);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_PhysicsBody);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Body->SetRestCollection(Fracture);
	Body->SetSimulatePhysics(true);
	Rigid->FinishSpawning(GetActorTransform());
	const float Radius=FMath::Max(135.f,float(Mesh->Bounds.SphereRadius)*2.2f);
	const float Speed=Surface==ERylraSurface::Glass ? 370.f : 208.f;
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Body,[Body,Contact,Radius,Speed]()
	{
		Body->AddRadialImpulse(Contact,Radius,Speed,RIF_Linear,true);
	}));
	Rigid->SetLifeSpan(5.5f);
	return true;
}
