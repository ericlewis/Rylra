#pragma once

#include "GameFramework/Actor.h"
#include "Components/SkeletalMeshComponent.h"
#include "RylraOperator.generated.h"

class AController;
class USaltHealthComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class USaltEquipmentInstance;
class URylraWeaponVisual;
class UOutlandsHarvestComponent;

/** A Salt character part. The pawn's original mesh continues to drive the pose. */
UCLASS()
class ARylraOperator : public AActor
{
	GENERATED_BODY()
public:
	ARylraOperator();
	static void Equip(AController* Controller);
	void ShowCrewGear(const UOutlandsHarvestComponent* Tools, uint8 Tool, uint8 Swing);
	static const TArray<FSoftObjectPath>& PatrolKit();
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Uniform;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Lifeline;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Helmet;
	UPROPERTY(Transient) TObjectPtr<URylraWeaponVisual> Carried;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> CrewTool;
	uint8 LastTool = MAX_uint8;
	uint8 LastSwing = 0;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Gauge;
	UFUNCTION() void HealthChanged(USaltHealthComponent* Health, float OldValue, float NewValue, AActor* DamageCauser);
};

/** Visuals share the existing equipment actor, inventory entry, cues and abilities. */
UCLASS()
class URylraWeaponVisual : public USkeletalMeshComponent
{
	GENERATED_BODY()
public:
	URylraWeaponVisual();
	static void Dress(USaltEquipmentInstance* Item);
	void SetModel(bool bSidearm, bool bViewModel);
private:
	UPROPERTY() TObjectPtr<USkeletalMesh> LongGun;
	UPROPERTY() TObjectPtr<USkeletalMesh> Sidearm;
	UPROPERTY() TObjectPtr<UStaticMesh> Magazine;
	UPROPERTY() TObjectPtr<class UMaterialInterface> Ceramic;
};
