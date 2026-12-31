// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Camera/PlayerCameraManager.h"

#include "SaltPlayerCameraManager.generated.h"

class FDebugDisplayInfo;
class UCanvas;
class UObject;


#define SALT_CAMERA_DEFAULT_FOV			(80.0f)
#define SALT_CAMERA_DEFAULT_PITCH_MIN	(-89.0f)
#define SALT_CAMERA_DEFAULT_PITCH_MAX	(89.0f)

class USaltUICameraManagerComponent;

/**
 * ASaltPlayerCameraManager
 *
 *	The base player camera manager class used by this project.
 */
UCLASS(notplaceable, MinimalAPI)
class ASaltPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:

	ASaltPlayerCameraManager(const FObjectInitializer& ObjectInitializer);

	USaltUICameraManagerComponent* GetUICameraComponent() const;

protected:

	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

	virtual void DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos) override;

private:
	/** The UI Camera Component, controls the camera when UI is doing something important that gameplay doesn't get priority over. */
	UPROPERTY(Transient)
	TObjectPtr<USaltUICameraManagerComponent> UICamera;
};
