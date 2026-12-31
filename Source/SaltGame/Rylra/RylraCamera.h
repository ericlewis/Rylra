#pragma once

#include "Camera/SaltPlayerCameraManager.h"
#include "RylraCamera.generated.h"

class UStaticMeshComponent;
class URylraWeaponVisual;

/** Local eyes and held items. Gameplay still uses Salt's pawn, control rotation and ASC. */
UCLASS()
class ARylraCamera : public ASaltPlayerCameraManager
{
	GENERATED_BODY()
public:
	ARylraCamera(const FObjectInitializer& Init);
	UMaterialInstanceDynamic* GetPortrait() const { return Portrait; }
protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;
private:
	void UpdateEquipmentView(class AOutlandsPlayerController* Player, ACharacter* Body, FMinimalViewInfo& View);
	UPROPERTY() TObjectPtr<class USceneCaptureComponent2D> Fitting;
	UPROPERTY() TObjectPtr<class UPointLightComponent> KeyLight;
	UPROPERTY() TObjectPtr<class UPointLightComponent> RimLight;
	UPROPERTY() TObjectPtr<class UTextureRenderTarget2D> PortraitBuffer;
	UPROPERTY() TObjectPtr<class UMaterialInterface> FieldGlass;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Portrait;
	double CaptureAfter = 0;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Rain;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> RainMaterial;
	UPROPERTY() TObjectPtr<UStaticMesh> Hatchet;
	UPROPERTY() TObjectPtr<UStaticMesh> Pick;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> HandTool;
	UPROPERTY() TObjectPtr<URylraWeaponVisual> Equipment;
	UPROPERTY() TObjectPtr<class UPoseableMeshComponent> Sleeves;
	UPROPERTY() TObjectPtr<class USkeletalMeshComponent> Gloves;
	TWeakObjectPtr<class USkeletalMeshComponent> ArmPose;
	int32 LastMagazine = INDEX_NONE;
	float Kick = 0.f;
	float Stride = 0;
	float Amplitude = 0;
	float EyeHeight = 0;
};
