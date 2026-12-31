#pragma once

#include "GameFramework/Actor.h"
#include "Rylra/RylraFieldState.h"
#include "RylraCampActor.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/** The durable site record is the source of truth. This actor is its world representation. */
UCLASS()
class SALTGAME_API ARylraCampActor : public AActor
{
	GENERATED_BODY()
public:
	ARylraCampActor();
	static bool HasModel(FName Kind);
	bool Configure(FName Kind, bool bGhost);
	void ShowState(const FRylraSite& Site);
	void SetPreview(bool bValid);
private:
	void AddFirewood();
	void Flicker();
	FTimerHandle FlickerTimer;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Crop;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Embers;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> Crackle;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Ghost;
};
