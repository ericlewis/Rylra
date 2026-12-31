// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Logging/LogMacros.h"

class UObject;

SALTGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogSalt, Log, All);
SALTGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogSaltExperience, Log, All);
SALTGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogSaltAbilitySystem, Log, All);
SALTGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogSaltTeams, Log, All);

SALTGAME_API FString GetClientServerContextString(UObject* ContextObject = nullptr);
