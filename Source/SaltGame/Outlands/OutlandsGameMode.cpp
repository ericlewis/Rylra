#include "Outlands/OutlandsGameMode.h"

#include "Character/SaltHealthComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Rylra/RylraCoopSession.h"
#include "Player/SaltPlayerState.h"
#include "Rylra/RylraGameState.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsHUD.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsRaiderDirector.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSkyDirector.h"
#include "Outlands/OutlandsSurvivalComponent.h"

#include "Rylra/RylraFieldComponent.h"
#include "Rylra/RylraMeadow.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsGameMode)

static TAutoConsoleVariable<float> CVarOutlandsExtractionHold(
	TEXT("Outlands.ExtractionHoldSeconds"), 4.0f,
	TEXT("Seconds the player must stay at the extraction site after pressing E before the run banks. <= 0 extracts instantly."));

AOutlandsGameMode::AOutlandsGameMode(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	PlayerControllerClass = AOutlandsPlayerController::StaticClass();
	PlayerStateClass = ARylraPlayerState::StaticClass();
	HUDClass = AOutlandsHUD::StaticClass();
	GameStateClass = ARylraGameState::StaticClass();
}

void AOutlandsGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	bHostedCamp = GetGameInstance()->GetSubsystem<URylraCoopSession>()->IsHosted();
	if (!bHostedCamp) InviteCode = FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(12);

	// Salt reads OptionsString on the next tick. Supplying the mode's default here
	// also works on levels created with plain Engine.WorldSettings.
	if (!UGameplayStatics::HasOption(OptionsString, TEXT("Experience")))
	{
		OptionsString += TEXT("?Experience=B_OutlandsExperience");
	}
}

UOutlandsSurvivalComponent* AOutlandsGameMode::GetCampBag() const
{
	return bHostedCamp ? ServerBag.Get() : (Host.IsValid() ? Host->Survival.Get() : nullptr);
}

URylraFieldComponent* AOutlandsGameMode::GetCampField() const
{
	return bHostedCamp ? ServerField.Get() : (Host.IsValid() ? Host->Field.Get() : nullptr);
}

AOutlandsPlayerController* AOutlandsGameMode::ActiveSurvivor() const
{
	if (!bHostedCamp) return Host.Get();
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = Cast<AOutlandsPlayerController>(It->Get());
		if (PC && PC!=ServerConsole.Get() && PC->GetPawn() && PC->Survival->IsWorldReady()) return PC;
	}
	return nullptr;
}

int32 AOutlandsGameMode::CrewCount() const
{
	int32 Count = 0;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (auto* PC = Cast<AOutlandsPlayerController>(It->Get()); PC && PC!=ServerConsole.Get()) ++Count;
	return Count;
}

bool AOutlandsGameMode::AcceptInvite(const FString& Options, FString& Error) const
{
	const bool bAllowed = bHostedCamp ?
		(GetWorld()->GetNetDriver() && GetWorld()->GetNetDriver()->IsEncryptionRequired() &&
		 UGameplayStatics::ParseOption(Options,TEXT("RylraOnline"))==TEXT("1")) :
		(GetNetMode()==NM_ListenServer && !InviteCode.IsEmpty() &&
		 UGameplayStatics::ParseOption(Options,TEXT("RylraInvite")).Equals(InviteCode,ESearchCase::IgnoreCase));
	if (!bAllowed)
		Error = TEXT("This invitation has expired or is incorrect.");
	else if (!GetCampBag() || !GetCampBag()->IsWorldReady() || GetCampBag()->HasSaveError())
		Error = TEXT("The host is still opening the camp.");
	else if (CrewCount() >= MaxCrew)
		Error = TEXT("The crew is full.");
	return Error.IsEmpty();
}

void AOutlandsGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty()) AcceptInvite(Options, ErrorMessage);
}

APlayerController* AOutlandsGameMode::Login(UPlayer* NewPlayer, ENetRole RemoteRole, const FString& Portal,
	const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	const bool bLocal = Cast<ULocalPlayer>(NewPlayer) != nullptr;
	if (bHostedCamp && !bLocal)
	{
		const auto* Connection = Cast<UNetConnection>(NewPlayer);
		if (!Connection || !Connection->IsEncryptionEnabled())
		{
			ErrorMessage = TEXT("Secure connection required.");
			return nullptr;
		}
	}
	// Re-check at admission. Multiple players can finish loading after the same pre-login.
	if (!bLocal && !AcceptInvite(Options, ErrorMessage)) return nullptr;
	auto* Controller = Super::Login(NewPlayer, RemoteRole, Portal, Options, UniqueId, ErrorMessage);
	if (auto* PC = Cast<AOutlandsPlayerController>(Controller))
	{
		if (!bLocal) PC->Survival->JoinHost(GetCampBag(),GetCampField());
		else if (bHostedCamp)
		{
			// The packaged Game target creates a local controller even with NullRHI.
			// It never receives a pawn, a pack, a return key or a crew slot.
			ServerConsole = PC;
			PC->Survival->SetComponentTickEnabled(false);
			if (PC->PlayerState) PC->PlayerState->SetIsOnlyASpectator(true);
		}
		else Host = PC;
	}
	return Controller;
}

bool AOutlandsGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	if (bHostedCamp && Player==ServerConsole.Get()) return false;
	if (const auto* PC = Cast<AOutlandsPlayerController>(Player))
		if (!PC->Survival->CanSpawnInCamp()) return false;
	return Super::PlayerCanRestart_Implementation(Player);
}

FTransform AOutlandsGameMode::ClearCrewStart(const ACharacter* Character, const FTransform& Start) const
{
	if (!Character || GetNetMode()==NM_Standalone) return Start;
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const FCollisionShape Shape = Capsule->GetCollisionShape();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(RylraArrival), false, Character);
	auto Blocked = [&](const FVector& Point)
	{
		return GetWorld()->OverlapBlockingTestByChannel(Point,FQuat::Identity,ECC_Pawn,Shape,Query);
	};
	if (!Blocked(Start.GetLocation())) return Start;

	// Meadow Reach has a single authored intake start. Salt may select it
	// even when a partial adjustment won't fit the spawned character.
	for (const float Radius : {150.f, 300.f})
	{
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const FVector Offset = FRotator(0,Start.Rotator().Yaw + 90 + 45*Index,0).Vector()*Radius;
			const FVector Center = Start.GetLocation()+Offset;
			FHitResult Floor;
			if (!GetWorld()->LineTraceSingleByChannel(Floor,Center+FVector(0,0,45),Center-FVector(0,0,210),ECC_Visibility,Query)
				|| Floor.ImpactNormal.Z<.85f || Cast<APawn>(Floor.GetActor())) continue;
			const FVector Spot = Floor.ImpactPoint+FVector(0,0,Capsule->GetScaledCapsuleHalfHeight()+4.f);
			if (FMath::Abs(Spot.Z-Center.Z)>75 || Blocked(Spot)) continue;
			FTransform Result = Start;
			Result.SetLocation(Spot);
			return Result;
		}
	}
	return Start;
}

APawn* AOutlandsGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	if (GetNetMode()!=NM_Standalone && Cast<AOutlandsPlayerController>(NewPlayer))
	{
		if (UClass* PawnClass = GetDefaultPawnClassForController(NewPlayer))
			return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer,
				ClearCrewStart(Cast<ACharacter>(PawnClass->GetDefaultObject()),SpawnTransform));
	}
	return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer,SpawnTransform);
}

void AOutlandsGameMode::Logout(AController* Exiting)
{
	if (auto* PC = Cast<AOutlandsPlayerController>(Exiting); PC && PC->Survival->IsGuest() && !GetWorld()->bIsTearingDown)
	{
		PC->Survival->SaveBeforeUnpossess();
		if (GetCampBag() && PC->Survival->IsWorldReady())
		{
			GetCampBag()->SaveWorld();
			if (Host.IsValid()) Host->ShowToast(TEXT("A crew member left the camp."));
		}
	}
	Super::Logout(Exiting);
}

void AOutlandsGameMode::BeginPlay()
{
	if (TActorIterator<ARylraMeadow> It(GetWorld()); It) Meadow = *It;
	Super::BeginPlay();
	if (bHostedCamp)
	{
		auto* Driver = GetWorld()->GetNetDriver();
		if (!Driver || !Driver->IsEncryptionRequired())
		{
			UE_LOG(LogTemp,Error,TEXT("[Rylra online] Required encrypted game driver is unavailable. Stopping."));
			FPlatformMisc::RequestExitWithStatus(false,1,TEXT("Rylra camp has no secure listener"));
			return;
		}
		// A packaged Game can otherwise run at hundreds of frames per second with
		// NullRHI. Let the network driver pace the host independently of graphics settings.
		Driver->bClampListenServerTickRate = true;
		Driver->SetNetServerMaxTickRate(30);
		ServerBag = NewObject<UOutlandsSurvivalComponent>(this);
		ServerField = NewObject<URylraFieldComponent>(this);
		ServerBag->SetIsReplicated(false);
		ServerField->SetIsReplicated(false);
		ServerBag->RegisterComponent();
		ServerField->RegisterComponent();
	}

	Goods = {
		{ FText::FromString(TEXT("Ember")), 42, 42, 0 },
		{ FText::FromString(TEXT("Ghostleaf")), 85, 85, 0 },
		{ FText::FromString(TEXT("Signal")), 155, 155, 0 }
	};

	FindOrSpawnSites();
	RestockCaches();
	InitializeDealers();
	RerollMarket();
	RunEndsAt = GetWorld()->GetTimeSeconds() + RunDurationSeconds;
	MarketChangesAt = GetWorld()->GetTimeSeconds() + MarketRefreshSeconds;
	UpdateClock(true);

	// Presentation stubs (WS1 sky, WS6 raiders) exist from minute one so their
	// owners never need to touch this file again.
	FActorSpawnParameters SkyParams;
	SkyParams.ObjectFlags |= RF_Transient;
	SkyParams.Name = TEXT("Outlands_SkyDirector");
	SkyParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (!bHostedCamp) SkyDirector = GetWorld()->SpawnActor<AOutlandsSkyDirector>(AOutlandsSkyDirector::StaticClass(), FTransform::Identity, SkyParams);
	if (GameState)
	{
		RaiderDirector = Cast<UOutlandsRaiderDirector>(GameState->AddComponentByClass(UOutlandsRaiderDirector::StaticClass(), false, FTransform::Identity, false));
	}
}

float AOutlandsGameMode::ClockHoursFromRun() const
{
	const float ElapsedMinutes = FMath::Max(0.0f, (GetRunDurationSeconds() - GetRemainingRunSeconds()) / 60.0f);
	// The first forest shift opens after sunrise. Street lights fade as the
	// player walks out of the yard, leaving a full day for a first camp.
	return FMath::Fmod((Meadow ? 7.25f : 8.f) + ElapsedMinutes, 24.f);
}

void AOutlandsGameMode::UpdateClock(bool bForceBroadcast)
{
	const float Hours = PinnedTimeOfDayHours >= 0.0f ? PinnedTimeOfDayHours : ClockHoursFromRun();
	if (!bForceBroadcast && FMath::IsNearlyEqual(Hours, TimeOfDayHours, 1.0e-5f)) return;
	TimeOfDayHours = Hours;
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnTimeOfDayChanged.Broadcast(TimeOfDayHours, GetNightAlpha());
}

float AOutlandsGameMode::GetNightAlpha() const
{
	return NightAt(TimeOfDayHours);
}

float AOutlandsGameMode::NightAt(float Hours)
{
	return FMath::Max(1.f-FMath::SmoothStep(4.95f,7.3f,Hours), FMath::SmoothStep(18.9f,20.5f,Hours));
}

void AOutlandsGameMode::SetTimeOfDayHours(float Hours)
{
	PinnedTimeOfDayHours = Hours < 0.0f ? -1.0f : FMath::Fmod(Hours, 24.0f);
	UpdateClock(true);
}

void AOutlandsGameMode::AddHeat(float Delta)
{
	SetHeat(Heat + Delta);
}

void AOutlandsGameMode::SetHeat(float NewHeat)
{
	const float Clamped = FMath::IsFinite(NewHeat) ? FMath::Clamp(NewHeat, 0.0f, 1.0f) : 0.0f;
	if (FMath::IsNearlyEqual(Clamped, Heat)) return;
	Heat = Clamped;
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnThreatChanged.Broadcast(Heat);
}

void AOutlandsGameMode::AddRaiderKill(FVector Where)
{
	++RaidersDowned;
	MarkEconomyDirty();
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnRaiderKilled.Broadcast(Where);
}

int32 AOutlandsGameMode::AddCredits(int32 Delta)
{
	Credits = static_cast<int32>(FMath::Clamp<int64>(static_cast<int64>(Credits) + Delta, 0, MAX_int32));
	MarkEconomyDirty();
	return Credits;
}

float AOutlandsGameMode::GetExtractionHoldSeconds() const
{
	return FMath::Max(0.0f, CVarOutlandsExtractionHold.GetValueOnGameThread());
}

float AOutlandsGameMode::GetExtractionProgress() const
{
	if (!HoldingSite.IsValid() || !GetWorld()) return -1.0f;
	const float HoldSeconds = GetExtractionHoldSeconds();
	if (HoldSeconds <= 0.0f) return 1.0f;
	return FMath::Clamp(static_cast<float>((GetWorld()->GetTimeSeconds() - HoldStartedAt) / HoldSeconds), 0.0f, 1.0f);
}

void AOutlandsGameMode::CancelExtraction()
{
	if (!HoldingSite.IsValid()) return;
	HoldingSite.Reset();
	HoldStartedAt = -1.0;
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnExtractionCancelled.Broadcast();
}

bool AOutlandsGameMode::HasRecentRunSummary(float Window) const
{
	return LastRunSummary.EndedAt >= 0.0 && GetWorld() && GetWorld()->GetTimeSeconds() - LastRunSummary.EndedAt < Window;
}

FString AOutlandsGameMode::GetMarketRadioLine() const
{
	if (!Dealers.IsValidIndex(EventDealerIndex) || !Goods.IsValidIndex(EventGoodIndex)) return FString();
	const FString Person = AOutlandsTraderSite::DealerPersonNameForIndex(EventDealerIndex);
	const FString Stall = AOutlandsTraderSite::DealerNameForIndex(EventDealerIndex);
	const FString Good = Goods[EventGoodIndex].Name.ToString();
	return bEventShortage
		? FString::Printf(TEXT("RADIO: %s at %s is short on %s, paying 45%% over"), *Person, *Stall, *Good)
		: FString::Printf(TEXT("RADIO: %s at %s is flooded with %s, prices down 30%%"), *Person, *Stall, *Good);
}

void AOutlandsGameMode::SetMarketEvent(int32 DealerIndex, int32 GoodIndex, bool bShortage)
{
	EventDealerIndex = Dealers.IsValidIndex(DealerIndex) ? DealerIndex : INDEX_NONE;
	EventGoodIndex = Goods.IsValidIndex(GoodIndex) ? GoodIndex : INDEX_NONE;
	bEventShortage = bShortage;
	ApplyDealerPrices();
	MarkEconomyDirty();
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnMarketShift.Broadcast(EventDealerIndex, EventGoodIndex, bEventShortage);
}

void AOutlandsGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!GetWorld() || Goods.IsEmpty())
	{
		return;
	}

	// Keep an empty camp reachable without consuming a crew's supplies between visits.
	if (bHostedCamp)
	{
		auto* Lead = ActiveSurvivor();
		if (auto* Driver = GetWorld()->GetNetDriver())
		{
			const int32 Rate = CrewCount() ? 30 : 10;
			if (Driver->GetNetServerMaxTickRate()!=Rate) Driver->SetNetServerMaxTickRate(Rate);
		}
		if (!Lead)
		{
			RunEndsAt += DeltaSeconds;
			MarketChangesAt += DeltaSeconds;
			return;
		}
		ServerCampTime += DeltaSeconds;
		if (ServerCampTime>=.25f)
		{
			Lead->Field->AdvanceHostedCamp(FMath::Min(ServerCampTime,2.f));
			ServerCampTime = 0.f;
		}
	}
	const float Now = GetWorld()->GetTimeSeconds();
	UpdateClock(false);
	if (Now >= MarketChangesAt)
	{
		RerollMarket();
		MarketChangesAt = Now + MarketRefreshSeconds;
		if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnMarketShift.Broadcast(EventDealerIndex, EventGoodIndex, bEventShortage);
		if (AOutlandsPlayerController* Player = ActiveSurvivor())
		{
			const FString Radio = GetMarketRadioLine();
			Player->ShowNotice(Radio.IsEmpty() ? TEXT("RADIO: Dealer prices shifted. New local shortage and surplus reports.") : Radio, EOutlandsNoticeKind::Market, 7.0f);
		}
	}
	if (HoldingSite.IsValid())
	{
		AOutlandsPlayerController* Player = ExtractingPlayer.Get();
		const USaltHealthComponent* Health = Player ? USaltHealthComponent::FindHealthComponent(Player->GetPawn()) : nullptr;
		if (!Player || !Player->GetPawn() || Player->GetNearbySite() != HoldingSite.Get() || Player->IsAnyPanelOpen() || !Health || Health->IsDeadOrDying())
		{
			CancelExtraction();
			if (Player) Player->ShowNotice(TEXT("Extraction cancelled. Stay on the pad to bank cargo."), EOutlandsNoticeKind::Warning, 4.0f);
		}
		else if (GetExtractionProgress() >= 1.0f)
		{
			HoldingSite.Reset();
			HoldStartedAt = -1.0;
			EndRun(true);
		}
	}
	if (Now >= RunEndsAt)
	{
		bFinishingEarlyCoastDay = false;
		RunEndsAt += RunDurationSeconds;
		++DayNumber;
		RestockCaches();
		UpdateClock(true);
		MarkEconomyDirty();
	}
}

void AOutlandsGameMode::FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation)
{
	Super::FinishRestartPlayer(NewPlayer, StartRotation);
	if (const auto* Lead = ActiveSurvivor(); Lead && NewPlayer!=Lead && Cast<AOutlandsPlayerController>(NewPlayer))
	{
		auto* FriendState = NewPlayer->GetPlayerState<ASaltPlayerState>();
		const auto* HostState = Lead->GetPlayerState<ASaltPlayerState>();
		if (FriendState && HostState) FriendState->SetGenericTeamId(HostState->GetGenericTeamId());
	}
	if (Cast<AOutlandsPlayerController>(NewPlayer))
	{
		if (USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(NewPlayer->GetPawn()))
		{
			Health->OnDeathStarted.AddUniqueDynamic(this, &ThisClass::HandlePlayerDeath);
			Health->OnHealthChanged.AddUniqueDynamic(this, &ThisClass::HandlePlayerHealthChanged);
		}
	}
}

void AOutlandsGameMode::HandlePlayerHealthChanged(USaltHealthComponent* HealthComponent, float OldValue, float NewValue, AActor* DamageInstigator)
{
	const auto* Pawn = HealthComponent ? Cast<APawn>(HealthComponent->GetOwner()) : nullptr;
	auto* Controller = Pawn ? Cast<AOutlandsPlayerController>(Pawn->GetController()) : nullptr;
	if (!Controller) return;
	if (NewValue>0 && OldValue>NewValue) Controller->Field->Wound(OldValue-NewValue);
	Controller->ClientHealthFeedback(OldValue,NewValue);
}

void AOutlandsGameMode::TryInteract(AOutlandsPlayerController* Player, AOutlandsSite* Site)
{
	if (!Player || !Site || Player->GetNearbySite() != Site)
	{
		if (Player)
		{
			Player->ShowToast(TEXT("Move closer to a cache, the broker, or extraction."));
		}
		return;
	}

	UOutlandsSurvivalComponent* Survival = Player->FindComponentByClass<UOutlandsSurvivalComponent>();
	UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	// Site subclasses added by later workstreams (e.g. raider drop stashes) handle themselves.
	if (Site->CanSelfInteract())
	{
		Site->SelfInteract(Player);
		return;
	}
	if (AOutlandsResourceSite* Resource = Cast<AOutlandsResourceSite>(Site))
	{
		if (!Resource->GetRequiredTool().IsNone())
		{
			Player->ShowToast(Resource->GetInteractLabel());
			return;
		}
		if (Survival)
		{
			const int32 Taken = Resource->Harvest();
			Survival->AddItem(Resource->ResourceType, Taken);
			Player->ShowToast(Taken > 0 ? FString::Printf(TEXT("Gathered %d %s."), Taken, *Resource->ResourceType.ToString()) : TEXT("This deposit is depleted."));
		}
		return;
	}

	if (AOutlandsLootSite* Cache = Cast<AOutlandsLootSite>(Site))
	{
		if (!Cache->IsStocked())
		{
			Player->ShowToast(TEXT("Empty. Supplies return at the next morning shift."));
			return;
		}
		const int32 Space = MaxCargoUnits - GetCargoCount();
		if (Space <= 0)
		{
			Player->ShowToast(TEXT("Cargo full. Sell at the broker or extract."));
			return;
		}
		const int32 GoodIndex = Cache->GetGoodIndex();
		if (!Goods.IsValidIndex(GoodIndex))
		{
			return;
		}
		const bool bWasStocked = Cache->IsStocked();
		const int32 Taken = Cache->TakeUnits(Space);
		Goods[GoodIndex].Held += Taken;
		if (bWasStocked && !Cache->IsStocked())
		{
			++CachesOpened;
			if (Survival)
			{
				Survival->AddItem(TEXT("Ration"), 1);
				Survival->AddItem(TEXT("Fiber"), 2);
				Survival->AddItem(TEXT("Scrap"), 6);
				Survival->AddItem(TEXT("Components"), 2);
			}
		}
		if (Survival) Survival->MarkDirty();
		Player->ShowNotice(FString::Printf(TEXT("Recovered %d %s. Cargo %d/%d."),
			Taken, *Goods[GoodIndex].Name.ToString(), GetCargoCount(), MaxCargoUnits), EOutlandsNoticeKind::Gain, 5.0f);
		if (Bus) Bus->OnCacheLooted.Broadcast(Cache, Taken, bWasStocked && !Cache->IsStocked());
		return;
	}

	if (const AOutlandsTraderSite* Trader = Cast<AOutlandsTraderSite>(Site))
	{
		Player->SetMarketOpen(!Player->IsMarketOpen());
		Player->ShowToast(Player->IsMarketOpen() ? FString::Printf(TEXT("%s open. 1-3 select, B buy, V sell."), *Trader->GetDealerName()) : TEXT("Market closed."));
		return;
	}

	if (AOutlandsExtractionSite* Extraction = Cast<AOutlandsExtractionSite>(Site))
	{
		if (GetExtractionHoldSeconds() <= 0.0f)
		{
			EndRun(true);
			return;
		}
		if (HoldingSite.IsValid())
		{
			CancelExtraction();
			Player->ShowNotice(TEXT("Extraction cancelled."), EOutlandsNoticeKind::Warning, 3.0f);
			return;
		}
		ExtractingPlayer = Player;
		HoldingSite = Extraction;
		HoldStartedAt = GetWorld()->GetTimeSeconds();
		if (Bus) Bus->OnExtractionStarted.Broadcast();
	}
}

void AOutlandsGameMode::TryTrade(AOutlandsPlayerController* Player, int32 GoodIndex, bool bBuy)
{
	TradeQuantity(Player, GoodIndex, bBuy, 1);
}

int32 AOutlandsGameMode::TradeQuantity(AOutlandsPlayerController* Player, int32 GoodIndex, bool bBuy, int32 Quantity)
{
	if (!HasAuthority() || !Player || Player->GetWorld() != GetWorld() || !Goods.IsValidIndex(GoodIndex) || Quantity <= 0) return 0;
	UOutlandsSurvivalComponent* Survival = Player->FindComponentByClass<UOutlandsSurvivalComponent>();
	const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(Player->GetPawn());
	if (!Survival || !Survival->IsWorldReady() || !Player->GetPawn() || !Health || Health->IsDeadOrDying()) return 0;
	UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	AOutlandsTraderSite* Trader = Cast<AOutlandsTraderSite>(Player->GetNearbySite());
	if ((Player->IsLocalController() && !Player->IsMarketOpen()) || !Trader || !Dealers.IsValidIndex(Trader->DealerIndex))
	{
		Player->SetMarketOpen(false);
		Player->ShowNotice(TEXT("Return to a dealer to trade."), EOutlandsNoticeKind::Warning, 5.0f);
		if (Bus) Bus->OnTradeRejected.Broadcast();
		return 0;
	}

	FOutlandsGoodState& Good = Goods[GoodIndex];
	int32& Stock = Dealers[Trader->DealerIndex].Stock[GoodIndex];
	const int32 Price = bBuy ? GetBuyPrice(GoodIndex, Trader) : GetSellPrice(GoodIndex, Trader);
	if (Price <= 0) return 0;
	int32 Units = Quantity;
	if (bBuy)
	{
		Units = FMath::Min(Units, FMath::Max(0, MaxCargoUnits - GetCargoCount()));
		Units = FMath::Min(Units, Credits / Price);
		Units = FMath::Min(Units, Stock);
		if (Units <= 0)
		{
			Player->ShowNotice(Stock <= 0 ? TEXT("Sold out. Try another dealer or wait for a shipment.") :
				GetCargoCount() >= MaxCargoUnits ? TEXT("Cargo full. Sell or store some first.") : TEXT("Not enough credits."), EOutlandsNoticeKind::Warning, 5.0f);
			if (Bus) Bus->OnTradeRejected.Broadcast();
			return 0;
		}
		Credits -= Units * Price;
		Good.Held += Units;
		Stock -= Units;
		TradeProfitThisRun -= Units * Price;
	}
	else
	{
		Units = FMath::Min(Units, Good.Held);
		Units = FMath::Min(Units, 48 - Stock);
		Units = FMath::Min(Units, (MAX_int32 - Credits) / Price);
		if (Units <= 0)
		{
			Player->ShowNotice(Good.Held <= 0 ? TEXT("You have none of that drug to sell.") : TEXT("Dealer storage is full. Try another market."), EOutlandsNoticeKind::Warning, 5.0f);
			if (Bus) Bus->OnTradeRejected.Broadcast();
			return 0;
		}
		Good.Held -= Units;
		Credits += Units * Price;
		Stock += Units;
		UnitsSoldThisRun += Units;
		TradeProfitThisRun += Units * Price;
		if (Units * Price > BestTradeValue)
		{
			BestTradeValue = Units * Price;
			BestTradeText = FString::Printf(TEXT("%d %s for %d CR at %s"), Units, *Good.Name.ToString(), Units * Price, *Trader->GetDealerName());
		}
	}
	Survival->MarkDirty();
	Player->ShowNotice(FString::Printf(TEXT("%s %d %s for %d credits at %s."), bBuy ? TEXT("Bought") : TEXT("Sold"),
		Units, *Good.Name.ToString(), Units * Price, *Trader->GetDealerName()), bBuy ? EOutlandsNoticeKind::Info : EOutlandsNoticeKind::Gain, 5.0f);
	if (Bus) Bus->OnTradeCommitted.Broadcast(bBuy, Units, Units * Price, GoodIndex, Trader);
	return Units;
}

int32 AOutlandsGameMode::GetBuyPrice(int32 GoodIndex, const AOutlandsTraderSite* Trader) const
{
	return BuyAt(GetSellPrice(GoodIndex, Trader));
}

int32 AOutlandsGameMode::BuyAt(int32 SellPrice)
{
	return SellPrice > 0 ? FMath::CeilToInt(SellPrice * 1.15f) : 0;
}

int32 AOutlandsGameMode::GetSellPrice(int32 GoodIndex, const AOutlandsTraderSite* Trader) const
{
	if (!Goods.IsValidIndex(GoodIndex)) return 0;
	const int32 Index = Trader ? Trader->DealerIndex : 0;
	return Dealers.IsValidIndex(Index) && Dealers[Index].Prices.IsValidIndex(GoodIndex) ? Dealers[Index].Prices[GoodIndex] : 0;
}

int32 AOutlandsGameMode::GetDealerStock(int32 GoodIndex, const AOutlandsTraderSite* Trader) const
{
	const int32 Index = Trader ? Trader->DealerIndex : 0;
	return Dealers.IsValidIndex(Index) && Dealers[Index].Stock.IsValidIndex(GoodIndex) ? Dealers[Index].Stock[GoodIndex] : 0;
}

FString AOutlandsGameMode::GetMarketHeadline(const AOutlandsTraderSite* Trader) const
{
	return MarketHeadline(Trader, Goods, EventDealerIndex, EventGoodIndex, bEventShortage);
}

FString AOutlandsGameMode::MarketHeadline(const AOutlandsTraderSite* Trader, const TArray<FOutlandsGoodState>& Board,
	int32 Dealer, int32 Good, bool bShortage)
{
	if (!Trader || Trader->DealerIndex < 0 || Trader->DealerIndex >= 3) return TEXT("Find a dealer to trade drugs.");
	if (Trader->DealerIndex == Dealer && Board.IsValidIndex(Good))
	{
		return FString::Printf(TEXT("%s %s: %s."), *Board[Good].Name.ToString(),
			bShortage ? TEXT("shortage") : TEXT("surplus"), bShortage ? TEXT("buyers paying a premium") : TEXT("fresh shipment, low prices"));
	}
	static const TCHAR* Reports[] = { TEXT("Ember supplier. Ghostleaf buyers pay more here."),
		TEXT("Signal supplier. Ember buyers pay more here."), TEXT("Ghostleaf supplier. Signal buyers pay more here.") };
	return Reports[Trader->DealerIndex];
}

int32 AOutlandsGameMode::GetCargoCount() const
{
	int32 Total = 0;
	for (const FOutlandsGoodState& Good : Goods)
	{
		Total += Good.Held;
	}
	return Total;
}

int32 AOutlandsGameMode::GetCargoValue() const
{
	int32 Total = 0;
	for (const FOutlandsGoodState& Good : Goods)
	{
		Total += Good.Held * Good.MarketPrice;
	}
	return Total;
}

float AOutlandsGameMode::GetRemainingRunSeconds() const
{
	return GetWorld() ? FMath::Max(0.0f, RunEndsAt - GetWorld()->GetTimeSeconds()) : 0.0f;
}

float AOutlandsGameMode::GetSecondsToMarketChange() const
{
	return GetWorld() ? FMath::Max(0.0f, MarketChangesAt - GetWorld()->GetTimeSeconds()) : 0.0f;
}

void AOutlandsGameMode::FindOrSpawnSites()
{
	FVector Origin(0.0f, -1200.0f, 150.0f);
	if (TActorIterator<APlayerStart> It(GetWorld()); It)
	{
		Origin = It->GetActorLocation();
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	bool DealerExists[3] = {false, false, false};
	for (TActorIterator<AOutlandsTraderSite> It(GetWorld()); It; ++It)
	{
		It->ConfigureDealer(FMath::Clamp(It->DealerIndex, 0, 2));
		DealerExists[It->DealerIndex] = true;
	}
	// Coastal-map paths already connect these clearings. Stable dealer indices own
	// the saved stock; actor names make the two runtime stalls easy to inspect.
	const FVector DealerLocations[] = { Origin + FVector(0.0f, 1150.0f, 0.0f),
		FVector(1750.0f, 4450.0f, 250.0f), FVector(-4400.0f, -4850.0f, 250.0f) };
	const FName DealerNames[] = { TEXT("Outlands_Dealer_Yard"), TEXT("Outlands_Dealer_Tide"), TEXT("Outlands_Dealer_Grove") };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		if (DealerExists[Index]) continue;
		FActorSpawnParameters DealerParams = SpawnParams;
		DealerParams.Name = DealerNames[Index];
		FVector Location;
		if (!FindDealerLocation(DealerLocations[Index], Location))
		{
			UE_LOG(LogTemp, Warning, TEXT("[Outlands market] No clear landscape site for dealer %d"), Index);
			continue;
		}
		if (AOutlandsTraderSite* Dealer = GetWorld()->SpawnActor<AOutlandsTraderSite>(Location, FRotator(0.0f, -90.0f, 0.0f), DealerParams))
		{
			Dealer->ConfigureDealer(Index, true);
		}
	}
	if (!TActorIterator<AOutlandsExtractionSite>(GetWorld()))
	{
		GetWorld()->SpawnActor<AOutlandsExtractionSite>(GroundedLocation(Origin + FVector(450.0f, 0.0f, 0.0f)), FRotator::ZeroRotator, SpawnParams);
	}
	if (!TActorIterator<AOutlandsLootSite>(GetWorld()))
	{
		const FVector Offsets[] = {
			FVector(-1800.0f, 500.0f, 0.0f), FVector(1700.0f, 600.0f, 0.0f),
			FVector(-2300.0f, 1700.0f, 0.0f), FVector(2200.0f, 1900.0f, 0.0f),
			FVector(-900.0f, 2800.0f, 0.0f), FVector(1050.0f, 3100.0f, 0.0f)
		};
		for (const FVector& Offset : Offsets)
		{
			GetWorld()->SpawnActor<AOutlandsLootSite>(GroundedLocation(Origin + Offset), FRotator::ZeroRotator, SpawnParams);
		}
	}
}

bool AOutlandsGameMode::FindDealerLocation(const FVector& Desired, FVector& OutLocation) const
{
	// Landscape is already loaded by the coastal map. Query its class without
	// adding the editor's landscape-building dependency to the runtime module.
	const UClass* LandscapeClass = FindObject<UClass>(nullptr, TEXT("/Script/Landscape.LandscapeProxy"));
	if (!LandscapeClass) return false;
	FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(OutlandsDealerGround), false);
	TArray<const AOutlandsResourceSite*> Nodes;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->IsA(LandscapeClass)) GroundQuery.AddIgnoredActor(*It);
		if (const AOutlandsResourceSite* Node = Cast<AOutlandsResourceSite>(*It)) Nodes.Add(Node);
	}
	for (int32 Ring = 0; Ring <= 8; ++Ring)
	{
		const int32 Samples = Ring == 0 ? 1 : 16;
		for (int32 Sample = 0; Sample < Samples; ++Sample)
		{
			const float Angle = Sample * 2.0f * PI / Samples;
			const FVector Candidate = Desired + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * (Ring * 250.0f);
			bool bClear = true;
			for (const AOutlandsResourceSite* Node : Nodes)
			{
				const bool bToolNode = !Node->GetRequiredTool().IsNone();
				const FVector Center = bToolNode ? Node->HarvestCollider->GetComponentLocation() : Node->GetActorLocation();
				const float Clearance = 350.0f + (bToolNode ? Node->HarvestCollider->GetScaledCapsuleRadius() : 50.0f);
				if (FVector::DistSquared2D(Candidate, Center) < FMath::Square(Clearance)) { bClear = false; break; }
			}
			if (!bClear) continue;
			float MinHeight = BIG_NUMBER;
			float MaxHeight = -BIG_NUMBER;
			const FVector Footprint[] = {FVector::ZeroVector, FVector(-150,-180,0), FVector(-150,180,0), FVector(150,-180,0), FVector(150,180,0)};
			for (const FVector& Corner : Footprint)
			{
				FHitResult Hit;
				const FVector Point = Candidate + Corner;
				if (!GetWorld()->LineTraceSingleByChannel(Hit, Point + FVector(0,0,3000), Point - FVector(0,0,5000), ECC_Visibility, GroundQuery) || Hit.ImpactNormal.Z < 0.95f)
				{
					bClear = false;
					break;
				}
				MinHeight = FMath::Min(MinHeight, static_cast<float>(Hit.ImpactPoint.Z));
				MaxHeight = FMath::Max(MaxHeight, static_cast<float>(Hit.ImpactPoint.Z));
			}
			if (bClear && MinHeight > -40.0f && MaxHeight - MinHeight < 20.0f)
			{
				OutLocation = FVector(Candidate.X, Candidate.Y, (MinHeight + MaxHeight) * 0.5f + 110.0f);
				return true;
			}
		}
	}
	return false;
}

FVector AOutlandsGameMode::GroundedLocation(const FVector& Candidate) const
{
	FHitResult Hit;
	const FVector Start = Candidate + FVector(0.0f, 0.0f, 1500.0f);
	const FVector End = Candidate - FVector(0.0f, 0.0f, 5000.0f);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility))
	{
		return Hit.ImpactPoint + FVector(0.0f, 0.0f, 110.0f);
	}
	return Candidate;
}

void AOutlandsGameMode::RestockCaches()
{
	for (TActorIterator<AOutlandsLootSite> It(GetWorld()); It; ++It)
	{
		const int32 GoodIndex = FMath::RandRange(0, Goods.Num() - 1);
		It->Restock(GoodIndex, FMath::RandRange(1, 4), Goods[GoodIndex].Name);
	}
}

void AOutlandsGameMode::RerollMarket()
{
	for (FOutlandsGoodState& Good : Goods)
	{
		Good.MarketPrice = FMath::Max(1, FMath::RoundToInt(Good.BasePrice * FMath::RandRange(0.85f, 1.15f)));
	}
	++MarketRevision;
	EventDealerIndex = FMath::RandRange(0, 2);
	EventGoodIndex = FMath::RandRange(0, Goods.Num() - 1);
	bEventShortage = FMath::RandBool();
	ApplyDealerPrices();
	for (FOutlandsDealerRecord& Dealer : Dealers)
	{
		for (int32 Index = 0; Index < Goods.Num(); ++Index)
		{
			const bool bEvent = Dealer.DealerIndex == EventDealerIndex && Index == EventGoodIndex;
			// Finite stocks survive trades and saves. Shipments replenish slowly;
			// local buyers clear some of an overstocked dealer's inventory.
			const int32 Shipment = bEvent ? (bEventShortage ? -3 : 8) : FMath::RandRange(2, 5);
			Dealer.Stock[Index] = FMath::Clamp(Dealer.Stock[Index] > 24 ? Dealer.Stock[Index] - 6 : Dealer.Stock[Index] + Shipment, 0, 48);
		}
	}
	MarkEconomyDirty();
}

void AOutlandsGameMode::ApplyDealerPrices()
{
	const float LocalPrices[3][3] = { {0.72f, 1.28f, 1.0f}, {1.28f, 1.0f, 0.72f}, {1.0f, 0.72f, 1.28f} };
	for (FOutlandsDealerRecord& Dealer : Dealers)
	{
		for (int32 Index = 0; Index < Goods.Num(); ++Index)
		{
			const bool bEvent = Dealer.DealerIndex == EventDealerIndex && Index == EventGoodIndex;
			const float EventMultiplier = bEvent ? (bEventShortage ? 1.45f : 0.70f) : 1.0f;
			Dealer.Prices[Index] = FMath::Max(1, FMath::RoundToInt(Goods[Index].MarketPrice * LocalPrices[Dealer.DealerIndex][Index] * EventMultiplier));
		}
	}
}

void AOutlandsGameMode::InitializeDealers()
{
	Dealers.Reset();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FOutlandsDealerRecord& Dealer = Dealers.AddDefaulted_GetRef();
		Dealer.DealerIndex = Index;
		Dealer.Stock = {10, 7, 5};
		Dealer.Prices = {42, 85, 155};
	}
}

void AOutlandsGameMode::MarkEconomyDirty()
{
	if (auto* Survival = GetCampBag()) Survival->MarkDirty();
}

void AOutlandsGameMode::EndRun(bool bExtracted)
{
	AOutlandsPlayerController* Player = ActiveSurvivor();
	CancelExtraction();
	FOutlandsRunSummary Summary;
	Summary.bExtracted = bExtracted;
	Summary.RunNumber = RunNumber;
	Summary.CreditsBefore = Credits;
	Summary.CachesOpened = CachesOpened;
	Summary.UnitsSold = UnitsSoldThisRun;
	Summary.TradeProfit = TradeProfitThisRun;
	Summary.RaidersDowned = RaidersDowned;
	Summary.BestTrade = BestTradeText;
	Summary.SecondsOnCoast = FMath::Clamp(GetRunDurationSeconds() - GetRemainingRunSeconds(), 0.0f, GetRunDurationSeconds());
	Summary.EndedAt = GetWorld()->GetTimeSeconds();
	if (bExtracted)
	{
		const int32 CargoPayout = GetCargoValue();
		const int32 CacheBonus = CachesOpened * 35;
		const int32 RaiderBounty = RaidersDowned * RaiderBountyCredits;
		Credits += CargoPayout + CacheBonus + RaiderBounty;
		++ExtractedRuns;
		Summary.CargoPayout = CargoPayout;
		Summary.CacheBonus = CacheBonus;
		Summary.RaiderBounty = RaiderBounty;
		if (Player)
		{
			Player->ShowNotice(FString::Printf(TEXT("EXTRACTED  +%d credits (%d cargo + %d cache bonus%s)%s"),
				CargoPayout + CacheBonus + RaiderBounty, CargoPayout, CacheBonus,
				RaiderBounty > 0 ? *FString::Printf(TEXT(" + %d bounty"), RaiderBounty) : TEXT(""),
				Credits >= GoalCredits ? TEXT("  •  CONTRACT COMPLETE") : TEXT("")), EOutlandsNoticeKind::Success, 7.0f);
		}
	}
	else
	{
		Credits = FMath::Max(0, Credits - 25);
		if (Player)
		{
			Player->ShowNotice(TEXT("Cargo lost. Check the map for your kit."), EOutlandsNoticeKind::Warning, 7.0f);
		}
	}
	Summary.CreditsAfter = Credits;
	Summary.bContractComplete = Credits >= GoalCredits;
	LastRunSummary = Summary;

	for (FOutlandsGoodState& Good : Goods)
	{
		Good.Held = 0;
	}
	if (Player)
	{
		Player->SetMarketOpen(false);
	}
	++RunNumber;
	CachesOpened = 0;
	UnitsSoldThisRun = 0;
	TradeProfitThisRun = 0;
	BestTradeValue = 0;
	BestTradeText.Reset();
	RaidersDowned = 0;
	SetHeat(0.0f);
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnRunEnded.Broadcast(LastRunSummary);
	if (Player)
	{
		if (UOutlandsSurvivalComponent* Survival = Player->FindComponentByClass<UOutlandsSurvivalComponent>()) Survival->SaveWorld();
	}
}

void AOutlandsGameMode::HandlePlayerDeath(AActor* OwningActor)
{
	if (APawn* Pawn = Cast<APawn>(OwningActor))
	{
		if (auto* Owner = Cast<AOutlandsPlayerController>(Pawn->GetController())) Owner->Field->Died();
		// A single death drops that player's supplies. The crew keeps its trade stock.
		if (GetNetMode() == NM_Standalone) EndRun(false);
	}
}

FOutlandsEconomyRecord AOutlandsGameMode::CaptureEconomy() const
{
	FOutlandsEconomyRecord Record;
	Record.Credits = Credits;
	Record.RunNumber = RunNumber;
	Record.ExtractedRuns = ExtractedRuns;
	Record.CachesOpened = CachesOpened;
	Record.RemainingRunSeconds = GetRemainingRunSeconds();
	Record.RemainingMarketSeconds = GetSecondsToMarketChange();
	Record.Dealers = Dealers;
	Record.MarketRevision = MarketRevision;
	Record.EventDealerIndex = EventDealerIndex;
	Record.EventGoodIndex = EventGoodIndex;
	Record.bEventShortage = bEventShortage;
	Record.TimeOfDayHours = TimeOfDayHours;
	Record.DayNumber = DayNumber;
	Record.Heat = Heat;
	Record.RaidersDowned = RaidersDowned;
	for (const FOutlandsGoodState& Good : Goods)
	{
		Record.Held.Add(Good.Held);
		Record.Prices.Add(Good.MarketPrice);
	}
	return Record;
}

void AOutlandsGameMode::RestoreEconomy(const FOutlandsEconomyRecord& Record)
{
	Credits = FMath::Max(0, Record.Credits);
	RunNumber = FMath::Max(1, Record.RunNumber);
	ExtractedRuns = FMath::Max(0, Record.ExtractedRuns);
	CachesOpened = FMath::Max(0, Record.CachesOpened);
	int32 CargoRoom = MaxCargoUnits;
	for (int32 Index = 0; Index < Goods.Num(); ++Index)
	{
		Goods[Index].Held = Record.Held.IsValidIndex(Index) ? FMath::Clamp(Record.Held[Index], 0, CargoRoom) : 0;
		CargoRoom -= Goods[Index].Held;
		Goods[Index].MarketPrice = Record.Prices.IsValidIndex(Index) ? FMath::Clamp(Record.Prices[Index], 1, 1000000) : Goods[Index].BasePrice;
	}
	// Empty dealer records identify a legacy v1 save. Keep the fresh local
	// markets generated at BeginPlay while preserving all legacy economy state.
	if (!Record.Dealers.IsEmpty())
	{
		for (const FOutlandsDealerRecord& Saved : Record.Dealers)
		{
			if (!Dealers.IsValidIndex(Saved.DealerIndex)) continue;
			FOutlandsDealerRecord& Dealer = Dealers[Saved.DealerIndex];
			for (int32 Index = 0; Index < Goods.Num(); ++Index)
			{
				if (Saved.Stock.IsValidIndex(Index)) Dealer.Stock[Index] = FMath::Clamp(Saved.Stock[Index], 0, 48);
				if (Saved.Prices.IsValidIndex(Index)) Dealer.Prices[Index] = FMath::Clamp(Saved.Prices[Index], 1, 1000000);
			}
		}
		MarketRevision = FMath::Max(0, Record.MarketRevision);
		EventDealerIndex = Dealers.IsValidIndex(Record.EventDealerIndex) ? Record.EventDealerIndex : INDEX_NONE;
		EventGoodIndex = Goods.IsValidIndex(Record.EventGoodIndex) ? Record.EventGoodIndex : INDEX_NONE;
		bEventShortage = Record.bEventShortage;
	}
	// Original coast saves used a 15-minute shift starting at 08:00. Match
	// both clocks so a recent save with the same countdown stays on its own
	// schedule. The next day uses the current rules without a format change.
	const float RecordedLength = Record.RemainingRunSeconds + (Record.TimeOfDayHours - 8.f) * 60.f;
	bFinishingEarlyCoastDay = !Meadow && Record.RemainingRunSeconds <= EarlyCoastDaySeconds &&
		FMath::IsNearlyEqual(RecordedLength, EarlyCoastDaySeconds, 1.f) &&
		UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("L_CoastalSurvival");
	RunEndsAt = GetWorld()->GetTimeSeconds() + FMath::Clamp(Record.RemainingRunSeconds, 1.0f, GetRunDurationSeconds());
	MarketChangesAt = GetWorld()->GetTimeSeconds() + FMath::Clamp(Record.RemainingMarketSeconds, 1.0f, MarketRefreshSeconds);
	// Additive baller fields: legacy saves carry -1/0 and derive from the run state.
	DayNumber = Record.DayNumber > 0 ? Record.DayNumber : FMath::Max(1, RunNumber);
	RaidersDowned = FMath::Max(0, Record.RaidersDowned);
	CancelExtraction();
	SetHeat(Record.Heat);
	if (!IsTimeOfDayPinned())
	{
		// The run-driven clock is a pure function of the remaining run time, so a saved
		// value and a derived value agree; the saved value simply wins this frame.
		TimeOfDayHours = Record.TimeOfDayHours >= 0.0f ? FMath::Fmod(Record.TimeOfDayHours, 24.0f) : ClockHoursFromRun();
		if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnTimeOfDayChanged.Broadcast(TimeOfDayHours, GetNightAlpha());
	}
	MarkEconomyDirty();
}

int32 AOutlandsGameMode::TakeCargo(int32 GoodIndex, int32 Count)
{
	if (!Goods.IsValidIndex(GoodIndex)) return 0;
	const int32 Taken = FMath::Min(Goods[GoodIndex].Held, FMath::Max(0, Count));
	Goods[GoodIndex].Held -= Taken;
	if (Taken > 0) MarkEconomyDirty();
	return Taken;
}

int32 AOutlandsGameMode::AddCargo(int32 GoodIndex, int32 Count)
{
	if (!Goods.IsValidIndex(GoodIndex)) return 0;
	const int32 Added = FMath::Min(FMath::Max(0, MaxCargoUnits - GetCargoCount()), FMath::Max(0, Count));
	Goods[GoodIndex].Held += Added;
	if (Added > 0) MarkEconomyDirty();
	return Added;
}
