#pragma once

#include "Components/ActorComponent.h"
#include "OutlandsHarvestComponent.generated.h"

class ACharacter;
class AOutlandsResourceSite;
class UAbilitySystemComponent;
class UAnimMontage;
class UNiagaraSystem;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;
struct FHitResult;

UENUM(BlueprintType)
enum class EOutlandsHeldTool : uint8
{
	Rifle,
	Axe,
	Pickaxe
};

/** Hand tools use Salt's unarmed locomotion, with the harvest montage layered over it. */
UCLASS(BlueprintType, meta=(BlueprintSpawnableComponent))
class SALTGAME_API UOutlandsHarvestComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UOutlandsHarvestComponent();
	UFUNCTION(Server, Reliable) void ServerSelectTool(EOutlandsHeldTool Tool);
	UFUNCTION(Server, Reliable) void ServerImpact(EOutlandsHeldTool Tool, FVector_NetQuantize10 Point);
	UFUNCTION(Client, Unreliable) void ClientHit(FVector_NetQuantize10 Point, FVector_NetQuantizeNormal Normal, int32 Yield, bool bTimber);
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	UFUNCTION(BlueprintCallable) bool SelectTool(EOutlandsHeldTool Tool);
	UFUNCTION(BlueprintPure) EOutlandsHeldTool GetSelectedTool() const { return SelectedTool; }
	uint8 GetSwingNumber() const { return SwingNumber; }
	UStaticMeshComponent* MakeHandTool(ACharacter* Character, EOutlandsHeldTool Tool) const;
	void PlayCrewSwing(ACharacter* Character) const;
	void ApplyToolPose(ACharacter* Character, bool bToolInHand) const;
	UFUNCTION(BlueprintCallable) bool BeginSwing();
	UFUNCTION(BlueprintCallable) void SetSwingHeld(bool bHeld);
	/** Stop an in-flight swing when a controller context takes over input. */
	void CancelSwing();
	/** Context panels suspend tool and rifle actions until fire is released. */
	void SetInteractionBlocked(bool bBlocked);
	UFUNCTION(BlueprintPure) AOutlandsResourceSite* GetTargetNode() const;
	UFUNCTION(BlueprintPure) float GetSwingProgress() const;
	UFUNCTION(BlueprintPure) bool IsSwinging() const { return bSwinging; }
	UFUNCTION(BlueprintPure) FString GetLastYieldText() const { return LastYieldText; }
	UFUNCTION(BlueprintPure) UStaticMeshComponent* GetToolMeshComponent() const { return ToolMesh; }
	/** World time (GetTimeSeconds) of the last authoritative tool impact; -100 before any. */
	UFUNCTION(BlueprintPure) double GetLastImpactTime() const { return LastImpactTime; }
	/** Seconds since the last authoritative impact (1000 before any), for the HUD crosshair pop. */
	UFUNCTION(BlueprintPure) float GetSecondsSinceImpact() const;
	UFUNCTION(BlueprintPure) FVector GetLastImpactPoint() const { return LastImpactPoint; }
	UFUNCTION(BlueprintPure) FVector GetLastImpactNormal() const { return LastImpactNormal; }
	UFUNCTION(BlueprintPure) int32 GetLastYield() const { return LastYield; }
	UFUNCTION(BlueprintPure) bool WasLastImpactTimber() const { return bLastImpactTimber; }
	/** True when the most recent connecting swing used the wrong tool. */
	UFUNCTION(BlueprintPure) bool WasLastImpactWrongTool() const { return bLastImpactWrongTool; }

private:
	ACharacter* GetLivingCharacter() const;
	bool TraceTarget(FHitResult& Hit) const;
	void ApplyImpact();
	void ResolveImpact(const FHitResult& Hit);
	double NextRemoteImpact = 0.0;
	uint8 SwingNumber = 0;
	void RestoreRifle(bool bWaitForFireRelease);
	void UpdateWeaponBlock();
	void ReleaseWeaponBlock();
	void HideEquipment();
	void RestoreEquipment();
	void SetFeedback(const FString& Text);
	FName GetToolName() const;

	UPROPERTY(EditDefaultsOnly, Category="Outlands|Harvest") TSoftObjectPtr<UStaticMesh> AxeMesh;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Harvest") TSoftObjectPtr<UStaticMesh> PickaxeMesh;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Harvest") TSoftObjectPtr<UAnimMontage> SwingAnimation;
	UPROPERTY() TSoftClassPtr<class UAnimInstance> ToolLayer;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Harvest") FTransform HandTransform;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Harvest") TObjectPtr<UNiagaraSystem> ImpactEffect;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Harvest") TObjectPtr<USoundBase> TimberImpactSound;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Harvest") TObjectPtr<USoundBase> StoneImpactSound;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Harvest") TObjectPtr<USoundBase> SwingSound;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ToolMesh;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> LoadedSwingAnimation;
	UPROPERTY(Transient) TWeakObjectPtr<ACharacter> ToolPawn;
	UPROPERTY(Transient) TWeakObjectPtr<UAbilitySystemComponent> BlockedASC;
	TMap<TWeakObjectPtr<AActor>, bool> HiddenEquipment;
	EOutlandsHeldTool SelectedTool = EOutlandsHeldTool::Rifle;
	bool bSwinging = false;
	bool bImpactApplied = false;
	bool bSwingHeld = false;
	bool bAwaitingFireRelease = false;
	bool bInteractionBlocked = false;
	double SwingStartedAt = 0.0;
	double NextSwingAt = 0.0;
	FString LastYieldText;
	double LastImpactTime = -100.0;
	FVector LastImpactPoint = FVector::ZeroVector;
	FVector LastImpactNormal = FVector::UpVector;
	int32 LastYield = 0;
	bool bLastImpactTimber = false;
	bool bLastImpactWrongTool = false;
};
