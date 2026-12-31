#include "Rylra/RylraCoopSession.h"

#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/NetConnection.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "GameMapsSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "SocketSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraCoopSession)

namespace
{
	const FName MeadowMap(TEXT("/Game/Rylra/Maps/L_MeadowReach"));

	bool ValidCampName(const FString& Value)
	{
		if (Value.IsEmpty() || Value.Len()>32) return false;
		for (TCHAR C : Value)
			if (!(C>='a' && C<='z') && !(C>='0' && C<='9') && C!='-') return false;
		return true;
	}

	FString CampFile(const FString& Name, const TCHAR* Extension)
	{
		return FPaths::ProjectSavedDir()/TEXT("OnlineCamps")/(Name+Extension);
	}

	bool ValidAddress(const FString& Address, bool bOnline)
	{
		TArray<FString> Octets;
		if (Address.ParseIntoArray(Octets,TEXT("."),false) != 4) return false;
		for (const FString& Octet : Octets)
		{
			if (Octet.IsEmpty() || Octet.Len() > 3 || (Octet.Len()>1 && Octet[0]=='0')) return false;
			for (TCHAR C : Octet) if (C < '0' || C > '9') return false;
			if (FCString::Atoi(*Octet)>255) return false;
		}
		const int32 A = FCString::Atoi(*Octets[0]), B = FCString::Atoi(*Octets[1]);
		if (bOnline) return A>0 && A<224 && !(A==169 && B==254);
		return A==10 || A==127 || (A==192 && B==168) || (A==172 && B>=16 && B<=31) ||
			(A==100 && B>=64 && B<=127) || (A==169 && B==254);
	}

	bool IsHex(const FString& Value, int32 Length)
	{
		if (Value.Len()!=Length) return false;
		for (TCHAR C : Value) if (!FChar::IsHexDigit(C)) return false;
		return true;
	}

	bool ReadAccess(const FString& Value, FString& Token, TArray<uint8>& Key)
	{
		FString Hex;
		if (!Value.Split(TEXT("."),&Token,&Hex) || !IsHex(Token,16) || !IsHex(Hex,64)) return false;
		Token.ToUpperInline();
		Key.SetNumUninitialized(32);
		return HexToBytes(Hex,Key.GetData())==32;
	}

	bool DecodeInvitation(const FString& Invite, FString& URL, FString& Token, TArray<uint8>& Key)
	{
		// Build the travel URL from validated fields only. The DTLS key never travels in a URL.
		URL.Reset();
		if (Invite.Len()>URylraCoopSession::MaxInvitationLength) return false;
		FString Endpoint, Code, Address, Port;
		if (!Invite.TrimStartAndEnd().Split(TEXT("#"),&Endpoint,&Code)) return false;
		const bool bOnline = Endpoint.RemoveFromStart(TEXT("RY1-"),ESearchCase::IgnoreCase);
		if (!Endpoint.Split(TEXT(":"),&Address,&Port) || !ValidAddress(Address,bOnline) ||
			Port.IsEmpty() || Port.Len()>5) return false;
		for (TCHAR C : Port) if (C<'0' || C>'9') return false;
		const int32 Number = FCString::Atoi(*Port);
		if (Number<=0 || Number>65535) return false;
		if (bOnline)
		{
			if (!ReadAccess(Code,Token,Key)) return false;
			URL = FString::Printf(TEXT("%s:%d?RylraOnline=1?EncryptionToken=%s"),*Address,Number,*Token);
		}
		else
		{
			if (!IsHex(Code,12)) return false;
			URL = FString::Printf(TEXT("%s:%d?RylraInvite=%s"),*Address,Number,*Code);
		}
		return true;
	}

	bool SupportsHostedTraffic()
	{
#if UE_WITH_DTLS
		FString Handler;
		GConfig->GetString(TEXT("PacketHandlerComponents"),TEXT("EncryptionComponent"),Handler,GEngineIni);
		auto* Allow = IConsoleManager::Get().FindConsoleVariable(TEXT("net.AllowEncryption"));
		auto* PSK = IConsoleManager::Get().FindConsoleVariable(TEXT("DTLS.PreSharedKeys"));
		return Handler==TEXT("DTLSHandlerComponent") && Allow && Allow->GetInt()>0 && PSK && PSK->GetInt()!=0;
#else
		return false;
#endif
	}

	bool LeaveSolo(AOutlandsPlayerController* Player, FString& Error)
	{
		if (!IsValid(Player) || Player->GetNetMode()!=NM_Standalone || !Player->Survival->SaveWorld())
		{
			Error = TEXT("Your solo world could not be saved. Resume play and try again.");
			return false;
		}
		return true;
	}
}

void URylraCoopSession::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bHosted = FParse::Value(FCommandLine::Get(),TEXT("-RylraHosted="),HostedName);
	if (bHosted && !ConfigureServer())
	{
		UE_LOG(LogTemp,Error,TEXT("[Rylra online] Start refused. Check camp name, exclusive ownership, access file and DTLS settings."));
		FPlatformMisc::RequestExitWithStatus(false,1,TEXT("Rylra hosted camp initialization failed"));
		return;
	}
	NetworkFailure = GEngine->OnNetworkFailure().AddWeakLambda(this,
		[this](UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Failure, const FString& Detail)
	{
		if ((World && World->GetGameInstance()!=GetGameInstance()) || !Driver ||
			(Driver->NetDriverName!=NAME_GameNetDriver && Driver->NetDriverName!=NAME_PendingNetDriver)) return;
		if (bHosted || Driver->GetNetMode()==NM_ListenServer || Driver->GetNetMode()==NM_DedicatedServer) return;
		if (bConnecting || Failure==ENetworkFailure::PendingConnectionFailure)
		{
			if (Failure == ENetworkFailure::OutdatedClient || Failure == ENetworkFailure::OutdatedServer)
				Notice = TEXT("Join failed. Everyone needs the same Rylra build.");
			else if (Detail.Contains(TEXT("invitation has expired"))) Notice = TEXT("Could not join. Ask the host for a fresh invitation.");
			else if (Detail.Contains(TEXT("crew is full"))) Notice = TEXT("The crew is full.");
			else if (Detail.Contains(TEXT("already joined"))) Notice = TEXT("This visitor is already in the camp.");
			else if (Detail.Contains(TEXT("visitor pass"))) Notice = TEXT("Could not read or save your visitor pass.");
			else if (bOnlineGuest) Notice = TEXT("Could not join. Check your online invitation and that the camp is running.");
			else Notice = TEXT("Could not join. Check the network and ask for the current invitation.");
		}
		else if (Notice.IsEmpty() && Driver->GetNetMode() == NM_Client)
			Notice = TEXT("Disconnected from camp. Rejoin when the host is online.");
		bConnecting = false;
		ClearClientKey();
	});
	TravelFailure = GEngine->OnTravelFailure().AddWeakLambda(this,
		[this](UWorld* World, ETravelFailure::Type Failure, const FString& Detail)
	{
		if ((World && World->GetGameInstance()!=GetGameInstance()) || (!bConnecting && !bHosting)) return;
		Notice = TEXT("Could not open the shared camp. Check the game build and network.");
		bConnecting = bHosting = false;
		ClearClientKey();
	});
}

void URylraCoopSession::Deinitialize()
{
	ClearClientKey();
	HostedKeys.Reset();
	if (HostedLock && HostedLock->IsValid())
		IFileManager::Get().Delete(*CampFile(HostedName,TEXT(".ready")));
	HostedLock.Reset();
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailure);
		GEngine->OnTravelFailure().Remove(TravelFailure);
	}
	Super::Deinitialize();
}

bool URylraCoopSession::ConfigureServer()
{
	if (!ValidCampName(HostedName) || !SupportsHostedTraffic()) return false;
	HostedLock = MakeUnique<FSystemWideCriticalSection>(TEXT("RylraCamp-")+HostedName);
	if (!HostedLock->IsValid()) return false;
	IFileManager::Get().Delete(*CampFile(HostedName,TEXT(".ready")));
	const FString Path = CampFile(HostedName,TEXT(".access"));
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines,*Path) || Lines.IsEmpty() || Lines.Num()>32) return false;
	TMap<FString,TArray<uint8>> Keys;
	for (const auto& Line : Lines)
	{
		FString Token;
		TArray<uint8> Key;
		if (!ReadAccess(Line,Token,Key) || Keys.Contains(Token)) return false;
		Keys.Add(Token,MoveTemp(Key));
	}
	auto* Allow = IConsoleManager::Get().FindConsoleVariable(TEXT("net.AllowEncryption"));
	Allow->Set(2,ECVF_SetByCode);
	if (Allow->GetInt()!=2) return false;
	// A packaged Game target ignores a command-line map override in Shipping.
	// Open the default map with an unattended listener only in this process.
	if (!IsRunningDedicatedServer()) GetMutableDefault<UGameMapsSettings>()->LocalMapOptions = TEXT("?listen");
	HostedKeys = MoveTemp(Keys);
	return true;
}

bool URylraCoopSession::PublishReady()
{
	auto* Driver = GetWorld()->GetNetDriver();
	if (HostedKeys.IsEmpty() || !Driver || !Driver->IsEncryptionRequired() || !Driver->GetLocalAddr()) return false;
	const FString Ready = FString::Printf(TEXT("%u:%d"), FPlatformProcess::GetCurrentProcessId(), Driver->GetLocalAddr()->GetPort());
	return FFileHelper::SaveStringToFile(Ready,*CampFile(HostedName,TEXT(".ready")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool URylraCoopSession::GetServerKey(const FString& Token, TArray<uint8>& Key) const
{
	if (!bHosted || !IsHex(Token,16)) return false;
	const auto* Found = HostedKeys.Find(Token);
	if (!Found) return false;
	Key = *Found;
	return true;
}

bool URylraCoopSession::GetClientKey(FString& Token, TArray<uint8>& Key) const
{
	if (!bOnlineGuest || !bConnecting || ClientKey.Num()!=32) return false;
	Token = ClientToken;
	Key = ClientKey;
	return true;
}

void URylraCoopSession::ClearClientKey(bool bStayOnline)
{
	FTSTicker::GetCoreTicker().RemoveTicker(HandshakeCheck);
	HandshakeCheck.Reset();
	bOnlineGuest = bStayOnline;
	ClientToken.Reset();
	if (!ClientKey.IsEmpty()) FMemory::Memzero(ClientKey.GetData(),ClientKey.Num());
	ClientKey.Empty();
}

bool URylraCoopSession::ParseInvite(const FString& Invite, FString& URL)
{
	FString Token;
	TArray<uint8> Key;
	return DecodeInvitation(Invite,URL,Token,Key);
}

TArray<FString> URylraCoopSession::Invitations() const
{
	TArray<FString> Result;
	const UWorld* World = GetWorld();
	const auto* Mode = World ? World->GetAuthGameMode<AOutlandsGameMode>() : nullptr;
	auto* Driver = World ? World->GetNetDriver() : nullptr;
	if (!Mode || Mode->GetInviteCode().IsEmpty() || !Driver || World->GetNetMode()!=NM_ListenServer || !Driver->GetLocalAddr()) return Result;
	const auto Bound = Driver->GetLocalAddr();
	const auto Append = [&](const FString& Address)
	{
		if (ValidAddress(Address,false))
			Result.AddUnique(FString::Printf(TEXT("%s:%d#%s"),*Address,Bound->GetPort(),*Mode->GetInviteCode()));
	};
	const FString ListenIP = Bound->ToString(false);
	if (ValidAddress(ListenIP,false)) Append(ListenIP);
	else if (auto* Sockets = ISocketSubsystem::Get())
	{
		TArray<TSharedPtr<FInternetAddr>> Addresses;
		Sockets->GetLocalAdapterAddresses(Addresses);
		for (const auto& IP : Addresses)
			if (IP.IsValid() && !IP->ToString(false).StartsWith(TEXT("127."))) Append(IP->ToString(false));
	}
	return Result;
}

bool URylraCoopSession::Host(AOutlandsPlayerController* Player, FString& Error)
{
	if (!LeaveSolo(Player,Error)) return false;
	DepartingPlayer = Player;
	bHosting = true;
	UGameplayStatics::OpenLevel(Player,MeadowMap,true,TEXT("listen"));
	return true;
}

bool URylraCoopSession::Join(AOutlandsPlayerController* Player, const FString& Invite, FString& Error)
{
	FString URL, Token;
	TArray<uint8> Key;
	if (!DecodeInvitation(Invite,URL,Token,Key))
	{
		Error = TEXT("Paste a complete online or private LAN invitation.");
		return false;
	}
	if (!Key.IsEmpty() && !SupportsHostedTraffic())
	{
		Error = TEXT("Secure connections are unavailable in this build.");
		return false;
	}
	if (!LeaveSolo(Player,Error)) return false;
	ClearClientKey();
	ClientKey = MoveTemp(Key);
	ClientToken = MoveTemp(Token);
	bOnlineGuest = !ClientKey.IsEmpty();
	DepartingPlayer = Player;
	bConnecting = true;
	Player->ClientTravel(URL,TRAVEL_Absolute);
	if (bOnlineGuest)
	{
		// Network deadlines use real time, independent of the game's clock.
		// Stop checking as soon as the server welcomes us, before loading the map.
		const double Deadline = FPlatformTime::Seconds()+12.;
		HandshakeCheck = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,[this,Deadline](float)
		{
			if (!bConnecting || !bOnlineGuest) return false;
			auto* Context = GetGameInstance()->GetWorldContext();
			UPendingNetGame* Pending = Context ? Context->PendingNetGame.Get() : nullptr;
			if (Pending && (Pending->bSuccessfullyConnected || !Pending->ConnectionError.IsEmpty())) return false;
			if (FPlatformTime::Seconds()<Deadline) return true;
			if (Pending && ClientToken==Pending->URL.GetOption(TEXT("EncryptionToken="),TEXT("")))
				Pending->ConnectionError = TEXT("Secure camp handshake timed out.");
			return false;
		}), .1f);
	}
	return true;
}

bool URylraCoopSession::Leave(AOutlandsPlayerController* Player, FString& Error, bool bQuit)
{
	if (!Player || Player->GetNetMode()==NM_Standalone) return false;
	if (Player->HasAuthority() && !Player->Survival->HasSaveError() && !Player->Survival->SaveWorld())
	{
		Error = TEXT("Camp save failed. Please check disk space and try again.");
		return false;
	}
	bConnecting = bHosting = false;
	ClearClientKey();
	if (auto* Mode = Player->GetWorld()->GetAuthGameMode<AOutlandsGameMode>())
	{
		Mode->StopInvitations();
		auto* World = Player->GetWorld();
		if (World->GetNumPlayerControllers() > 1)
		{
			// Let each guest travel back to solo before tearing down the net
			// driver. Bound the wait for a peer whose connection has gone away.
			if (World->GetTimerManager().IsTimerActive(CloseTimer)) return true;
			for (auto It = World->GetPlayerControllerIterator(); It; ++It)
				if (auto* Peer = Cast<AOutlandsPlayerController>(It->Get()); Peer && Peer!=Player)
				{
					// Dispatch the reliable return before the next actor-replication
					// pass can recycle the other departing players' channels.
					Peer->ClientCampClosed();
					if (auto* Connection = Peer->GetNetConnection()) Connection->FlushNet();
				}
			Player->ShowToast(TEXT("Camp saved. Returning the crew to solo play."));
			const double Until = FPlatformTime::Seconds() + 4.;
			World->GetTimerManager().SetTimer(CloseTimer,FTimerDelegate::CreateWeakLambda(Player,[this,Player,Until,bQuit]()
			{
				auto* Current = Player->GetWorld();
				if (Current->GetNumPlayerControllers()>1 && FPlatformTime::Seconds()<Until) return;
				FinishLeaving(Player,bQuit);
				// Clearing an executing timer can destroy this lambda and its captures.
				// Travel is deferred until the next frame. Clear the timer last.
				Current->GetTimerManager().ClearTimer(CloseTimer);
			}), .1f, true);
			return true;
		}
	}
	FinishLeaving(Player,bQuit);
	return true;
}

void URylraCoopSession::FinishLeaving(AOutlandsPlayerController* Player, bool bQuit)
{
	if (bQuit) UKismetSystemLibrary::QuitGame(Player,Player,EQuitPreference::Quit,false);
	else UGameplayStatics::OpenLevel(Player,MeadowMap,true);
}

void AOutlandsPlayerController::ClientCampClosed_Implementation()
{
	GetGameInstance()->GetSubsystem<URylraCoopSession>()->ReturnFromCamp(this);
}

void URylraCoopSession::ReturnFromCamp(AOutlandsPlayerController* Player)
{
	if (Player->HasAuthority()) return;
	Notice = bOnlineGuest ? TEXT("Could not verify the secure connection. Returned to solo.") :
		TEXT("The host saved and closed camp. You are back in your solo world.");
	bConnecting = false;
	ClearClientKey();
	FinishLeaving(Player,false);
}

FText URylraCoopSession::LoadingHint() const
{
	if (bHosting)
		return NSLOCTEXT("Rylra", "OpeningCamp", "Press Escape to copy a fresh invitation for your crew.");
	if (bConnecting && bOnlineGuest)
		return NSLOCTEXT("Rylra", "JoiningOnline", "Connecting to your online camp. The server keeps your world and kit.");
	if (bConnecting)
		return NSLOCTEXT("Rylra", "JoiningCamp", "Your host saves the camp and your kit between visits.");
	return NSLOCTEXT("Rylra", "OpeningSolo", "Press Escape to play with friends. Your solo save stays separate.");
}

void URylraCoopSession::PlayerReady(AOutlandsPlayerController* Player)
{
	// Joining can start before the departing pawn's first PlayerTick. It must
	// never consume the result intended for the newly loaded world.
	if (Player==DepartingPlayer.Get()) return;
	DepartingPlayer.Reset();
	if (!bHosted) ClearClientKey(bOnlineGuest && !Player->HasAuthority());
	if (bConnecting && Player->HasAuthority() && Notice.IsEmpty())
		Notice = TEXT("Could not join. Check the network and request a new invitation.");
	if (bHosting && Player->GetNetMode()==NM_ListenServer)
		Player->ShowToast(TEXT("Camp open. Press Escape to copy an invitation."));
	if (!Notice.IsEmpty())
	{
		UE_LOG(LogTemp,Display,TEXT("[Rylra coop] %s"),*Notice);
		Player->ShowNotice(Notice,EOutlandsNoticeKind::Warning,12.f);
		Notice.Reset();
	}
	bHosting = bConnecting = false;
	if (!bTriedLocalJoin && !bHosted && Player->GetNetMode()==NM_Standalone)
	{
		bTriedLocalJoin = true;
		FString Name;
		if (FParse::Value(FCommandLine::Get(),TEXT("-RylraLocalCamp="),Name) && ValidCampName(Name))
		{
			// The local launcher passes a name only. Restrict this shortcut to
			// loopback, then use exactly the same authenticated path as any guest.
			FString Ready, Process, Port;
			TArray<FString> Keys;
			FString Error = TEXT("Your local camp is unavailable. Start its server first.");
			if (FFileHelper::LoadFileToString(Ready,*CampFile(Name,TEXT(".ready"))) && Ready.Split(TEXT(":"),&Process,&Port) &&
				Port.IsNumeric() && FFileHelper::LoadFileToStringArray(Keys,*CampFile(Name,TEXT(".access"))) &&
				!Keys.IsEmpty() && Join(Player,TEXT("RY1-127.0.0.1:")+Port+TEXT("#")+Keys[0],Error)) return;
			Player->ShowNotice(Error,EOutlandsNoticeKind::Warning,12.f);
		}
	}
}
