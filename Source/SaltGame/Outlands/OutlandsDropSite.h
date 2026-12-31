#pragma once

// Owned by WS6 (Living coast). A raider stash: the crate a downed raider leaves behind.
// Transient (never saved: SaveWorld only iterates loot and resource sites), picks itself
// up through AOutlandsSite::CanSelfInteract/SelfInteract and self-destroys after a while.

#include "Outlands/OutlandsSite.h"
#include "OutlandsDropSite.generated.h"

class UNiagaraSystem;
class USoundBase;
struct FStreamableHandle;

UCLASS(NotPlaceable)
class SALTGAME_API AOutlandsDropSite : public AOutlandsSite
{
	GENERATED_BODY()

public:
	AOutlandsDropSite();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual FString GetInteractLabel() const override;
	virtual bool CanSelfInteract() const override { return true; }
	virtual void SelfInteract(AOutlandsPlayerController* Player) override;

	/** Sets the payload; GoodIndex -1 for no contraband. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Stash")
	void ConfigurePayload(int32 InScrap, int32 InComponents, int32 InCredits, int32 InGoodIndex, int32 InGoodUnits, const FString& InGoodName);

	UFUNCTION(BlueprintPure, Category = "Outlands|Stash") int32 GetScrap() const { return Scrap; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Stash") int32 GetComponents() const { return Components; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Stash") int32 GetCredits() const { return Credits; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Stash") int32 GetGoodIndex() const { return GoodIndex; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Stash") int32 GetGoodUnits() const { return GoodUnits; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Stash") bool WasLooted() const { return bLooted; }

	/** Seconds an unclaimed stash stays on the beach. */
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Stash") float LifetimeSeconds = 120.0f;

	/** True once the pickup chime and burst finished their async preload (requested at BeginPlay; skipped, never sync-loaded, before then). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Stash") bool ArePickupCuesLoaded() const { return PickupSound != nullptr && PickupBurst != nullptr; }

private:
	void PlaceOnGround();
	void PreloadPickupCues();
	void HandlePickupCuesLoaded();
	UPROPERTY(Transient) TObjectPtr<USoundBase> PickupSound;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> PickupBurst;
	TSharedPtr<FStreamableHandle> PreloadHandle;
	int32 Scrap = 6;
	int32 Components = 0;
	int32 Credits = 15;
	int32 GoodIndex = INDEX_NONE;
	int32 GoodUnits = 0;
	FString GoodName;
	bool bLooted = false;
};
