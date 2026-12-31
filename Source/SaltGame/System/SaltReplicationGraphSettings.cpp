// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltReplicationGraphSettings.h"
#include "Misc/App.h"
#include "System/SaltReplicationGraph.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltReplicationGraphSettings)

USaltReplicationGraphSettings::USaltReplicationGraphSettings()
{
	CategoryName = TEXT("Game");
	DefaultReplicationGraphClass = USaltReplicationGraph::StaticClass();
}
