#pragma once

#include "GameModes/SaltGameState.h"
#include "Outlands/OutlandsGameMode.h"
#include "Player/SaltPlayerState.h"
#include "Rylra/RylraFieldState.h"
#include "RylraGameState.generated.h"

/** A visitor can finish identification without appearing to the other players. */
UCLASS()
class ARylraPlayerState final : public ASaltPlayerState
{
	GENERATED_BODY()

public:
	virtual bool IsNetRelevantFor(const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation) const override;
	// Engine join/leave messages reference the player state even before a
	// visitor is admitted. Camp notifications follow successful admission.
	virtual bool ShouldBroadCastWelcomeMessage(bool bExiting) override { return false; }
};

USTRUCT()
struct FRylraCrewMember
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<APlayerState> Member;
	UPROPERTY() FVector_NetQuantize Location = FVector::ZeroVector;
	UPROPERTY() uint8 Tool = 0;
	UPROPERTY() uint8 Swing = 0;
};

USTRUCT()
struct FRylraResourceView
{
	GENERATED_BODY()
	UPROPERTY() FName Node;
	UPROPERTY() int32 Units = 0;
};

/** Public information for clients. Construction uses replicated building actors.
 * Personal inventory and nearby crate contents travel on the owning controller. */
UCLASS()
class SALTGAME_API ARylraGameState final : public ASaltGameState
{
	GENERATED_BODY()
public:
	ARylraGameState(const FObjectInitializer& Initializer = FObjectInitializer::Get());
	virtual void BeginPlay() override;
	UFUNCTION(NetMulticast, Unreliable) void MulticastBlast(FVector_NetQuantize10 Origin);
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	ARylraMeadow* GetMeadow() const { return Meadow; }
	const TArray<FRylraCrewMember>& GetCrew() const { return Crew; }
	float GetTimeOfDayHours() const { return Economy.TimeOfDayHours; }
	int32 GetDayNumber() const { return Economy.DayNumber; }
	int32 GetCredits() const { return Economy.Credits; }
	int32 GetMarketRevision() const { return Economy.MarketRevision; }
	int32 GetEventDealerIndex() const { return Economy.EventDealerIndex; }
	bool IsEventShortage() const { return Economy.bEventShortage; }
	float GetSecondsToMarketChange() const { return Economy.RemainingMarketSeconds; }
	float GetExtractionProgress() const { return Extraction; }
	int32 GetCargoCount() const;
	int32 GetMaxCargoUnits() const { return MaxCargo; }
	const TArray<FOutlandsGoodState>& GetGoods() const { return Goods; }
	int32 GetBuyPrice(int32 Index, const AOutlandsTraderSite* Trader) const;
	int32 GetSellPrice(int32 Index, const AOutlandsTraderSite* Trader) const;
	int32 GetDealerStock(int32 Index, const AOutlandsTraderSite* Trader) const;
	FString GetMarketHeadline(const AOutlandsTraderSite* Trader) const;
	UPROPERTY(Replicated) float MarketRefreshSeconds = 75.f;

private:
	void Publish(AOutlandsGameMode& Mode);
	UFUNCTION() void OnRep_Camp();
	UFUNCTION() void OnRep_Terrain();
	UFUNCTION() void OnRep_Economy();
	UPROPERTY(Transient) TObjectPtr<ARylraMeadow> Meadow;
	UPROPERTY(ReplicatedUsing=OnRep_Economy) FOutlandsEconomyRecord Economy;
	UPROPERTY(Replicated) TArray<FOutlandsGoodState> Goods;
	UPROPERTY(Replicated) TArray<FRylraCrewMember> Crew;
	UPROPERTY(Replicated) int32 MaxCargo = 12;
	UPROPERTY(Replicated) float Extraction = -1.f;
	UPROPERTY(ReplicatedUsing=OnRep_Camp) TArray<FRylraSite> Sites;
	UPROPERTY(ReplicatedUsing=OnRep_Camp) bool bRelay = false;
	UPROPERTY(ReplicatedUsing=OnRep_Terrain) TArray<FRylraResourceView> Resources;
	UPROPERTY(ReplicatedUsing=OnRep_Terrain) TArray<FOutlandsCacheRecord> Caches;
	UPROPERTY(ReplicatedUsing=OnRep_Terrain) TArray<FName> Broken;
	bool bCampPending = false;
	bool bTerrainPending = false;
	bool bTerrainReady = false;
	float RefreshIn = 0.f;
};
