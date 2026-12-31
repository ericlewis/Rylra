#pragma once

#include "Components/ActorComponent.h"
#include "OutlandsTraversalComponent.generated.h"

class ACharacter;
class UAnimMontage;
class UAnimSequence;
class UAbilitySystemComponent;

/** Short, collision-checked vaults for the local Outlands survival mode. */
UCLASS(BlueprintType, meta=(BlueprintSpawnableComponent))
class SALTGAME_API UOutlandsTraversalComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UOutlandsTraversalComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UFUNCTION(BlueprintPure) bool CanVault() const;
	UFUNCTION(BlueprintCallable) bool TryVault();
	UFUNCTION(BlueprintCallable) void CancelVault();
	UFUNCTION(BlueprintPure) bool IsVaulting() const { return VaultPawn.IsValid(); }
	UFUNCTION(BlueprintPure) float GetVaultProgress() const;
	/** Save the grounded departure pose if an autosave occurs during traversal. */
	FTransform GetSaveTransform() const;

private:
	bool FindRoute(TArray<FVector>& Route) const;
	ACharacter* GetEligibleCharacter() const;
	void FinishVault(bool bLanded);
	UPROPERTY(Transient) TWeakObjectPtr<ACharacter> VaultPawn;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> VaultMontage;
	UPROPERTY(Transient) TWeakObjectPtr<UAbilitySystemComponent> BlockedAbilities;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Traversal") TSoftObjectPtr<UAnimSequence> VaultPose;
	TArray<FVector> ActiveRoute;
	FTransform DepartureTransform;
	float Elapsed = 0.0f;
	float Duration = 0.7f;
	bool bOwnsMoveInputLock = false;
	bool bOriginalControllerYaw = false;
};
