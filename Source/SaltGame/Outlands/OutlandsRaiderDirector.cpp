#include "Outlands/OutlandsRaiderDirector.h"

#include "AbilitySystem/SaltAbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Character/SaltHealthComponent.h"
#include "Character/SaltPawnExtensionComponent.h"
#include "Cosmetics/SaltControllerComponent_CharacterParts.h"
#include "Rylra/RylraOperator.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameModes/SaltGameMode.h"
#include "GameplayAbilitySpec.h"
#include "GameplayEffect.h"
#include "GameplayTagContainer.h"
#include "HAL/IConsoleManager.h"
#include "Inventory/SaltInventoryItemDefinition.h"
#include "Kismet/GameplayStatics.h"
#include "SaltGameplayTags.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsCoast.h"
#include "Outlands/OutlandsDropSite.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsRaiderController.h"
#include "Outlands/OutlandsRunTypes.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSoundscapeComponent.h"
#include "Player/SaltPlayerState.h"
#include "Sound/SoundBase.h"
#include "System/SaltAssetManager.h"
#include "System/SaltGameData.h"
#include "Teams/SaltTeamAgentInterface.h"
#include "Teams/SaltTeamSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsRaiderDirector)

static TAutoConsoleVariable<int32> CVarOutlandsThreat(
	TEXT("Outlands.Threat"), 0,
	TEXT("1 enables coastal raiders (patrols, camp raids, stash drops). The coastal game mode enables these by default. Also -OutlandsThreat=1 on the command line."));

namespace OutlandsThreat
{
	constexpr float SiteClearance = 1200.0f;   // never spawn this close to a stall or the extraction pad
	constexpr float PlayerClearance = 800.0f;  // nor on top of the player
	constexpr float PatrolMinRadius = 3500.0f;
	constexpr float PatrolMaxRadius = 5500.0f;
	constexpr float CampRaidInland = 3500.0f;  // land lies at -Y of the shoreline
	constexpr int32 FallbackRaiderTeam = 200;  // used only when the experience registered no second team
	constexpr double DyingGraceSeconds = 10.0; // destroy a dead raider's controller after this even if the pawn lingers
	// Loaded asynchronously the moment threat turns on (never per spawn, never synchronously).
	static const TCHAR* AutoRespawnPath = TEXT("/ShooterCore/Game/Respawn/GA_AutoRespawn.GA_AutoRespawn_C");
	static const TCHAR* CosmeticPickerPath = TEXT("/Game/Characters/Cosmetics/B_PickRandomCharacter.B_PickRandomCharacter_C");
	static const TCHAR* RaidAlarmPath = TEXT("/Game/Audio/Sounds/SFX/Salt_ControlPoint_CapturedByEnemy_01.Salt_ControlPoint_CapturedByEnemy_01");
	// Construction fixtures the headless suites place; patrols keep clear of them.
	static const FVector Fixtures[] = { FVector(-2700.0f, -4800.0f, 0.0f), FVector(-4100.0f, -5700.0f, 0.0f) };
}

UOutlandsRaiderDirector::UOutlandsRaiderDirector(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickInterval = 0.5f;
	// The base class never spawns on its own: ServerCreateBots is a no-op and the director paces patrols itself.
	NumBotsToCreate = 0;
	BotControllerClass = AOutlandsRaiderController::StaticClass();
	RandomBotNames = { TEXT("Dock Rat"), TEXT("Cutter"), TEXT("Salt"), TEXT("Brine"), TEXT("Haskett"), TEXT("Reef") };
}

void UOutlandsRaiderDirector::BeginPlay()
{
	Super::BeginPlay(); // registers the experience-loaded callback -> ServerCreateBots_Implementation
	int32 Value = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("OutlandsThreat="), Value))
	{
		bThreatEnabled = Value != 0;
	}
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this))
	{
		RunEndHandle = Bus->OnRunEnded.AddUObject(this, &ThisClass::HandleRunEnded);
	}
	if (IsThreatEnabled()) PreloadThreatAssets();
}

void UOutlandsRaiderDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnRunEnded.Remove(RunEndHandle);
	RunEndHandle.Reset();
	if (PreloadHandle.IsValid())
	{
		PreloadHandle->ReleaseHandle();
		PreloadHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void UOutlandsRaiderDirector::ServerCreateBots_Implementation()
{
	// Experience loaded (teams, pawn data and ability sets exist). Intentionally spawns nothing and does no
	// world queries: with threat off the director costs nothing beyond its 0.5 s empty tick.
	bExperienceReady = true;
	RemainingBotNames = RandomBotNames;
}

bool UOutlandsRaiderDirector::IsThreatEnabled() const
{
	return bThreatEnabled || CVarOutlandsThreat.GetValueOnGameThread() > 0;
}

void UOutlandsRaiderDirector::SetThreatEnabled(bool bEnabled)
{
	if (bThreatEnabled == bEnabled) return;
	bThreatEnabled = bEnabled;
	UE_LOG(LogTemp, Display, TEXT("[Outlands threat] SetThreatEnabled(%d)"), bEnabled ? 1 : 0);
	if (!IsThreatEnabled()) DespawnAllRaiders();
	else
	{
		PreloadThreatAssets();
		if (GetWorld() && NextPatrolAt < 0.0)
		{
			const AOutlandsGameMode* Mode = GetOutlandsGameMode();
			NextPatrolAt = GetWorld()->GetTimeSeconds() + FMath::Lerp(PatrolIntervalCalm, PatrolIntervalHot, Mode ? Mode->GetHeat() : 0.0f);
		}
	}
}

void UOutlandsRaiderDirector::SetPatrolsPaused(bool bPaused)
{
	bPatrolsPaused = bPaused;
}

AOutlandsGameMode* UOutlandsRaiderDirector::GetOutlandsGameMode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<AOutlandsGameMode>() : nullptr;
}

APawn* UOutlandsRaiderDirector::GetPlayerPawn() const
{
	const auto* Mode = GetOutlandsGameMode();
	const auto* Player = Mode ? Mode->ActiveSurvivor() : nullptr;
	return Player ? Player->GetPawn() : nullptr;
}

void UOutlandsRaiderDirector::PreloadThreatAssets()
{
	if (bAssetsRequested) return;
	bAssetsRequested = true;
	TArray<FSoftObjectPath> Paths;
	Paths.Append(ARylraOperator::PatrolKit());
	if (RaiderWeaponDefinition.IsValid()) Paths.Add(FSoftObjectPath(RaiderWeaponDefinition.ToString()));
	if (RaiderRifleDefinition.IsValid()) Paths.Add(FSoftObjectPath(RaiderRifleDefinition.ToString()));
	Paths.Add(FSoftObjectPath(OutlandsThreat::AutoRespawnPath));
	Paths.Add(FSoftObjectPath(OutlandsThreat::CosmeticPickerPath));
	Paths.Add(FSoftObjectPath(OutlandsThreat::RaidAlarmPath));
	PreloadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleThreatAssetsLoaded), FStreamableManager::DefaultAsyncLoadPriority, false, false, TEXT("OutlandsThreatAssets"));
	if (!PreloadHandle.IsValid()) HandleThreatAssetsLoaded();
}

void UOutlandsRaiderDirector::HandleThreatAssetsLoaded()
{
	RaiderWeapon = Cast<UClass>(FSoftObjectPath(RaiderWeaponDefinition.ToString()).ResolveObject());
	RaiderRifle = Cast<UClass>(FSoftObjectPath(RaiderRifleDefinition.ToString()).ResolveObject());
	AutoRespawnClass = Cast<UClass>(FSoftObjectPath(OutlandsThreat::AutoRespawnPath).ResolveObject());
	CosmeticPickerClass = Cast<UClass>(FSoftObjectPath(OutlandsThreat::CosmeticPickerPath).ResolveObject());
	RaidAlarm = Cast<USoundBase>(FSoftObjectPath(OutlandsThreat::RaidAlarmPath).ResolveObject());
	bAssetsLoaded = RaiderWeapon != nullptr;
	if (!RaiderWeapon) UE_LOG(LogTemp, Warning, TEXT("[Outlands threat] Raider weapon definition missing: %s"), *RaiderWeaponDefinition.ToString());
	UE_LOG(LogTemp, Display, TEXT("[Outlands threat] Assets ready: pistol %d, rifle %d, auto-respawn %d, cosmetics %d, alarm %d"),
		RaiderWeapon != nullptr, RaiderRifle != nullptr, AutoRespawnClass != nullptr, CosmeticPickerClass != nullptr, RaidAlarm != nullptr);
}

TSubclassOf<USaltInventoryItemDefinition> UOutlandsRaiderDirector::ChooseRaiderWeapon(const AOutlandsGameMode* Mode) const
{
	if (Mode && RaiderRifle && Mode->GetRunNumber() >= RifleFromRun) return RaiderRifle;
	return RaiderWeapon;
}

FString UOutlandsRaiderDirector::GetWeaponClassNameForRun() const
{
	const TSubclassOf<USaltInventoryItemDefinition> Definition = ChooseRaiderWeapon(GetOutlandsGameMode());
	return Definition ? Definition->GetName() : FString();
}

int32 UOutlandsRaiderDirector::GetPlayerTeamId() const
{
	const auto* Mode = GetOutlandsGameMode();
	const auto* Player = Mode ? Mode->ActiveSurvivor() : nullptr;
	const ASaltPlayerState* PlayerState = Player ? Player->GetPlayerState<ASaltPlayerState>() : nullptr;
	return PlayerState ? GenericTeamIdToInteger(PlayerState->GetGenericTeamId()) : INDEX_NONE;
}

int32 UOutlandsRaiderDirector::GetRaiderTeamId() const
{
	const int32 PlayerTeam = GetPlayerTeamId();
	if (const USaltTeamSubsystem* Teams = GetWorld() ? GetWorld()->GetSubsystem<USaltTeamSubsystem>() : nullptr)
	{
		TArray<int32> Ids = Teams->GetTeamIDs();
		Ids.Sort();
		for (const int32 Id : Ids)
		{
			if (Id != PlayerTeam && Id != INDEX_NONE) return Id;
		}
	}
	return OutlandsThreat::FallbackRaiderTeam;
}

// ---------------------------------------------------------------------------
// World queries
// ---------------------------------------------------------------------------

FVector UOutlandsRaiderDirector::GroundedLocation(const FVector& Candidate) const
{
	FHitResult Hit;
	const FVector Start = Candidate + FVector(0.0f, 0.0f, 1500.0f);
	const FVector End = Candidate - FVector(0.0f, 0.0f, 5000.0f);
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility))
	{
		return Hit.ImpactPoint + FVector(0.0f, 0.0f, 110.0f);
	}
	return Candidate;
}

bool UOutlandsRaiderDirector::FindClearSpot(const FVector& Center, float MinRadius, float MaxRadius, const FVector& PreferredDirection, FVector& OutLocation) const
{
	UWorld* World = GetWorld();
	if (!World) return false;
	const UClass* LandscapeClass = FindObject<UClass>(nullptr, TEXT("/Script/Landscape.LandscapeProxy"));
	TArray<FVector> Avoid;
	for (TActorIterator<AOutlandsSite> It(World); It; ++It)
	{
		if (Cast<AOutlandsTraderSite>(*It) || Cast<AOutlandsExtractionSite>(*It)) Avoid.Add(It->GetActorLocation());
	}
	for (const FVector& Fixture : OutlandsThreat::Fixtures) Avoid.Add(Fixture);
	const APawn* Player = GetPlayerPawn();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OutlandsRaiderSpawn), false);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(40.0f, 90.0f);
	const int32 Rings = MaxRadius > MinRadius + 1.0f ? 6 : 1;
	const int32 Samples = 12;
	const float BaseAngle = PreferredDirection.IsNearlyZero() ? FMath::FRandRange(0.0f, 2.0f * PI) : FMath::Atan2(PreferredDirection.Y, PreferredDirection.X);
	for (int32 Ring = 0; Ring < Rings; ++Ring)
	{
		const float Radius = Rings > 1 ? FMath::Lerp(MinRadius, MaxRadius, Ring / static_cast<float>(Rings - 1)) : MaxRadius;
		for (int32 Sample = 0; Sample < Samples; ++Sample)
		{
			// Alternate left/right of the preferred heading so the first clear spot is the closest to it.
			const float Offset = ((Sample + 1) / 2) * (Sample % 2 == 1 ? 1.0f : -1.0f) * (2.0f * PI / Samples);
			const float Angle = BaseAngle + Offset;
			const FVector Candidate = Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * Radius;
			if (OutlandsCoast::IsWater(GetWorld(), Candidate)) continue;
			bool bClear = true;
			for (const FVector& Point : Avoid)
			{
				if (FVector::DistSquared2D(Candidate, Point) < FMath::Square(OutlandsThreat::SiteClearance)) { bClear = false; break; }
			}
			if (!bClear) continue;
			if (Player && FVector::DistSquared2D(Candidate, Player->GetActorLocation()) < FMath::Square(OutlandsThreat::PlayerClearance)) continue;
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Candidate + FVector(0, 0, 3000), Candidate - FVector(0, 0, 5000), ECC_Visibility, Query)) continue;
			if (Hit.ImpactNormal.Z < 0.8f || Hit.ImpactPoint.Z < -40.0f) continue;
			if (LandscapeClass && (!Hit.GetActor() || !Hit.GetActor()->IsA(LandscapeClass))) continue;
			const FVector Spot = Hit.ImpactPoint + FVector(0, 0, 100.0f);
			if (World->OverlapBlockingTestByChannel(Spot, FQuat::Identity, ECC_Pawn, Capsule, Query)) continue;
			OutLocation = Spot;
			return true;
		}
	}
	return false;
}

void UOutlandsRaiderDirector::BuildWaypoints()
{
	UWorld* World = GetWorld();
	if (!World) return;
	Waypoints.Reset();
	TArray<const AOutlandsTraderSite*> Stalls;
	for (TActorIterator<AOutlandsTraderSite> It(World); It; ++It) Stalls.Add(*It);
	Stalls.Sort([](const AOutlandsTraderSite& A, const AOutlandsTraderSite& B) { return A.DealerIndex < B.DealerIndex; });
	// Loop: yard stall -> pier -> tide stall -> camp clearing -> grove stall. Stops sit beside the stalls, not on them.
	auto AddStop = [this, World](const FVector& Desired)
	{
		FVector Spot;
		if (FindClearSpot(Desired, 0.0f, 900.0f, FVector::ZeroVector, Spot)) Waypoints.Add(Spot);
		else Waypoints.Add(GroundedLocation(Desired));
	};
	if (Stalls.IsValidIndex(0)) AddStop(Stalls[0]->GetActorLocation() + FVector(600, -600, 0));
	AddStop(FVector(0.0f, 4000.0f, 150.0f));
	if (Stalls.IsValidIndex(1)) AddStop(Stalls[1]->GetActorLocation() + FVector(-700, -500, 0));
	AddStop(FVector(-500.0f, -1100.0f, 150.0f));
	if (Stalls.IsValidIndex(2)) AddStop(Stalls[2]->GetActorLocation() + FVector(700, 600, 0));
	UE_LOG(LogTemp, Display, TEXT("[Outlands threat] %d patrol waypoints"), Waypoints.Num());
}

AActor* UOutlandsRaiderDirector::FindCampStorageNear(const FVector& From, float Range) const
{
	AActor* Best = nullptr;
	float BestDistance = FMath::Square(Range);
	for (TActorIterator<AOutlandsBuilding> It(GetWorld()); It; ++It)
	{
		if (It->IsPreview() || It->GetRecord().Piece != EOutlandsBuildPiece::Storage) continue;
		const float Distance = FVector::DistSquared2D(It->GetActorLocation(), From);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = *It;
		}
	}
	return Best;
}

// ---------------------------------------------------------------------------
// Spawning
// ---------------------------------------------------------------------------

void UOutlandsRaiderDirector::StripAutoRespawn(ASaltPlayerState* PlayerState) const
{
	USaltAbilitySystemComponent* ASC = PlayerState ? PlayerState->GetSaltAbilitySystemComponent() : nullptr;
	if (!ASC) return;
	// The experience's ability set already holds this class in memory; FindObject never loads.
	UClass* AutoRespawn = AutoRespawnClass ? AutoRespawnClass.Get() : FindObject<UClass>(nullptr, OutlandsThreat::AutoRespawnPath);
	if (!AutoRespawn) return;
	if (FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(AutoRespawn))
	{
		ASC->ClearAbility(Spec->Handle);
	}
}

AOutlandsRaiderController* UOutlandsRaiderDirector::SpawnRaiderAt(const FVector& Location, float Yaw)
{
	UWorld* World = GetWorld();
	ASaltGameMode* GameMode = GetGameMode<ASaltGameMode>();
	if (!World || !GameMode || !bExperienceReady) return nullptr;
	FActorSpawnParameters SpawnInfo;
	SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnInfo.OverrideLevel = GetComponentLevel();
	SpawnInfo.ObjectFlags |= RF_Transient;
	AOutlandsRaiderController* Controller = World->SpawnActor<AOutlandsRaiderController>(AOutlandsRaiderController::StaticClass(), Location, FRotator(0.0f, Yaw, 0.0f), SpawnInfo);
	if (!Controller) return nullptr;
#if WITH_SERVER_CODE
	if (Controller->PlayerState) Controller->PlayerState->SetPlayerName(CreateBotName(Controller->PlayerState->GetPlayerId()));
#endif
	// Team creation hands the bot the least-populated team; raiders are always the other side.
	GameMode->GenericPlayerInitialization(Controller);
	if (ASaltPlayerState* PlayerState = Controller->GetPlayerState<ASaltPlayerState>())
	{
		PlayerState->SetGenericTeamId(IntegerToGenericTeamId(GetRaiderTeamId()));
		StripAutoRespawn(PlayerState);
	}
	const FTransform SpawnTransform(FRotator(0.0f, Yaw, 0.0f), Location);
	GameMode->RestartPlayerAtTransform(Controller, SpawnTransform);
	APawn* Pawn = Controller->GetPawn();
	if (!Pawn)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Outlands threat] Raider pawn failed to spawn at %s"), *Location.ToCompactString());
		Controller->Destroy();
		return nullptr;
	}
	if (USaltPawnExtensionComponent* Extension = USaltPawnExtensionComponent::FindPawnExtensionComponent(Pawn))
	{
		Extension->CheckDefaultInitialization();
	}
	// Cosmetics: the experience adds B_PickRandomCharacter to controllers; fall back to it explicitly if the row missed bots.
	if (!Controller->FindComponentByClass<USaltControllerComponent_CharacterParts>())
	{
		UClass* Picker = CosmeticPickerClass ? CosmeticPickerClass.Get() : FindObject<UClass>(nullptr, OutlandsThreat::CosmeticPickerPath);
		if (Picker && Picker->IsChildOf(UActorComponent::StaticClass()))
		{
			Controller->AddComponentByClass(Picker, false, FTransform::Identity, false);
		}
	}
	ARylraOperator::Equip(Controller);
	if (USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(Pawn))
	{
		Health->OnDeathStarted.AddUniqueDynamic(this, &ThisClass::HandleRaiderDeathStarted);
		Health->OnDeathFinished.AddUniqueDynamic(this, &ThisClass::HandleRaiderDeathFinished);
	}
	if (Waypoints.IsEmpty()) BuildWaypoints();
	Controller->SetWaypoints(Waypoints);
	Controller->EnsureArmed(ChooseRaiderWeapon(GetOutlandsGameMode())); // retried from TickComponent until the equipment manager and the item class are ready
	Raiders.Add(Controller);
	SpawnedBotList.Add(Controller);
	++SpawnedThisRun;
	UE_LOG(LogTemp, Display, TEXT("[Outlands threat] Raider %s spawned at %s (team %d, player team %d)"),
		Controller->PlayerState ? *Controller->PlayerState->GetPlayerName() : TEXT("?"), *Location.ToCompactString(), GetRaiderTeamId(), GetPlayerTeamId());
	return Controller;
}

int32 UOutlandsRaiderDirector::SpawnSquad(const FVector& Anchor, int32 Count, float MinRadius, float MaxRadius, const FVector& PreferredDirection)
{
	if (!IsThreatEnabled() || !bExperienceReady || !GetWorld()) return 0;
	Count = FMath::Clamp(Count, 1, 3);
	const int32 Room = MaxLiveRaiders - GetRaiderCount();
	if (Room <= 0) return 0;
	Count = FMath::Min(Count, Room);
	FVector First;
	if (!FindClearSpot(Anchor, MinRadius, MaxRadius, PreferredDirection, First))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Outlands threat] No clear ground for a squad around %s"), *Anchor.ToCompactString());
		return 0;
	}
	const APawn* Player = GetPlayerPawn();
	int32 Spawned = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FVector Spot = First;
		if (Index > 0 && !FindClearSpot(First, 150.0f, 450.0f, FVector::ZeroVector, Spot)) Spot = First + FVector(120.0f * Index, 90.0f * Index, 0.0f);
		const FVector Face = Player ? (Player->GetActorLocation() - Spot) : (Anchor - Spot);
		if (SpawnRaiderAt(Spot, Face.Rotation().Yaw)) ++Spawned;
	}
	return Spawned;
}

int32 UOutlandsRaiderDirector::SpawnPatrolAt(FVector Location, int32 Count)
{
	return SpawnSquad(Location, Count, 0.0f, 900.0f, FVector::ZeroVector);
}

int32 UOutlandsRaiderDirector::SpawnPatrolNearPlayer(int32 Count)
{
	const APawn* Player = GetPlayerPawn();
	if (!Player) return 0;
	const FVector From = Player->GetActorLocation();
	const FVector Velocity = Player->GetVelocity();
	FVector Heading = Velocity.SizeSquared2D() > 100.0f ? Velocity.GetSafeNormal2D() : Player->GetActorForwardVector().GetSafeNormal2D();
	// Bias toward the stall the player is heading to, so the patrol is between them and their money.
	const AOutlandsTraderSite* Destination = nullptr;
	float BestScore = -2.0f;
	for (TActorIterator<AOutlandsTraderSite> It(GetWorld()); It; ++It)
	{
		const FVector ToStall = It->GetActorLocation() - From;
		if (ToStall.SizeSquared2D() > FMath::Square(9000.0f) || ToStall.SizeSquared2D() < FMath::Square(1500.0f)) continue;
		const float Score = FVector::DotProduct(ToStall.GetSafeNormal2D(), Heading);
		if (Score > BestScore)
		{
			BestScore = Score;
			Destination = *It;
		}
	}
	if (Destination) Heading = (Destination->GetActorLocation() - From).GetSafeNormal2D();
	return SpawnSquad(From, Count, OutlandsThreat::PatrolMinRadius, OutlandsThreat::PatrolMaxRadius, Heading);
}

int32 UOutlandsRaiderDirector::ForceCampRaid()
{
	int32 Spawned = 0;
	TryCampRaid(GetOutlandsGameMode(), true, Spawned);
	return Spawned;
}

bool UOutlandsRaiderDirector::IsCampRaidReady() const
{
	const AOutlandsGameMode* Mode = GetOutlandsGameMode();
	const APawn* Player = GetPlayerPawn();
	if (!Mode || !Player || !GetWorld() || !IsThreatEnabled()) return false;
	if (Mode->GetHeat() <= CampRaidHeat || GetWorld()->GetTimeSeconds() - LastCampRaidAt < CampRaidCooldown) return false;
	return FindCampStorageNear(Player->GetActorLocation(), CampRaidRange) != nullptr;
}

bool UOutlandsRaiderDirector::TryCampRaid(AOutlandsGameMode* Mode, bool bForce, int32& OutSpawned)
{
	OutSpawned = 0;
	UWorld* World = GetWorld();
	APawn* Player = GetPlayerPawn();
	if (!World || !Mode || !Player || !IsThreatEnabled()) return false;
	const double Now = World->GetTimeSeconds();
	if (!bForce && (Mode->GetHeat() <= CampRaidHeat || Now - LastCampRaidAt < CampRaidCooldown)) return false;
	const AActor* Storage = FindCampStorageNear(Player->GetActorLocation(), CampRaidRange);
	if (!Storage && !bForce) return false;
	const FVector Camp = Storage ? Storage->GetActorLocation() : Player->GetActorLocation();
	const FVector Inland = Camp + FVector(0.0f, -OutlandsThreat::CampRaidInland, 0.0f);
	const int32 Size = 2 + (Mode->GetHeat() > 0.8f ? 1 : 0);
	OutSpawned = SpawnSquad(Inland, Size, 0.0f, 1500.0f, FVector::ZeroVector);
	if (OutSpawned <= 0) return false;
	LastCampRaidAt = Now;
	++CampRaids;
	AddIncident(0.15f);
	if (AOutlandsPlayerController* Controller = GetOutlandsGameMode() ? GetOutlandsGameMode()->ActiveSurvivor() : nullptr)
	{
		Controller->ShowNotice(TEXT("RAID: raiders are moving on your camp."), EOutlandsNoticeKind::Warning, 6.0f);
	}
	if (RaidAlarm) UGameplayStatics::PlaySound2D(this, RaidAlarm);
	UE_LOG(LogTemp, Display, TEXT("[Outlands threat] Camp raid: %d raiders inland of %s"), OutSpawned, *Camp.ToCompactString());
	return true;
}

void UOutlandsRaiderDirector::DespawnAllRaiders()
{
	TArray<TObjectPtr<AOutlandsRaiderController>> All = Raiders;
	All.Append(Dying);
	Raiders.Reset();
	Dying.Reset();
	DyingSince.Reset();
	for (AOutlandsRaiderController* Controller : All)
	{
		if (!IsValid(Controller)) continue;
		SpawnedBotList.Remove(Controller);
		Controller->SetDead();
		if (APawn* Pawn = Controller->GetPawn())
		{
			Controller->UnPossess();
			Pawn->Destroy();
		}
		Controller->Destroy();
	}
}

void UOutlandsRaiderDirector::AddIncident(float Amount)
{
	Incident = FMath::Clamp(Incident + Amount, 0.0f, 1.0f);
	bIncidentSeeded = true;
}

// ---------------------------------------------------------------------------
// Death, drops, bounty
// ---------------------------------------------------------------------------

void UOutlandsRaiderDirector::SpawnDrop(const FVector& Where, AOutlandsGameMode* Mode)
{
	UWorld* World = GetWorld();
	if (!World) return;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	AOutlandsDropSite* Drop = World->SpawnActor<AOutlandsDropSite>(AOutlandsDropSite::StaticClass(), GroundedLocation(Where), FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f), Params);
	if (!Drop) return;
	int32 GoodIndex = INDEX_NONE;
	int32 Units = 0;
	FString GoodName;
	if (Mode && Mode->IsEventShortage() && Mode->GetGoods().IsValidIndex(Mode->GetEventGoodIndex()))
	{
		GoodIndex = Mode->GetEventGoodIndex();
		Units = FMath::RandRange(0, 2);
		GoodName = Mode->GetGoods()[GoodIndex].Name.ToString();
	}
	Drop->ConfigurePayload(FMath::RandRange(4, 8), FMath::RandRange(0, 1), FMath::RandRange(10, 25), GoodIndex, Units, GoodName);
	++DropsSpawned;
}

void UOutlandsRaiderDirector::HandleRaiderDeathStarted(AActor* OwningActor)
{
	APawn* Pawn = Cast<APawn>(OwningActor);
	if (!Pawn) return;
	AOutlandsRaiderController* Controller = Cast<AOutlandsRaiderController>(Pawn->GetController());
	if (Controller)
	{
		Controller->SetDead();
		if (Raiders.Remove(Controller) > 0)
		{
			Dying.Add(Controller);
			DyingSince.Add(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
		}
	}
	++Kills;
	AddIncident(0.2f);
	AOutlandsGameMode* Mode = GetOutlandsGameMode();
	const FVector Where = Pawn->GetActorLocation();
	if (Mode) Mode->AddRaiderKill(Where); // ++RaidersDowned, bounty at extraction, OnRaiderKilled
	SpawnDrop(Where, Mode);
	UE_LOG(LogTemp, Display, TEXT("[Outlands threat] Raider down at %s (kills %d)"), *Where.ToCompactString(), Kills);
}

void UOutlandsRaiderDirector::HandleRaiderDeathFinished(AActor* OwningActor)
{
	// The Salt character destroys itself next tick; the controller follows from TickComponent once its pawn is gone.
	APawn* Pawn = Cast<APawn>(OwningActor);
	AOutlandsRaiderController* Controller = Pawn ? Cast<AOutlandsRaiderController>(Pawn->GetController()) : nullptr;
	if (Controller && !Dying.Contains(Controller))
	{
		Raiders.Remove(Controller);
		Dying.Add(Controller);
		DyingSince.Add(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
	}
}

void UOutlandsRaiderDirector::PruneRaiders()
{
	Raiders.RemoveAll([](const TObjectPtr<AOutlandsRaiderController>& Controller) { return !IsValid(Controller); });
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	for (int32 Index = Dying.Num() - 1; Index >= 0; --Index)
	{
		AOutlandsRaiderController* Controller = Dying[Index];
		const bool bTimedOut = DyingSince.IsValidIndex(Index) && Now - DyingSince[Index] > OutlandsThreat::DyingGraceSeconds;
		if (IsValid(Controller) && IsValid(Controller->GetPawn()) && !bTimedOut) continue;
		if (IsValid(Controller))
		{
			SpawnedBotList.Remove(Controller);
			if (APawn* Pawn = Controller->GetPawn())
			{
				Controller->UnPossess();
				if (IsValid(Pawn)) Pawn->Destroy();
			}
			Controller->Destroy();
		}
		Dying.RemoveAt(Index);
		if (DyingSince.IsValidIndex(Index)) DyingSince.RemoveAt(Index);
	}
}

bool UOutlandsRaiderDirector::DamageRaider(int32 Index, float Amount, bool bFromPlayer)
{
	AOutlandsRaiderController* Controller = GetRaider(Index);
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	USaltPawnExtensionComponent* Extension = USaltPawnExtensionComponent::FindPawnExtensionComponent(Pawn);
	USaltAbilitySystemComponent* TargetASC = Extension ? Extension->GetSaltAbilitySystemComponent() : nullptr;
	if (!TargetASC || Amount <= 0.0f) return false;
	UAbilitySystemComponent* SourceASC = TargetASC;
	if (bFromPlayer)
	{
		const APlayerController* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		const ASaltPlayerState* PlayerState = Player ? Player->GetPlayerState<ASaltPlayerState>() : nullptr;
		SourceASC = PlayerState ? PlayerState->GetSaltAbilitySystemComponent() : nullptr;
		if (!SourceASC) return false;
	}
	const TSubclassOf<UGameplayEffect> DamageGE = USaltAssetManager::GetSubclass(USaltGameData::Get().DamageGameplayEffect_SetByCaller);
	if (!DamageGE) return false;
	// MakeEffectContext records the source owner (player state) as instigator and its avatar (pawn) as effect causer,
	// which is exactly what USaltDamageExecution feeds USaltTeamSubsystem::CanCauseDamage.
	FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(DamageGE, 1.0f, SourceASC->MakeEffectContext());
	if (!SpecHandle.IsValid()) return false;
	SpecHandle.Data->SetSetByCallerMagnitude(SaltGameplayTags::SetByCaller_Damage, Amount);
	SourceASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data, TargetASC);
	return true;
}

bool UOutlandsRaiderDirector::SetPlayerDamageImmune(bool bImmune)
{
	const APlayerController* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const ASaltPlayerState* PlayerState = Player ? Player->GetPlayerState<ASaltPlayerState>() : nullptr;
	USaltAbilitySystemComponent* ASC = PlayerState ? PlayerState->GetSaltAbilitySystemComponent() : nullptr;
	if (!ASC) return false;
	const FGameplayTag Immunity = FGameplayTag::RequestGameplayTag(TEXT("Gameplay.DamageImmunity"));
	if (bImmune) ASC->AddLooseGameplayTag(Immunity);
	else if (ASC->HasMatchingGameplayTag(Immunity)) ASC->RemoveLooseGameplayTag(Immunity);
	return true;
}

// ---------------------------------------------------------------------------
// Heat and scheduler
// ---------------------------------------------------------------------------

void UOutlandsRaiderDirector::UpdateHeat(float DeltaTime, AOutlandsGameMode* Mode)
{
	if (!Mode) return;
	const float Duration = FMath::Max(1.0f, Mode->GetRunDurationSeconds());
	const float Remaining = FMath::Clamp(Mode->GetRemainingRunSeconds(), 0.0f, Duration);
	const float Base = 0.35f * FMath::Clamp(Mode->GetCargoValue() / 600.0f, 0.0f, 1.0f) + 0.35f * (1.0f - Remaining / Duration);
	if (!bIncidentSeeded)
	{
		// Carry a restored save's heat forward as incident so a reload does not cool the coast.
		Incident = FMath::Clamp(Mode->GetHeat() - Base, 0.0f, 0.3f);
		bIncidentSeeded = true;
	}
	Incident = FMath::Max(0.0f, Incident - IncidentDecayPerSecond * DeltaTime);
	float Heat = Base + Incident;
	if (Remaining <= FinalMinutesSeconds) Heat = FMath::Max(Heat, FinalMinutesFloor);
	Mode->SetHeat(Heat);
}

void UOutlandsRaiderDirector::UpdateScheduler(AOutlandsGameMode* Mode)
{
	UWorld* World = GetWorld();
	if (!World || !Mode || bPatrolsPaused || !bExperienceReady) return;
	const double Now = World->GetTimeSeconds();
	const float Heat = Mode->GetHeat();
	if (NextPatrolAt < 0.0) NextPatrolAt = Now + FMath::Lerp(PatrolIntervalCalm, PatrolIntervalHot, Heat);
	int32 RaidSpawned = 0;
	if (TryCampRaid(Mode, false, RaidSpawned))
	{
		NextPatrolAt = Now + FMath::Lerp(PatrolIntervalCalm, PatrolIntervalHot, Heat);
		return;
	}
	if (Now < NextPatrolAt) return;
	NextPatrolAt = Now + FMath::Lerp(PatrolIntervalCalm, PatrolIntervalHot, Heat);
	const float Elapsed = Mode->GetRunDurationSeconds() - Mode->GetRemainingRunSeconds();
	if (Mode->GetRunNumber() <= 1 && Elapsed < FirstRunGraceSeconds) return;
	if (GetRaiderCount() >= MaxLiveRaiders) return;
	const int32 Size = FMath::Clamp(1 + FMath::FloorToInt(Heat * 2.0f) + (Mode->GetRunNumber() >= 3 ? 1 : 0), 1, 3);
	SpawnPatrolNearPlayer(Size);
}

void UOutlandsRaiderDirector::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!HasAuthority() || !GetWorld()) return;
	PruneRaiders();
	if (!IsThreatEnabled())
	{
		if (Raiders.Num() > 0 || Dying.Num() > 0) DespawnAllRaiders();
		return;
	}
	if (!bAssetsRequested) PreloadThreatAssets(); // threat turned on through the CVar
	AOutlandsGameMode* Mode = GetOutlandsGameMode();
	if (Mode && Mode->IsHostedCamp() && !Mode->ActiveSurvivor()) return;
	// Late arming: the equipment manager, ability system and the async item class settle after RestartPlayerAtTransform.
	const TSubclassOf<USaltInventoryItemDefinition> Weapon = ChooseRaiderWeapon(Mode);
	for (AOutlandsRaiderController* Controller : Raiders)
	{
		if (IsValid(Controller) && !Controller->IsArmed())
		{
			if (Weapon) Controller->EnsureArmed(Weapon);
			StripAutoRespawn(Controller->GetPlayerState<ASaltPlayerState>());
		}
	}
	UpdateHeat(DeltaTime, Mode);
	UpdateScheduler(Mode);
	UpdateMusicThreat(Mode);
}

UOutlandsSoundscapeComponent* UOutlandsRaiderDirector::FindSoundscape()
{
	if (CachedSoundscape.IsValid()) return CachedSoundscape.Get();
	const APlayerController* PlayerController = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	UOutlandsSoundscapeComponent* Soundscape = PlayerController ? PlayerController->FindComponentByClass<UOutlandsSoundscapeComponent>() : nullptr;
	CachedSoundscape = Soundscape;
	return Soundscape;
}

void UOutlandsRaiderDirector::NotifyRaiderContact(float Level)
{
	if (!IsThreatEnabled()) return;
	Level = FMath::Clamp(Level, 0.0f, 1.0f);
	if (Level <= 0.0f) return;
	if (UOutlandsSoundscapeComponent* Soundscape = FindSoundscape()) Soundscape->SetThreatLevel(Level, MusicThreatHoldSeconds);
	LastMusicThreat = Level;
}

void UOutlandsRaiderDirector::UpdateMusicThreat(const AOutlandsGameMode* Mode)
{
	// Raiders drive WS4's music: sight and trigger pulls arrive through NotifyRaiderContact the moment they happen;
	// this 0.5 s sample only adds the tension of a raider that is merely nearby.
	const APawn* Player = GetPlayerPawn();
	UWorld* World = GetWorld();
	if (!Player || !World || Raiders.IsEmpty()) return;
	float Level = 0.0f;
	for (const AOutlandsRaiderController* Controller : Raiders)
	{
		if (!IsValid(Controller) || Controller->IsDead() || !IsValid(Controller->GetPawn())) continue;
		if (Controller->CanSeeTarget() || Controller->IsFiring())
		{
			Level = 1.0f;
			break;
		}
		if (FVector::DistSquared2D(Controller->GetPawn()->GetActorLocation(), Player->GetActorLocation()) < FMath::Square(MusicNearbyRange))
		{
			Level = FMath::Max(Level, MusicNearbyThreat);
		}
	}
	NotifyRaiderContact(Level);
}

void UOutlandsRaiderDirector::HandleRunEnded(const FOutlandsRunSummary& Summary)
{
	// A new day: the coast resets. Heat was zeroed by the game mode; raiders and the incident memory go with it.
	DespawnAllRaiders();
	Incident = 0.0f;
	bIncidentSeeded = true;
	LastMusicThreat = 0.0f;
	SpawnedThisRun = 0;
	CampRaids = 0;
	NextPatrolAt = -1.0;
	LastCampRaidAt = -1000.0;
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

int32 UOutlandsRaiderDirector::GetRaiderCount() const
{
	int32 Count = 0;
	for (const AOutlandsRaiderController* Controller : Raiders)
	{
		if (IsValid(Controller) && !Controller->IsDead() && IsValid(Controller->GetPawn())) ++Count;
	}
	return Count;
}

TArray<APawn*> UOutlandsRaiderDirector::GetRaiderPawns() const
{
	TArray<APawn*> Pawns;
	for (const AOutlandsRaiderController* Controller : Raiders)
	{
		if (IsValid(Controller) && !Controller->IsDead() && IsValid(Controller->GetPawn())) Pawns.Add(Controller->GetPawn());
	}
	return Pawns;
}

TArray<AOutlandsRaiderController*> UOutlandsRaiderDirector::GetRaiderControllers() const
{
	TArray<AOutlandsRaiderController*> Result;
	for (AOutlandsRaiderController* Controller : Raiders)
	{
		if (IsValid(Controller) && !Controller->IsDead() && IsValid(Controller->GetPawn())) Result.Add(Controller);
	}
	return Result;
}

AOutlandsRaiderController* UOutlandsRaiderDirector::GetRaider(int32 Index) const
{
	const TArray<AOutlandsRaiderController*> Live = GetRaiderControllers();
	return Live.IsValidIndex(Index) ? Live[Index] : nullptr;
}

APawn* UOutlandsRaiderDirector::GetRaiderPawn(int32 Index) const
{
	const AOutlandsRaiderController* Controller = GetRaider(Index);
	return Controller ? Controller->GetPawn() : nullptr;
}

float UOutlandsRaiderDirector::GetRaiderHealth(int32 Index) const
{
	const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(GetRaiderPawn(Index));
	return Health ? Health->GetHealth() : -1.0f;
}

int32 UOutlandsRaiderDirector::GetRaiderTeam(int32 Index) const
{
	const AOutlandsRaiderController* Controller = GetRaider(Index);
	const ASaltPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ASaltPlayerState>() : nullptr;
	return PlayerState ? GenericTeamIdToInteger(PlayerState->GetGenericTeamId()) : INDEX_NONE;
}

FString UOutlandsRaiderDirector::GetRaiderName(int32 Index) const
{
	const AOutlandsRaiderController* Controller = GetRaider(Index);
	return Controller && Controller->PlayerState ? Controller->PlayerState->GetPlayerName() : FString();
}

FString UOutlandsRaiderDirector::GetRaiderWeaponName(int32 Index) const
{
	const AOutlandsRaiderController* Controller = GetRaider(Index);
	return Controller ? Controller->GetWeaponName() : FString();
}

float UOutlandsRaiderDirector::GetNearestRaiderDistance(FVector From) const
{
	float Best = BIG_NUMBER;
	for (const APawn* Pawn : GetRaiderPawns())
	{
		Best = FMath::Min(Best, static_cast<float>(FVector::Dist2D(Pawn->GetActorLocation(), From)));
	}
	return Best;
}

float UOutlandsRaiderDirector::GetSecondsToNextPatrol() const
{
	if (!GetWorld() || NextPatrolAt < 0.0) return -1.0f;
	return static_cast<float>(FMath::Max(0.0, NextPatrolAt - GetWorld()->GetTimeSeconds()));
}
