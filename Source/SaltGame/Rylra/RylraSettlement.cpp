#include "Rylra/RylraFieldComponent.h"

#include "Algo/Count.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsCoast.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsRaiderDirector.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Rylra/RylraCampActor.h"

namespace
{
	constexpr float CircuitSpan = 800.f;
	constexpr float UseDistance = 280.f;
	bool Connects(const FRylraSite& A, FVector Target, float Radius)
	{
		return FVector::DistSquared(A.Pose.GetLocation(),Target) < FMath::Square(Radius);
	}
	bool Conducts(const FRylraSite& S)
	{
		return S.bPowered && (S.Kind=="Generator" || S.Kind=="Repeater");
	}
}

bool URylraFieldComponent::Reachable(const FVector& Target, float Range, const AActor* Ignore) const
{
	if (!Ready() || Target.ContainsNaN()) return false;
	const APawn* Pawn = Player->GetPawn();
	if (FVector::DistSquared(Target,Pawn->GetActorLocation()) > FMath::Square(Range)) return false;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RylraReach),false,Pawn);
	if (Ignore) Query.AddIgnoredActor(Ignore);
	return !GetWorld()->LineTraceTestByChannel(Pawn->GetPawnViewLocation(),Target+FVector(0,0,25),ECC_Visibility,Query);
}

bool URylraFieldComponent::Near(FName Kind, float Radius) const
{
	if (!Ready()) return false;
	const FVector Here = Player->GetPawn()->GetActorLocation();
	if (Kind == "Bench" || Kind == "PoweredBench")
	{
		for (TActorIterator<AOutlandsBuilding> It(GetWorld()); It; ++It)
		{
			const auto Record = It->GetRecord();
			if (Record.Piece != EOutlandsBuildPiece::Workbench || !Record.Id.IsValid() || It->Tags.Contains("OutlandsPreview")) continue;
			if (!Reachable(It->GetActorLocation(), Radius, *It)) continue;
			if (Kind == "Bench") return true;
			for (const auto& Node : Shared().State.Sites)
				if (Conducts(Node) && Connects(Node,It->GetActorLocation(),CircuitSpan)) return true;
		}
		return false;
	}
	for (const auto& Site : Shared().State.Sites)
	{
		if (!Connects(Site,Here,Radius)) continue;
		if ((Kind == "Heat" || Kind == "HotStill") && Site.Fuel > 0 &&
			(Site.Kind == "Still" || (Kind == "Heat" && Site.Kind == "Fire")) &&
			Reachable(Site.Pose.GetLocation(),Radius,Shared().Camp.FindRef(Site.Id))) return true;
		if (Kind == Site.Kind) return true;
	}
	return false;
}

bool URylraFieldComponent::GroundPoint(FVector Desired, FVector& Result) const
{
	if (Desired.ContainsNaN() || !Player) return false;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RylraGround),false,Player->GetPawn());
	if (!GetWorld()->LineTraceSingleByChannel(Hit,Desired+FVector(0,0,85),Desired-FVector(0,0,420),ECC_Visibility,Params)
		|| Hit.ImpactNormal.Z < .86f || Cast<ARylraCampActor>(Hit.GetActor()) || Cast<APawn>(Hit.GetActor())) return false;
	Result = Hit.ImpactPoint;
	return true;
}

bool URylraFieldComponent::CanPlace(FName Kind, FVector Point, FVector& Result) const
{
	if (Kind=="Recovery" || Kind=="Salvage" || !ARylraCampActor::HasModel(Kind) || !Ready() || Bag->GetItemCount(Kind)<1) return false;
	if (Algo::CountIf(Shared().State.Sites,[](const FRylraSite& S){ return S.Kind!="Salvage" && S.Kind!="Recovery"; })>=128) return false;
	if (!GroundPoint(Point,Result) || !Reachable(Result,355)) return false;
	if (FVector::Dist2D(Player->GetPawn()->GetActorLocation(),Result) < 100.f || Result.Z < OutlandsCoast::WaterLevel(GetWorld())-20) return false;
	if (Kind=="Basket" && FMath::Abs(OutlandsCoast::DistanceToBank(GetWorld(), Result))>650.f) return false;
	for (const auto& Other : Shared().State.Sites)
		if (Connects(Other,Result,115.f)) return false;
	const FVector Extent(38,38,35);
	return !GetWorld()->OverlapBlockingTestByChannel(Result+FVector(0,0,60), FQuat::Identity,
		ECC_Pawn,FCollisionShape::MakeBox(Extent),FCollisionQueryParams(SCENE_QUERY_STAT(RylraFootprint),false,Player->GetPawn()));
}

void URylraFieldComponent::UpdatePreview()
{
	if (!Ready() || Placement.IsNone()) return;
	if (!Preview)
	{
		Preview = GetWorld()->SpawnActor<ARylraCampActor>();
		if (!Preview || !Preview->Configure(Placement,true)) { Close(); return; }
	}
	const FRotator View = Player->GetControlRotation();
	const float Forward = FMath::Clamp(215.f+float(FRotator::NormalizeAxis(View.Pitch))*1.75f,115.f,280.f);
	const FVector Aim = Player->GetPawn()->GetActorLocation() + FRotator(0,View.Yaw,0).Vector()*Forward;
	FVector Ground = Aim-FVector(0,0,90);
	bValidPreview = CanPlace(Placement,Aim,Ground);
	Preview->SetActorLocationAndRotation(Ground,FRotator(0,View.Yaw+PlacementYaw,0));
	Preview->SetPreview(bValidPreview);
}

bool URylraFieldComponent::PlaceSite(FName Kind, FVector Point, float Yaw)
{
	FVector Ground;
	if (!FMath::IsFinite(Yaw) || !CanPlace(Kind,Point,Ground)) return false;
	if (!Player->HasAuthority())
	{
		Player->ServerPlaceDevice(Kind,Ground,FRotator::NormalizeAxis(Yaw));
		return true;
	}
	FRylraSite Site;
	Site.Id = FGuid::NewGuid();
	Site.Kind = Kind;
	Site.Pose = FTransform(FRotator(0,Yaw,0),Ground);
	Site.bActive = Kind == "Lamp" || Kind == "Repeater" || Kind == "Basket";
	SpawnSite(Site);
	if (!Shared().Camp.Contains(Site.Id)) return false;
	if (!Bag->TrySpendItems({{Kind,1}}))
	{
		Shared().Camp.FindChecked(Site.Id)->Destroy();
		Shared().Camp.Remove(Site.Id);
		return false;
	}
	Shared().State.Sites.Add(Site);
	Close();
	Message(Describe(Kind) + TEXT(" placed."));
	return true;
}

void URylraFieldComponent::SpawnSite(const FRylraSite& Site)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARylraCampActor* Actor = GetWorld()->SpawnActor<ARylraCampActor>(ARylraCampActor::StaticClass(),Site.Pose,Params);
	if (!Actor) return;
	if (!Actor->Configure(Site.Kind,false)) { Actor->Destroy(); return; }
	Shared().Camp.Add(Site.Id,Actor);
	Actor->ShowState(Site);
}

void URylraFieldComponent::RemoveSite(int32 Index)
{
	const auto Id = Shared().State.Sites[Index].Id;
	if (State.Home == Id) State.Home.Invalidate();
	if (ARylraCampActor* Actor = Shared().Camp.FindRef(Id)) Actor->Destroy();
	Shared().Camp.Remove(Id);
	Shared().State.Integrity.Remove(Id);
	Shared().State.Sites.RemoveAt(Index);
	Bag->MarkDirty();
}

int32 URylraFieldComponent::Closest() const
{
	if (!Ready()) return INDEX_NONE;
	const FVector Here = Player->GetPawn()->GetActorLocation();
	const FVector Look = Player->GetControlRotation().Vector().GetSafeNormal2D();
	int32 Best = INDEX_NONE;
	float Score = 0;
	for (int32 i = 0; i < Shared().State.Sites.Num(); ++i)
	{
		const auto& S = Shared().State.Sites[i];
		const FVector To = S.Pose.GetLocation()-Here;
		if (To.SizeSquared() > UseDistance*UseDistance) continue;
		const float Facing = FVector::DotProduct(To.GetSafeNormal2D(),Look);
		if (Facing < .45f && To.Size2D() > 95.f) continue;
		const float Value = 1.5f + Facing - float(To.Size2D())/UseDistance;
		if (Value>Score && Reachable(S.Pose.GetLocation(),UseDistance,Shared().Camp.FindRef(S.Id))) { Score=Value; Best=i; }
	}
	return Best;
}

FGuid URylraFieldComponent::ClosestSiteId() const
{
	const int32 Index = Closest();
	return Index == INDEX_NONE ? FGuid() : Shared().State.Sites[Index].Id;
}

bool URylraFieldComponent::CanReachBuilding(const AOutlandsBuilding* Building, float Range) const
{
	return IsValid(Building) && !Building->IsPreview() && Building->GetRecord().Id.IsValid() &&
		Reachable(Building->GetActorLocation(),Range,Building);
}

void URylraFieldComponent::ApplySharedSites(const TArray<FRylraSite>& Sites, bool bRelay)
{
	if (GetOwner()->HasAuthority()) return;
	TSet<FGuid> Live;
	for (const auto& Site : Sites)
	{
		Live.Add(Site.Id);
		if (auto* Actor = Camp.FindRef(Site.Id).Get(); IsValid(Actor))
		{
			if (!Actor->GetActorTransform().Equals(Site.Pose)) Actor->SetActorTransform(Site.Pose);
			Actor->ShowState(Site);
		}
		else SpawnSite(Site);
	}
	for (auto It = Camp.CreateIterator(); It; ++It)
		if (!Live.Contains(It.Key()))
		{
			if (IsValid(It.Value())) It.Value()->Destroy();
			It.RemoveCurrent();
		}
	State.Sites = Sites;
	State.bRelay = bRelay;
}

bool URylraFieldComponent::UseSite(bool bSecondary)
{
	const int32 Index = Closest();
	if (Index == INDEX_NONE) return false;
	auto& Site = Shared().State.Sites[Index];
	if (!Player->HasAuthority()) { Player->ServerUseDevice(Site.Id,bSecondary); return true; }
	const FName Kind = Site.Kind;
	if (Kind == "Recovery" || Kind == "Salvage")
	{
		bool bLeft=false;
		for (auto& Pair : Site.Contents)
		{
			const int32 Before=Bag->GetItemCount(Pair.Key);
			Bag->AddItem(Pair.Key, Pair.Value);
			Pair.Value -= Bag->GetItemCount(Pair.Key)-Before;
			bLeft |= Pair.Value>0;
		}
		if (auto* Mode=GetWorld()->GetAuthGameMode<AOutlandsGameMode>())
			for (int32 I=0;I<Site.Cargo.Num();++I)
			{
				Site.Cargo[I]-=Mode->AddCargo(I,Site.Cargo[I]);
				bLeft |= Site.Cargo[I]>0;
			}
		if (bLeft)
		{
			Bag->MarkDirty();
			Message(TEXT("Make room for the remaining supplies."),false);
			return true;
		}
		RemoveSite(Index);
		Message(Kind=="Recovery" ? TEXT("Recovered your field kit.") : TEXT("Recovered salvage."));
		return true;
	}
	if (Site.Stock>0 && (Kind=="Fire" || Kind=="Still" || Kind=="Receiver"))
	{
		if (bSecondary) { Message(TEXT("Collect the supplies before packing."),false); return false; }
		if (Kind=="Receiver")
		{
			if (Bag->GetItemCount("Components")>999997 || Bag->GetItemCount("Ration")>999998) return false;
			Bag->AddItem("Components",3);
			Bag->AddItem("Ration",2);
			--Site.Stock;
			Message(TEXT("Collected the supply delivery."));
		}
		else
		{
			const int32 Count = FMath::Min(Site.Stock,1000000-Bag->GetItemCount("Charcoal"));
			if (Count<=0) return false;
			Bag->AddItem("Charcoal",Count);
			Site.Stock -= Count;
			Message(TEXT("Collected charcoal."));
		}
		return true;
	}
	if (Kind=="Breaker" && (!bSecondary || Site.bActive))
	{
		if (bSecondary) { Message(TEXT("Disarm before packing."),false); return false; }
		Site.bActive=!Site.bActive;
		Site.Fuel=Site.bActive ? 5.f : 0.f;
		if (ARylraCampActor* Device=Shared().Camp.FindRef(Site.Id)) Device->ShowState(Site);
		Bag->MarkDirty();
		Message(Site.bActive ? TEXT("Pulse breaker armed. Move clear!") : TEXT("Breaker disarmed."),!Site.bActive);
		return true;
	}
	if (bSecondary && Kind != "Generator" && Kind != "Locker")
	{
		if (Site.Kind == "Planter" && Site.bActive) { Message(TEXT("Harvest the crop before packing the bed."),false); return false; }
		RemoveSite(Index);
		Bag->AddItem(Kind,1);
		Message(Describe(Kind) + TEXT(" packed."));
		return true;
	}
	if (Kind=="Fire" || Kind=="Still" || (Kind=="Locker" && bSecondary))
	{
		if (Site.Fuel >= 480.f || !Bag->TrySpendItems({{"Timber",2}})) { Message(TEXT("Needs 2 timber or space for fuel."),false); return false; }
		Site.Fuel += Kind=="Locker" ? 300.f : 90.f;
		Message(Kind=="Locker" ? TEXT("Camp maintenance supplied.") : TEXT("Fire stoked. Use the craft page nearby."));
	}
	else if (Kind=="Catchment" || Kind=="Basket")
	{
		if (Site.Stock < 1) { Message(Kind=="Basket" ? TEXT("No catch yet.") : TEXT("Waiting for rain."),false); return false; }
		Bag->AddItem(Kind=="Catchment" ? "Water" : "Catch",Site.Stock);
		Site.Stock = 0;
		Message(Kind=="Basket" ? TEXT("Collected fish.") : TEXT("Bottled rainwater."));
	}
	else if (Kind=="Planter")
	{
		if (Site.Progress >= 1.f)
		{
			Site.bActive = false; Site.Progress = 0;
			Bag->AddItem("Produce",4); Bag->AddItem("Seed",2); Bag->AddItem("Fiber",3);
			Message(TEXT("Picked greens, fibre and seeds."));
		}
		else if (!Site.bActive)
		{
			if (!Bag->TrySpendItems({{"Seed",1}})) { Message(TEXT("Gather a seed from a tree."),false); return false; }
			Site.bActive = true;
			Message(TEXT("Planted. Water the bed or wait for rain."));
		}
		else
		{
			if (Site.Fuel > 90.f || !Bag->TrySpendItems({{"Water",1}})) { Message(TEXT("Needs drinking water and dry soil."),false); return false; }
			Site.Fuel += 110.f;
			Message(TEXT("Soil watered."));
		}
	}
	else if (Kind=="Locker")
	{
		State.Home = Site.Id;
		Message(TEXT("Return point set. Feed timber with T to maintain nearby structures."));
	}
	else if (Kind=="Generator")
	{
		if (bSecondary)
		{
			if (Site.Fuel <= 0) { Message(TEXT("Generator empty."),false); return false; }
			Site.bActive = !Site.bActive;
		}
		else
		{
			if (Site.Fuel >= 600 || !Bag->TrySpendItems({{"Fuel",1}})) { Message(TEXT("Needs a fuel can or room in the tank."),false); return false; }
			Site.Fuel += 150.f; Site.bActive = true;
		}
		Message(Site.bActive ? TEXT("Generator running.") : TEXT("Generator stopped."));
	}
	else if (Kind=="Receiver")
	{
		if (!Site.bPowered) { Message(TEXT("Connect power within 8 metres."),false); return false; }
		if (Site.Progress > 0) { Message(TEXT("A supply call is already out."),false); return false; }
		Site.bActive = true; Site.Progress = 1;
		Message(TEXT("Signal sent. Keep the radio powered for 45 seconds."));
	}
	else if (Kind=="Lamp") { Site.bActive = !Site.bActive; Message(Site.bActive ? TEXT("Switch on.") : TEXT("Switch off.")); }
	else if (Kind=="Repeater") Message(Site.bPowered ? TEXT("Circuit live.") : TEXT("No power within 8 metres."),Site.bPowered);
	return true;
}

bool URylraFieldComponent::GatherShore()
{
	if (!Ready() || State.ScavengeTime > 0.f) return false;
	const FVector Here = Player->GetPawn()->GetActorLocation();
	if (FMath::Abs(OutlandsCoast::DistanceToBank(GetWorld(), Here)) > 590.f) return false;
	if (!Player->HasAuthority()) { Player->ServerPack(ERylraPackAction::Shore,NAME_None); return true; }
	Bag->AddItem("Brine",2);
	const bool bCatch = State.FishingTime <= 0;
	if (bCatch) { Bag->AddItem("Catch",1); State.FishingTime = 32.f; }
	State.ScavengeTime = 6.f;
	Message(bCatch ? TEXT("Found shellfish and two flasks of shore water.") : TEXT("Collected shore water. Purify it by a fire."));
	return true;
}

void URylraFieldComponent::AdvanceCamp(float Dt)
{
	// Clear expired timers first. Each rupture may remove other devices and
	// must finish before computing power or allocating site references.
	TArray<FVector, TInlineAllocator<4>> Expired;
	for (int32 I=Shared().State.Sites.Num()-1; I>=0; --I)
	{
		auto& Site=Shared().State.Sites[I];
		if (Site.Kind!="Breaker" || !Site.bActive) continue;
		Site.Fuel-=Dt;
		if (Site.Fuel>0) continue;
		Expired.Add(Site.Pose.GetLocation()+FVector(0,0,29));
		RemoveSite(I);
	}
	for (const FVector& Origin : Expired) Shockwave(Origin);
	if (State.bRespawning) return;
	TArray<int32, TInlineAllocator<16>> Live;
	for (int32 i = 0; i < Shared().State.Sites.Num(); ++i)
	{
		auto& Site = Shared().State.Sites[i];
		Site.bPowered = false;
		if (Site.Kind=="Generator" && Site.bActive)
		{
			Site.Fuel = FMath::Max(0.f,Site.Fuel-Dt);
			Site.bPowered = Site.bActive = Site.Fuel > 0;
			if (Site.bPowered) Live.Add(i);
		}
	}
	// Only generators seed the walk. A disconnected ring of junctions must go dark.
	for (int32 n = 0; n < Live.Num(); ++n)
	{
		const auto& Source = Shared().State.Sites[Live[n]];
		for (int32 i=0; i<Shared().State.Sites.Num(); ++i)
		{
			auto& Target = Shared().State.Sites[i];
			if (Target.bPowered || (Target.Kind!="Repeater" && Target.Kind!="Lamp" && Target.Kind!="Receiver")) continue;
			if (!Connects(Source,Target.Pose.GetLocation(),CircuitSpan)) continue;
			Target.bPowered = true;
			if (Target.Kind=="Repeater") Live.Add(i);
		}
	}
	const float Rain = GetStorm();
	for (auto& Site : Shared().State.Sites)
	{
		const FName K = Site.Kind;
		if (K=="Fire" || K=="Still" || K=="Locker")
		{
			const float Previous = Site.Fuel;
			Site.Fuel = FMath::Max(0.f,Site.Fuel-Dt);
			if (Previous > 0 && K!="Locker")
			{
				Site.Progress += Dt;
				if (Site.Progress >= 28.f)
				{
					// In a shared camp the output waits at the station for any
					// crew member. Solo games preserve automatic collection.
					if (GetNetMode()!=NM_Standalone) { ++Site.Stock; Bag->MarkDirty(); }
					else Bag->AddItem("Charcoal",1);
					Site.Progress -= 28.f;
				}
			}
		}
		else if (K=="Planter" || K=="Catchment")
		{
			const FVector Top = Site.Pose.GetLocation()+FVector(0,0,110);
			const bool bRain = Rain>.3f && !GetWorld()->LineTraceTestByChannel(Top,Top+FVector(0,0,1500),ECC_Visibility,
				FCollisionQueryParams(SCENE_QUERY_STAT(RylraRain),false,Shared().Camp.FindRef(Site.Id)));
			if (K=="Catchment")
			{
				if (bRain && Site.Stock<10) Site.Progress += Dt*Rain;
				if (Site.Progress >= 8) { ++Site.Stock; Site.Progress=0; }
			}
			else
			{
				if (bRain) Site.Fuel = FMath::Min(160.f,Site.Fuel+3*Dt);
				if (Site.bActive && Site.Fuel > 0 && Site.Progress < 1)
				{
					Site.Progress = FMath::Min(1.f,Site.Progress+Dt/95.f);
					Site.Fuel = FMath::Max(0.f,Site.Fuel-Dt);
				}
			}
		}
		else if (K=="Basket" && Site.Stock < 4)
		{
			Site.Progress += Dt;
			if (Site.Progress >= 45) { ++Site.Stock; Site.Progress=0; }
		}
		else if (K=="Receiver" && Site.bPowered && Site.bActive)
		{
			Site.Progress += Dt;
			if (Site.Progress >= 46)
			{
				Site.bActive = false; Site.Progress = 0; Shared().State.bRelay = true;
				++Shared().State.Deliveries;
				if (auto* Mode = GetWorld()->GetAuthGameMode<AOutlandsGameMode>()) Mode->AddCredits(60);
				if (GetNetMode()!=NM_Standalone)
				{
					++Site.Stock;
					for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
						if (auto* Crew = Cast<AOutlandsPlayerController>(It->Get()))
							Crew->ShowToast(TEXT("Coast relay online. Collect the delivery at the radio."));
				}
				else
				{
					Bag->AddItem("Components",3); Bag->AddItem("Ration",2);
					Message(TEXT("Coast relay online. Supply delivery received."));
				}
			}
		}
		if (ARylraCampActor* Actor = Shared().Camp.FindRef(Site.Id)) Actor->ShowState(Site);
	}
	PressureClock += Dt;
	TArray<APawn*> NearbyRaiders;
	if (PressureClock >= 6.f)
	{
		PressureClock = 0;
		if (const auto* Mode = GetWorld()->GetAuthGameMode<AOutlandsGameMode>())
			if (const auto* Director = Mode->GetRaiderDirector()) NearbyRaiders = Director->GetRaiderPawns();
	}
	for (TActorIterator<AOutlandsBuilding> It(GetWorld()); It; ++It)
	{
		const FGuid Id = It->GetRecord().Id;
		if (!Id.IsValid() || It->Tags.Contains("OutlandsPreview")) continue;
		float& Strength = Shared().State.Integrity.FindOrAdd(Id,100.f);
		const bool bKept = Shared().State.Sites.ContainsByPredicate([&It](const FRylraSite& S){
			return S.Kind=="Locker" && S.Fuel>0 && Connects(S,It->GetActorLocation(),1200);
		});
		const float Maximum = Shared().State.Reinforced.Contains(Id) ? 180.f : 100.f;
		Strength = FMath::Clamp(Strength + Dt*(bKept ? .25f : -.015f - Rain*.09f),1.f,Maximum);
		It->SetCondition(Strength);
		if (bKept && It->GetRecord().BreachMask && Strength>=Maximum)
			It->SetWallDamage(0.f, It->GetActorLocation(), true);
		for (const auto* Intruder : NearbyRaiders)
		{
			if (!Intruder || FVector::DistSquared(It->GetActorLocation(),Intruder->GetActorLocation()) > 230.f*230.f) continue;
			const bool bCrate = It->GetRecord().Piece==EOutlandsBuildPiece::Storage;
			if (!bCrate && It->GetRecord().Piece!=EOutlandsBuildPiece::Door) continue;
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByChannel(Hit,Intruder->GetPawnViewLocation(),It->GetActorLocation()+FVector(0,0,48),
				ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(RylraRaid),false,Intruder)) && Hit.GetActor()!=*It) continue;
			if (bCrate && !It->IsSecured())
			{
				if (Bag->LoseSupplies(Id)) Message(TEXT("A patrol took supplies from an unlocked crate."),false);
			}
			else if (It->IsSecured())
			{
				Strength=FMath::Max(1.f,Strength-18.f);
				if (Strength<=1)
				{
					Shared().State.Locked.Remove(Id);
					It->SetProtection(Shared().State.Reinforced.Contains(Id),false);
					if (!bCrate && !It->IsDoorOpen()) It->ToggleDoor();
					Message(TEXT("A camp lock broke under pressure."),false);
				}
				else Message(TEXT("A patrol is damaging a secured piece."),false);
				Bag->MarkDirty();
			}
			break;
		}
	}
}

bool URylraFieldComponent::RepairStructure(AOutlandsBuilding* Building, bool bUpgrade)
{
	if (!Ready() || !IsValid(Building) || Building->Tags.Contains("OutlandsPreview") || !Reachable(Building->GetActorLocation(),465.f,Building)) return false;
	const FGuid Id = Building->GetRecord().Id;
	if (!Id.IsValid()) return false;
	if (!Player->HasAuthority())
	{
		Player->ServerStructure(bUpgrade ? ERylraStructureAction::Reinforce : ERylraStructureAction::Repair,Building);
		return true;
	}
	float& Strength = Shared().State.Integrity.FindOrAdd(Id,100.f);
	if (bUpgrade)
	{
		if (Shared().State.Reinforced.Contains(Id) || !Bag->TrySpendItems({{"Ingot",2}})) return false;
		Shared().State.Reinforced.Add(Id);
		Strength = 180;
		Building->SetProtection(true,Building->IsSecured());
		Message(TEXT("Reinforced with refined stock."));
	}
	else
	{
		const float Maximum = Shared().State.Reinforced.Contains(Id) ? 180.f : 100.f;
		if (Strength > Maximum-1.f || !Bag->TrySpendItems({{"Timber",1}})) return false;
		Strength = FMath::Min(Strength+40.f, Maximum);
		Message(TEXT("Structure repaired."));
	}
	Building->SetWallDamage(1.f-Strength/(Shared().State.Reinforced.Contains(Id) ? 180.f : 100.f),
		Player->GetPawn()->GetActorLocation(),true);
	Bag->MarkDirty();
	return true;
}

bool URylraFieldComponent::ToggleLock(AOutlandsBuilding* Building)
{
	if (!Ready() || !IsValid(Building) || Player->GetNearbyBuilding()!=Building || Building->IsPreview() ||
		!Reachable(Building->GetActorLocation(),410.f,Building)) return false;
	const auto R = Building->GetRecord();
	if (!R.Id.IsValid() || (R.Piece!=EOutlandsBuildPiece::Storage && R.Piece!=EOutlandsBuildPiece::Door)) return false;
	if (!Player->HasAuthority()) { Player->ServerStructure(ERylraStructureAction::Lock,Building); return true; }
	if (Shared().State.Locked.Remove(R.Id))
	{
		Building->SetProtection(Shared().State.Reinforced.Contains(R.Id),false);
		Bag->AddItem("Lock",1);
		Message(TEXT("Padlock removed and packed."));
	}
	else
	{
		if (Player->IsStorageOpen() || !Bag->TrySpendItems({{"Lock",1}}))
		{
			Message(TEXT("Close the crate and bring a padlock."),false);
			return false;
		}
		if (Building->IsDoorOpen()) Building->ToggleDoor();
		Shared().State.Locked.Add(R.Id);
		Building->SetProtection(Shared().State.Reinforced.Contains(R.Id),true);
		Message(TEXT("Secured. Press L to unlock."));
	}
	return true;
}

void URylraFieldComponent::ForgetBuilding(FGuid Id)
{
	Shared().State.Integrity.Remove(Id);
	Shared().State.Reinforced.Remove(Id);
	Shared().State.Locked.Remove(Id);
	Bag->ForgetStorage(Id);
}

TArray<FName> URylraFieldComponent::StorageItems() const
{
	TArray<FName> Items;
	if (!Ready() || !Player->GetContextBuilding()) return Items;
	for (const auto& Pair : Bag->GetInventory()) if (Pair.Value > 0) Items.Add(Pair.Key);
	for (const auto& Pair : Bag->GetStoredInventory(Player->GetContextBuilding()->GetRecord().Id))
		if (Pair.Value > 0) Items.AddUnique(Pair.Key);
	Items.Sort(FNameLexicalLess());
	return Items;
}
