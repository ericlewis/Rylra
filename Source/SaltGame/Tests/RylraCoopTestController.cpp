#include "Tests/RylraCoopTestController.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "ImageUtils.h"
#include "LoadingScreenManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Rylra/RylraPauseMenu.h"
#include "Widgets/SViewport.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Outlands/OutlandsWeaponComponent.h"
#include "Rylra/RylraCoopSession.h"
#include "Rylra/RylraFieldComponent.h"
#include "Rylra/RylraGameState.h"
#include "Rylra/RylraMeadow.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraCoopTestController)

#if !UE_BUILD_SHIPPING

namespace
{
	using Piece = EOutlandsBuildPiece;
	using Player = AOutlandsPlayerController;
	const FName Stand(TEXT("MF_-9020_-3098"));

	AOutlandsBuilding* FindPiece(UWorld* World, Piece Type)
	{
		for (TActorIterator<AOutlandsBuilding> It(World); It; ++It)
			if (It->GetRecord().Id.IsValid() && It->GetRecord().Piece == Type) return *It;
		return nullptr;
	}

	int32 CountPieces(UWorld* World)
	{
		int32 Count = 0;
		for (TActorIterator<AOutlandsBuilding> It(World); It; ++It)
			if (It->GetRecord().Id.IsValid()) ++Count;
		return Count;
	}

	void Move(Player* PC, FVector Point, float Yaw)
	{
		PC->GetCharacter()->GetCharacterMovement()->StopMovementImmediately();
		const FRotator Facing(0,Yaw,0);
		PC->GetPawn()->TeleportTo(Point,Facing,false,true);
		PC->SetControlRotation(Facing);
		PC->ClientSetRotation(Facing);
		PC->GetPawn()->ForceNetUpdate();
	}

	bool At(Player* PC, double X, double Y)
	{
		return FVector::Dist2D(PC->GetPawn()->GetActorLocation(),FVector(X,Y,0)) < 60.;
	}

	URylraPauseMenu* ActiveMenu(UWorld* World)
	{
		TArray<UUserWidget*> Widgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World,Widgets,URylraPauseMenu::StaticClass(),false);
		for (auto* Widget : Widgets)
			if (auto* Menu = Cast<URylraPauseMenu>(Widget); Menu && Menu->IsActivated()) return Menu;
		return nullptr;
	}

	bool PressButton(URylraPauseMenu* Menu, const TCHAR* Caption)
	{
		UButton* Target = nullptr;
		Menu->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			if (auto* Button = Cast<UButton>(Widget))
				if (auto* Label = Cast<UTextBlock>(Button->GetContent()); Label &&
					(Label->GetText().ToString()==Caption || Label->GetText().ToString().StartsWith(FString(Caption)+TEXT("    ["))))
					Target = Button;
		});
		if (!Target || !Target->GetIsEnabled() || Target->GetCachedGeometry().GetLocalSize().X < 1.f) return false;
		Target->OnClicked.Broadcast();
		return true;
	}

	void Escape(Player* PC)
	{
		auto* View = PC->GetWorld()->GetGameViewport();
		const auto Device = IPlatformInputDeviceMapper::Get().GetPrimaryInputDeviceForUser(PC->GetPlatformUserId());
		View->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Escape,IE_Pressed,1.f,-1,Device,false,View->Viewport));
		View->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Escape,IE_Released,0.f,-1,Device,false,View->Viewport));
	}

	bool CampIntact(UWorld* World, Player* PC)
	{
		const auto* Crate = FindPiece(World,Piece::Storage);
		const auto* Door = FindPiece(World,Piece::Door);
		const auto& Sites = PC->Field->GetSettlement().Sites;
		return Crate && Door && Door->IsDoorOpen() && Crate->IsSecured() && Crate->IsReinforced() &&
			CountPieces(World)==5 && FindPiece(World,Piece::Foundation) && FindPiece(World,Piece::Wall) &&
			FindPiece(World,Piece::Doorway) && Sites.Num()==1 && Sites[0].Kind=="Fire";
	}
}

bool URylraCoopTestController::Capture(Player* PC,const TCHAR* Name) const
{
	if (!bRender) return true;
	auto* Viewport = PC->GetWorld()->GetGameViewport();
	if (!Viewport || !Viewport->GetGameViewportWidget()) return false;
	FIntVector Size;
	TArray<FColor> Pixels;
	if (!FSlateApplication::Get().TakeScreenshot(Viewport->GetGameViewportWidget().ToSharedRef(),Pixels,Size) ||
		Pixels.IsEmpty() || Pixels.Num()!=Size.X*Size.Y) return false;
	for (auto& Pixel : Pixels) Pixel.A = 255;
	TArray64<uint8> Image;
	FImageUtils::PNGCompressImageArray(Size.X,Size.Y,Pixels,Image);
	const auto File = FPaths::ProjectSavedDir()/TEXT("Checks")/TestSlot/(Scenario+TEXT("-")+Name+TEXT(".png"));
	return FFileHelper::SaveArrayToFile(Image,*File);
}

FString URylraCoopTestController::TestInvitation() const
{
	FString Invite;
	if (Scenario.StartsWith(TEXT("Online")))
	{
		const FString Path = FPaths::ProjectSavedDir()/TEXT("OnlineCamps")/(TestSlot+TEXT(".invite"));
		if (!FFileHelper::LoadFileToString(Invite,*Path)) return {};
		Invite.TrimStartAndEndInline();
		if (!Invite.StartsWith(TEXT("RY1-127.0.0.1:")) && !Invite.StartsWith(TEXT("127.0.0.1:"))) return {};
	}
	else FParse::Value(FCommandLine::Get(),TEXT("RylraTestInvite="),Invite);
	return Invite;
}

bool URylraCoopTestController::EnterThroughMenu(Player* PC, bool bHost)
{
	auto* World = GetWorld();
	const double Now = FPlatformTime::Seconds();
	if (MenuStep==0)
	{
		if (PC->GetWorldReadyAt()<0. || World->GetTimeSeconds()-PC->GetWorldReadyAt()<4.) return false;
		Escape(PC);
		MenuTime = Now;
		++MenuStep;
		return false;
	}
	auto* Menu = ActiveMenu(World);
	if (!Menu || Now-MenuTime<.7 || !UGameplayStatics::IsGamePaused(PC)) return false;
	if (MenuStep==1)
	{
		if (!Capture(PC,TEXT("solo")) || !PressButton(Menu,TEXT("Play with friends"))) return false;
		MenuTime = Now;
		++MenuStep;
		return false;
	}
	if (!Capture(PC,TEXT("friends"))) return false;
	if (bHost) return PressButton(Menu,TEXT("Host shared camp"));
	const FString Invite = TestInvitation();
	bool bMasked = false;
	Menu->WidgetTree->ForEachWidget([&](UWidget* Widget)
	{
		if (auto* Entry = Cast<UEditableTextBox>(Widget))
		{
			bMasked = Entry->GetIsPassword();
			if (bMasked) Entry->SetText(FText::FromString(Invite));
		}
	});
	if (!bMasked)
	{
		Finish(false,TEXT("Invitation field is not masked"));
		return false;
	}
	UE_LOG(LogTemp,Display,TEXT("[coop-test] Invitation field is masked"));
	return PressButton(Menu,TEXT("Join camp"));
}

void URylraCoopTestController::Next(const TCHAR* Check)
{
	UE_LOG(LogTemp,Display,TEXT("[coop-test] %s %d %s"), *Scenario, Step, Check);
	++Step;
	Since = FPlatformTime::Seconds();
}

void URylraCoopTestController::Finish(bool bPassed, const FString& Message)
{
	bEnded = true;
	UE_LOG(LogTemp,Display,TEXT("[coop-test] %s %s step=%d %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),*Scenario,Step,*Message);
	EndTest(bPassed ? 0 : 1);
}

void URylraCoopTestController::OnTick(float DeltaSeconds)
{
	if (bEnded) return;
	if (Scenario.IsEmpty())
	{
		const TCHAR* Cmd = FCommandLine::Get();
		bRender = FParse::Param(Cmd,TEXT("RylraCapture"));
		FString IP;
		if (!FParse::Value(Cmd,TEXT("RylraScenario="),Scenario) ||
			!FParse::Value(Cmd,TEXT("MULTIHOME="),IP) || IP!=TEXT("127.0.0.1") ||
			!FParse::Value(Cmd,TEXT("OutlandsSaveSlot="),TestSlot) || !TestSlot.StartsWith(TEXT("Rylra_Automation_")) ||
			TestSlot != FPaths::MakeValidFileName(TestSlot))
			return Finish(false,TEXT("Requires disposable slot and loopback"));
		Since = FPlatformTime::Seconds();
	}
	auto* World = GetWorld();
	if (Scenario==TEXT("OnlineSeed"))
	{
		// The isolated test provisions one builder. All construction and storage
		// requests then go through the remote player's normal RPCs.
		auto* Mode = World ? World->GetAuthGameMode<AOutlandsGameMode>() : nullptr;
		if (!Mode || !Mode->IsHostedCamp()) return;
		if (TestSlot!=TEXT("Rylra_Automation_")+World->GetGameInstance()->GetSubsystem<URylraCoopSession>()->CampName())
			return Finish(false,TEXT("Online test requires a matching disposable camp"));
		auto* Visitor = Mode->ActiveSurvivor();
		if (!Visitor || !Visitor->Survival->IsGuest()) return;
		if (Step==0 && !CountPieces(World))
		{
			Move(Visitor,FVector(-3170,-5040,105),65);
			Visitor->Survival->AddItem("Timber",60);
			Visitor->Survival->AddItem("Scrap",15);
			Visitor->Survival->AddItem("Stone",8);
			Visitor->Survival->AddItem("Components",2);
			Next(TEXT("First remote builder equipped at the meadow"));
		}
		else if (Step==1 && CountPieces(World)==2 && Visitor->Survival->GetItemCount("Timber")==0)
		{
			Move(Visitor,FVector(-3170,-5040,105),65);
			Next(TEXT("Second remote visitor reached the crate"));
		}
		return;
	}
	auto* PC = World ? Cast<Player>(World->GetFirstPlayerController()) : nullptr;
	const bool bHost = Scenario.StartsWith(TEXT("Host"));
	if (FPlatformTime::Seconds()-Since > (bHost ? 205. : 120.))
	{
		FString Detail = TEXT("No local controller");
		if (PC)
			Detail = FString::Printf(TEXT("mode=%d ready=%d pawn=%s pos=%s pieces=%d timber=%d kit=%d rifle=%d target=%s tool=%d toast=%s"),
				int32(PC->GetNetMode()),PC->Survival->IsWorldReady(),*GetNameSafe(PC->GetPawn()),
				PC->GetPawn() ? *PC->GetPawn()->GetActorLocation().ToCompactString() : TEXT("-"),
				CountPieces(World),PC->Survival->GetItemCount("Timber"),PC->Survival->GetItemCount("Dressing"),
				PC->ModularWeapon->IsRifleReady(),*GetNameSafe(PC->Harvesting->GetTargetNode()),
				int32(PC->Harvesting->GetSelectedTool()),*PC->GetVisibleToast());
		return Finish(false,Detail);
	}
	if (!PC || !PC->GetCharacter() || !PC->Survival->IsWorldReady() || !World->GetGameState<ARylraGameState>()) return;
	auto* Session = World->GetGameInstance()->GetSubsystem<URylraCoopSession>();
	if (bRender)
		if (const auto* Loading = World->GetGameInstance()->GetSubsystem<ULoadingScreenManager>(); Loading && Loading->GetLoadingScreenDisplayStatus()) return;
	if (World->GetNetMode()==NM_Standalone)
	{
		if (PC->Survival->GetSaveSlot()!=TestSlot) return Finish(false,TEXT("Wrong solo slot"));
		if (Step==0)
		{
			if (bRender)
			{
				if (EnterThroughMenu(PC,bHost)) Next(TEXT("Escape, pause, Friends menu and travel button"));
				return;
			}
			FString Error;
			if (bHost)
			{
				FString URL;
				if (URylraCoopSession::ParseInvite(TEXT("10.0.0.1:7777?listen#123456789ABC"),URL) ||
					URylraCoopSession::ParseInvite(TEXT("10.0.0.1:70000#123456789ABC"),URL) ||
					!URylraCoopSession::ParseInvite(TEXT("100.64.1.2:7777#123456789ABC"),URL))
					return Finish(false,TEXT("Invite validation"));
				if (!Session->Host(PC,Error)) return Finish(false,Error);
			}
			else
			{
				const FString Invite = TestInvitation();
				if (Scenario.StartsWith(TEXT("Online")))
				{
					FString URL;
					if (!URylraCoopSession::ParseInvite(Invite,URL) || URL.Contains(Invite.Right(64)) ||
						URylraCoopSession::ParseInvite(TEXT("8.8.8.8:7777#123456789ABC"),URL) ||
						URylraCoopSession::ParseInvite(Invite+TEXT("?listen"),URL))
						return Finish(false,TEXT("Online invitation validation"));
				}
				if (!Session->Join(PC,Invite,Error)) return Finish(false,Error);
			}
			Next(TEXT("Solo saved, travel requested"));
		}
		if (Scenario==TEXT("OnlineFull") && Step==1 &&
			PC->GetNotices().ContainsByPredicate([](const auto& N) { return N.Text.Contains(TEXT("crew is full")); }))
			return Finish(CountPieces(World)==0,TEXT("Fifth player refused"));
		if ((Scenario==TEXT("Reject") || Scenario.StartsWith(TEXT("OnlineReject"))) && Step==1 && FPlatformTime::Seconds()-Since>2. &&
			PC->GetNotices().ContainsByPredicate([](const auto& N) { return N.Text.Contains(TEXT("Could not join")); }))
			return Finish(CountPieces(World)==0,TEXT("Incorrect invitation refused"));
		if (Scenario==TEXT("Duplicate") && Step==1 &&
			PC->GetNotices().ContainsByPredicate([](const auto& N) { return N.Text.Contains(TEXT("already in the camp")); }))
			return Finish(CountPieces(World)==0,TEXT("Duplicate pass refused with visible reason"));
		if (Step==99)
			Finish(CountPieces(World)==0 && PC->Survival->GetItemCount("Timber")==0 && PC->Survival->GetItemCount("Dressing")==1,TEXT("Solo restored independently"));
		return;
	}
	if (Step==99 || !Step) return;
	// A pending net driver changes GetNetMode before the old solo controller
	// is replaced. Only drive the UI on the real, replicated visitor.
	if (!bHost && (PC->HasAuthority() || !PC->Survival->GetSaveSlot().IsEmpty())) return;
	if (Scenario==TEXT("Reject")) return Finish(false,TEXT("Incorrect invitation admitted"));
	if (Scenario==TEXT("Duplicate")) return Finish(false,TEXT("Same pass admitted twice"));
	if (Scenario==TEXT("HostCrew") || Scenario.StartsWith(TEXT("Claim")))
	{
		CheckCrew(PC);
		return;
	}
	if (bRender && Step==1 && MenuStep<4)
	{
		const double Now = FPlatformTime::Seconds();
		if (MenuStep==2)
		{
			if (PC->GetWorldReadyAt()<0. || World->GetTimeSeconds()-PC->GetWorldReadyAt()<3.) return;
			Escape(PC);
			MenuTime = Now;
			++MenuStep;
			return;
		}
		auto* Menu = ActiveMenu(World);
		if (!Menu || Now-MenuTime<.75) return;
		if (UGameplayStatics::IsGamePaused(PC) || !Capture(PC,TEXT("camp")) || !PressButton(Menu,TEXT("Resume")))
			return Finish(false,TEXT("Shared world menu paused or failed to resume"));
		++MenuStep;
		UE_LOG(LogTemp,Display,TEXT("[coop-test] Shared world menu kept simulation running"));
		MenuTime = Now;
		return;
	}
	if (bRender && MenuStep==4 && FPlatformTime::Seconds()-MenuTime<.5) return;
	if (Scenario.StartsWith(TEXT("Online"))) return CheckOnline(PC);
	if (bHost && World->GetNetMode()==NM_ListenServer) CheckHost(PC);
	if (!bHost && World->GetNetMode()==NM_Client) CheckGuest(PC);
}

void URylraCoopTestController::CheckOnline(Player* PC)
{
	auto* World = PC->GetWorld();
	auto* Session = World->GetGameInstance()->GetSubsystem<URylraCoopSession>();
	const auto* Driver = World->GetNetDriver();
	if (Scenario.StartsWith(TEXT("OnlineReject")) || Scenario==TEXT("OnlineFull") ||
		!Session->IsOnlineGuest() || !Driver || !Driver->ServerConnection || !Driver->ServerConnection->IsEncryptionEnabled())
		return Finish(false,TEXT("Invalid online admission or unencrypted connection"));
	const auto* State = World->GetGameState<ARylraGameState>();
	auto* Bag = PC->Survival.Get();
	const auto* Box = FindPiece(World,Piece::Storage);
	const int32 Timber = Bag->GetItemCount("Timber");
	if (State->GetCrew().IsEmpty()) return;
	if (Step==1)
	{
		if (!Capture(PC,TEXT("arrival"))) return Finish(false,TEXT("Online capture failed"));
		Next(TEXT("DTLS connected and crew replicated without a local host pawn"));
	}
	if (Scenario.StartsWith(TEXT("OnlineCrew")))
	{
		if (Step==2 && State->GetCrew().Num()==4) Next(TEXT("All four remote survivors visible"));
		if (Step!=3 || !FPaths::FileExists(FPaths::ProjectSavedDir()/TEXT("OnlineCamps")/(TestSlot+TEXT(".leave")))) return;
	}
	else
	{
		if (State->GetCrew().Num()!=1) return;
		if (Scenario==TEXT("OnlineBuild") && Step==2)
		{
			if (!At(PC,-3170,-5040) || Timber!=60) return;
			if (CountPieces(World) || !PC->Construction->PlacePieceAtTransform(FTransform(FVector(-2700,-4800,0)),Piece::Foundation) ||
				!PC->Construction->PlacePieceAtTransform(FTransform(FVector(-3300,-4800,0)),Piece::Storage))
				return Finish(false,PC->Construction->GetStatusText());
			Next(TEXT("Remote player requested foundation and storage"));
			return;
		}
		if (!Box || PC->GetNearbyBuilding()!=Box || !FindPiece(World,Piece::Foundation)) return;
		const FGuid Id = Box->GetRecord().Id;
		const int32 Stock = Bag->GetStoredInventory(Id).FindRef("Timber");
		if (Scenario==TEXT("OnlineAddWall") && Step==2)
		{
			if (CountPieces(World)!=2 || Timber!=45 || Stock!=1) return;
			if (!PC->Construction->PlacePieceAtTransform(FTransform(FVector(-2700,-4650,30)),Piece::Wall))
				return Finish(false,PC->Construction->GetStatusText());
			Next(TEXT("Returning builder requested a wall on the original foundation"));
			return;
		}
		if (Scenario==TEXT("OnlineAddWall") || Scenario==TEXT("OnlineCollect") ||
			Scenario==TEXT("OnlineWallReturn") || Scenario==TEXT("OnlineWallPeer"))
		{
			if (CountPieces(World)!=3 || !FindPiece(World,Piece::Wall)) return;
			if (Scenario==TEXT("OnlineAddWall") && Step==3)
			{
				if (Timber!=39 || Stock!=1) return;
				if (!Bag->MoveStack(Id,"Timber",1,true)) return Finish(false,TEXT("Shared deposit refused"));
				Next(TEXT("Server charged six timber for the wall and the builder deposited one"));
				return;
			}
			if (Scenario==TEXT("OnlineCollect") && Step==2)
			{
				if (Timber!=1 || Stock!=2) return;
				if (!Bag->MoveStack(Id,"Timber",1,false)) return Finish(false,TEXT("Shared withdrawal refused"));
				Next(TEXT("The other player collected the deposit with the builder offline"));
				return;
			}
			const bool bBuilder = Scenario==TEXT("OnlineAddWall") || Scenario==TEXT("OnlineWallReturn");
			if (Timber!=(bBuilder ? 38 : 2) || Stock!=(Scenario==TEXT("OnlineAddWall") ? 2 : 1)) return;
			Next(TEXT("Verified foundation, wall, storage and personal timber"));
		}
		else if (CountPieces(World)!=2) return;
		else if (Scenario==TEXT("OnlineBuild"))
		{
			if (Step==3 && Timber==47)
			{
				// The client can use two single-item transfers, just like the storage menu.
				if (!Bag->MoveStack(Id,"Timber",1,true) || !Bag->MoveStack(Id,"Timber",1,true))
					return Finish(false,TEXT("Deposit refused"));
				Next(TEXT("Server charged construction and builder deposited two timber"));
				return;
			}
			if (Step!=4 || Stock!=2 || Timber!=45) return;
		}
		else if (Scenario==TEXT("OnlineVisit"))
		{
			if (Step==2 && Stock==2 && !Timber)
			{
				if (!Bag->MoveStack(Id,"Timber",1,false)) return Finish(false,TEXT("Withdrawal refused"));
				Next(TEXT("New visitor withdrew timber with the builder offline"));
				return;
			}
			if (Step!=3 || Stock!=1 || Timber!=1) return;
		}
		else if (Scenario==TEXT("OnlineReturn") || Scenario==TEXT("OnlineReturnPeer"))
		{
			if (Stock!=1 || Timber!=(Scenario==TEXT("OnlineReturn") ? 45 : 1)) return;
			Next(TEXT("Restored the shared base, crate and separate kit after process restart"));
		}
		else return Finish(false,TEXT("Unexpected online scenario"));
		if (!Capture(PC,TEXT("base"))) return Finish(false,TEXT("Base capture failed"));
	}
	FString Error;
	if (!Session->Leave(PC,Error)) return Finish(false,Error);
	Step=99;
}

void URylraCoopTestController::CheckCrew(Player* PC)
{
	auto* World = GetWorld();
	auto* Session = World->GetGameInstance()->GetSubsystem<URylraCoopSession>();
	auto* Bag = PC->Survival.Get();
	auto* Crate = FindPiece(World,Piece::Storage);
	if (PC->HasAuthority() && Step==1)
	{
		if (Crate || Bag->GetSaveSlot()!=TestSlot+TEXT("_Friends")) return Finish(false,TEXT("Expected fresh crew world"));
		const FVector Arrival = PC->GetPawn()->GetActorLocation();
		Move(PC,FVector(-3170,-5040,105),65);
		Bag->AddItem("Timber",6);
		Bag->AddItem("Scrap",3);
		Bag->AddItem("Components",1);
		if (!PC->Construction->PlacePieceAtTransform(FTransform(FVector(-3300,-4800,0)),Piece::Storage))
			return Finish(false,PC->Construction->GetStatusText());
		Crate = FindPiece(World,Piece::Storage);
		const auto Invites = Session->Invitations();
		if (!Crate || Invites.Num()!=1 || !Invites[0].StartsWith(TEXT("127.0.0.1:")) ||
			!Bag->MoveStack(Crate->GetRecord().Id,"Timber",1,true)) return Finish(false,TEXT("Crew setup failed"));
		// A stationary host must not prevent any guest from entering the map.
		Move(PC,Arrival,13);
		Next(TEXT("One timber in the shared crate, host occupies the start"));
		UE_LOG(LogTemp,Display,TEXT("[coop-test] INVITE %s"),*Invites[0]);
		return;
	}
	if (!Crate) return;
	const auto Id = Crate->GetRecord().Id;
	const auto Contents = Bag->GetStoredInventory(Id);
	if (PC->HasAuthority())
	{
		const FVector Spots[] = {FVector(-3460,-4940,105),FVector(-3480,-4690,105),FVector(-3160,-4650,105)};
		int32 Joining = 0, Held = 0;
		for (auto It=World->GetPlayerControllerIterator(); It; ++It)
		{
			auto* Friend = Cast<Player>(It->Get());
			if (!Friend || Friend==PC || !Friend->GetPawn() || !Friend->Survival->IsWorldReady()) continue;
			if (Joining>=UE_ARRAY_COUNT(Spots)) return Finish(false,TEXT("Crew count exceeded cap"));
			if (Step==2)
			{
				const double Separation = FVector::Dist2D(PC->GetPawn()->GetActorLocation(),Friend->GetPawn()->GetActorLocation());
				if (Separation<80. || Separation>800.) return Finish(false,FString::Printf(TEXT("Bad guest arrival %.1f cm from host"),Separation));
				Next(TEXT("Guest spawned clear of the stationary host at the intake"));
			}
			const FVector& Spot = Spots[Joining++];
			if (!At(Friend,Spot.X,Spot.Y)) Move(Friend,Spot,(Crate->GetActorLocation()-Spot).Rotation().Yaw);
			Held += Friend->Survival->GetItemCount("Timber");
		}
		if (Joining!=3 || Contents.FindRef("Dressing")!=3) return;
		if (Held!=1 || Contents.FindRef("Timber") || Bag->GetItemCount("Timber") || Bag->GetItemCount("Dressing")!=1)
			return Finish(false,TEXT("Stack was lost or duplicated"));
		Next(TEXT("Three withdrawals, one winner and three conserved deposits"));
		FString Error;
		if (!Session->Leave(PC,Error)) return Finish(false,Error);
		Step=99;
		return;
	}
	if (Step==1 && Scenario==TEXT("Claim0")) Next(TEXT("First visitor admitted"));
	if ((Step==1 || Step==2) && World->GetGameState<ARylraGameState>()->GetCrew().Num()==4 && PC->GetNearbyBuilding()==Crate)
	{
		if (!Bag->MoveStack(Id,"Timber",1,false) || !Bag->MoveStack(Id,"Dressing",1,true))
			return Finish(false,TEXT("Claim not submitted"));
		Next(TEXT("Four peers visible, contested withdrawal and personal deposit submitted"));
		// The host closes the camp with all three guests connected.
		Step=99;
	}
}

void URylraCoopTestController::CheckHost(Player* PC)
{
	auto* World = GetWorld();
	auto* Bag = PC->Survival.Get();
	if (Bag->GetSaveSlot()!=TestSlot+TEXT("_Friends")) return Finish(false,TEXT("Host slot is not isolated"));
	auto* Session = World->GetGameInstance()->GetSubsystem<URylraCoopSession>();
	const bool bCold = Scenario == TEXT("HostReload");
	Player* Guest = nullptr;
	for (auto It = World->GetPlayerControllerIterator(); It; ++It)
		if (auto* Peer = Cast<Player>(It->Get()); Peer && Peer!=PC && Peer->GetPawn() && Peer->Survival->IsWorldReady()) Guest=Peer;
	if (Step==1)
	{
		const auto Invites = Session->Invitations();
		if (Invites.Num()!=1 || !Invites[0].StartsWith(TEXT("127.0.0.1:"))) return Finish(false,TEXT("Loopback address missing"));
		if (bCold)
		{
			const auto* Crate = FindPiece(World,Piece::Storage);
			if (!CampIntact(World,PC) || Bag->GetStoredInventory(Crate->GetRecord().Id).FindRef("Timber")!=20 ||
				Bag->GetItemCount("Dressing")!=2 || Bag->GetItemCount("Timber")!=26) return Finish(false,TEXT("Cold restore lost host or world state"));
			Next(TEXT("Cold restore verified with no clients connected"));
		}
		else
		{
			if (CountPieces(World)!=0) return Finish(false,TEXT("Expected an unused world"));
			Move(PC,FVector(-3170,-5040,105),65);
			Bag->AddItem("Timber",60);
			Bag->AddItem("Scrap",15);
			Bag->AddItem("Stone",8);
			Bag->AddItem("Components",2);
			if (!PC->Construction->PlacePieceAtTransform(FTransform(FVector(-2700,-4800,0)),Piece::Foundation) ||
				!PC->Construction->PlacePieceAtTransform(FTransform(FVector(-3300,-4800,0)),Piece::Storage))
				return Finish(false,PC->Construction->GetStatusText());
			const auto* Crate = FindPiece(World,Piece::Storage);
			if (!Crate || !Bag->MoveStack(Crate->GetRecord().Id,"Timber",21,true) || !Bag->SaveWorld())
				return Finish(false,TEXT("Host deposit failed"));
			Next(TEXT("Host built and stocked the base"));
		}
		UE_LOG(LogTemp,Display,TEXT("[coop-test] INVITE %s"),*Invites[0]);
		return;
	}
	if (Step==2 && Guest)
	{
		if (bCold)
		{
			if (Guest->Survival->GetItemCount("Timber")!=9 || Guest->Survival->GetItemCount("Dressing")!=0)
				return Finish(false,TEXT("Incorrect returning kit"));
			Next(TEXT("Host recognized visitor after restart"));
		}
		else
		{
			if (Guest->Survival->GetItemCount("Timber") || Guest->Survival->GetItemCount("Dressing")!=1)
				return Finish(false,TEXT("New guest inherited the host inventory"));
			auto* Land = World->GetGameState<ARylraGameState>()->GetMeadow();
			if (!Land) return Finish(false,TEXT("Meadow missing"));
			Move(Guest,FVector(-9180,-3098,Land->Height(-9180,-3098)+110),0);
			Next(TEXT("Guest joined with separate starter kit"));
		}
		return;
	}
	if (bCold)
	{
		if (Step==3 && !Guest && World->GetNumPlayerControllers()==1)
		{
			FString Error;
			if (!Session->Leave(PC,Error)) return Finish(false,Error);
			Step=99;
		}
		return;
	}
	auto* Crate = FindPiece(World,Piece::Storage);
	if (!Crate) return Finish(false,TEXT("Crate disappeared"));
	const FGuid Id = Crate->GetRecord().Id;
	if (Step==3 && Guest && Guest->Survival->GetItemCount("Timber")==11)
	{
		auto* Pack = Guest->Survival.Get();
		// Additional materials are fixtures. Only the tree yield and ordinary inventory actions are under test.
		Pack->AddItem("Timber",18);
		Pack->AddItem("Stone",8);
		Pack->AddItem("Scrap",6);
		Pack->AddItem("Components",3);
		Pack->AddItem("Lock",1);
		Pack->AddItem("Ingot",2);
		Move(Guest,FVector(-3440,-4980,105),52);
		Next(TEXT("Server confirmed harvest and credited only the guest"));
	}
	if (Step==4 && Bag->GetStoredInventory(Id).FindRef("Dressing")==1)
	{
		if (!Bag->MoveStack(Id,"Dressing",1,false) || Bag->MoveStack(Id,"Dressing",1,false)) return Finish(false,TEXT("Non-conserving transfer"));
		Next(TEXT("Host received guest deposit exactly once"));
	}
	if (Step==5 && Guest && Crate->IsSecured() && Crate->IsReinforced() && PC->Field->GetSettlement().Sites.Num()==1 &&
		PC->Field->GetSettlement().Sites[0].Fuel>0.f)
	{
		if (Bag->MoveStack(Id,"Timber",1,false) || Bag->GetStoredInventory(Id).FindRef("Timber")!=20 || CountPieces(World)!=3)
			return Finish(false,TEXT("Lock or stale placement failed"));
		Move(Guest,FVector(-2330,-4800,105),180);
		Next(TEXT("Lit hearth, reinforcement, lock and stale request checks passed"));
	}
	if (Step==6 && Guest && CampIntact(World,PC))
	{
		if (Guest->Survival->GetItemCount("Timber")!=9 || Bag->GetItemCount("Timber")!=26)
			return Finish(false,TEXT("Placement costs were not charged to the builder"));
		Move(PC,FVector(-2560,-5160,105),60);
		Next(TEXT("Host sees guest doorway and open door"));
	}
	if (Step==7 && !Guest && World->GetNumPlayerControllers()==1)
	{
		if (!CampIntact(World,PC)) return Finish(false,TEXT("Camp changed on disconnect"));
		Next(TEXT("READY FOR REJOIN"));
	}
	if (Step==8 && Guest)
	{
		if (Guest->Survival->GetItemCount("Timber")!=9) return Finish(false,TEXT("Reconnect created a new kit"));
		Next(TEXT("Returning player rejoined live camp"));
	}
	if (Step==9 && !Guest && World->GetNumPlayerControllers()==1)
	{
		FString Error;
		if (!Session->Leave(PC,Error)) return Finish(false,Error);
		Step=99;
	}
}

void URylraCoopTestController::CheckGuest(Player* PC)
{
	auto* World = GetWorld();
	auto* Bag = PC->Survival.Get();
	auto* Field = PC->Field.Get();
	const bool bReturning = Scenario != TEXT("Build");
	auto* Crate = FindPiece(World,Piece::Storage);
	auto* Door = FindPiece(World,Piece::Door);
	if (!Crate) return;
	const auto Id = Crate->GetRecord().Id;
	const auto Stored = [&]() { return Bag->GetStoredInventory(Id).FindRef("Timber"); };
	if (World->GetGameState<ARylraGameState>()->GetCrew().Num()!=2) return;
	if (Step==1 && bReturning)
	{
		if (!CampIntact(World,PC) || !PC->ModularWeapon->IsRifleReady() || !At(PC,-2330,-4800)) return;
		if (Bag->GetItemCount("Timber")!=9 || Bag->GetItemCount("Stone")!=4 || Bag->GetItemCount("Scrap")!=1 ||
			Bag->GetItemCount("Dressing")!=0 || Bag->GetItemCount("Lock") || Bag->GetItemCount("Ingot"))
			return Finish(false,TEXT("Guest kit did not persist"));
		Next(TEXT("Restored guest kit, position, door, crate and hearth"));
	}
	if (Step==1 && !bReturning && At(PC,-9180,-3098))
	{
		if (CountPieces(World)!=2 || !PC->ModularWeapon->IsRifleReady()) return;
		if (!Bag->GetSaveSlot().IsEmpty() || Bag->SaveWorld() || Bag->LoadWorld()) return Finish(false,TEXT("Client may write world"));
		Field->TogglePage(0);
		if (!Field->IsOpen()) return Finish(false,TEXT("Cannot open guest inventory"));
		Field->Close();
		PC->Harvesting->SelectTool(EOutlandsHeldTool::Axe);
		Next(TEXT("Late join, Salt gear and guest field book ready"));
	}
	if ((Step==2 || Step==3) && !bReturning && At(PC,-9180,-3098) && Bag->GetItemCount("Timber")==0)
	{
		auto* Tree = FindObjectFast<AOutlandsResourceSite>(World->PersistentLevel,Stand);
		if (!Tree) return;
		FVector Eye;
		FRotator View;
		PC->GetPlayerViewPoint(Eye,View);
		const auto Target = FVector(-9020,-3098,PC->GetPawn()->GetActorLocation().Z+25);
		PC->SetControlRotation((Target-Eye).Rotation());
		// Re-aim after each turn, including during the wind-up. Framerate
		// and loading hitches can move the shoulder camera between samples.
		if (PC->Harvesting->GetTargetNode()!=Tree) { AimSamples = 0; return; }
		if (++AimSamples < 6 || World->GetTimeSeconds()<NextSwing) return;
		if (!PC->Harvesting->BeginSwing()) return;
		NextSwing = World->GetTimeSeconds()+2.5;
		if (Step==2) Next(TEXT("Guest swung hatchet at MAWI tree"));
		else UE_LOG(LogTemp,Display,TEXT("[coop-test] Re-aimed before another swing"));
	}
	if (Step==3 && At(PC,-3440,-4980) && Bag->GetItemCount("Timber")==29 && Stored()==21)
	{
		auto* Tree = FindObjectFast<AOutlandsResourceSite>(World->PersistentLevel,Stand);
		if (!Tree || Tree->GetHitsRemaining()!=3) return;
		PC->Construction->ToggleBuildMode();
		if (!PC->Construction->GetPreviewBuilding() || !PC->Construction->PlacePieceAtTransform(FTransform(FVector(-2700,-4650,30)),Piece::Wall))
			return Finish(false,PC->Construction->GetStatusText());
		PC->ServerBuild(Piece::Wall,FVector(-2700,-4650,30),0);
		PC->ServerBuild(Piece::Foundation,FVector(9000,9000,0),0);
		PC->Construction->ToggleBuildMode();
		Next(TEXT("Sent paid wall, duplicate cell and out-of-range request"));
	}
	if (Step==4 && CountPieces(World)==3 && Bag->GetItemCount("Timber")==23)
	{
		PC->Interact();
		if (!PC->IsStorageOpen() || !Bag->MoveStack(Id,"Timber",1,false) || !Bag->MoveStack(Id,"Dressing",1,true))
			return Finish(false,TEXT("Cannot use shared storage"));
		PC->CloseContextPanels();
		Next(TEXT("Guest took timber and deposited a dressing"));
	}
	if (Step==5 && Stored()==20 && Bag->GetItemCount("Timber")==24 && !Bag->GetItemCount("Dressing") &&
		Bag->GetStoredInventory(Id).FindRef("Dressing")==0)
	{
		if (!Field->ToggleLock(Crate) || !Field->RepairStructure(Crate,true) || !Field->QueueRecipe("Fire"))
			return Finish(false,TEXT("Failed to secure crate or queue fire"));
		PC->ServerTransfer(Id,"Timber",false);
		PC->ServerStructure(ERylraStructureAction::Dismantle,Crate);
		Next(TEXT("Guest secured crate, tried stale withdrawal and queued hearth"));
	}
	if (Step==6 && Crate->IsSecured() && Crate->IsReinforced() && Bag->GetItemCount("Fire")==1)
	{
		if (Bag->GetItemCount("Timber")!=21 || !Field->PlaceSite("Fire",FVector(-3670,-4980,0),0)) return Finish(false,TEXT("Guest device placement failed"));
		PC->SetControlRotation(FRotator(-15,180,0));
		Next(TEXT("Guest spent crafted hearth"));
	}
	if (Step==7 && At(PC,-3440,-4980) && Field->GetSettlement().Sites.Num()==1 &&
		Field->GetSettlement().Sites[0].Fuel==0.f && FPlatformTime::Seconds()-Since>.8)
	{
		if (!Field->UseSite()) return Finish(false,TEXT("Cannot use guest hearth"));
		UE_LOG(LogTemp,Display,TEXT("[coop-test] Guest fed the shared hearth"));
		Since = FPlatformTime::Seconds();
	}
	if (Step==7 && At(PC,-2330,-4800) && Field->GetSettlement().Sites.Num()==1)
	{
		if (!PC->Construction->PlacePieceAtTransform(FTransform(FRotator(0,90,0),FVector(-2550,-4800,30)),Piece::Doorway))
			return Finish(false,PC->Construction->GetStatusText());
		Next(TEXT("Guest attached frame"));
	}
	if (Step==8 && FindPiece(World,Piece::Doorway))
	{
		if (!PC->Construction->PlacePieceAtTransform(FTransform(FRotator(0,90,0),FVector(-2550,-4800,30)),Piece::Door))
			return Finish(false,PC->Construction->GetStatusText());
		Next(TEXT("Guest attached door"));
	}
	if (Step==9 && Door && Bag->GetItemCount("Timber")==9)
	{
		PC->Interact();
		PC->SetControlRotation(FRotator(-12,-165,0));
		Next(TEXT("Guest opened door"));
	}
	if ((Step==10 || (bReturning && Step==2)) && CampIntact(World,PC) && FPlatformTime::Seconds()-Since>(bRender ? 5.5 : 1.5))
	{
		if (!Capture(PC,TEXT("base"))) return Finish(false,TEXT("Cannot capture base"));
		if (World->LineTraceTestByChannel(FVector(-2660,-4800,150),FVector(-2450,-4800,150),ECC_Visibility))
			return Finish(false,TEXT("Open door still blocks passage"));
		FString Error;
		if (!World->GetGameInstance()->GetSubsystem<URylraCoopSession>()->Leave(PC,Error)) return Finish(false,Error);
		Step=99;
	}
}
#else
void URylraCoopTestController::OnTick(float DeltaSeconds) {}
#endif
