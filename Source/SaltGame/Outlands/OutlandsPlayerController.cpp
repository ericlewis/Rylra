#include "Outlands/OutlandsPlayerController.h"

#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "InputKeyEventArgs.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsDrugComponent.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsFeedbackComponent.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSoundscapeComponent.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Outlands/OutlandsWeaponComponent.h"
#include "Outlands/OutlandsTraversalComponent.h"

#include "Rylra/RylraFieldComponent.h"
#include "Rylra/RylraCoopSession.h"
#include "Rylra/RylraCamera.h"
#include "Components/PrimitiveComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsPlayerController)

AOutlandsPlayerController::AOutlandsPlayerController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PlayerCameraManagerClass = ARylraCamera::StaticClass();
	Survival = CreateDefaultSubobject<UOutlandsSurvivalComponent>(TEXT("Survival"));
	Field = CreateDefaultSubobject<URylraFieldComponent>(TEXT("Field"));
	Construction = CreateDefaultSubobject<UOutlandsConstructionComponent>(TEXT("Construction"));
	ModularWeapon = CreateDefaultSubobject<UOutlandsWeaponComponent>(TEXT("ModularWeapon"));
	Harvesting = CreateDefaultSubobject<UOutlandsHarvestComponent>(TEXT("Harvesting"));
	DrugEffects = CreateDefaultSubobject<UOutlandsDrugComponent>(TEXT("DrugEffects"));
	Traversal = CreateDefaultSubobject<UOutlandsTraversalComponent>(TEXT("Traversal"));
	Feedback = CreateDefaultSubobject<UOutlandsFeedbackComponent>(TEXT("Feedback"));
	Soundscape = CreateDefaultSubobject<UOutlandsSoundscapeComponent>(TEXT("Soundscape"));
}

void AOutlandsPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ThisClass::Interact).bConsumeInput = false;
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &ThisClass::OnToggleBuild).bConsumeInput = false;
	InputComponent->BindKey(EKeys::G, IE_Pressed, this, &ThisClass::OnCycleBuild).bConsumeInput = false;
	InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &ThisClass::OnPlaceBuild).bConsumeInput = false;
	InputComponent->BindKey(EKeys::BackSpace, IE_Pressed, this, &ThisClass::OnDismantle).bConsumeInput = false;
	InputComponent->BindKey(EKeys::LeftBracket, IE_Pressed, this, &ThisClass::OnPreviousPart).bConsumeInput = false;
	InputComponent->BindKey(EKeys::RightBracket, IE_Pressed, this, &ThisClass::OnNextPart).bConsumeInput = false;
	InputComponent->BindKey(EKeys::H, IE_Pressed, this, &ThisClass::OnToggleHelp).bConsumeInput = false;
}

bool AOutlandsPlayerController::IsFieldOpen() const
{
	return Field && Field->IsOpen();
}

bool AOutlandsPlayerController::DismissContext()
{
	if (Field && Field->DismissSearch()) return true;
	if (IsAnyPanelOpen() || Field->IsPlacing()) CloseContextPanels();
	else if (bControlsHelpVisible) bControlsHelpVisible = false;
	else if (Construction->GetIsBuildMode()) OnToggleBuild();
	else return false;
	return true;
}

bool AOutlandsPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (Params.Key == EKeys::Escape && Params.Event == IE_Pressed && DismissContext()) return true;
	if (Field && Field->HandleKey(Params.Key, Params.Event)) return true;
	const bool bInContext = IsFieldOpen() || Field->IsPlacing() || Construction->GetIsBuildMode() || bWorkbenchOpen || bMarketOpen || bStorageOpen || bInventoryOpen;
	if (Params.Key == EKeys::P && !bInContext)
	{
		if (Params.Event == IE_Pressed) bFirstPerson = !bFirstPerson;
		return true;
	}
	if (Params.Key == EKeys::SpaceBar || Params.Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		if (Params.Event == IE_Pressed) bVaultJumpHeld = false;
		if (Params.Event == IE_Released)
		{
			const bool bConsumed = bVaultJumpHeld;
			bVaultJumpHeld = false;
			if (bConsumed) return true;
		}
		else if (bInContext || Traversal->IsVaulting() || bVaultJumpHeld) return true;
		else if (Params.Event == IE_Pressed && Traversal->TryVault())
		{
			bVaultJumpHeld = true;
			return true;
		}
	}
	if (Traversal->IsVaulting() && Params.Event != IE_Released &&
		(Params.Key == EKeys::LeftMouseButton || Params.Key == EKeys::RightMouseButton || Params.Key == EKeys::R)) return true;
	if (Params.Key == EKeys::LeftMouseButton && (bInContext || Traversal->IsVaulting()) && Params.Event != IE_Released)
	{
		Harvesting->SetSwingHeld(false);
		if (Construction->GetIsBuildMode() && Params.Event==IE_Pressed) OnPlaceBuild();
		return true;
	}
	if (Params.Key == EKeys::LeftMouseButton && Harvesting->GetSelectedTool() != EOutlandsHeldTool::Rifle)
	{
		Harvesting->SetSwingHeld(!bInContext && (Params.Event == IE_Pressed || Params.Event == IE_Repeat));
		if (Params.Event == IE_Released) Super::InputKey(Params);
		return true;
	}
	// Route contextual keys before Enhanced Input sees them. A legacy BindKey
	// cannot reliably consume a pawn's higher-priority reload/crouch/quickbar map.
	// Releases still reach Salt so an action held before opening a tool can stop.
	if (Params.Event == IE_Pressed || Params.Event == IE_Repeat)
	{
		if (Params.Key == EKeys::E && (bMarketOpen || bInventoryOpen))
		{
			if (Params.Event == IE_Pressed) CloseContextPanels();
			return true;
		}
		if ((Params.Key == EKeys::B || Params.Key == EKeys::V) && (bMarketOpen || bStorageOpen))
		{
			if (Params.Event == IE_Pressed)
			{
				if (Params.Key == EKeys::B) OnBuy(); else OnSell();
			}
			return true;
		}
		if (Params.Key == EKeys::F5 || Params.Key == EKeys::F9)
		{
			if (Params.Event == IE_Pressed)
			{
				if (Params.Key == EKeys::F5) OnSave(); else OnLoad();
			}
			return true;
		}
		if (Params.Key == EKeys::I)
		{
			if (Params.Event == IE_Pressed) ToggleInventory();
			return true;
		}
		if (Params.Key == EKeys::U && (bInventoryOpen || bMarketOpen))
		{
			if (Params.Event == IE_Pressed) OnConsume();
			return true;
		}
		if (Params.Key == EKeys::Q && bMarketOpen)
		{
			if (Params.Event == IE_Pressed) CycleTradeQuantity();
			return true;
		}
		if (Params.Key == EKeys::MouseScrollUp || Params.Key == EKeys::MouseScrollDown)
		{
			if (Construction->GetIsBuildMode() && Params.Event==IE_Pressed)
			{
				const int32 Offset=Params.Key==EKeys::MouseScrollUp ? 7 : 1;
				const int32 Piece=static_cast<int32>(Construction->GetSelectedPiece());
				Construction->SelectPiece(static_cast<EOutlandsBuildPiece>((Piece+Offset)%8));
			}
			else if (!bInContext && Params.Event == IE_Pressed)
			{
				const int32 Direction=Params.Key==EKeys::MouseScrollUp ? 1 : 2;
				Harvesting->SelectTool(static_cast<EOutlandsHeldTool>((static_cast<int32>(Harvesting->GetSelectedTool())+Direction)%3));
			}
			return true;
		}
		if (!bInContext && (Params.Key == EKeys::One || Params.Key == EKeys::Two || Params.Key == EKeys::Three))
		{
			if (Params.Event == IE_Pressed)
				Harvesting->SelectTool(Params.Key == EKeys::One ? EOutlandsHeldTool::Axe :
					Params.Key == EKeys::Two ? EOutlandsHeldTool::Pickaxe : EOutlandsHeldTool::Rifle);
			return true;
		}
		const FKey NumberKeys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
			EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight };
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(NumberKeys); ++Index)
		{
			if (Params.Key == NumberKeys[Index] &&
				bInContext)
			{
				if (Params.Event == IE_Pressed) SelectContextIndex(Index);
				return true;
			}
		}
		if (Params.Key == EKeys::R && Construction->GetIsBuildMode())
		{
			if (Params.Event == IE_Pressed) OnRotateBuild();
			return true;
		}
		if (Params.Key == EKeys::C && bWorkbenchOpen)
		{
			if (Params.Event == IE_Pressed) OnInstallPart();
			return true;
		}
	}
	return Super::InputKey(Params);
}

bool AOutlandsPlayerController::ShouldShowLoadingScreen(FString& OutReason) const
{
	// Level travel can finish before the guest has a pawn or a restored kit.
	// Later deaths use the ordinary respawn presentation.
	if (GetNetMode()!=NM_Client || WorldReadyAt>=0.) return false;
	OutReason = TEXT("Waiting for the shared camp and the local player");
	return true;
}

void AOutlandsPlayerController::PlayerTick(float DeltaTime)
{
	Harvesting->SetInteractionBlocked(IsFieldOpen() || Field->IsPlacing() || Traversal->IsVaulting() || Construction->GetIsBuildMode() || bWorkbenchOpen || bStorageOpen || bMarketOpen || bInventoryOpen);
	Super::PlayerTick(DeltaTime);
	if (IsFieldOpen() || Field->IsPlacing() || Construction->GetIsBuildMode() || bWorkbenchOpen || bStorageOpen || bMarketOpen || bInventoryOpen)
	{
		Harvesting->SetSwingHeld(false);
		if (Harvesting->IsSwinging()) Harvesting->CancelSwing();
	}
	if ((bWorkbenchOpen || bStorageOpen) && (!ContextBuilding.IsValid() || ContextBuilding->IsSecured() || GetNearbyBuilding() != ContextBuilding.Get())) CloseContextPanels();
	if (bMarketOpen && !Cast<AOutlandsTraderSite>(GetNearbySite())) CloseContextPanels();
	if (WorldReadyAt < 0.0 && Survival->IsWorldReady() && GetPawn() && GetWorld())
	{
		WorldReadyAt = GetWorld()->GetTimeSeconds();
		if (IsLocalController()) GetGameInstance()->GetSubsystem<URylraCoopSession>()->PlayerReady(this);
	}
	PruneNotices();
}

void AOutlandsPlayerController::OnUnPossess()
{
	// PIE may remove the local player before the world teardown delegate fires.
	// Save while GetPawn() still points at the live pawn and its transform.
	if (HasAuthority() && GetWorld() && !GetWorld()->bIsTearingDown &&
		Survival && Survival->IsWorldReady() && GetPawn())
	{
		Survival->SaveBeforeUnpossess();
	}
	Traversal->CancelVault();
	Super::OnUnPossess();
}

AOutlandsSite* AOutlandsPlayerController::GetNearbySite() const
{
	const APawn* Pawn = GetPawn();
	if (!Pawn || !GetWorld()) return nullptr;
	AOutlandsSite* Nearest = nullptr;
	float Best = FMath::Square(InteractionRange);
	for (TActorIterator<AOutlandsSite> It(GetWorld()); It; ++It)
	{
		// Trees and ore are targeted by a tool trace, not the proximity-use key.
		if (const AOutlandsResourceSite* Resource = Cast<AOutlandsResourceSite>(*It))
			if (!Resource->GetRequiredTool().IsNone()) continue;
		const float Distance = FVector::DistSquared2D(Pawn->GetActorLocation(), It->GetActorLocation());
		if (Distance < Best && FMath::Abs(Pawn->GetActorLocation().Z - It->GetActorLocation().Z) < 320.0f)
		{
			Best = Distance;
			Nearest = *It;
		}
	}
	return Nearest;
}

AOutlandsBuilding* AOutlandsPlayerController::GetNearbyBuilding() const
{
	const APawn* Pawn = GetPawn();
	if (!Pawn || !GetWorld()) return nullptr;
	AOutlandsBuilding* Nearest = nullptr;
	float Best = FMath::Square(InteractionRange);
	for (TActorIterator<AOutlandsBuilding> It(GetWorld()); It; ++It)
	{
		const FOutlandsBuildingRecord Record = It->GetRecord();
		if (!Record.Id.IsValid() || It->Tags.Contains(TEXT("OutlandsPreview"))) continue;
		if (Record.Piece != EOutlandsBuildPiece::Door && Record.Piece != EOutlandsBuildPiece::Storage && Record.Piece != EOutlandsBuildPiece::Workbench) continue;
		const float Distance = FVector::DistSquared2D(Pawn->GetActorLocation(), It->GetActorLocation());
		if (Distance < Best && FMath::Abs(Pawn->GetActorLocation().Z - It->GetActorLocation().Z) < 320.0f)
		{
			Best = Distance;
			Nearest = *It;
		}
	}
	return Nearest;
}

void AOutlandsPlayerController::SetMarketOpen(bool bOpen)
{
	if (bOpen) Traversal->CancelVault();
	CloseContextPanels();
	bMarketOpen = bOpen;
	if (bOpen && Construction->GetIsBuildMode()) Construction->ToggleBuildMode();
	Harvesting->SetInteractionBlocked(bOpen || Construction->GetIsBuildMode());
	UpdateMenuInput();
}

void AOutlandsPlayerController::UpdateMenuInput()
{
	const bool bOpen = bMarketOpen || bInventoryOpen;
	if (!IsLocalController() || bOpen == bMenuInputActive) return;
	bMenuInputActive = bOpen;
	// Balance our own ignore-input requests so closing a menu does not clear
	// movement restrictions owned by another gameplay system.
	SetIgnoreMoveInput(bOpen);
	SetIgnoreLookInput(bOpen);
	bShowMouseCursor = bOpen;
	if (bOpen)
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
	}
}

void AOutlandsPlayerController::CloseContextPanels()
{
	if (Field) Field->Close();
	bMarketOpen = false;
	bWorkbenchOpen = false;
	bStorageOpen = false;
	bInventoryOpen = false;
	ContextBuilding.Reset();
	Harvesting->SetInteractionBlocked(Construction->GetIsBuildMode());
	UpdateMenuInput();
}

void AOutlandsPlayerController::ToggleInventory()
{
	if (!Survival->IsWorldReady() || !GetPawn()) return;
	const bool bOpen = !bInventoryOpen;
	if (bOpen) Traversal->CancelVault();
	// Switch market -> inventory without briefly returning focus to the world.
	bMarketOpen = false;
	bWorkbenchOpen = false;
	bStorageOpen = false;
	ContextBuilding.Reset();
	if (Construction->GetIsBuildMode()) Construction->ToggleBuildMode();
	bInventoryOpen = bOpen;
	Harvesting->SetInteractionBlocked(bOpen);
	UpdateMenuInput();
	if (bOpen)
	{
		bControlsHelpVisible = false;
		Harvesting->SetSwingHeld(false);
		Harvesting->CancelSwing();
	}
}

void AOutlandsPlayerController::CycleTradeQuantity()
{
	TradeQuantity = TradeQuantity == 1 ? 5 : TradeQuantity == 5 ? MAX_int32 : 1;
}

void AOutlandsPlayerController::OnConsume()
{
	if (!bInventoryOpen && !bMarketOpen) return;
	if (HasAuthority()) DrugEffects->TryConsume(SelectedGoodIndex);
	else ServerConsumeCargo(SelectedGoodIndex);
}

void AOutlandsPlayerController::ShowToast(const FString& Message)
{
	ShowNotice(Message, EOutlandsNoticeKind::Info, 5.0f);
}

void AOutlandsPlayerController::ShowToastKind(const FString& Text, int32 Kind)
{
	ShowNotice(Text, static_cast<EOutlandsNoticeKind>(FMath::Clamp(Kind, 0, static_cast<int32>(EOutlandsNoticeKind::Warning))), 0.0f);
}

void AOutlandsPlayerController::ShowNotice(const FString& Text, EOutlandsNoticeKind Kind, float Duration)
{
	if (Text.IsEmpty()) return;
	if (HasAuthority() && !IsLocalController())
	{
		if (GetNetConnection() && !GetWorld()->bIsTearingDown) ClientNotice(Text,Kind,Duration);
		return;
	}
	if (Duration <= 0.0f)
	{
		switch (Kind)
		{
		case EOutlandsNoticeKind::Gain: Duration = 3.0f; break;
		case EOutlandsNoticeKind::Success: Duration = 7.0f; break;
		case EOutlandsNoticeKind::Market: Duration = 7.0f; break;
		default: Duration = 5.0f; break;
		}
	}
	PruneNotices();
	while (Notices.Num() >= MaxVisibleNotices) Notices.RemoveAt(0);
	FOutlandsNotice& Notice = Notices.AddDefaulted_GetRef();
	Notice.Text = Text;
	Notice.Kind = Kind;
	Notice.ShownAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	Notice.Duration = Duration;
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnNoticeShown.Broadcast(Notice);
}

void AOutlandsPlayerController::AddResourceGain(FName Resource, int32 Amount)
{
	if (Resource.IsNone() || Amount == 0) return;
	if (HasAuthority() && !IsLocalController())
	{
		if (GetNetConnection()) ClientGain(Resource,Amount);
		return;
	}
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	PruneNotices();
	for (int32 Index = Notices.Num() - 1; Index >= 0; --Index)
	{
		FOutlandsNotice& Notice = Notices[Index];
		if (Notice.Kind != EOutlandsNoticeKind::Gain || Notice.Resource != Resource || Now - Notice.ShownAt > ResourceGainMergeSeconds) continue;
		Notice.Amount += Amount;
		Notice.Text = FString::Printf(TEXT("%+d %s"), Notice.Amount, *Resource.ToString());
		Notice.ShownAt = Now;
		return;
	}
	ShowNotice(FString::Printf(TEXT("%+d %s"), Amount, *Resource.ToString()), EOutlandsNoticeKind::Gain, 3.0f);
	Notices.Last().Resource = Resource;
	Notices.Last().Amount = Amount;
}

bool AOutlandsPlayerController::IsNoticeLive(const FOutlandsNotice& Notice, double Now) const
{
	return Now < Notice.ShownAt + Notice.Duration;
}

void AOutlandsPlayerController::PruneNotices()
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	Notices.RemoveAll([this, Now](const FOutlandsNotice& Notice) { return !IsNoticeLive(Notice, Now); });
}

FString AOutlandsPlayerController::GetVisibleToast() const
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	for (int32 Index = Notices.Num() - 1; Index >= 0; --Index)
		if (IsNoticeLive(Notices[Index], Now)) return Notices[Index].Text;
	return FString();
}

TArray<FOutlandsNotice> AOutlandsPlayerController::GetNotices() const
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	TArray<FOutlandsNotice> Live;
	for (const FOutlandsNotice& Notice : Notices)
		if (IsNoticeLive(Notice, Now)) Live.Add(Notice);
	return Live;
}

int32 AOutlandsPlayerController::GetNoticeCount() const
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	int32 Count = 0;
	for (const FOutlandsNotice& Notice : Notices)
		if (IsNoticeLive(Notice, Now)) ++Count;
	return Count;
}

void AOutlandsPlayerController::ClearNotices()
{
	Notices.Reset();
}

void AOutlandsPlayerController::Interact()
{
	if (Traversal->IsVaulting()) return;
	if (!Survival->IsWorldReady()) return;
	if (bMarketOpen || bWorkbenchOpen || bStorageOpen || bInventoryOpen)
	{
		CloseContextPanels();
		return;
	}
	if (!Field->GetActionPrompt().IsEmpty())
	{
		if (!Field->UseSite()) Field->GatherShore();
		return;
	}
	AOutlandsBuilding* Building = GetNearbyBuilding();
	AOutlandsSite* Site = GetNearbySite();
	if (Building && (!Site || FVector::DistSquared(GetPawn()->GetActorLocation(), Building->GetActorLocation()) < FVector::DistSquared(GetPawn()->GetActorLocation(), Site->GetActorLocation())))
	{
		const EOutlandsBuildPiece Piece = Building->GetRecord().Piece;
		if (Building->IsSecured()) { ShowToast(TEXT("Secured. Use L to release the lock.")); return; }
		if (Piece == EOutlandsBuildPiece::Door)
		{
			if (HasAuthority()) Building->ToggleDoor();
			else ServerStructure(ERylraStructureAction::Door,Building);
			return;
		}
		const bool bWasOpen = ContextBuilding.Get() == Building && (bWorkbenchOpen || bStorageOpen);
		CloseContextPanels();
		if (!bWasOpen)
		{
			if (Construction->GetIsBuildMode()) Construction->ToggleBuildMode();
			ContextBuilding = Building;
			bWorkbenchOpen = Piece == EOutlandsBuildPiece::Workbench;
			bStorageOpen = Piece == EOutlandsBuildPiece::Storage;
			Harvesting->SetInteractionBlocked(bWorkbenchOpen || bStorageOpen);
		}
		return;
	}
	if (!HasAuthority())
	{
		if (Cast<AOutlandsTraderSite>(Site)) SetMarketOpen(true);
		else if (Site) ServerSite(Site->GetFName());
		else ShowToast(TEXT("Move closer to a cache, broker or extraction."));
		return;
	}
	if (auto* Mode = GetWorld()->GetAuthGameMode<AOutlandsGameMode>()) Mode->TryInteract(this, Site);
}

bool AOutlandsPlayerController::SelectContextIndex(int32 Index)
{
	if (Index < 0) return false;
	if (Construction->GetIsBuildMode() && Index < 8)
	{
		Construction->SelectPiece(static_cast<EOutlandsBuildPiece>(Index));
		return true;
	}
	if (bWorkbenchOpen && Index < 5)
	{
		SelectedPartIndex = Index;
		return true;
	}
	if ((bMarketOpen || bInventoryOpen) && Index < 3)
	{
		SelectedGoodIndex = Index;
		return true;
	}
	return false;
}

void AOutlandsPlayerController::OnBuy()
{
	if (bStorageOpen && ContextBuilding.IsValid()) Survival->TransferStorage(ContextBuilding->GetRecord().Id, true);
	else if (bMarketOpen && !HasAuthority()) ServerTrade(SelectedGoodIndex,TradeQuantity,true);
	else if (bMarketOpen)
		if (AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this))) Mode->TradeQuantity(this, SelectedGoodIndex, true, TradeQuantity);
}

void AOutlandsPlayerController::OnSell()
{
	if (bStorageOpen && ContextBuilding.IsValid()) Survival->TransferStorage(ContextBuilding->GetRecord().Id, false);
	else if (bMarketOpen && !HasAuthority()) ServerTrade(SelectedGoodIndex,TradeQuantity,false);
	else if (bMarketOpen)
		if (AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this))) Mode->TradeQuantity(this, SelectedGoodIndex, false, TradeQuantity);
}

void AOutlandsPlayerController::OnToggleBuild()
{
	Traversal->CancelVault();
	if (!Survival->IsWorldReady()) return;
	CloseContextPanels();
	Construction->ToggleBuildMode();
	Harvesting->SetInteractionBlocked(Construction->GetIsBuildMode());
}
void AOutlandsPlayerController::OnCycleBuild() { if (Construction->GetIsBuildMode()) Construction->CyclePiece(); }
void AOutlandsPlayerController::OnRotateBuild() { if (Construction->GetIsBuildMode()) Construction->RotatePreview(); }
void AOutlandsPlayerController::OnPlaceBuild()
{
	if (Construction->GetIsBuildMode()) { Construction->ConfirmPlacement(); if (HasAuthority() || !Construction->IsPreviewPlaceable()) ShowToast(Construction->GetStatusText()); }
}
void AOutlandsPlayerController::OnDismantle()
{
	if (Construction->GetIsBuildMode()) { if (!Construction->DemolishTarget() || HasAuthority()) ShowToast(Construction->GetStatusText()); }
}
void AOutlandsPlayerController::OnPreviousPart() { if (bWorkbenchOpen) SelectedPartIndex = (SelectedPartIndex + 4) % 5; }
void AOutlandsPlayerController::OnNextPart() { if (bWorkbenchOpen) SelectedPartIndex = (SelectedPartIndex + 1) % 5; }
void AOutlandsPlayerController::OnInstallPart() { InstallSelectedPart(); }
bool AOutlandsPlayerController::InstallSelectedPart()
{
	if (!bWorkbenchOpen || !ContextBuilding.IsValid() || GetNearbyBuilding() != ContextBuilding.Get()) return false;
	if (!HasAuthority())
	{
		ServerFitPart(ContextBuilding.Get(),SelectedPartIndex);
		return true;
	}
	const bool bInstalled = ModularWeapon->CraftOrTogglePart(SelectedPartIndex);
	ShowToast(ModularWeapon->GetStatusText());
	return bInstalled;
}
void AOutlandsPlayerController::OnSave()
{
	if (!HasAuthority()) { ShowToast(TEXT("The host saves this camp automatically.")); return; }
	ShowToast(Survival->SaveWorld() ? TEXT("World saved.") : TEXT("World could not be saved yet."));
}

void AOutlandsPlayerController::OnLoad()
{
	if (GetNetMode() != NM_Standalone) { ShowToast(TEXT("Reopen the camp to restore a shared world.")); return; }
	ShowToast(Survival->LoadWorld() ? TEXT("Saved world restored.") : TEXT("No compatible saved world yet."));
}
void AOutlandsPlayerController::OnToggleHelp() { bControlsHelpVisible = !bControlsHelpVisible; }

void AOutlandsPlayerController::UpdateHiddenComponents(const FVector& Location, TSet<FPrimitiveComponentId>& Hidden)
{
	Super::UpdateHiddenComponents(Location,Hidden);
	if ((!IsFirstPerson() && !IsFieldOpen()) || !GetPawn() || GetViewTarget() != GetPawn()) return;
	TArray<AActor*> Parts;
	GetPawn()->GetAttachedActors(Parts,true,true);
	Parts.Add(GetPawn());
	for (const AActor* Part : Parts)
	{
		if (!IsValid(Part)) continue;
		TInlineComponentArray<UPrimitiveComponent*> Primitives(Part);
		for (const auto* Primitive : Primitives)
			if (Primitive && Primitive->IsRegistered()) Hidden.Add(Primitive->GetPrimitiveSceneId());
	}
}
