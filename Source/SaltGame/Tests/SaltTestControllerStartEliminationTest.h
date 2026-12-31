// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "GauntletTestControllerBootTest.h"

#include "SaltTestControllerStartEliminationTest.generated.h"

UCLASS()
class USaltTestControllerStartEliminationTest : public UGauntletTestControllerBootTest
{
	GENERATED_BODY()

protected:
	virtual bool IsBootProcessComplete() const override;
};
