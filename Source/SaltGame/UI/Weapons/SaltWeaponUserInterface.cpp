// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltWeaponUserInterface.h"

#include "Equipment/SaltEquipmentManagerComponent.h"
#include "GameFramework/Pawn.h"
#include "Weapons/SaltWeaponInstance.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltWeaponUserInterface)

struct FGeometry;

USaltWeaponUserInterface::USaltWeaponUserInterface(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void USaltWeaponUserInterface::NativeConstruct()
{
	Super::NativeConstruct();
}

void USaltWeaponUserInterface::NativeDestruct()
{
	Super::NativeDestruct();
}

void USaltWeaponUserInterface::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (APawn* Pawn = GetOwningPlayerPawn())
	{
		if (USaltEquipmentManagerComponent* EquipmentManager = Pawn->FindComponentByClass<USaltEquipmentManagerComponent>())
		{
			if (USaltWeaponInstance* NewInstance = EquipmentManager->GetFirstInstanceOfType<USaltWeaponInstance>())
			{
				if (NewInstance != CurrentInstance && NewInstance->GetInstigator() != nullptr)
				{
					USaltWeaponInstance* OldWeapon = CurrentInstance;
					CurrentInstance = NewInstance;
					RebuildWidgetFromWeapon();
					OnWeaponChanged(OldWeapon, CurrentInstance);
				}
			}
		}
	}
}

void USaltWeaponUserInterface::RebuildWidgetFromWeapon()
{
	
}

