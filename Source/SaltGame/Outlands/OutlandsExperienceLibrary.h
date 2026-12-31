#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "OutlandsExperienceLibrary.generated.h"

class USaltExperienceDefinition;

/** Narrow editor scripting support for the Outlands experience copy. */
UCLASS()
class SALTGAME_API UOutlandsExperienceLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Returns -1 if the expected action property shape is unavailable. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Editor")
	static int32 CountEliminationActionEntries(USaltExperienceDefinition* Experience);

	/** Removes exactly one TDM scoring component, bot spawner, and score widget. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Editor")
	static bool StripEliminationActions(USaltExperienceDefinition* Experience);
};
