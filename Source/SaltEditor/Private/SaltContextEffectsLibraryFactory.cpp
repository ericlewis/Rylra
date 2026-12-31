// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltContextEffectsLibraryFactory.h"

#include "Feedback/ContextEffects/SaltContextEffectsLibrary.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltContextEffectsLibraryFactory)

class FFeedbackContext;
class UClass;
class UObject;

USaltContextEffectsLibraryFactory::USaltContextEffectsLibraryFactory(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SupportedClass = USaltContextEffectsLibrary::StaticClass();

	bCreateNew = true;
	bEditorImport = false;
	bEditAfterNew = true;
}

UObject* USaltContextEffectsLibraryFactory::FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	USaltContextEffectsLibrary* SaltContextEffectsLibrary = NewObject<USaltContextEffectsLibrary>(InParent, Name, Flags);

	return SaltContextEffectsLibrary;
}
