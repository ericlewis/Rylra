// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltPerfStatContainerBase.h"

#include "Blueprint/WidgetTree.h"
#include "SaltPerfStatWidgetBase.h"
#include "Settings/SaltSettingsLocal.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltPerfStatContainerBase)

//////////////////////////////////////////////////////////////////////
// USaltPerfStatsContainerBase

USaltPerfStatContainerBase::USaltPerfStatContainerBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void USaltPerfStatContainerBase::NativeConstruct()
{
	Super::NativeConstruct();
	UpdateVisibilityOfChildren();

	USaltSettingsLocal::Get()->OnPerfStatDisplayStateChanged().AddUObject(this, &ThisClass::UpdateVisibilityOfChildren);
}

void USaltPerfStatContainerBase::NativeDestruct()
{
	USaltSettingsLocal::Get()->OnPerfStatDisplayStateChanged().RemoveAll(this);

	Super::NativeDestruct();
}

void USaltPerfStatContainerBase::UpdateVisibilityOfChildren()
{
	USaltSettingsLocal* UserSettings = USaltSettingsLocal::Get();

	const bool bShowTextWidgets = (StatDisplayModeFilter == ESaltStatDisplayMode::TextOnly) || (StatDisplayModeFilter == ESaltStatDisplayMode::TextAndGraph);
	const bool bShowGraphWidgets = (StatDisplayModeFilter == ESaltStatDisplayMode::GraphOnly) || (StatDisplayModeFilter == ESaltStatDisplayMode::TextAndGraph);
	
	check(WidgetTree);
	WidgetTree->ForEachWidget([&](UWidget* Widget)
	{
		if (USaltPerfStatWidgetBase* TypedWidget = Cast<USaltPerfStatWidgetBase>(Widget))
		{
			const ESaltStatDisplayMode SettingMode = UserSettings->GetPerfStatDisplayState(TypedWidget->GetStatToDisplay());

			bool bShowWidget = false;
			switch (SettingMode)
			{
			case ESaltStatDisplayMode::Hidden:
				bShowWidget = false;
				break;
			case ESaltStatDisplayMode::TextOnly:
				bShowWidget = bShowTextWidgets;
				break;
			case ESaltStatDisplayMode::GraphOnly:
				bShowWidget = bShowGraphWidgets;
				break;
			case ESaltStatDisplayMode::TextAndGraph:
				bShowWidget = bShowTextWidgets || bShowGraphWidgets;
				break;
			}

			TypedWidget->SetVisibility(bShowWidget ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
	});
}

