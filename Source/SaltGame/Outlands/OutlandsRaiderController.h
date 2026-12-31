#pragma once

// Owned by WS6 (Living coast). A coastal raider: a ShooterCore bot pawn driven by
// native steering (waypoints, whisker traces, pursue band, bursts through the ASC
// input tags). No behaviour tree, no navmesh. Spawned only by UOutlandsRaiderDirector.

#include "Player/SaltPlayerBotController.h"
#include "Templates/SubclassOf.h"
#include "OutlandsRaiderController.generated.h"

class USaltAbilitySystemComponent;
class USaltInventoryItemDefinition;
class USaltInventoryItemInstance;
class USaltInventoryManagerComponent;
class USaltQuickBarComponent;

UCLASS(NotBlueprintable)
class SALTGAME_API AOutlandsRaiderController : public ASaltPlayerBotController
{
	GENERATED_BODY()

public:
	AOutlandsRaiderController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void Tick(float DeltaTime) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Patrol loop; the raider starts at the waypoint nearest its spawn. */
	void SetWaypoints(const TArray<FVector>& InWaypoints);
	/** Adds the weapon to this controller's inventory and quick bar; true once the pawn has it equipped. Safe to call repeatedly. */
	bool EnsureArmed(TSubclassOf<USaltInventoryItemDefinition> Definition);
	/** Stops steering and firing; the Salt death flow owns the pawn from here. */
	void SetDead();

	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") bool IsArmed() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") FString GetWeaponName() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") int32 GetMagazineAmmo() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") bool IsPursuing() const { return Target.IsValid(); }
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") bool CanSeeTarget() const { return Target.IsValid() && bTargetVisible; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") bool IsFiring() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") int32 GetTriggerPulls() const { return TriggerPulls; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") bool IsDead() const { return bDead; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") FVector GetSpawnLocation() const { return SpawnLocation; }
	/** Straight-line distance from the spawn point (patrol/pursuit progress for the harness). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") float GetDistanceFromSpawn() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") int32 GetWaypointIndex() const { return WaypointIndex; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") int32 GetWaypointCount() const { return Waypoints.Num(); }
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") FString GetStateName() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") USaltInventoryManagerComponent* GetRaiderInventory() const { return Inventory; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Raider") USaltQuickBarComponent* GetRaiderQuickBar() const { return QuickBar; }

	// Tuning (cm, s, deg)
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float SightRange = 1800.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float SightConeDegrees = 120.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float LoseTargetSeconds = 6.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float FireRange = 1500.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float PursueMinDistance = 900.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float PursueMaxDistance = 1400.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float WhiskerLength = 250.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float WaypointRadius = 250.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float BurstMinSeconds = 0.4f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float BurstMaxSeconds = 0.9f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float FireCooldownSeconds = 1.2f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float ShotIntervalSeconds = 0.3f;
	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Raider") float DecisionIntervalSeconds = 0.1f;

private:
	void UpdateSenses(double Now, APawn* MyPawn);
	void UpdateSteering(double Now, APawn* MyPawn);
	void UpdateWeapon(double Now, float DeltaTime, APawn* MyPawn);
	bool HasLineOfSight(const APawn* MyPawn, const APawn* Other) const;
	bool WhiskerBlocked(const APawn* MyPawn, const FVector& From, const FVector& Direction, float Length) const;
	void PressFire(USaltAbilitySystemComponent* ASC);
	void ReleaseFire(USaltAbilitySystemComponent* ASC);
	USaltAbilitySystemComponent* GetSaltASC() const;
	void NotifyContact() const;

	UPROPERTY(VisibleAnywhere, Category = "Outlands|Raider") TObjectPtr<USaltInventoryManagerComponent> Inventory;
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Raider") TObjectPtr<USaltQuickBarComponent> QuickBar;
	UPROPERTY(Transient) TObjectPtr<USaltInventoryItemInstance> WeaponItem;

	TWeakObjectPtr<APawn> Target;
	TArray<FVector> Waypoints;
	FVector LastSeenLocation = FVector::ZeroVector;
	FVector SteerDirection = FVector::ZeroVector;
	FVector UnstickDirection = FVector::ZeroVector;
	FVector SpawnLocation = FVector::ZeroVector;
	double LastSeenAt = -100.0;
	double NextDecisionAt = 0.0;
	double BurstEndsAt = -1.0;
	double NextBurstAt = 0.0;
	double NextShotAt = 0.0;
	double ReleaseAt = -1.0;
	double StrafeFlipAt = 0.0;
	double StuckSince = -1.0;
	double UnstickUntil = -1.0;
	double ReloadPressedAt = -100.0;
	int32 WaypointIndex = 0;
	int32 TriggerPulls = 0;
	float StrafeSign = 1.0f;
	float AvoidSign = 1.0f;
	bool bTargetVisible = false;
	bool bFirePressed = false;
	bool bReloadPressed = false;
	bool bDead = false;
};
