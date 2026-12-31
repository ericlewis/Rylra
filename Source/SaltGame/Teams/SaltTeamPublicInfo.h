// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "SaltTeamInfoBase.h"

#include "SaltTeamPublicInfo.generated.h"

class USaltTeamCreationComponent;
class USaltTeamDisplayAsset;
class UObject;
struct FFrame;

UCLASS()
class ASaltTeamPublicInfo : public ASaltTeamInfoBase
{
	GENERATED_BODY()

	friend USaltTeamCreationComponent;

public:
	ASaltTeamPublicInfo(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	USaltTeamDisplayAsset* GetTeamDisplayAsset() const { return TeamDisplayAsset; }

private:
	UFUNCTION()
	void OnRep_TeamDisplayAsset();

	void SetTeamDisplayAsset(TObjectPtr<USaltTeamDisplayAsset> NewDisplayAsset);

private:
	UPROPERTY(ReplicatedUsing=OnRep_TeamDisplayAsset)
	TObjectPtr<USaltTeamDisplayAsset> TeamDisplayAsset;
};
