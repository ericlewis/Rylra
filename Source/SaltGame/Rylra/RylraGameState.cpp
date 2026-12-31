#include "Rylra/RylraGameState.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Cosmetics/SaltPawnComponent_CharacterParts.h"
#include "GameFramework/PlayerState.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Rylra/RylraOperator.h"
#include "Net/UnrealNetwork.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSkyDirector.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Rylra/RylraBreakable.h"
#include "Rylra/RylraFieldComponent.h"
#include "Rylra/RylraMeadow.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraGameState)

bool ARylraPlayerState::IsNetRelevantFor(const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation) const
{
	if (const auto* PC = Cast<AOutlandsPlayerController>(GetOwner()))
		if (PC != RealViewer && !PC->Survival->CanSpawnInCamp()) return false;
	return Super::IsNetRelevantFor(RealViewer,ViewTarget,SrcLocation);
}

ARylraGameState::ARylraGameState(const FObjectInitializer& Initializer) : Super(Initializer)
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARylraGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, Economy);
	DOREPLIFETIME(ThisClass, Goods);
	DOREPLIFETIME(ThisClass, Crew);
	DOREPLIFETIME(ThisClass, MaxCargo);
	DOREPLIFETIME(ThisClass, MarketRefreshSeconds);
	DOREPLIFETIME(ThisClass, Extraction);
	DOREPLIFETIME(ThisClass, Sites);
	DOREPLIFETIME(ThisClass, bRelay);
	DOREPLIFETIME(ThisClass, Resources);
	DOREPLIFETIME(ThisClass, Caches);
	DOREPLIFETIME(ThisClass, Broken);
}

void ARylraGameState::BeginPlay()
{
	Super::BeginPlay();
	if (TActorIterator<ARylraMeadow> It(GetWorld()); It) Meadow = *It;
	if (!HasAuthority())
	{
		GetWorld()->SpawnActor<AOutlandsSkyDirector>();
		OnRep_Economy();
		bCampPending = bTerrainPending = true;
	}
}

void ARylraGameState::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority())
	{
		RefreshIn -= DeltaSeconds;
		if (RefreshIn > 0.f) return;
		RefreshIn = .2f;
		if (auto* Mode = GetWorld()->GetAuthGameMode<AOutlandsGameMode>()) Publish(*Mode);
		return;
	}

	const auto* PC = Cast<AOutlandsPlayerController>(GetWorld()->GetFirstPlayerController());
	if (!PC || !PC->Survival->IsWorldReady() || !PC->GetPawn()) return;
	RefreshIn -= DeltaSeconds;
	if (RefreshIn <= 0.f)
	{
		RefreshIn = .16f;
		for (const auto& Peer : Crew)
		{
			auto* Body = Peer.Member ? Peer.Member->GetPawn() : nullptr;
			if (!IsValid(Body) || Body==PC->GetPawn()) continue;
			if (auto* Wearer = Body->FindComponentByClass<USaltPawnComponent_CharacterParts>())
				for (auto* Part : Wearer->GetCharacterPartActors())
					if (auto* Soldier = Cast<ARylraOperator>(Part))
						Soldier->ShowCrewGear(PC->Harvesting,Peer.Tool,Peer.Swing);
		}
	}
	if (bCampPending)
	{
		PC->Field->ApplySharedSites(Sites,bRelay);
		bCampPending = false;
	}
	if (bTerrainPending && !Goods.IsEmpty())
	{
		TMap<FName,int32> Units;
		for (const auto& Node : Resources) Units.Add(Node.Node,Node.Units);
		if (Meadow) Meadow->RestoreHarvest(Units);
		for (TActorIterator<AOutlandsResourceSite> It(GetWorld()); It; ++It)
			if (const auto* Remaining = Units.Find(It->GetFName()); Remaining && It->RemainingUnits != *Remaining)
				It->RestoreUnits(*Remaining);
		for (TActorIterator<AOutlandsLootSite> It(GetWorld()); It; ++It)
		{
			const auto* Entry = Caches.FindByPredicate([&It](const auto& E) { return E.Name == It->GetFName(); });
			if (Entry && Goods.IsValidIndex(Entry->GoodIndex) && (It->GetGoodIndex() != Entry->GoodIndex || It->GetUnits() != Entry->Units))
				It->Restock(Entry->GoodIndex, Entry->Units, Goods[Entry->GoodIndex].Name);
		}
		const TSet<FName> Missing(Broken);
		for (TActorIterator<ARylraBreakable> It(GetWorld()); It; ++It)
			if (!It->IsBroken() && Missing.Contains(It->PieceId))
			{
				It->SetBroken(true);
				const FVector At = It->GetActorLocation();
				if (bTerrainReady && FVector::DistSquared(At,PC->GetPawn()->GetActorLocation()) < FMath::Square(5500.f))
					It->ReleaseFracture(At);
			}
		bTerrainReady = true;
		bTerrainPending = false;
	}
}

void ARylraGameState::MulticastBlast_Implementation(FVector_NetQuantize10 Origin)
{
	if (const auto* PC = Cast<AOutlandsPlayerController>(GetWorld()->GetFirstPlayerController()))
		PC->Field->PlayBlast(Origin);
}

void ARylraGameState::Publish(AOutlandsGameMode& Mode)
{
	Economy = Mode.CaptureEconomy();
	Goods = Mode.GetGoods();
	MaxCargo = Mode.GetMaxCargoUnits();
	MarketRefreshSeconds = Mode.MarketRefreshSeconds;
	Extraction = Mode.GetExtractionProgress();
	Crew.Reset();
	if (!Mode.GetCampBag() || !Mode.GetCampBag()->IsWorldReady() ||
		Mode.CrewCount() < (Mode.IsHostedCamp() ? 1 : 2)) return;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const auto* PC = Cast<AOutlandsPlayerController>(It->Get());
		if (!PC || !PC->GetPawn() || !PC->Survival->IsWorldReady()) continue;
		auto& Peer = Crew.AddDefaulted_GetRef();
		Peer.Member = PC->PlayerState;
		Peer.Location = PC->GetPawn()->GetActorLocation();
		Peer.Tool = uint8(PC->Harvesting->GetSelectedTool());
		Peer.Swing = PC->Harvesting->GetSwingNumber();
	}
	const auto& State = Mode.GetCampField()->GetSettlement();
	bRelay = State.bRelay;
	Sites = State.Sites;
	Broken.Reset();
	for (const auto& Part : State.Environment)
		if (Part.Value <= 0.f) Broken.Add(Part.Key);
	Caches.Reset();
	for (TActorIterator<AOutlandsLootSite> It(GetWorld()); It; ++It)
		Caches.Add({It->GetFName(),It->GetGoodIndex(),It->GetUnits()});
	Resources.Reset();
	for (TActorIterator<AOutlandsResourceSite> It(GetWorld()); It; ++It)
	{
		// A pristine MAWI stand stays instanced on every peer. Only changed
		// nodes need a stable coordinate key, including on a late join.
		if (It->ActorHasTag(TEXT("MeadowHarvest")) && It->RemainingUnits == 4 * It->UnitsPerHarvest) continue;
		Resources.Add({It->GetFName(),It->RemainingUnits});
	}
}

void ARylraGameState::OnRep_Camp() { bCampPending = true; }
void ARylraGameState::OnRep_Terrain() { bTerrainPending = true; }

void ARylraGameState::OnRep_Economy()
{
	const float H = Economy.TimeOfDayHours;
	if (H < 0.f) return;
	if (auto* Bus = UOutlandsEventBus::Get(this))
		Bus->OnTimeOfDayChanged.Broadcast(H, AOutlandsGameMode::NightAt(H));
}

int32 ARylraGameState::GetCargoCount() const
{
	int32 Total = 0;
	for (const auto& Good : Goods) Total += Good.Held;
	return Total;
}

int32 ARylraGameState::GetBuyPrice(int32 Index, const AOutlandsTraderSite* Trader) const
{
	return AOutlandsGameMode::BuyAt(GetSellPrice(Index,Trader));
}

int32 ARylraGameState::GetSellPrice(int32 Index, const AOutlandsTraderSite* Trader) const
{
	const int32 Dealer = Trader ? Trader->DealerIndex : 0;
	return Economy.Dealers.IsValidIndex(Dealer) && Economy.Dealers[Dealer].Prices.IsValidIndex(Index) ? Economy.Dealers[Dealer].Prices[Index] : 0;
}

int32 ARylraGameState::GetDealerStock(int32 Index, const AOutlandsTraderSite* Trader) const
{
	const int32 Dealer = Trader ? Trader->DealerIndex : 0;
	return Economy.Dealers.IsValidIndex(Dealer) && Economy.Dealers[Dealer].Stock.IsValidIndex(Index) ? Economy.Dealers[Dealer].Stock[Index] : 0;
}

FString ARylraGameState::GetMarketHeadline(const AOutlandsTraderSite* Trader) const
{
	return AOutlandsGameMode::MarketHeadline(Trader, Goods, Economy.EventDealerIndex, Economy.EventGoodIndex, Economy.bEventShortage);
}
