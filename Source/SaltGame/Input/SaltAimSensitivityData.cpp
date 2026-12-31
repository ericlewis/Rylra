// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltAimSensitivityData.h"

#include "Settings/SaltSettingsShared.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltAimSensitivityData)

USaltAimSensitivityData::USaltAimSensitivityData(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SensitivityMap =
	{
		{ ESaltGamepadSensitivity::Slow,			0.5f },
		{ ESaltGamepadSensitivity::SlowPlus,		0.75f },
		{ ESaltGamepadSensitivity::SlowPlusPlus,	0.9f },
		{ ESaltGamepadSensitivity::Normal,		1.0f },
		{ ESaltGamepadSensitivity::NormalPlus,	1.1f },
		{ ESaltGamepadSensitivity::NormalPlusPlus,1.25f },
		{ ESaltGamepadSensitivity::Fast,			1.5f },
		{ ESaltGamepadSensitivity::FastPlus,		1.75f },
		{ ESaltGamepadSensitivity::FastPlusPlus,	2.0f },
		{ ESaltGamepadSensitivity::Insane,		2.5f },
	};
}

const float USaltAimSensitivityData::SensitivtyEnumToFloat(const ESaltGamepadSensitivity InSensitivity) const
{
	if (const float* Sens = SensitivityMap.Find(InSensitivity))
	{
		return *Sens;
	}

	return 1.0f;
}

