// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "CommonUserWidget.h"
#include "Performance/SaltPerformanceStatTypes.h"

#include "SaltPerfStatContainerBase.generated.h"

class UObject;
struct FFrame;

/**
 * USaltPerfStatsContainerBase
 *
 * Panel that contains a set of USaltPerfStatWidgetBase widgets and manages
 * their visibility based on user settings.
 */
 UCLASS(Abstract)
class USaltPerfStatContainerBase : public UCommonUserWidget
{
public:
	USaltPerfStatContainerBase(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	GENERATED_BODY()

	//~UUserWidget interface
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	//~End of UUserWidget interface

	UFUNCTION(BlueprintCallable)
	void UpdateVisibilityOfChildren();

protected:
	// Are we showing text or graph stats?
	UPROPERTY(EditAnywhere, Category=Display)
	ESaltStatDisplayMode StatDisplayModeFilter = ESaltStatDisplayMode::TextAndGraph;
};
