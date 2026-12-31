#include "Rylra/RylraFieldComponent.h"

#include "AbilitySystem/Attributes/SaltHealthSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/SaltHealthComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Rylra/RylraGameState.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "GameplayEffect.h"
#include "SaltGameplayTags.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "UObject/ConstructorHelpers.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsCoast.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Rylra/RylraBlast.h"
#include "Rylra/RylraBreakable.h"
#include "Rylra/RylraCampActor.h"
#include "Rylra/RylraOperator.h"
#include "Rylra/RylraMeadow.h"
#include "System/SaltAssetManager.h"
#include "System/SaltGameData.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraFieldComponent)

URylraFieldComponent::URylraFieldComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Dust(TEXT("/Game/Effects/Particles/Impacts/NS_ImpactConcrete.NS_ImpactConcrete"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Glass(TEXT("/Game/Effects/Particles/Impacts/NS_ImpactGlass.NS_ImpactGlass"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Blast(TEXT("/Game/Audio/Sounds/Explosions/Explosions_Grenade_Punch-Close_03.Explosions_Grenade_Punch-Close_03"));
	static ConstructorHelpers::FObjectFinder<USoundBase> WoodHit(TEXT("/Game/Audio/Sounds/SFX/Salt_MeleeImpact_01.Salt_MeleeImpact_01"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SteelHit(TEXT("/Game/Audio/Sounds/Impacts/Salt_ImpactPlaster_02.Salt_ImpactPlaster_02"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sliver(TEXT("/Game/ModularWoodenBuildings/StaticMeshes/WoodPlanks/SM_Plank1m_02.SM_Plank1m_02"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Steel(TEXT("/Game/Outlands/Art/Materials/M_RustyMetal.M_RustyMetal"));
	BreakDust = Dust.Object;
	GlassDust = Glass.Object;
	BlastSound = Blast.Object;
	SplinterSound = WoodHit.Object;
	DentSound = SteelHit.Object;
	ShardMesh = Sliver.Object;
	ShardSteel = Steel.Object;
	ShardWood = ShardMesh ? ShardMesh->GetMaterial(0) : nullptr;
}

void URylraFieldComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ThisClass, State, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ThisClass, bCovered, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ThisClass, bByFire, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ThisClass, bExhausted, COND_OwnerOnly);
}

void URylraFieldComponent::SetSprintHeld(bool bHeld)
{
	if (bSprinting == bHeld) return;
	bSprinting = bHeld;
	if (!GetOwner()->HasAuthority()) ServerSprint(bHeld);
}

void URylraFieldComponent::ServerSprint_Implementation(bool bHeld)
{
	bSprinting = bHeld;
}

void URylraFieldComponent::BeginPlay()
{
	Super::BeginPlay();
	if (auto* Mode = Cast<AOutlandsGameMode>(GetOwner()))
	{
		Bag = Mode->GetCampBag();
		SetComponentTickEnabled(false);
		return;
	}
	Player = CastChecked<AOutlandsPlayerController>(GetOwner());
	Bag = Player->Survival;
	// These components first appear on impact. Let Unreal compile their
	// rendering pipelines asynchronously while the level is still loading.
	if (FApp::CanEverRender() && Player->IsLocalController())
	{
		if (BreakDust) BreakDust->PrecacheAssetPSOs();
		if (GlassDust) GlassDust->PrecacheAssetPSOs();
		ARylraBlast::PrecacheEffects();
		ARylraBreakable::PrecacheFractures(GetWorld());
		for (const TCHAR* Art : {TEXT("T_Resources"),TEXT("T_Workshop"),TEXT("T_Gear"),TEXT("T_Construction")})
		{
			const FString Path=FString::Printf(TEXT("/Game/Rylra/FieldUI/%s.%s"),Art,Art);
			Sheets.Add(LoadObject<UTexture2D>(nullptr,*Path));
		}
	}
	Start = FTransform(FRotator(0,25,0), FVector(-3700,-2200,125));
	if (TActorIterator<APlayerStart> It(GetWorld()); It) Start = It->GetActorTransform();
}

void URylraFieldComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsValid(Preview)) Preview->Destroy();
	Super::EndPlay(Reason);
}

bool URylraFieldComponent::Ready() const
{
	return IsValid(Player) && IsValid(Player->GetPawn()) && IsValid(Bag) && Bag->IsWorldReady();
}

void URylraFieldComponent::Message(const FString& Text, bool bSuccess)
{
	LastAction = Text;
	RecipeFlash = 4.f;
	Player->ShowNotice(Text, bSuccess ? EOutlandsNoticeKind::Success : EOutlandsNoticeKind::Warning, 3.5f);
	if (bSuccess) Bag->MarkDirty();
}

float URylraFieldComponent::Weather(float Hour, int32 Day)
{
	// Two fronts sweep the estuary each day, offset by the tidal drift.
	const float Local = FMath::Fmod(Hour + 24.f - .6f * ((Day-1) % 6), 24.f);
	const float ToFront = FMath::Min(FMath::Abs(Local - 12.3f), FMath::Abs(Local - 21.6f));
	return 1.f - FMath::SmoothStep(.45f, 1.85f, ToFront);
}

float URylraFieldComponent::GetStorm() const
{
	const AOutlandsGameMode* Mode = GetWorld()->GetAuthGameMode<AOutlandsGameMode>();
	if (Mode) return Weather(Mode->GetTimeOfDayHours(), Mode->GetDayNumber());
	const auto* WorldState = GetWorld()->GetGameState<ARylraGameState>();
	return WorldState ? Weather(WorldState->GetTimeOfDayHours(), WorldState->GetDayNumber()) : 0.f;
}

float URylraFieldComponent::MovementScale() const
{
	const float Cold = State.Warmth < 20.f ? .78f : 1.f;
	const float Load = Bag && Bag->GetItemCount("Stone") + Bag->GetItemCount("Timber") > 150 ? .82f : 1.f;
	const float Pace = State.Wading > 0.f ? .55f : bRunning ? 1.32f : .83f;
	return Cold * Pace * Load;
}

bool URylraFieldComponent::ChangeHealth(float Delta)
{
	if (!Ready() || !Player->HasAuthority() || FMath::IsNearlyZero(Delta)) return false;
	APawn* Pawn = Player->GetPawn();
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
	const USaltHealthComponent* HP = USaltHealthComponent::FindHealthComponent(Pawn);
	if (!ASC || !HP || HP->IsDeadOrDying()) return false;
	const USaltGameData& Data = USaltGameData::Get();
	const TSubclassOf<UGameplayEffect> Effect = Delta > 0 ?
		USaltAssetManager::GetSubclass(Data.HealGameplayEffect_SetByCaller) :
		USaltAssetManager::GetSubclass(Data.DamageGameplayEffect_SetByCaller);
	const FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(Effect,1.f,ASC->MakeEffectContext());
	if (!Spec.IsValid()) return false;
	Spec.Data->SetSetByCallerMagnitude(Delta > 0 ? SaltGameplayTags::SetByCaller_Heal : SaltGameplayTags::SetByCaller_Damage, FMath::Abs(Delta));
	TGuardValue<bool> Guard(bEnvironmental, true);
	ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	return true;
}

void URylraFieldComponent::Wound(float Amount)
{
	if (bEnvironmental || Amount < 8 || !Ready() || !Player->HasAuthority() || State.bRespawning) return;
	const float Absorb = FMath::Min(State.Armor, Amount * .35f);
	State.Armor -= Absorb;
	if (Absorb > 0) ChangeHealth(Absorb);
	if (Amount - Absorb >= 12.f)
	{
		const bool bFirstWound = State.Bleeding<=0.f;
		State.Bleeding = FMath::Min(55.f, State.Bleeding + 11.f + .25f * Amount);
		if (bFirstWound) Message(TEXT("Bleeding. Use a dressing [6]."), false);
	}
	Bag->MarkDirty();
}

void URylraFieldComponent::TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(Delta,TickType,TickFunction);
	if (!Ready()) return;
	IntroTime+=Delta;
	APawn* Pawn = Player->GetPawn();
	const USaltHealthComponent* HP = USaltHealthComponent::FindHealthComponent(Pawn);
	if (!HP || HP->IsDeadOrDying()) return;
	if (LastAvatar.Get() != Pawn)
	{
		ARylraOperator::Equip(Player);
		LastAvatar = Pawn;
		LastFallSpeed = 0;
		if (!bInitialized)
		{
			bInitialized = true;
			Player->Harvesting->SelectTool(EOutlandsHeldTool::Axe);
		}
		if (Player->HasAuthority() && State.bRespawning)
		{
			Pawn->SetActorTransform(SafeTransform(Start), false, nullptr, ETeleportType::TeleportPhysics);
			State.bRespawning = false;
			State.Health = HP->GetMaxHealth();
			Player->Harvesting->SelectTool(EOutlandsHeldTool::Axe);
			Message(TEXT("Back on your feet. Find your lost kit on the chart [M]."));
		}
	}
	if (bRestoreHealth)
	{
		if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn))
		{
			ASC->SetNumericAttributeBase(USaltHealthSet::GetHealthAttribute(), FMath::Clamp(State.Health,1.f,HP->GetMaxHealth()));
			bRestoreHealth = false;
		}
	}
	if (IsPlacing()) UpdatePreview();
	RecipeFlash = FMath::Max(0.f, RecipeFlash - Delta);
	const FVector Velocity = Pawn->GetVelocity();
	if (const ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		const bool bGrounded = Character->GetCharacterMovement()->IsMovingOnGround();
		bRunning = bGrounded && bSprinting && !bExhausted && !Character->bIsCrouched && Velocity.Size2D() > 20 && State.Wading == 0;
		if (Player->HasAuthority() && bGrounded && LastFallSpeed > 1050.f)
		{
			ChangeHealth(-FMath::Min(100.f,(LastFallSpeed-1050.f)*.11f));
			if (State.bRespawning) return;
		}
		LastFallSpeed = bGrounded ? 0.f : FMath::Max(0.f,static_cast<float>(-Velocity.Z));
	}
	SinceTick += Delta;
	if (SinceTick < .25f) return;
	const float Dt = FMath::Min(SinceTick,2.f);
	SinceTick = 0;
	if (auto* WorldState = GetWorld()->GetGameState<ARylraGameState>())
		if (auto* Meadow = WorldState->GetMeadow()) Meadow->PrepareHarvest(Pawn->GetActorLocation());
	if (!Player->HasAuthority()) return;
	if (!Bag->IsGuest()) AdvanceCamp(Dt);
	AdvanceQueue(Dt);
	AdvanceBody(Dt);
	if (State.bRespawning) return;
	if (!Bag->IsGuest()) AdvanceNature(Dt);
}

void URylraFieldComponent::AdvanceBody(float Dt)
{
	const APawn* Pawn = Player->GetPawn();
	const FVector Position = Pawn->GetActorLocation();
	const AOutlandsGameMode* Mode = GetWorld()->GetAuthGameMode<AOutlandsGameMode>();
	const float Night = Mode ? Mode->GetNightAlpha() : 0;
	const float Rain = GetStorm();
	bCovered = GetWorld()->LineTraceTestByChannel(Position, Position + FVector(0,0,480), ECC_Visibility,
		FCollisionQueryParams(SCENE_QUERY_STAT(RylraCover), false, Pawn));
	bByFire = Near("Heat", 510.f);
	const bool bSea = Position.Z < OutlandsCoast::WaterLevel(GetWorld()) + 85.f && OutlandsCoast::IsWater(GetWorld(), Position);
	State.Wading = bSea ? State.Wading+Dt : 0.f;
	const bool bDrenched = bSea || (!bCovered && Rain > .28f);
	State.Wetness = FMath::Clamp(State.Wetness + Dt * (bDrenched ? (bSea ? 11.f : Rain*1.6f) : bByFire ? -4.f : -.5f),0.f,100.f);
	const float Comfort = 75.f - 49.f*Night - (bCovered ? 0.f : Rain*27.f) - State.Wetness*.38f +
		(bByFire ? 58.f : 0.f) + (State.bCoat ? 22.f : 0.f) + (bCovered ? 12.f : 0.f);
	State.Warmth = FMath::Clamp(FMath::FInterpTo(State.Warmth,Comfort,Dt,bByFire ? .12f : .035f),0.f,100.f);
	// The fenced transformer yard leaks industrial dust. Distance, exposure time and equipment all matter.
	const float Distance = FVector::Dist2D(Position, FVector(3540,-2100,0));
	State.Exposure = FMath::Clamp(State.Exposure + Dt * (Distance < 1150 ? (State.bMask ? .12f : 2.5f) : -.42f), 0.f, 100.f);
	const float Effort = bRunning ? 2.5f : 1.f;
	State.Water = FMath::Max(0.f, State.Water - Dt*.077f*Effort);
	State.Food = FMath::Max(0.f, State.Food - Dt*.053f*Effort);
	if (bRunning) State.Stamina -= 7.5f*Dt;
	else if (!Player->Harvesting->IsSwinging()) State.Stamina += Dt*(State.Food > 10 && State.Water > 10 ? 12.f : 4.f);
	State.Stamina = FMath::Clamp(State.Stamina, 0.f,100.f);
	if (State.Stamina <= 1.f) bExhausted = true;
	if (State.Stamina > 24.f) bExhausted = false;
	State.FishingTime = FMath::Max(0.f, State.FishingTime-Dt);
	State.ScavengeTime = FMath::Max(0.f, State.ScavengeTime-Dt);
	const float Harm = (State.Bleeding > 0 ? .75f : 0.f) + (State.Water <= 0 ? 1.f : 0.f)
		+ (State.Food <= 0 ? .55f : 0.f) + (State.Warmth < 15.f ? .8f : 0.f)
		+ (State.Exposure > 55.f ? 1.6f : 0.f) + (State.Wading > 14.f ? 5.f : 0.f);
	State.Bleeding = FMath::Max(0.f,State.Bleeding-Dt);
	SinceDamage += Dt;
	if (SinceDamage >= 1.f)
	{
		const float Step = SinceDamage;
		SinceDamage = 0;
		if (Harm > 0) ChangeHealth(-Harm*Step);
		else if (bByFire && State.Food > 50 && State.Water > 40)
		{
			// Passive recovery should not fire Salt's instant pickup effects every second.
			const auto* HP = USaltHealthComponent::FindHealthComponent(Pawn);
			if (HP && HP->GetHealth() < HP->GetMaxHealth())
				if (auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player->GetPawn()))
					ASC->SetNumericAttributeBase(USaltHealthSet::GetHealthAttribute(),FMath::Min(HP->GetMaxHealth(),HP->GetHealth()+.45f*Step));
		}
	}
}

bool URylraFieldComponent::CanHarvest() const
{
	return State.Stamina >= 5.f && State.ToolWear < 100.f && !IsPlacing() && !IsOpen();
}

void URylraFieldComponent::ApplyWear()
{
	State.ToolWear = FMath::Min(100.f,State.ToolWear + 1.65f);
	State.Stamina = FMath::Max(0.f,State.Stamina - 5.f);
	if (State.ToolWear >= 100) Message(TEXT("Tools worn. Make a tool wrap in the field book [Tab]."),false);
}

void URylraFieldComponent::OnImpact(bool bWood, FName Resource)
{
	ApplyWear();
	if (bWood)
	{
		Bag->AddItem("Fiber",2);
		Bag->AddItem("Seed",1);
	}
	else if (Resource == "Scrap") Bag->AddItem("Ore",3);
	else Bag->AddItem("Ore",1);
}

void URylraFieldComponent::AdvanceHostedCamp(float Dt)
{
	// The game mode ticks shared progress once. Use a live survivor for effects
	// and damage attribution without transferring the settlement to that player.
	if (!Ready() || !Player->HasAuthority() || !Bag->IsGuest()) return;
	AdvanceCamp(Dt);
	Shared().AdvanceNature(Dt);
}

void URylraFieldComponent::AdvanceNature(float Dt)
{
	// Track only depleted sites. Avoid rebuilding collision until the node returns.
	for (TActorIterator<AOutlandsResourceSite> It(GetWorld()); It; ++It)
	{
		if (It->RemainingUnits > 0) continue;
		float& Remaining = State.Regrowth.FindOrAdd(It->GetFName(), It->ResourceType == "Timber" ? 520.f : 750.f);
		Remaining -= Dt;
		if (Remaining > 0) continue;
		bool bOccupied = false;
		for (auto PC=GetWorld()->GetPlayerControllerIterator(); PC; ++PC)
		{
			const APawn* Body = PC->IsValid() ? PC->Get()->GetPawn() : nullptr;
			if (Body && FVector::DistSquared(Body->GetActorLocation(),It->GetActorLocation())<1000.f*1000.f)
			{
				bOccupied = true;
				break;
			}
		}
		if (bOccupied) continue;
		It->RestoreUnits(4*It->UnitsPerHarvest);
		State.Regrowth.Remove(It->GetFName());
	}
}

FRylraFieldState URylraFieldComponent::Capture() const
{
	FRylraFieldState Saved = State;
	if (Ready() && !Saved.bRespawning && !bRestoreHealth)
		if (const USaltHealthComponent* HP = USaltHealthComponent::FindHealthComponent(Player->GetPawn()))
			Saved.Health = HP->GetHealth();
	return Saved;
}

void URylraFieldComponent::Restore(const FRylraFieldState& Saved)
{
	Close();
	for (auto& Pair : Camp) if (IsValid(Pair.Value)) Pair.Value->Destroy();
	Camp.Reset();
	State = Saved;
	if (!Bag->IsGuest()) RestoreEnvironment();
	State.Sites.RemoveAll([](const FRylraSite& Site) { return !Site.Id.IsValid() || !ARylraCampActor::HasModel(Site.Kind) || Site.Pose.ContainsNaN(); });
	State.Orders.RemoveAll([](const FRylraOrder& Order) { return FindRecipe(Order.Recipe)==nullptr; });
	for (const FRylraSite& Site : State.Sites) SpawnSite(Site);
	bRestoreHealth = true;
	LastAvatar.Reset();
	LastFallSpeed = 0;
	SinceDamage = 0;
	bSprinting = false;
}

FTransform URylraFieldComponent::SafeTransform(FTransform Fallback) const
{
	if (!State.bRespawning) return Fallback;
	for (const auto& Site : Shared().State.Sites)
	{
		if (Site.Id != State.Home || Site.Kind != "Locker") continue;
		FVector Floor;
		for (const FVector& Offset : {FVector(125,0,0),FVector(-125,0,0),FVector(0,125,0),FVector(0,-125,0)})
		{
			if (!GroundPoint(Site.Pose.GetLocation()+Offset,Floor)) continue;
			const FVector Spot = Floor + FVector(0,0,105);
			if (!GetWorld()->OverlapBlockingTestByChannel(Spot,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(40,94),
				FCollisionQueryParams(SCENE_QUERY_STAT(RylraRespawn), false, Player->GetPawn())))
				return FTransform(Site.Pose.Rotator(),Spot);
		}
	}
	if (const auto* Mode = GetWorld()->GetAuthGameMode<AOutlandsGameMode>())
		return Mode->ClearCrewStart(Player->GetCharacter(),Start);
	return Start;
}

void URylraFieldComponent::Died()
{
	if (!Ready() || !Player->HasAuthority() || State.bRespawning) return;
	Close();
	Player->CloseContextPanels();
	while (!State.Orders.IsEmpty()) CancelLast();
	FRylraSite Drop;
	Drop.Id = FGuid::NewGuid();
	Drop.Kind = "Recovery";
	Drop.Pose = Player->GetPawn()->GetActorTransform();
	FVector Location;
	if (GroundPoint(Drop.Pose.GetLocation(),Location)) Drop.Pose.SetLocation(Location);
	for (const auto& Pair : Bag->GetInventory())
		if (Pair.Value > 0) Drop.Contents.Add(Pair.Key,Pair.Value);
	if (!Drop.Contents.IsEmpty() && Bag->TrySpendItems(Drop.Contents))
	{
		Shared().State.Sites.Add(Drop);
		SpawnSite(Drop);
	}
	State.bRespawning = true;
	++State.Deaths;
	State.Food = 64;
	State.Water = 58;
	State.Warmth = 66;
	State.Stamina = 100;
	State.Health = 100;
	State.Bleeding = State.Wading = State.Wetness = State.Exposure = 0;
	State.Armor = 0;
	State.ToolWear = 0;
	bSprinting = false;
	Bag->MarkDirty();
}
