// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Engine/GameEngine.h"

#include "SaltGameEngine.generated.h"

class IEngineLoop;
class UObject;


UCLASS()
class USaltGameEngine : public UGameEngine
{
	GENERATED_BODY()

public:

	USaltGameEngine(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

protected:

	virtual void Init(IEngineLoop* InEngineLoop) override;
};
