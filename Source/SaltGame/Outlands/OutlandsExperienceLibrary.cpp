#include "Outlands/OutlandsExperienceLibrary.h"

#include "GameFeatureAction.h"
#include "GameFeatureAction_AddComponents.h"
#include "GameFeatures/GameFeatureAction_AddWidget.h"
#include "GameModes/SaltExperienceDefinition.h"
#include "UObject/UnrealType.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsExperienceLibrary)

namespace
{
constexpr TCHAR ScoringClass[] = TEXT("/ShooterCore/Elimination/B_TeamDeathMatchScoring.B_TeamDeathMatchScoring_C");
constexpr TCHAR BotClass[] = TEXT("/ShooterCore/Bot/B_ShooterBotSpawner.B_ShooterBotSpawner_C");
constexpr TCHAR ScoreWidgetClass[] = TEXT("/ShooterCore/Elimination/UI/W_ScoreWidget_Elimination.W_ScoreWidget_Elimination_C");
constexpr TCHAR DestinationPackage[] = TEXT("/Game/Outlands/Experiences/B_OutlandsExperience");

struct FMatchEntryCounts
{
	int32 Scoring = 0;
	int32 Bots = 0;
	int32 ScoreWidget = 0;

	int32 Total() const { return Scoring + Bots + ScoreWidget; }
};

const FArrayProperty* FindWidgetArrayProperty()
{
	const FArrayProperty* Property = FindFProperty<FArrayProperty>(UGameFeatureAction_AddWidgets::StaticClass(), TEXT("Widgets"));
	const FStructProperty* Inner = Property ? CastField<FStructProperty>(Property->Inner) : nullptr;
	return Inner && Inner->Struct == FSaltHUDElementEntry::StaticStruct() ? Property : nullptr;
}

bool CountEntries(const USaltExperienceDefinition* Experience, FMatchEntryCounts& Counts)
{
	if (!Experience)
	{
		return false;
	}

	const FArrayProperty* WidgetsProperty = FindWidgetArrayProperty();
	if (!WidgetsProperty)
	{
		return false;
	}

	for (const UGameFeatureAction* Action : Experience->Actions)
	{
		if (const UGameFeatureAction_AddComponents* Components = Cast<UGameFeatureAction_AddComponents>(Action))
		{
			for (const FGameFeatureComponentEntry& Entry : Components->ComponentList)
			{
				const FString Path = Entry.ComponentClass.ToSoftObjectPath().ToString();
				Counts.Scoring += Path == ScoringClass;
				Counts.Bots += Path == BotClass;
			}
		}
		else if (const UGameFeatureAction_AddWidgets* Widgets = Cast<UGameFeatureAction_AddWidgets>(Action))
		{
			FScriptArrayHelper Array(WidgetsProperty, WidgetsProperty->ContainerPtrToValuePtr<void>(Widgets));
			for (int32 Index = 0; Index < Array.Num(); ++Index)
			{
				const FSaltHUDElementEntry* Entry = reinterpret_cast<const FSaltHUDElementEntry*>(Array.GetRawPtr(Index));
				Counts.ScoreWidget += Entry->WidgetClass.ToSoftObjectPath().ToString() == ScoreWidgetClass;
			}
		}
	}
	return true;
}
}

int32 UOutlandsExperienceLibrary::CountEliminationActionEntries(USaltExperienceDefinition* Experience)
{
	FMatchEntryCounts Counts;
	return CountEntries(Experience, Counts) ? Counts.Total() : -1;
}

bool UOutlandsExperienceLibrary::StripEliminationActions(USaltExperienceDefinition* Experience)
{
	if (!Experience || !Experience->HasAnyFlags(RF_ClassDefaultObject)
		|| Experience->GetOutermost()->GetName() != DestinationPackage)
	{
		UE_LOG(LogTemp, Error, TEXT("[Outlands experience] Expected duplicated Outlands experience CDO"));
		return false;
	}

	FMatchEntryCounts Before;
	if (!CountEntries(Experience, Before) || Before.Scoring != 1 || Before.Bots != 1 || Before.ScoreWidget != 1)
	{
		UE_LOG(LogTemp, Error, TEXT("[Outlands experience] Expected one scoring, bot, and score widget row; found %d, %d, %d"),
			Before.Scoring, Before.Bots, Before.ScoreWidget);
		return false;
	}

	for (UGameFeatureAction* Action : Experience->Actions)
	{
		if (!Action || Action->GetOutermost() != Experience->GetOutermost())
		{
			UE_LOG(LogTemp, Error, TEXT("[Outlands experience] Inline action is not owned by the duplicate"));
			return false;
		}
	}

	const FArrayProperty* WidgetsProperty = FindWidgetArrayProperty();
	Experience->Modify();
	for (UGameFeatureAction* Action : Experience->Actions)
	{
		if (UGameFeatureAction_AddComponents* Components = Cast<UGameFeatureAction_AddComponents>(Action))
		{
			Components->Modify();
			for (int32 Index = Components->ComponentList.Num() - 1; Index >= 0; --Index)
			{
				const FString Path = Components->ComponentList[Index].ComponentClass.ToSoftObjectPath().ToString();
				if (Path == ScoringClass || Path == BotClass)
				{
					Components->ComponentList.RemoveAt(Index);
				}
			}
		}
		else if (UGameFeatureAction_AddWidgets* Widgets = Cast<UGameFeatureAction_AddWidgets>(Action))
		{
			Widgets->Modify();
			FScriptArrayHelper Array(WidgetsProperty, WidgetsProperty->ContainerPtrToValuePtr<void>(Widgets));
			for (int32 Index = Array.Num() - 1; Index >= 0; --Index)
			{
				const FSaltHUDElementEntry* Entry = reinterpret_cast<const FSaltHUDElementEntry*>(Array.GetRawPtr(Index));
				if (Entry->WidgetClass.ToSoftObjectPath().ToString() == ScoreWidgetClass)
				{
					Array.RemoveValues(Index);
				}
			}
		}
	}

#if WITH_EDITORONLY_DATA
	Experience->UpdateAssetBundleData();
#endif
	FMatchEntryCounts After;
	const bool bClean = CountEntries(Experience, After) && After.Total() == 0;
	UE_LOG(LogTemp, Display, TEXT("[Outlands experience] Stripped scoring, bot spawner, and score widget: %s"),
		bClean ? TEXT("yes") : TEXT("no"));
	return bClean;
}
