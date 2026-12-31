#pragma once

#include "GameFramework/Actor.h"
#include "RylraBlast.generated.h"

class UNiagaraComponent;
class UPointLightComponent;

/** Transient effects only. The shockwave and its collision changes are resolved
 * synchronously by the survival controller, independently of render rate. */
UCLASS(NotPlaceable)
class SALTGAME_API ARylraBlast : public AActor
{
	GENERATED_BODY()
public:
	ARylraBlast();
	/** Request the two effect pipelines without spawning an explosion. */
	static void PrecacheEffects();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY() TObjectPtr<UNiagaraComponent> Burst;
	UPROPERTY() TObjectPtr<UNiagaraComponent> Burn;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
};
