#pragma once

#include "Components/ActorComponent.h"
#include "Outlands/OutlandsSurvivalTypes.h"
#include "Outlands/OutlandsSaveGame.h"
#include "OutlandsSurvivalComponent.generated.h"

class UOutlandsSaveGame;
class URylraFieldComponent;

USTRUCT()
struct FRylraStack
{
	GENERATED_BODY()
	UPROPERTY() FName Item;
	UPROPERTY() int32 Count = 0;
};

USTRUCT()
struct FRylraKitView
{
	GENERATED_BODY()
	UPROPERTY() TArray<FRylraStack> Pack;
	UPROPERTY() FGuid Crate;
	UPROPERTY() TArray<FRylraStack> Stored;
	UPROPERTY() TArray<int32> Cargo;
};

/** A pack for each player. In hosted mode the game mode owns the shared snapshot. */
UCLASS(BlueprintType, meta=(BlueprintSpawnableComponent))
class SALTGAME_API UOutlandsSurvivalComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UOutlandsSurvivalComponent();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	void JoinHost(UOutlandsSurvivalComponent* Host, URylraFieldComponent* Camp);
	bool CanSpawnInCamp() const { return !bGuest || MemberId.IsValid(); }
	void SaveBeforeUnpossess();
	bool HasSaveError() const { return bSaveError; }
	bool IsGuest() const { return bGuest; }
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintPure) int32 GetItemCount(FName Item) const;
	UFUNCTION(BlueprintCallable) void AddItem(FName Item, int32 Count);
	UFUNCTION(BlueprintCallable) bool TrySpendItems(const TMap<FName, int32>& Cost);
	UFUNCTION(BlueprintPure) bool CanAfford(const TMap<FName, int32>& Cost) const;
	UFUNCTION(BlueprintPure) TMap<FName, int32> GetInventory() const { return Inventory; }
	UFUNCTION(BlueprintPure) TMap<FName, int32> GetStoredInventory(FGuid BuildingId) const;
	UFUNCTION(BlueprintPure) int32 GetStoredCargoCount(FGuid BuildingId) const;
	UFUNCTION(BlueprintPure) bool IsStorageEmpty(FGuid BuildingId) const;
	UFUNCTION(BlueprintCallable) void TransferStorage(FGuid BuildingId, bool bDeposit);
	UFUNCTION(BlueprintCallable) bool MoveStack(FGuid BuildingId, FName Item, int32 Count, bool bDeposit);
	bool LoseSupplies(FGuid BuildingId);
	void ForgetStorage(FGuid BuildingId);
	/** Transfer ownership of stored contents to a physical drop on collapse. */
	void SpillStorage(FGuid BuildingId, FRylraSite& Drop);
	UFUNCTION(BlueprintPure) FOutlandsWeaponConfig GetWeaponConfig() const { return WeaponConfig; }
	UFUNCTION(BlueprintCallable) void SetWeaponConfig(const FOutlandsWeaponConfig& Config);
	UFUNCTION(BlueprintCallable) bool SaveWorld();
	UFUNCTION(BlueprintCallable) bool LoadWorld();
	UFUNCTION(BlueprintPure) bool IsWorldReady() const { return bWorldReady; }
	UFUNCTION(BlueprintCallable) void MarkDirty();
	/** Tests supply a separate slot before initialization through the launch URL OutlandsSaveSlot. */
	UFUNCTION(BlueprintPure) FString GetSaveSlot() const { return SaveSlot; }
private:
	void OpenWorld();
	bool ApplyLoadedWorld();
	void UpdateKit();
	void RememberGuest();
	void RestoreGuest();
	UFUNCTION() void OnRep_Kit();
	UFUNCTION(Client, Reliable) void ClientOpenPass(FGuid SettlementId);
	UFUNCTION(Server, Reliable) void ServerIdentify(FGuid Member);
	TArray<FOutlandsStorageRecord>& Crates();
	const TArray<FOutlandsStorageRecord>& Crates() const;
	UPROPERTY(Transient) TObjectPtr<URylraCoopSave> Settlement;
	TWeakObjectPtr<UOutlandsSurvivalComponent> HostBag;
	FGuid MemberId;
	bool bGuest = false;
	bool bOpened = false;
	bool bRequestedPass = false;
	bool bSaveError = false;
	UPROPERTY(ReplicatedUsing=OnRep_Kit) FRylraKitView Kit;

	void SaveBeforeTearDown(UWorld* World);
	FDelegateHandle TearDownHandle;
	UPROPERTY() TMap<FName, int32> Inventory;
	UPROPERTY() TArray<FOutlandsStorageRecord> Storage;
	UPROPERTY(Replicated) FOutlandsWeaponConfig WeaponConfig;
	UPROPERTY() TObjectPtr<UOutlandsSaveGame> PendingSave;
	FString SaveSlot;
	UPROPERTY(Replicated) bool bWorldReady = false;
	bool bDirty = false;
	float AutosaveElapsed = 0.0f;
};
