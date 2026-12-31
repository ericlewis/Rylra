// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltGameSession.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltGameSession)


ASaltGameSession::ASaltGameSession(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

bool ASaltGameSession::ProcessAutoLogin()
{
	// This is actually handled in SaltGameMode::TryDedicatedServerLogin
	return true;
}

void ASaltGameSession::HandleMatchHasStarted()
{
	Super::HandleMatchHasStarted();
}

void ASaltGameSession::HandleMatchHasEnded()
{
	Super::HandleMatchHasEnded();
}

