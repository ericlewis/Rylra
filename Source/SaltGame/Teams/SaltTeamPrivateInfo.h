// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "SaltTeamInfoBase.h"

#include "SaltTeamPrivateInfo.generated.h"

class UObject;

UCLASS()
class ASaltTeamPrivateInfo : public ASaltTeamInfoBase
{
	GENERATED_BODY()

public:
	ASaltTeamPrivateInfo(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
};
