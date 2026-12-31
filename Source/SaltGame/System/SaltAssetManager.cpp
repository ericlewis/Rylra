// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltAssetManager.h"
#if WITH_EDITOR
#include "Rylra/RylraTraders.h"
#include "Rylra/RylraOperator.h"
#include "Outlands/OutlandsDealerBarks.h"
#endif
#include "SaltLogChannels.h"
#include "Materials/MaterialInstanceConstant.h"
#include "SaltGameplayTags.h"
#include "SaltGameData.h"
#include "AbilitySystemGlobals.h"
#include "Character/SaltPawnData.h"
#include "Misc/App.h"
#include "Stats/StatsMisc.h"
#include "Engine/Engine.h"
#include "AbilitySystem/SaltGameplayCueManager.h"
#include "Misc/ScopedSlowTask.h"
#include "System/SaltAssetManagerStartupJob.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltAssetManager)

const FName FSaltBundles::Equipped("Equipped");

//////////////////////////////////////////////////////////////////////

static FAutoConsoleCommand CVarDumpLoadedAssets(
	TEXT("Salt.DumpLoadedAssets"),
	TEXT("Shows all assets that were loaded via the asset manager and are currently in memory."),
	FConsoleCommandDelegate::CreateStatic(USaltAssetManager::DumpLoadedAssets)
);

//////////////////////////////////////////////////////////////////////

#define STARTUP_JOB_WEIGHTED(JobFunc, JobWeight) StartupJobs.Add(FSaltAssetManagerStartupJob(#JobFunc, [this](const FSaltAssetManagerStartupJob& StartupJob, TSharedPtr<FStreamableHandle>& LoadHandle){JobFunc;}, JobWeight))
#define STARTUP_JOB(JobFunc) STARTUP_JOB_WEIGHTED(JobFunc, 1.f)

//////////////////////////////////////////////////////////////////////

USaltAssetManager::USaltAssetManager()
{
	DefaultPawnData = nullptr;
}

USaltAssetManager& USaltAssetManager::Get()
{
	check(GEngine);

	if (USaltAssetManager* Singleton = Cast<USaltAssetManager>(GEngine->AssetManager))
	{
		return *Singleton;
	}

	UE_LOG(LogSalt, Fatal, TEXT("Invalid AssetManagerClassName in DefaultEngine.ini.  It must be set to SaltAssetManager!"));

	// Fatal error above prevents this from being called.
	return *NewObject<USaltAssetManager>();
}

UObject* USaltAssetManager::SynchronousLoadAsset(const FSoftObjectPath& AssetPath)
{
	if (AssetPath.IsValid())
	{
		TUniquePtr<FScopeLogTime> LogTimePtr;

		if (ShouldLogAssetLoads())
		{
			LogTimePtr = MakeUnique<FScopeLogTime>(*FString::Printf(TEXT("Synchronously loaded asset [%s]"), *AssetPath.ToString()), nullptr, FScopeLogTime::ScopeLog_Seconds);
		}

		if (UAssetManager::IsInitialized())
		{
			return UAssetManager::GetStreamableManager().LoadSynchronous(AssetPath, false);
		}

		// Use LoadObject if asset manager isn't ready yet.
		return AssetPath.TryLoad();
	}

	return nullptr;
}

bool USaltAssetManager::ShouldLogAssetLoads()
{
	static bool bLogAssetLoads = FParse::Param(FCommandLine::Get(), TEXT("LogAssetLoads"));
	return bLogAssetLoads;
}

void USaltAssetManager::AddLoadedAsset(const UObject* Asset)
{
	if (ensureAlways(Asset))
	{
		FScopeLock LoadedAssetsLock(&LoadedAssetsCritical);
		LoadedAssets.Add(Asset);
	}
}

void USaltAssetManager::DumpLoadedAssets()
{
	UE_LOG(LogSalt, Log, TEXT("========== Start Dumping Loaded Assets =========="));

	for (const UObject* LoadedAsset : Get().LoadedAssets)
	{
		UE_LOG(LogSalt, Log, TEXT("  %s"), *GetNameSafe(LoadedAsset));
	}

	UE_LOG(LogSalt, Log, TEXT("... %d assets in loaded pool"), Get().LoadedAssets.Num());
	UE_LOG(LogSalt, Log, TEXT("========== Finish Dumping Loaded Assets =========="));
}

void USaltAssetManager::StartInitialLoading()
{
	SCOPED_BOOT_TIMING("USaltAssetManager::StartInitialLoading");

	// This does all of the scanning, need to do this now even if loads are deferred
	Super::StartInitialLoading();

	STARTUP_JOB(InitializeGameplayCueManager());

	{
		// Load base game data asset
		STARTUP_JOB_WEIGHTED(GetGameData(), 25.f);
	}

	// The two Salt base meshes can begin precaching before their shared blue
	// instances finish PostLoad on a warm packaged start. Resolve the parent
	// first, then its children, before streaming the coastal experience.
	if (FApp::CanEverRender() && FPlatformProperties::RequiresCookedData())
	{
		for (const TCHAR* Variant : {TEXT("Manny/MI_Manny_01_Blue"), TEXT("Manny/MI_Manny_02_Blue"),
			TEXT("Quinn/MI_Quinn_01_Blue"), TEXT("Quinn/MI_Quinn_02_Blue")})
		{
			const FString Path = FString(TEXT("/Game/Characters/Heroes/Mannequin/Materials/Instances/")) + Variant;
			const auto* Instance = GetAsset(TSoftObjectPtr<UMaterialInstanceConstant>(FSoftObjectPath(Path + TEXT(".") + FPaths::GetCleanFilename(Path))));
			ensureAlwaysMsgf(Instance && Instance->GetUsageByFlag(MATUSAGE_SkeletalMesh) && Instance->GetUsageByFlag(MATUSAGE_Nanite),
				TEXT("Character material is missing its cooked shader flags: %s"), Variant);
		}
	}

	// Run all the queued up startup jobs
	DoAllStartupJobs();
}

void USaltAssetManager::InitializeGameplayCueManager()
{
	SCOPED_BOOT_TIMING("USaltAssetManager::InitializeGameplayCueManager");

	USaltGameplayCueManager* GCM = USaltGameplayCueManager::Get();
	check(GCM);
	GCM->LoadAlwaysLoadedCues();
}


const USaltGameData& USaltAssetManager::GetGameData()
{
	return GetOrLoadTypedGameData<USaltGameData>(SaltGameDataPath);
}

const USaltPawnData* USaltAssetManager::GetDefaultPawnData() const
{
	return GetAsset(DefaultPawnData);
}

UPrimaryDataAsset* USaltAssetManager::LoadGameDataOfClass(TSubclassOf<UPrimaryDataAsset> DataClass, const TSoftObjectPtr<UPrimaryDataAsset>& DataClassPath, FPrimaryAssetType PrimaryAssetType)
{
	UPrimaryDataAsset* Asset = nullptr;

	DECLARE_SCOPE_CYCLE_COUNTER(TEXT("Loading GameData Object"), STAT_GameData, STATGROUP_LoadTime);
	if (!DataClassPath.IsNull())
	{
#if WITH_EDITOR
		FScopedSlowTask SlowTask(0, FText::Format(NSLOCTEXT("SaltEditor", "BeginLoadingGameDataTask", "Loading GameData {0}"), FText::FromName(DataClass->GetFName())));
		const bool bShowCancelButton = false;
		const bool bAllowInPIE = true;
		SlowTask.MakeDialog(bShowCancelButton, bAllowInPIE);
#endif
		UE_LOG(LogSalt, Log, TEXT("Loading GameData: %s ..."), *DataClassPath.ToString());
		SCOPE_LOG_TIME_IN_SECONDS(TEXT("    ... GameData loaded!"), nullptr);

		// This can be called recursively in the editor because it is called on demand from PostLoad so force a sync load for primary asset and async load the rest in that case
		if (GIsEditor)
		{
			Asset = DataClassPath.LoadSynchronous();
			LoadPrimaryAssetsWithType(PrimaryAssetType);
		}
		else
		{
			TSharedPtr<FStreamableHandle> Handle = LoadPrimaryAssetsWithType(PrimaryAssetType);
			if (Handle.IsValid())
			{
				Handle->WaitUntilComplete(0.0f, false);

				// This should always work
				Asset = Cast<UPrimaryDataAsset>(Handle->GetLoadedAsset());
			}
		}
	}

	if (Asset)
	{
		GameDataMap.Add(DataClass, Asset);
	}
	else
	{
		// It is not acceptable to fail to load any GameData asset. It will result in soft failures that are hard to diagnose.
		UE_LOG(LogSalt, Fatal, TEXT("Failed to load GameData asset at %s. Type %s. This is not recoverable and likely means you do not have the correct data to run %s."), *DataClassPath.ToString(), *PrimaryAssetType.ToString(), FApp::GetProjectName());
	}

	return Asset;
}


void USaltAssetManager::DoAllStartupJobs()
{
	SCOPED_BOOT_TIMING("USaltAssetManager::DoAllStartupJobs");
	const double AllStartupJobsStartTime = FPlatformTime::Seconds();

	if (IsRunningDedicatedServer())
	{
		// No need for periodic progress updates, just run the jobs
		for (const FSaltAssetManagerStartupJob& StartupJob : StartupJobs)
		{
			StartupJob.DoJob();
		}
	}
	else
	{
		if (StartupJobs.Num() > 0)
		{
			float TotalJobValue = 0.0f;
			for (const FSaltAssetManagerStartupJob& StartupJob : StartupJobs)
			{
				TotalJobValue += StartupJob.JobWeight;
			}

			float AccumulatedJobValue = 0.0f;
			for (FSaltAssetManagerStartupJob& StartupJob : StartupJobs)
			{
				const float JobValue = StartupJob.JobWeight;
				StartupJob.SubstepProgressDelegate.BindLambda([This = this, AccumulatedJobValue, JobValue, TotalJobValue](float NewProgress)
					{
						const float SubstepAdjustment = FMath::Clamp(NewProgress, 0.0f, 1.0f) * JobValue;
						const float OverallPercentWithSubstep = (AccumulatedJobValue + SubstepAdjustment) / TotalJobValue;

						This->UpdateInitialGameContentLoadPercent(OverallPercentWithSubstep);
					});

				StartupJob.DoJob();

				StartupJob.SubstepProgressDelegate.Unbind();

				AccumulatedJobValue += JobValue;

				UpdateInitialGameContentLoadPercent(AccumulatedJobValue / TotalJobValue);
			}
		}
		else
		{
			UpdateInitialGameContentLoadPercent(1.0f);
		}
	}

	StartupJobs.Empty();

	UE_LOG(LogSalt, Display, TEXT("All startup jobs took %.2f seconds to complete"), FPlatformTime::Seconds() - AllStartupJobsStartTime);
}

void USaltAssetManager::UpdateInitialGameContentLoadPercent(float GameContentPercent)
{
	// Could route this to the early startup loading screen
}

#if WITH_EDITOR
void USaltAssetManager::PreBeginPIE(bool bStartSimulate)
{
	Super::PreBeginPIE(bStartSimulate);

	{
		FScopedSlowTask SlowTask(0, NSLOCTEXT("SaltEditor", "BeginLoadingPIEData", "Loading PIE Data"));
		const bool bShowCancelButton = false;
		const bool bAllowInPIE = true;
		SlowTask.MakeDialog(bShowCancelButton, bAllowInPIE);

		const USaltGameData& LocalGameDataCommon = GetGameData();

		// Intentionally after GetGameData to avoid counting GameData time in this timer
		SCOPE_LOG_TIME_IN_SECONDS(TEXT("PreBeginPIE asset preloading complete"), nullptr);

		// You could add preloading of anything else needed for the experience we'll be using here
		// (e.g., by grabbing the default experience from the world settings + the experience override in developer settings)
	}
}
#endif

#if WITH_EDITOR
void USaltAssetManager::ModifyCook(TConstArrayView<const ITargetPlatform*> Platforms, TArray<FName>& ToCook, TArray<FName>& NeverCook)
{
	Super::ModifyCook(Platforms,ToCook,NeverCook);
	for (const auto& Garment : ARylraOperator::PatrolKit())
		ToCook.AddUnique(Garment.GetLongPackageFName());
	for (const TCHAR* Appearance : RylraTraders::Appearances)
		ToCook.AddUnique(FSoftObjectPath(Appearance).GetLongPackageFName());
	ToCook.AddUnique(FSoftObjectPath(RylraTraders::ActorClass).GetLongPackageFName());
	for (const auto Clip : {EOutlandsDealerGesture::ThumbsUp, EOutlandsDealerGesture::TaDa})
		ToCook.AddUnique(FSoftObjectPath(UOutlandsDealerBarks::GestureAnimationPath(Clip)).GetLongPackageFName());
}
#endif
