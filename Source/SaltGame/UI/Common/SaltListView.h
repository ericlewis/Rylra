// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "CommonListView.h"

#include "SaltListView.generated.h"

#define UE_API SALTGAME_API

class UUserWidget;
class ULocalPlayer;
class USaltWidgetFactory;

UCLASS(MinimalAPI, meta = (DisableNativeTick))
class USaltListView : public UCommonListView
{
	GENERATED_BODY()

public:
	UE_API USaltListView(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

#if WITH_EDITOR
	UE_API virtual void ValidateCompiledDefaults(IWidgetCompilerLog& InCompileLog) const override;
#endif

protected:
	UE_API virtual UUserWidget& OnGenerateEntryWidgetInternal(UObject* Item, TSubclassOf<UUserWidget> DesiredEntryClass, const TSharedRef<STableViewBase>& OwnerTable) override;
	//virtual bool OnIsSelectableOrNavigableInternal(UObject* SelectedItem) override;

protected:
	UPROPERTY(EditAnywhere, Instanced, Category="Entry Creation")
	TArray<TObjectPtr<USaltWidgetFactory>> FactoryRules;
};

#undef UE_API
