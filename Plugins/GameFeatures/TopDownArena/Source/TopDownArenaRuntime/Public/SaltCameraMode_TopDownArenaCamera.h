// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Camera/SaltCameraMode.h"
#include "Curves/CurveFloat.h"

#include "SaltCameraMode_TopDownArenaCamera.generated.h"

class UObject;


/**
 * USaltCameraMode_TopDownArenaCamera
 *
 *	A basic third person camera mode that looks down at a fixed arena.
 */
UCLASS(Abstract, Blueprintable)
class USaltCameraMode_TopDownArenaCamera : public USaltCameraMode
{
	GENERATED_BODY()

public:

	USaltCameraMode_TopDownArenaCamera();

protected:

	//~USaltCameraMode interface
	virtual void UpdateView(float DeltaTime) override;
	//~End of USaltCameraMode interface

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Third Person")
	float ArenaWidth;

	UPROPERTY(EditDefaultsOnly, Category = "Third Person")
	float ArenaHeight;

	UPROPERTY(EditDefaultsOnly, Category = "Third Person")
	FRotator DefaultPivotRotation;

	UPROPERTY(EditDefaultsOnly, Category = "Third Person")
	FRuntimeFloatCurve BoundsSizeToDistance;
};
