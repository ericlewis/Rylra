#include "Rylra/RylraFieldComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GeometryCollection/GeometryCollectionActor.h"
#include "GameplayEffect.h"
#include "Kismet/GameplayStatics.h"
#include "SaltGameplayTags.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Rylra/RylraBlast.h"
#include "Rylra/RylraBreakable.h"
#include "Rylra/RylraCampActor.h"
#include "Rylra/RylraMeadow.h"
#include "Rylra/RylraGameState.h"
#include "Sound/SoundBase.h"
#include "System/SaltAssetManager.h"
#include "System/SaltGameData.h"

namespace
{
	using StrikeType = ERylraStrike;
	using Surface = ERylraSurface;

	float Loss(StrikeType Kind, Surface Material)
	{
		if (Kind == StrikeType::Blast) return Material==Surface::Masonry ? 136.f : 204.f;
		const bool bLight = Material==Surface::Glass || Material==Surface::Brush;
		if (bLight) return 30.f;
		if (Kind == StrikeType::Bullet) return Material==Surface::Masonry ? 3.f : Material==Surface::Timber ? 8.f : 6.f;
		if (Kind == StrikeType::Axe) return Material==Surface::Timber ? 22.f : 5.f;
		return Material==Surface::Timber ? 10.f : 19.f;
	}

	// A blast acts on each visible target once. A wall hit by this wave still
	// shields what stood behind it at the instant of the blast.
	struct FBlastTarget
	{
		TWeakObjectPtr<AActor> Actor;
		FVector Point;
		float Force;
	};
}

bool URylraFieldComponent::CanStrike(const AActor* Actor)
{
	return IsValid(Actor) && (Actor->IsA<AOutlandsBuilding>() || Actor->IsA<ARylraCampActor>() || Actor->IsA<ARylraBreakable>());
}

void URylraFieldComponent::CommittedHit(const FHitResult& Hit)
{
	const AActor* Target = Hit.GetActor();
	if (!IsValid(Target) || !Target->HasAuthority() || !Target->GetWorld()) return;
	if (!CanStrike(Target) && !Target->IsA<AOutlandsResourceSite>() && !Cast<UInstancedStaticMeshComponent>(Hit.GetComponent())) return;
	// The server resolves rifle impacts once, including hits on local foliage proxies.
	auto* Mode = Target->GetWorld()->GetAuthGameMode<AOutlandsGameMode>();
	auto* PC = Mode ? Mode->ActiveSurvivor() : nullptr;
	if (PC && PC->Field) PC->Field->Strike(Hit,StrikeType::Bullet);
}

bool URylraFieldComponent::Strike(const FHitResult& Hit, ERylraStrike Kind)
{
	if (!Ready() || !Hit.bBlockingHit || Hit.bStartPenetrating || Hit.ImpactPoint.ContainsNaN()) return false;
	auto* Mode=GetWorld()->GetAuthGameMode<AOutlandsGameMode>();
	if (!Mode || !Mode->GetMeadow()) return false;
	AActor* Target=Hit.GetActor();
	if (Kind==StrikeType::Bullet && Cast<UInstancedStaticMeshComponent>(Hit.GetComponent()))
		Target=Mode->GetMeadow()->ResolveFoliageHit(Hit);
	if (!DamageTarget(Target,Hit.ImpactPoint,Hit.TraceStart,Kind,1.f)) return false;
	if (Kind==StrikeType::Axe || Kind==StrikeType::Pick) ApplyWear();
	Bag->MarkDirty();
	return true;
}

bool URylraFieldComponent::DamageTarget(AActor* Target, FVector Point, FVector From, ERylraStrike Kind, float Scale)
{
	if (!IsValid(Target) || Target->IsActorBeingDestroyed() || Target->IsHidden() || Scale<=0.f) return false;
	const bool bBlast=Kind==StrikeType::Blast;
	const bool bTool=Kind==StrikeType::Pick || Kind==StrikeType::Axe;
	auto Contact=[&](const FString& Label, Surface Material, float Fraction)
	{
		const bool bWood=Material==Surface::Timber || Material==Surface::Brush;
		if (bTool)
		{
			ImpactLabel=Label;
			ImpactLevel=FMath::Clamp(Fraction,0.f,1.f);
			ImpactUntil=GetWorld()->GetTimeSeconds()+1.25;
		}
		if (bTool || Fraction<=0)
		{
			UGameplayStatics::PlaySoundAtLocation(this,bWood ? SplinterSound.Get() : DentSound.Get(),Point,
				bBlast ? .25f : .68f,Fraction>0 ? .94f : .54f);
			auto* Effect = Material==Surface::Glass ? GlassDust.Get() : BreakDust.Get();
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,Effect,Point,(From-Point).Rotation(),
				FVector(Fraction>0 ? .42f : 1.12f),true,true,ENCPoolMethod::AutoRelease);
		}
	};
	if (auto* Node=Cast<AOutlandsResourceSite>(Target))
	{
		if (bTool || Node->RemainingUnits<=0 || Node->GetRequiredTool().IsNone()) return false;
		// Destroyed deposits never grant harvesting rewards. Only direct
		// axe/pick contacts go through the inventory-yield path.
		const bool bTree=Node->ResourceType=="Timber";
		const int32 LossUnits=bBlast ? FMath::CeilToInt(Scale*Node->UnitsPerHarvest*7.f) :
			FMath::Max(1,Node->UnitsPerHarvest/(bTree ? 3 : 6));
		Node->LastHitFrom=From;
		if (LossUnits>=Node->RemainingUnits)
		{
			if (auto* Bus=UOutlandsEventBus::Get(this)) Bus->OnNodeDepleting.Broadcast(Node,From);
		}
		Node->RestoreUnits(FMath::Max(0,Node->RemainingUnits-LossUnits));
		Bag->MarkDirty();
		return true;
	}
	if (auto* Part=Cast<ARylraBreakable>(Target))
	{
		if (Part->PieceId.IsNone() || Part->Strength<=0) return false;
		float& Health=Shared().State.Environment.FindOrAdd(Part->PieceId,Part->Strength);
		Health=FMath::Max(0.f,Health-Scale*Loss(Kind,Part->Surface));
		const bool bMetal=Part->Surface==Surface::Sheet || Part->Surface==Surface::Fuel;
		Contact(Part->Surface==Surface::Fuel ? TEXT("FUEL") : bMetal ? TEXT("METAL") :
			Part->Surface==Surface::Masonry ? TEXT("CONCRETE") : Part->Surface==Surface::Glass ? TEXT("GLASS") : TEXT("TIMBER"),
			Part->Surface,Health/Part->Strength);
		if (Health<=0) BreakProp(Part,Point);
		return true;
	}
	if (auto* Building=Cast<AOutlandsBuilding>(Target))
	{
		const auto Record=Building->GetRecord();
		if (Building->IsPreview() || !Record.Id.IsValid()) return false;
		const bool bArmoured=Building->IsReinforced();
		const Surface Material=bArmoured ? Surface::Sheet : Surface::Timber;
		const float Max=bArmoured ? 180.f : 100.f;
		float& Health=Shared().State.Integrity.FindOrAdd(Record.Id,Max);
		Health=FMath::Max(0.f,Health-Scale*Loss(Kind,Material));
		Contact(UOutlandsConstructionComponent::GetPieceDisplayName(Record.Piece).ToUpper(),Material,Health/Max);
		if (Health<=0) Collapse(Building);
		else
		{
			Building->SetWallDamage(1.f-Health/Max,Point,false);
			if (Record.BreachMask!=Building->GetRecord().BreachMask)
				Fragments(Point,FVector(29,12,85),bArmoured,5);
		}
		return true;
	}
	if (auto* Device=Cast<ARylraCampActor>(Target))
	{
		const int32 Index=Shared().State.Sites.IndexOfByPredicate([&](const FRylraSite& S){ return Shared().Camp.FindRef(S.Id)==Device; });
		if (Index==INDEX_NONE) return false;
		const auto& Site=Shared().State.Sites[Index];
		const FName Item=Site.Kind;
		if (Item=="Recovery" || Item=="Salvage") return false;
		const bool bWood=Item=="Planter" || Item=="Basket";
		const Surface Material=bWood ? Surface::Timber : Item=="Fire" ? Surface::Masonry : Surface::Sheet;
		const float Max=Item=="Locker" ? 104.f : Item=="Lamp" || Item=="Repeater" ? 18.f : 52.f;
		float& Health=Shared().State.Integrity.FindOrAdd(Site.Id,Max);
		Health=FMath::Max(0.f,Health-Scale*Loss(Kind,Material));
		Contact(Describe(Item).ToUpper(),Material,Health/Max);
		if (Health<=0)
		{
			const FVector At=Device->GetActorLocation();
			const bool bFuel=(Item=="Generator" && Site.Fuel>0) || (Item=="Breaker" && Site.bActive);
			FRylraSite Drop;
			if (Item=="Planter" && Site.bActive) Drop.Contents.Add("Seed",1);
			if (Item=="Basket" && Site.Stock>0) Drop.Contents.Add("Catch",Site.Stock);
			if (Item=="Catchment" && Site.Stock>0) Drop.Contents.Add("Water",Site.Stock);
			if ((Item=="Fire" || Item=="Still") && Site.Stock>0) Drop.Contents.Add("Charcoal",Site.Stock);
			if (Item=="Receiver" && Site.Stock>0)
			{
				Drop.Contents.Add("Components",3*Site.Stock);
				Drop.Contents.Add("Ration",2*Site.Stock);
			}
			if (Site.Id==State.Home) Message(TEXT("Home locker destroyed. Return point lost."),false);
			RemoveSite(Index);
			Fragments(At+FVector(0,0,40),FVector(41),!bWood,6);
			DropSalvage(MoveTemp(Drop),At);
			if (bFuel) Shockwave(At+FVector(0,0,38));
		}
		return true;
	}
	return false;
}

void URylraFieldComponent::BreakProp(ARylraBreakable* Part, FVector Contact)
{
	TArray<ARylraBreakable*> Queue{Part};
	for (int32 I=0;I<Queue.Num();++I)
	{
		auto* Piece=Queue[I];
		if (Piece->IsBroken()) continue;
		const auto Bounds=Piece->Mesh->Bounds;
		Piece->SetBroken(true);
		Shared().State.Environment.Add(Piece->PieceId,0.f);
		const bool bMetal=Piece->Surface!=Surface::Timber && Piece->Surface!=Surface::Brush;
		const bool bClose=FVector::DistSquared(Bounds.Origin,Player->GetPawn()->GetActorLocation())<FMath::Square(5500.f);
		if (bClose && !Piece->ReleaseFracture(I==0 ? Contact : Bounds.Origin))
			Fragments(Bounds.Origin,Bounds.BoxExtent.ComponentMin(FVector(180)),bMetal,Bounds.SphereRadius>120 ? 8 : 4);
		if (Piece->Surface==Surface::Fuel) PendingBlasts.Add(Bounds.Origin);
		// Only follow edges from this break. A member with another intact
		// bearing remains in place until that bearing fails too.
		for (TActorIterator<ARylraBreakable> It(GetWorld());It;++It)
			if (!It->IsBroken() && It->Supports.Contains(Piece) && !It->HasSupport()) Queue.AddUnique(*It);
	}
	Bag->MarkDirty();
	SettleCamp();
	if (!bResolvingImpacts && PendingBlasts.Num()) Shockwave(PendingBlasts.Pop());
}

void URylraFieldComponent::Collapse(AOutlandsBuilding* Building)
{
	TArray<AOutlandsBuilding*> Falling{Building};
	Player->Construction->FindDependents(Building,Falling);
	for (AOutlandsBuilding* Piece : Falling) Piece->SetActorEnableCollision(false);
	for (AOutlandsBuilding* Piece : Falling)
	{
		const auto Record=Piece->GetRecord();
		if (Player->GetContextBuilding()==Piece) Player->CloseContextPanels();
		if (Record.Piece==EOutlandsBuildPiece::Storage && !Bag->IsStorageEmpty(Record.Id))
		{
			FRylraSite Drop;
			Bag->SpillStorage(Record.Id,Drop);
			DropSalvage(MoveTemp(Drop),Piece->GetActorLocation());
		}
		FVector Center,Extent;
		Piece->GetActorBounds(false,Center,Extent);
		const bool bMetal=Piece->IsReinforced() || Record.Piece==EOutlandsBuildPiece::Workbench;
		if (auto* Bus=UOutlandsEventBus::Get(this)) Bus->OnPieceDismantled.Broadcast(Center,bMetal);
		Fragments(Center,Extent,bMetal,10);
		ForgetBuilding(Record.Id);
		Piece->Destroy();
	}
	if (Falling.Num()>1) Message(FString::Printf(TEXT("Support lost. %d pieces collapsed."),Falling.Num()),false);
	SettleCamp();
	Bag->MarkDirty();
}

void URylraFieldComponent::DropSalvage(FRylraSite&& Drop, FVector Position)
{
	if (Drop.Contents.IsEmpty() && Drop.Cargo.IsEmpty()) return;
	Drop.Id=FGuid::NewGuid();
	Drop.Kind="Salvage";
	Drop.Pose=FTransform(Position);
	SpawnSite(Drop);
	Shared().State.Sites.Add(MoveTemp(Drop));
	SettleCamp();
}

void URylraFieldComponent::SettleCamp()
{
	// A generator, a planter or a loot bundle cannot stay suspended in air.
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RylraDebrisFloor),false,Player->GetPawn());
	for (const auto& Pair : Camp) Query.AddIgnoredActor(Pair.Value);
	for (auto& Site : Shared().State.Sites)
	{
		const FVector StartPoint=Site.Pose.GetLocation();
		FHitResult Floor;
		if (GetWorld()->LineTraceSingleByChannel(Floor,StartPoint+FVector(0,0,6),StartPoint-FVector(0,0,4000),ECC_Visibility,Query)
			&& Floor.ImpactPoint.Z<StartPoint.Z-7 && Floor.ImpactNormal.Z>.5f)
		{
			Site.Pose.SetLocation(Floor.ImpactPoint);
			if (ARylraCampActor* Actor=Shared().Camp.FindRef(Site.Id)) Actor->SetActorLocation(Floor.ImpactPoint);
		}
	}
}

void URylraFieldComponent::RestoreEnvironment()
{
	ImpactUntil=0;
	PendingBlasts.Reset();
	DiscardDebris();
	for (TActorIterator<ARylraBreakable> It(GetWorld());It;++It)
	{
		const float* Health=Shared().State.Environment.Find(It->PieceId);
		It->SetBroken(Health && *Health<=0.f);
	}
}

void URylraFieldComponent::Fragments(FVector Center,FVector Extent,bool bMetal,int32 Count)
{
	if (!ShardMesh || Count<=0) return;
	// Limit the transient physics cost even during a chain reaction. Collision
	// changes and saved state are independent of the cosmetic fragment budget.
	if (FVector::DistSquared(Center,Player->GetPawn()->GetActorLocation())>FMath::Square(5500.f)) return;
	int32 Live=0;
	for (TActorIterator<AOutlandsBuildDebris> It(GetWorld());It;++It) Live+=It->GetActiveChunkCount();
	Count=FMath::Min(Count,96-Live);
	if (Count<=0) return;
	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags|=RF_Transient;
	Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pieces=GetWorld()->SpawnActor<AOutlandsBuildDebris>(AOutlandsBuildDebris::StaticClass(),FTransform(Center),Spawn);
	if (Pieces) Pieces->Launch(Center,Extent,bMetal,Count,ShardMesh,ShardWood,ShardSteel);
}

void URylraFieldComponent::DiscardDebris()
{
	for (TActorIterator<ARylraBlast> It(GetWorld());It;++It) It->Destroy();
	for (TActorIterator<AOutlandsBuildDebris> It(GetWorld());It;++It) It->Destroy();
	for (TActorIterator<AGeometryCollectionActor> It(GetWorld());It;++It)
		if (It->ActorHasTag(TEXT("RylraFracture"))) It->Destroy();
}

void URylraFieldComponent::PlayBlast(FVector Origin)
{
	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags |= RF_Transient;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	GetWorld()->SpawnActor<ARylraBlast>(ARylraBlast::StaticClass(),FTransform(Origin),Spawn);
	UGameplayStatics::PlaySoundAtLocation(this,BlastSound,Origin,.8f,.82f);
}

void URylraFieldComponent::Shockwave(FVector Center)
{
	// Resolve chained ruptures iteratively, once per tank, after collecting
	// each blast's contacts. This also protects the camp array from reentry.
	PendingBlasts.Add(Center);
	if (bResolvingImpacts) return;
	TGuardValue<bool> Guard(bResolvingImpacts,true);
	constexpr float Radius=620.f;
	while (!PendingBlasts.IsEmpty())
	{
		const FVector Origin=PendingBlasts.Pop();
		// Only the cue is transient. Late joiners receive the changed cover and
		// resources independently without replaying an earlier chain reaction.
		if (auto* Public = GetWorld()->GetGameState<ARylraGameState>(); Public && GetNetMode()!=NM_Standalone && Public->HasAuthority())
			Public->MulticastBlast(Origin);
		else PlayBlast(Origin);
		if (auto* Mode=GetWorld()->GetAuthGameMode<AOutlandsGameMode>())
			if (auto* Land=Mode->GetMeadow()) Land->PrepareBlast(Origin,Radius);
		TArray<FOverlapResult> Hits;
		GetWorld()->OverlapMultiByObjectType(Hits,Origin,FQuat::Identity,FCollisionObjectQueryParams::AllObjects,
			FCollisionShape::MakeSphere(Radius),FCollisionQueryParams(SCENE_QUERY_STAT(RylraBlast)));
		TSet<AActor*> Seen;
		TArray<FBlastTarget> Affected;
		for (const auto& Overlap : Hits)
		{
			AActor* Actor=Overlap.GetActor();
			if (!IsValid(Actor) || Seen.Contains(Actor) ||
				!(CanStrike(Actor) || Actor->IsA<AOutlandsResourceSite>() || Actor->IsA<APawn>())) continue;
			const auto* Component=Overlap.GetComponent();
			if (!Component) continue;
			const FVector Towards=Component->Bounds.Origin;
			FHitResult Barrier;
			const bool bBlocked=GetWorld()->LineTraceSingleByChannel(Barrier,Origin,Towards,ECC_Visibility);
			if (bBlocked && Barrier.GetActor()!=Actor) continue;
			const FVector Point=bBlocked ? Barrier.ImpactPoint : Towards;
			const float Fraction=FVector::Distance(Origin,Point)/Radius;
			if (Fraction>=1.f) continue;
			Seen.Add(Actor);
			Affected.Add({Actor,Point,1.f-Fraction*Fraction});
		}
		for (const auto& Hit : Affected)
		{
			AActor* Target=Hit.Actor.Get();
			if (!Target) continue;
			if (Target->IsA<APawn>())
			{
				auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
				if (!ASC) continue;
				auto Effect=USaltAssetManager::GetSubclass(USaltGameData::Get().DamageGameplayEffect_SetByCaller);
				auto Spec=ASC->MakeOutgoingSpec(Effect,1.f,ASC->MakeEffectContext());
				if (!Spec.IsValid()) continue;
				Spec.Data->SetSetByCallerMagnitude(SaltGameplayTags::SetByCaller_Damage,Hit.Force*90.f);
				ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
			}
			else DamageTarget(Target,Hit.Point,Origin,StrikeType::Blast,Hit.Force);
		}
	}
	Bag->MarkDirty();
}
