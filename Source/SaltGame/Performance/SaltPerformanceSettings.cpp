// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltPerformanceSettings.h"

#include "Engine/PlatformSettingsManager.h"
#include "Misc/EnumRange.h"
#include "Performance/SaltPerformanceStatTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltPerformanceSettings)

//////////////////////////////////////////////////////////////////////

USaltPlatformSpecificRenderingSettings::USaltPlatformSpecificRenderingSettings()
{
	MobileFrameRateLimits.Append({ 20, 30, 45, 60, 90, 120 });
}

const USaltPlatformSpecificRenderingSettings* USaltPlatformSpecificRenderingSettings::Get()
{
	USaltPlatformSpecificRenderingSettings* Result = UPlatformSettingsManager::Get().GetSettingsForPlatform<ThisClass>();
	check(Result);
	return Result;
}

//////////////////////////////////////////////////////////////////////

USaltPerformanceSettings::USaltPerformanceSettings()
{
	PerPlatformSettings.Initialize(USaltPlatformSpecificRenderingSettings::StaticClass());

	CategoryName = TEXT("Game");

	DesktopFrameRateLimits.Append({ 30, 60, 120, 144, 160, 165, 180, 200, 240, 360 });

	// Default to all stats are allowed
	FSaltPerformanceStatGroup& StatGroup = UserFacingPerformanceStats.AddDefaulted_GetRef();
	for (ESaltDisplayablePerformanceStat PerfStat : TEnumRange<ESaltDisplayablePerformanceStat>())
	{
		StatGroup.AllowedStats.Add(PerfStat);
	}
}

