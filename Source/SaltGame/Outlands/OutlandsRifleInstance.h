#pragma once

#include "Weapons/SaltRangedWeaponInstance.h"
#include "Outlands/OutlandsSurvivalTypes.h"
#include "OutlandsRifleInstance.generated.h"

class UStaticMeshComponent;
class UAbilitySystemComponent;

/** Runtime tuning for a copy of Salt's rifle. The inherited Blueprint still owns animation. */
UCLASS(Blueprintable)
class SALTGAME_API UOutlandsRifleInstance : public USaltRangedWeaponInstance
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable) void Configure(const FOutlandsWeaponConfig& Config);
	UFUNCTION(BlueprintPure) float GetEffectiveRange() const { return MaxDamageRange; }
	UFUNCTION(BlueprintPure) float GetAimSpreadMultiplier() const { return SpreadAngleMultiplier_Aiming; }
	UFUNCTION(BlueprintPure) float GetModuleSpreadScale() const { return ModuleSpreadScale; }
	UFUNCTION(BlueprintPure) float GetRecoveryDelay() const { return SpreadRecoveryCooldownDelay; }
	UFUNCTION(BlueprintPure) int32 GetVisibleModuleCount() const { return VisibleModuleCount; }
	virtual void OnEquipped() override;
	void RestoreAnimationLayer();
	virtual void OnUnequipped() override;
	virtual void DestroyEquipmentActors() override;
	virtual float GetDistanceAttenuation(float Distance, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr) const override;
private:
	void RebuildModuleMeshes(const FOutlandsWeaponConfig& Config);
	void ClearModuleMeshes();
	void ReleaseDropBlock();
	bool bCapturedDefaults = false;
	float BaseRange = 0.0f;
	float BaseAimSpread = 1.0f;
	float BaseRecoveryDelay = 0.0f;
	float BaseStandingSpread = 1.0f;
	float ModuleSpreadScale = 1.0f;
	float RangeScale = 1.0f;
	int32 VisibleModuleCount = 0;
	FRichCurve BaseSpreadCurve;
	UPROPERTY(Transient) TWeakObjectPtr<UAbilitySystemComponent> DropBlockedASC;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ModuleMeshes;
};
