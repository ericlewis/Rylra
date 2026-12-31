#pragma once

#include "Components/ActorComponent.h"
#include "OutlandsWeaponComponent.generated.h"

class UOutlandsRifleInstance;
class USaltInventoryItemDefinition;
class USaltInventoryItemInstance;
class APawn;

/** Controller-owned bridge between persistent module ownership and Salt equipment. */
UCLASS(BlueprintType, meta=(BlueprintSpawnableComponent))
class SALTGAME_API UOutlandsWeaponComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UOutlandsWeaponComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	UFUNCTION(BlueprintCallable) bool CraftOrTogglePart(int32 Slot);
	UFUNCTION(BlueprintCallable) void ApplyConfiguration();
	/** Restore absolute ammo counts after loading. Delayed until the rifle and its configured capacity exist. */
	UFUNCTION(BlueprintCallable) void RestoreAmmo(int32 Loaded, int32 Spare);
	UFUNCTION(BlueprintPure) FString GetStatusText() const { return StatusText; }
	UFUNCTION(BlueprintPure) FString GetPartSummary(int32 Slot) const;
	UFUNCTION(BlueprintPure) bool IsRifleReady() const;
	UFUNCTION(BlueprintPure) UOutlandsRifleInstance* GetEquippedRifle() const;
	UFUNCTION(BlueprintPure) int32 GetMagazineCapacity() const;
	UFUNCTION(BlueprintPure) int32 GetLoadedAmmo() const;
	UFUNCTION(BlueprintPure) int32 GetSpareAmmo() const;
	UFUNCTION(BlueprintPure) bool HasAmmoState() const { return RifleItem != nullptr || bPendingAmmo; }
	UFUNCTION(BlueprintPure) USaltInventoryItemInstance* GetRifleItem() const { return RifleItem; }
	/** WS3 workbench pulse: world time, slot and direction of the last successful install/remove (-1 before any). */
	UFUNCTION(BlueprintPure) double GetLastPartChangedAt() const { return LastPartChangedAt; }
	UFUNCTION(BlueprintPure) int32 GetLastPartChangedIndex() const { return LastPartChangedIndex; }
	UFUNCTION(BlueprintPure) bool WasLastPartInstalled() const { return bLastPartInstalled; }
private:
	void PlayPartChangedSound(bool bInstalled) const;
	double LastPartChangedAt = -1.0;
	int32 LastPartChangedIndex = -1;
	bool bLastPartInstalled = false;
	void EnsureRifle();
	void ApplyPendingAmmo();
	void NormalizeAmmoToCapacity();
	UPROPERTY(EditDefaultsOnly, Category="Outlands") TSoftClassPtr<USaltInventoryItemDefinition> RifleDefinition;
	UPROPERTY(Transient) TObjectPtr<USaltInventoryItemInstance> RifleItem;
	UPROPERTY(Transient) TWeakObjectPtr<APawn> EquippedPawn;
	UPROPERTY(Transient) TWeakObjectPtr<UOutlandsRifleInstance> ConfiguredRifle;
	uint32 ConfigSignature = MAX_uint32;
	bool bPendingAmmo = false;
	int32 PendingLoadedAmmo = 0;
	int32 PendingSpareAmmo = 0;
	bool bObservedAmmo = false;
	int32 LastLoadedAmmo = 0;
	int32 LastSpareAmmo = 0;
	FString StatusText = TEXT("Waiting for rifle loadout...");
};
