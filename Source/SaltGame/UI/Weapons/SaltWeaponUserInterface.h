// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "CommonUserWidget.h"

#include "SaltWeaponUserInterface.generated.h"

class USaltWeaponInstance;
class UObject;
struct FGeometry;

UCLASS()
class USaltWeaponUserInterface : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	USaltWeaponUserInterface(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION(BlueprintImplementableEvent)
	void OnWeaponChanged(USaltWeaponInstance* OldWeapon, USaltWeaponInstance* NewWeapon);

private:
	void RebuildWidgetFromWeapon();

private:
	UPROPERTY(Transient)
	TObjectPtr<USaltWeaponInstance> CurrentInstance;
};
