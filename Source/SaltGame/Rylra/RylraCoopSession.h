#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "Engine/TimerHandle.h"
#include "HAL/CriticalSection.h"
#include "RylraCoopSession.generated.h"

class AOutlandsPlayerController;

/** Private LAN and authenticated hosted invitations. Survives level travel. */
UCLASS()
class SALTGAME_API URylraCoopSession final : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	bool Host(AOutlandsPlayerController* Player, FString& Error);
	bool Join(AOutlandsPlayerController* Player, const FString& Invite, FString& Error);
	bool Leave(AOutlandsPlayerController* Player, FString& Error, bool bQuit=false);
	void ReturnFromCamp(AOutlandsPlayerController* Player);
	TArray<FString> Invitations() const;
	FText LoadingHint() const;
	void PlayerReady(AOutlandsPlayerController* Player);
	static bool ParseInvite(const FString& Invite, FString& URL);
	static constexpr int32 MaxInvitationLength = 112;
	bool IsHosted() const { return bHosted; }
	bool IsOnlineGuest() const { return bOnlineGuest; }
	const FString& CampName() const { return HostedName; }
	bool PublishReady();
	bool GetServerKey(const FString& Token, TArray<uint8>& Key) const;
	bool GetClientKey(FString& Token, TArray<uint8>& Key) const;
private:
	bool ConfigureServer();
	void ClearClientKey(bool bStayOnline = false);
	bool bHosted = false;
	bool bOnlineGuest = false;
	bool bTriedLocalJoin = false;
	FString HostedName;
	TUniquePtr<FSystemWideCriticalSection> HostedLock;
	TMap<FString,TArray<uint8>> HostedKeys;
	FString ClientToken;
	TArray<uint8> ClientKey;
	void FinishLeaving(AOutlandsPlayerController* Player, bool bQuit);
	FTimerHandle CloseTimer;
	FTSTicker::FDelegateHandle HandshakeCheck;
	FString Notice;
	TWeakObjectPtr<AOutlandsPlayerController> DepartingPlayer;
	bool bConnecting = false;
	bool bHosting = false;
	FDelegateHandle NetworkFailure;
	FDelegateHandle TravelFailure;
};
