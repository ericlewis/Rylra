#include "Outlands/OutlandsSurvivalComponent.h"

#include "Engine/World.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Net/DataChannel.h"
#include "Net/UnrealNetwork.h"
#include "Character/SaltPawnExtensionComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsDrugComponent.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsTraversalComponent.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsWeaponComponent.h"

#include "Rylra/RylraFieldComponent.h"
#include "Rylra/RylraCoopSession.h"
#include "Rylra/RylraMeadow.h"
#include "Rylra/RylraSaveReader.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsSurvivalComponent)

UOutlandsSurvivalComponent::UOutlandsSurvivalComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.25f;
}

void UOutlandsSurvivalComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner()->HasAuthority()) return;
	if (GetOwner()->IsA<AOutlandsGameMode>()) return;
	if (const auto* Mode=GetWorld()->GetAuthGameMode<AOutlandsGameMode>(); Mode && Mode->IsHostedCamp() &&
		CastChecked<APlayerController>(GetOwner())->IsLocalController()) return;
	Inventory = {{"Ration", 1}, {"Water", 1}, {"Dressing", 1}};
	if (GetNetMode() == NM_Standalone) OpenWorld();
}

void UOutlandsSurvivalComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ThisClass, Kit, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ThisClass, bWorldReady, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ThisClass, WeaponConfig, COND_OwnerOnly);
}

void UOutlandsSurvivalComponent::OpenWorld()
{
	bOpened = true;
	TearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &ThisClass::SaveBeforeTearDown);
	const bool bServer = GetOwner()->IsA<AOutlandsGameMode>();
	const bool bCoop = bServer || GetNetMode() == NM_ListenServer;
	SaveSlot = TEXT("Rylra_") + UGameplayStatics::GetCurrentLevelName(this, true) + (bCoop ? TEXT("_Friends") : TEXT("_v01"));
	FString Requested;
	if (const auto* Mode = GetWorld()->GetAuthGameMode<AOutlandsGameMode>())
		Requested = UGameplayStatics::ParseOption(Mode->OptionsString, TEXT("OutlandsSaveSlot"));
	FParse::Value(FCommandLine::Get(), TEXT("OutlandsSaveSlot="), Requested);
	if (!Requested.IsEmpty() && (!bCoop || Requested.StartsWith(TEXT("Rylra_Automation_"))))
		SaveSlot = FPaths::MakeValidFileName(Requested) + (bCoop ? TEXT("_Friends") : TEXT(""));
	if (bServer)
		SaveSlot = TEXT("Rylra_Online_") + GetWorld()->GetGameInstance()->GetSubsystem<URylraCoopSession>()->CampName();
	if (!bCoop)
	{
		if (UGameplayStatics::DoesSaveGameExist(SaveSlot, 0) && !LoadWorld() && !PendingSave)
		{
			bSaveError = true;
			UE_LOG(LogTemp,Error,TEXT("[Rylra save] Cannot read the existing solo world. Writes blocked."));
		}
		return;
	}

	// Alternate complete generations. An interrupted write never replaces the
	// most recent good copy. Never turn an unreadable world into an empty save.
	bool bExisting = false;
	for (const FString& Slot : { SaveSlot, SaveSlot + TEXT("_B") })
	{
		if (!UGameplayStatics::DoesSaveGameExist(Slot, 0)) continue;
		bExisting = true;
		auto* Copy = RylraSave::Load<URylraCoopSave>(Slot);
		if (Copy && Copy->Version == 3 && Copy->SettlementId.IsValid() && Copy->Generation > 0 &&
			Copy->MapName == UGameplayStatics::GetCurrentLevelName(this, true) &&
			(!Settlement || Copy->Generation > Settlement->Generation)) Settlement = Copy;
	}
	if (Settlement) PendingSave = Settlement;
	else if (bExisting)
	{
		bSaveError = true;
		UE_LOG(LogTemp, Error, TEXT("[Rylra coop] Both generations of %s are unreadable. Writes blocked."), *SaveSlot);
	}
	else
	{
		Settlement = NewObject<URylraCoopSave>(this);
		Settlement->SettlementId = FGuid::NewGuid();
	}
}

void UOutlandsSurvivalComponent::JoinHost(UOutlandsSurvivalComponent* Host, URylraFieldComponent* Camp)
{
	check(Host && Host != this && GetOwner()->HasAuthority());
	bGuest = true;
	HostBag = Host;
	auto* Player = CastChecked<AOutlandsPlayerController>(GetOwner());
	Player->Field->ShareCamp(Camp);
}

void UOutlandsSurvivalComponent::ClientOpenPass_Implementation(FGuid SettlementId)
{
	if (!SettlementId.IsValid() || GetOwner()->HasAuthority()) return;
	if (auto* Session = GetWorld()->GetGameInstance()->GetSubsystem<URylraCoopSession>(); Session->IsOnlineGuest())
	{
		const auto* Driver = GetWorld()->GetNetDriver();
		if (!Driver || !Driver->ServerConnection || !Driver->ServerConnection->IsEncryptionEnabled())
		{
			Session->ReturnFromCamp(CastChecked<AOutlandsPlayerController>(GetOwner()));
			return;
		}
	}
	// Only a random, per-world return key lives on the guest. A display name
	// or a client-supplied inventory is never used to select a saved pack.
	FString Slot = TEXT("Rylra_Visitor_") + SettlementId.ToString(EGuidFormats::Digits);
#if !UE_BUILD_SHIPPING
	FString TestSlot;
	if (FParse::Value(FCommandLine::Get(),TEXT("OutlandsSaveSlot="),TestSlot) && TestSlot.StartsWith(TEXT("Rylra_Automation_")))
		Slot = FPaths::MakeValidFileName(TestSlot) + TEXT("_") + Slot;
#endif
	URylraGuestPass* Pass = nullptr;
	if (UGameplayStatics::DoesSaveGameExist(Slot,0))
		Pass = RylraSave::Load<URylraGuestPass>(Slot);
	else
	{
		Pass = NewObject<URylraGuestPass>(this);
		Pass->MemberId = FGuid::NewGuid();
		if (!UGameplayStatics::SaveGameToSlot(Pass,Slot,0)) Pass = nullptr;
	}
	ServerIdentify(Pass ? Pass->MemberId : FGuid());
}

void UOutlandsSurvivalComponent::ServerIdentify_Implementation(FGuid Member)
{
	if (!bGuest || !bRequestedPass || MemberId.IsValid() || !HostBag.IsValid()) return;
	bool bDuplicate = false;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (const auto* Other = Cast<AOutlandsPlayerController>(It->Get()))
			if (Other->Survival != this && Other->Survival->MemberId == Member) bDuplicate = true;
	if (!Member.IsValid() || bDuplicate)
	{
		// Admission finishes only after the visitor returns their pass. Use the
		// engine's join failure path so the reason survives the map transition.
		if (UNetConnection* Connection = CastChecked<APlayerController>(GetOwner())->GetNetConnection())
		{
			FString Reason = bDuplicate ? TEXT("This player has already joined.") : TEXT("Could not read or save the visitor pass.");
			Connection->SendCloseReason(ENetCloseResult::JoinFailure);
			FNetControlMessage<NMT_Failure>::Send(Connection, Reason);
			Connection->FlushNet(true);
			Connection->Close(ENetCloseResult::JoinFailure);
		}
		return;
	}
	MemberId = Member;
	// The controller can exchange its pass without a pawn. Wait until now
	// to run Salt's normal spawn path and publish a character to the crew.
	auto* PC = CastChecked<APlayerController>(GetOwner());
	if (!PC->GetPawn())
		if (auto* Mode = GetWorld()->GetAuthGameMode()) Mode->HandleStartingNewPlayer(PC);
}

void UOutlandsSurvivalComponent::MarkDirty()
{
	if (!GetOwner()->HasAuthority()) return;
	if (bGuest && HostBag.IsValid()) HostBag->bDirty = true;
	else bDirty = true;
}

TArray<FOutlandsStorageRecord>& UOutlandsSurvivalComponent::Crates()
{
	return HostBag.IsValid() ? HostBag->Storage : Storage;
}

const TArray<FOutlandsStorageRecord>& UOutlandsSurvivalComponent::Crates() const
{
	return HostBag.IsValid() ? HostBag->Storage : Storage;
}

void UOutlandsSurvivalComponent::UpdateKit()
{
	auto CopyStacks = [](const TMap<FName,int32>& Source,TArray<FRylraStack>& Out)
	{
		Out.Reset();
		for (const auto& Pair : Source)
			if (Pair.Value > 0) Out.Add({Pair.Key, Pair.Value});
	};
	CopyStacks(Inventory, Kit.Pack);
	const auto* PC = CastChecked<AOutlandsPlayerController>(GetOwner());
	const auto* Building = PC->GetNearbyBuilding();
	Kit.Crate.Invalidate();
	Kit.Stored.Reset();
	Kit.Cargo.Reset();
	if (!Building || Building->IsSecured() || Building->GetRecord().Piece != EOutlandsBuildPiece::Storage) return;
	Kit.Crate = Building->GetRecord().Id;
	for (const auto& Record : Crates())
		if (Record.BuildingId == Kit.Crate)
		{
			CopyStacks(Record.Items, Kit.Stored);
			Kit.Cargo = Record.TradeGoods;
			break;
		}
}

void UOutlandsSurvivalComponent::OnRep_Kit()
{
	Inventory.Reset();
	for (const auto& Entry : Kit.Pack) Inventory.Add(Entry.Item, Entry.Count);
	Storage.Reset();
	if (Kit.Crate.IsValid())
	{
		auto& Crate = Storage.AddDefaulted_GetRef();
		Crate.BuildingId = Kit.Crate;
		for (const auto& Entry : Kit.Stored) Crate.Items.Add(Entry.Item, Entry.Count);
		Crate.TradeGoods = Kit.Cargo;
	}
}

void UOutlandsSurvivalComponent::RememberGuest()
{
	if (!bGuest || !bWorldReady || !MemberId.IsValid() || !HostBag.IsValid() || !HostBag->Settlement) return;
	auto* Player = CastChecked<AOutlandsPlayerController>(GetOwner());
	// Logout may run after OnUnPossess. Keep the final live pawn snapshot.
	if (!Player->GetPawn()) return;
	auto& Record = HostBag->Settlement->Guests.FindOrAdd(MemberId);
	Record.Inventory = Inventory;
	Record.Field = Player->Field->Capture();
	Record.Weapon = WeaponConfig;
	Record.DrugState = Player->DrugEffects->CaptureState();
	Record.Pose = Player->Field->SafeTransform(Player->Traversal->GetSaveTransform());
	Record.View = Player->GetControlRotation();
	if (Player->ModularWeapon->HasAmmoState())
	{
		Record.Loaded = Player->ModularWeapon->GetLoadedAmmo();
		Record.Spare = Player->ModularWeapon->GetSpareAmmo();
	}
}

void UOutlandsSurvivalComponent::RestoreGuest()
{
	auto* Player = CastChecked<AOutlandsPlayerController>(GetOwner());
	const auto* Saved = HostBag->Settlement->Guests.Find(MemberId);
	if (Saved)
	{
		Inventory = Saved->Inventory;
		SetWeaponConfig(Saved->Weapon);
		Player->Field->Restore(Saved->Field);
		if (Saved->Pose.IsValid())
		{
			Player->GetPawn()->TeleportTo(Saved->Pose.GetLocation(), Saved->Pose.Rotator());
			Player->SetControlRotation(Saved->View);
			Player->ClientSetRotation(Saved->View);
		}
		Player->DrugEffects->RestoreState(Saved->DrugState);
		if (Saved->Loaded >= 0 && Saved->Spare >= 0) Player->ModularWeapon->RestoreAmmo(Saved->Loaded, Saved->Spare);
	}
	bWorldReady = true;
	UpdateKit();
	MarkDirty();
	UE_LOG(LogTemp, Display, TEXT("[Rylra coop] %s guest ready, %d pack entries"), Saved ? TEXT("Returning") : TEXT("New"), Inventory.Num());
	Player->ShowToast(Saved ? TEXT("Welcome back. Your kit has been restored.") : TEXT("Joined the crew. This camp is shared."));
}

void UOutlandsSurvivalComponent::SaveBeforeUnpossess()
{
	if (bGuest)
	{
		RememberGuest();
		MarkDirty();
	}
	else SaveWorld();
}

void UOutlandsSurvivalComponent::SaveBeforeTearDown(UWorld* World)
{
	// This delegate runs while world actors still exist, before component EndPlay.
	if (World == GetWorld() && GetOwner()->HasAuthority() && bWorldReady) SaveWorld();
}

void UOutlandsSurvivalComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FWorldDelegates::OnWorldBeginTearDown.Remove(TearDownHandle);
	if (!bGuest && bWorldReady && GetWorld() && !GetWorld()->bIsTearingDown) SaveWorld();
	Super::EndPlay(EndPlayReason);
}

void UOutlandsSurvivalComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetOwner()->HasAuthority() || bSaveError) return;
	if (bGuest)
	{
		if (!HostBag.IsValid() || !HostBag->bWorldReady || !HostBag->Settlement) return;
		if (!bRequestedPass)
		{
			bRequestedPass = true;
			ClientOpenPass(HostBag->Settlement->SettlementId);
		}
		if (bWorldReady) UpdateKit();
		else if (MemberId.IsValid()) ApplyLoadedWorld();
		return;
	}
	if (!bOpened)
	{
		if (auto* PC = Cast<APlayerController>(GetOwner()))
		{
			const auto* Mode=GetWorld()->GetAuthGameMode<AOutlandsGameMode>();
			if (!PC->IsLocalController() || !Mode || Mode->IsHostedCamp()) return;
		}
		OpenWorld();
		if (bSaveError)
		{
			if (GetOwner()->IsA<AOutlandsGameMode>())
				FPlatformMisc::RequestExitWithStatus(false,1,TEXT("Unreadable Rylra online camp"));
			return;
		}
	}
	if (!bWorldReady)
	{
		ApplyLoadedWorld();
		return;
	}
	if (GetOwner()->IsA<AOutlandsGameMode>() && !bDirty && !GetWorld()->GetAuthGameMode<AOutlandsGameMode>()->CrewCount()) return;
	AutosaveElapsed += DeltaTime;
	if (AutosaveElapsed >= 60.0f || (bDirty && AutosaveElapsed >= 5.0f)) SaveWorld();
}

int32 UOutlandsSurvivalComponent::GetItemCount(FName Item) const
{
	const int32* Count = Inventory.Find(Item);
	return Count ? *Count : 0;
}

void UOutlandsSurvivalComponent::AddItem(FName Item, int32 Count)
{
	if (!GetOwner()->HasAuthority() || Item.IsNone() || Count <= 0) return;
	Inventory.FindOrAdd(Item) = FMath::Clamp<int64>(static_cast<int64>(GetItemCount(Item)) + Count, 0, 1000000);
	MarkDirty();
	if (bWorldReady) if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnResourceChanged.Broadcast(Item, Count);
}

bool UOutlandsSurvivalComponent::CanAfford(const TMap<FName, int32>& Cost) const
{
	for (const auto& Pair : Cost)
		if (Pair.Key.IsNone() || Pair.Value < 0 || GetItemCount(Pair.Key) < Pair.Value) return false;
	return true;
}

bool UOutlandsSurvivalComponent::TrySpendItems(const TMap<FName, int32>& Cost)
{
	if (!GetOwner()->HasAuthority() || !bWorldReady || !CanAfford(Cost)) return false;
	for (const auto& Pair : Cost) Inventory.FindOrAdd(Pair.Key) -= Pair.Value;
	MarkDirty();
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this))
		for (const auto& Pair : Cost) if (Pair.Value != 0) Bus->OnResourceChanged.Broadcast(Pair.Key, -Pair.Value);
	return true;
}

TMap<FName, int32> UOutlandsSurvivalComponent::GetStoredInventory(FGuid BuildingId) const
{
	for (const FOutlandsStorageRecord& Record : Crates())
		if (Record.BuildingId == BuildingId) return Record.Items;
	return {};
}

int32 UOutlandsSurvivalComponent::GetStoredCargoCount(FGuid BuildingId) const
{
	int32 Count = 0;
	for (const FOutlandsStorageRecord& Record : Crates())
		if (Record.BuildingId == BuildingId)
			for (int32 Units : Record.TradeGoods) Count += Units;
	return Count;
}

bool UOutlandsSurvivalComponent::IsStorageEmpty(FGuid BuildingId) const
{
	if (GetStoredCargoCount(BuildingId) > 0) return false;
	for (const auto& Pair : GetStoredInventory(BuildingId)) if (Pair.Value > 0) return false;
	return true;
}

void UOutlandsSurvivalComponent::TransferStorage(FGuid BuildingId, bool bDeposit)
{
	AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner());
	if (Player && !Player->HasAuthority())
	{
		if (bWorldReady && BuildingId.IsValid()) Player->ServerTransfer(BuildingId,NAME_None,bDeposit);
		return;
	}
	AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
	if (!bWorldReady || !Player || !Mode || !BuildingId.IsValid()) return;
	AOutlandsBuilding* Building = Player->GetNearbyBuilding();
	if (!Building || Building->IsSecured() || !Player->Field->CanReachBuilding(Building,410.f) || Building->GetRecord().Id != BuildingId || Building->GetRecord().Piece != EOutlandsBuildPiece::Storage) return;
	FOutlandsStorageRecord* Record = Crates().FindByPredicate([BuildingId](const FOutlandsStorageRecord& Entry) { return Entry.BuildingId == BuildingId; });
	if (!Record)
	{
		Record = &Crates().AddDefaulted_GetRef();
		Record->BuildingId = BuildingId;
	}
	Record->TradeGoods.SetNumZeroed(Mode->GetGoods().Num());
	if (bDeposit)
	{
		for (auto& Pair : Inventory)
		{
			int32& Stored = Record->Items.FindOrAdd(Pair.Key);
			const int32 Moved = FMath::Min(1000000-Stored,Pair.Value);
			Stored += Moved;
			Pair.Value -= Moved;
		}
		for (int32 Index = 0; Index < Record->TradeGoods.Num(); ++Index)
			Record->TradeGoods[Index] += Mode->TakeCargo(Index, MAX_int32);
		Player->ShowToast(TEXT("Materials, spare modules and cargo stored. Equipped rifle stays with you."));
	}
	else
	{
		for (auto& Pair : Record->Items)
		{
			const int32 Moved = FMath::Min(1000000-GetItemCount(Pair.Key),Pair.Value);
			AddItem(Pair.Key,Moved);
			Pair.Value -= Moved;
		}
		for (int32 Index = 0; Index < Record->TradeGoods.Num(); ++Index)
			Record->TradeGoods[Index] -= Mode->AddCargo(Index, Record->TradeGoods[Index]);
		Player->ShowToast(TEXT("Withdrew materials and available cargo. Excess cargo remains stored."));
	}
	MarkDirty();
}

bool UOutlandsSurvivalComponent::MoveStack(FGuid BuildingId, FName Item, int32 Count, bool bDeposit)
{
	auto* PC = Cast<AOutlandsPlayerController>(GetOwner());
	if (!PC || !bWorldReady || Count <= 0 || Item.IsNone() || !BuildingId.IsValid()) return false;
	if (!PC->HasAuthority())
	{
		if (Count != 1) return false;
		PC->ServerTransfer(BuildingId,Item,bDeposit);
		return true;
	}
	const auto* Building = PC->GetNearbyBuilding();
	if (!Building || Building->IsSecured() || !PC->Field->CanReachBuilding(Building,410.f) || Building->GetRecord().Id != BuildingId ||
		Building->GetRecord().Piece != EOutlandsBuildPiece::Storage) return false;
	auto* Record = Crates().FindByPredicate([BuildingId](const FOutlandsStorageRecord& S){ return S.BuildingId == BuildingId; });
	const int32 Have = GetItemCount(Item);
	const int32 Stored = Record ? Record->Items.FindRef(Item) : 0;
	if (bDeposit ? (Have < Count || Count > 1000000-Stored) : (Stored < Count || Count > 1000000-Have)) return false;
	if (!Record)
	{
		Record = &Crates().AddDefaulted_GetRef();
		Record->BuildingId = BuildingId;
	}
	const int32 Change = bDeposit ? -Count : Count;
	Record->Items.FindOrAdd(Item) -= Change;
	Inventory.FindOrAdd(Item) += Change;
	MarkDirty();
	if (auto* Bus=UOutlandsEventBus::Get(this)) Bus->OnResourceChanged.Broadcast(Item,Change);
	return true;
}

bool UOutlandsSurvivalComponent::LoseSupplies(FGuid BuildingId)
{
	for (auto& S : Crates())
	{
		if (S.BuildingId != BuildingId) continue;
		for (auto& Item : S.Items)
		{
			if (Item.Value <= 0) continue;
			Item.Value -= FMath::Min(Item.Value,2);
			MarkDirty();
			return true;
		}
	}
	return false;
}

void UOutlandsSurvivalComponent::SpillStorage(FGuid BuildingId, FRylraSite& Drop)
{
	for (auto& Crate : Crates())
	{
		if (Crate.BuildingId != BuildingId) continue;
		Drop.Contents = MoveTemp(Crate.Items);
		Drop.Cargo = MoveTemp(Crate.TradeGoods);
		break;
	}
	ForgetStorage(BuildingId);
}

void UOutlandsSurvivalComponent::ForgetStorage(FGuid BuildingId)
{
	Crates().RemoveAll([BuildingId](const FOutlandsStorageRecord& S){ return S.BuildingId == BuildingId; });
	MarkDirty();
}

void UOutlandsSurvivalComponent::SetWeaponConfig(const FOutlandsWeaponConfig& Config)
{
	WeaponConfig = Config;
	WeaponConfig.Optic = !!Config.Optic;
	WeaponConfig.Muzzle = !!Config.Muzzle;
	WeaponConfig.Magazine = !!Config.Magazine;
	WeaponConfig.Stock = !!Config.Stock;
	WeaponConfig.Barrel = !!Config.Barrel;
	MarkDirty();
}

bool UOutlandsSurvivalComponent::SaveWorld()
{
	AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner());
	AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
	if (bGuest || bSaveError || !bWorldReady || !GetOwner()->HasAuthority() || !Mode || !Mode->GetCampField()) return false;
	const bool bServer = Mode==GetOwner() && Mode->IsHostedCamp();
	if (!bServer && (!Player || !Player->GetPawn())) return false;
	UOutlandsSaveGame* Save = nullptr;
	FString Slot = SaveSlot;
	if (Settlement)
	{
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (auto* Other = Cast<AOutlandsPlayerController>(It->Get())) Other->Survival->RememberGuest();
		auto* Next = NewObject<URylraCoopSave>(this);
		Next->Version = 3;
		Next->SettlementId = Settlement->SettlementId;
		Next->Generation = Settlement->Generation + 1;
		Next->Guests = Settlement->Guests;
		if (Next->Generation % 2 == 0) Slot += TEXT("_B");
		Save = Next;
	}
	else Save = NewObject<UOutlandsSaveGame>(this);
	Save->MapName = UGameplayStatics::GetCurrentLevelName(this, true);
	Save->Storage = Storage;
	Save->Economy = Mode->CaptureEconomy();
	Save->Field = Mode->GetCampField()->Capture();
	Save->SavedAt = FDateTime::UtcNow();
	if (Player)
	{
		Save->Inventory = Inventory;
		Save->Weapon = WeaponConfig;
		Save->DrugState = Player->DrugEffects->CaptureState();
		Save->PlayerTransform = Player->Field->SafeTransform(Player->Traversal->GetSaveTransform());
		Save->ViewRotation = Player->GetControlRotation();
		if (auto* Weapon = Player->ModularWeapon.Get(); Weapon && Weapon->HasAmmoState())
		{
			Save->RifleLoadedAmmo = Weapon->GetLoadedAmmo();
			Save->RifleSpareAmmo = Weapon->GetSpareAmmo();
		}
	}
	for (TActorIterator<AOutlandsBuilding> It(GetWorld()); It; ++It)
	{
		const FOutlandsBuildingRecord Record = It->GetRecord();
		if (Record.Id.IsValid() && !It->Tags.Contains(TEXT("OutlandsPreview"))) Save->Buildings.Add(Record);
	}
	for (TActorIterator<AOutlandsLootSite> It(GetWorld()); It; ++It)
	{
		FOutlandsCacheRecord& Cache = Save->Caches.AddDefaulted_GetRef();
		Cache.Name = It->GetFName();
		Cache.GoodIndex = It->GetGoodIndex();
		Cache.Units = It->GetUnits();
	}
	for (TActorIterator<AOutlandsResourceSite> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("MeadowHarvest")) && It->RemainingUnits==4*It->UnitsPerHarvest) continue;
		Save->ResourceUnits.Add(It->GetFName(), It->RemainingUnits);
	}
	const bool bSaved = UGameplayStatics::SaveGameToSlot(Save, Slot, 0);
	if (bSaved)
	{
		if (Settlement) Settlement = CastChecked<URylraCoopSave>(Save);
		bDirty = false;
		AutosaveElapsed = 0.0f;
		UE_LOG(LogTemp, Display, TEXT("[Outlands save] Saved %s: %d buildings, %d inventory kinds"), *Slot, Save->Buildings.Num(), Save->Inventory.Num());
		if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnSaveCompleted.Broadcast();
	}
	else if (Settlement)
	{
		AutosaveElapsed = 0.f;
		MarkDirty();
		UE_LOG(LogTemp, Error, TEXT("[Rylra coop] Camp save failed. Keeping the last good generation."));
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (auto* Peer=Cast<AOutlandsPlayerController>(It->Get()); Peer && Peer->GetPawn())
				Peer->ShowNotice(TEXT("Camp save failed. Check disk space before leaving."), EOutlandsNoticeKind::Warning);
	}
	return bSaved;
}

bool UOutlandsSurvivalComponent::LoadWorld()
{
	if (!GetOwner()->HasAuthority() || GetNetMode() != NM_Standalone || SaveSlot.IsEmpty()) return false;
	UOutlandsSaveGame* Save = RylraSave::Load<UOutlandsSaveGame>(SaveSlot);
	if (!Save || Save->Version != 2 || Save->MapName != UGameplayStatics::GetCurrentLevelName(this, true))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Outlands save] No compatible save in %s for current map"), *SaveSlot);
		return false;
	}
	PendingSave = Save;
	bWorldReady = false;
	return ApplyLoadedWorld();
}

bool UOutlandsSurvivalComponent::ApplyLoadedWorld()
{
	AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner());
	AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
	if (!Mode || Mode->GetGoods().IsEmpty()) return false;
	if (Mode!=GetOwner())
	{
		if (!Player || !Player->GetPawn()) return false;
		const USaltPawnExtensionComponent* PawnExtension = USaltPawnExtensionComponent::FindPawnExtensionComponent(Player->GetPawn());
		if (!PawnExtension || !PawnExtension->GetSaltAbilitySystemComponent()) return false;
	}
	if (bGuest)
	{
		RestoreGuest();
		return true;
	}
	if (PendingSave)
	{
		if (Player)
		{
			if (Player->Construction->GetIsBuildMode()) Player->Construction->ToggleBuildMode();
			Player->Traversal->CancelVault();
			Player->CloseContextPanels();
		}
		TArray<AOutlandsBuilding*> Existing;
		for (TActorIterator<AOutlandsBuilding> It(GetWorld()); It; ++It) Existing.Add(*It);
		for (AOutlandsBuilding* Building : Existing) Building->Destroy();
		Mode->GetCampField()->Restore(PendingSave->Field);
		Inventory = PendingSave->Inventory;
		for (auto& Pair : Inventory) Pair.Value = FMath::Clamp(Pair.Value, 0, 1000000);
		Storage = PendingSave->Storage;
		SetWeaponConfig(PendingSave->Weapon);
		Mode->RestoreEconomy(PendingSave->Economy);
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		for (const FOutlandsBuildingRecord& Record : PendingSave->Buildings)
		{
			if (!Record.Id.IsValid() || Record.Transform.ContainsNaN()) continue;
			if (AOutlandsBuilding* Building = GetWorld()->SpawnActor<AOutlandsBuilding>(AOutlandsBuilding::StaticClass(), Record.Transform, Spawn))
				{
				Building->ConfigureFromRecord(Record);
				Building->SetProtection(PendingSave->Field.Reinforced.Contains(Record.Id),PendingSave->Field.Locked.Contains(Record.Id));
			}
		}
		for (TActorIterator<AOutlandsLootSite> It(GetWorld()); It; ++It)
		{
			const FOutlandsCacheRecord* Cache = PendingSave->Caches.FindByPredicate([&It](const FOutlandsCacheRecord& Entry) { return Entry.Name == It->GetFName(); });
			if (Cache && Mode->GetGoods().IsValidIndex(Cache->GoodIndex))
				It->Restock(Cache->GoodIndex, Cache->Units, Mode->GetGoods()[Cache->GoodIndex].Name);
		}
		if (auto* Meadow=Mode->GetMeadow()) Meadow->RestoreHarvest(PendingSave->ResourceUnits);
		for (TActorIterator<AOutlandsResourceSite> It(GetWorld()); It; ++It)
			if (const int32* Units = PendingSave->ResourceUnits.Find(It->GetFName())) It->RestoreUnits(*Units);
		if (Player && !PendingSave->PlayerTransform.ContainsNaN())
		{
			Player->GetPawn()->SetActorTransform(PendingSave->PlayerTransform, false, nullptr, ETeleportType::TeleportPhysics);
			Player->SetControlRotation(PendingSave->ViewRotation);
		}
		bWorldReady = true;
		if (Player)
		{
			Player->DrugEffects->RestoreState(PendingSave->DrugState);
			auto* Weapon = Player->ModularWeapon.Get();
			Weapon->ApplyConfiguration();
			if (PendingSave->RifleLoadedAmmo >= 0 && PendingSave->RifleSpareAmmo >= 0)
				Weapon->RestoreAmmo(PendingSave->RifleLoadedAmmo, PendingSave->RifleSpareAmmo);
		}
		UE_LOG(LogTemp, Display, TEXT("[Outlands save] Restored %s: %d buildings"), *SaveSlot, PendingSave->Buildings.Num());
		PendingSave = nullptr;
	}
	else
	{
		bWorldReady = true;
	}
	bDirty = Settlement && Settlement->Generation == 0;
	AutosaveElapsed = 0.0f;
	if (Mode==GetOwner() && ((bDirty && !SaveWorld()) ||
		!GetWorld()->GetGameInstance()->GetSubsystem<URylraCoopSession>()->PublishReady()))
	{
		bSaveError = true;
		bWorldReady = false;
		UE_LOG(LogTemp,Error,TEXT("[Rylra online] Failed to persist the camp or publish local readiness."));
		FPlatformMisc::RequestExitWithStatus(false,1,TEXT("Online camp startup failed"));
		return false;
	}
	if (Settlement) UE_LOG(LogTemp, Display, TEXT("[Rylra coop] Host ready, generation %lld, %d visitors"), Settlement->Generation, Settlement->Guests.Num());
	return true;
}
