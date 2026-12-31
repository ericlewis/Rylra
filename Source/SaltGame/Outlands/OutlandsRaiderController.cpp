#include "Outlands/OutlandsRaiderController.h"

#include "AbilitySystem/SaltAbilitySystemComponent.h"
#include "Character/SaltHealthComponent.h"
#include "Character/SaltPawnExtensionComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "Equipment/SaltEquipmentInstance.h"
#include "Equipment/SaltEquipmentManagerComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagContainer.h"
#include "Inventory/SaltInventoryItemDefinition.h"
#include "Inventory/SaltInventoryItemInstance.h"
#include "Inventory/SaltInventoryManagerComponent.h"
#include "Equipment/SaltQuickBarComponent.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsRaiderDirector.h"
#include "Rylra/RylraOperator.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsRaiderController)

namespace OutlandsRaiderTags
{
	static FGameplayTag Fire() { return FGameplayTag::RequestGameplayTag(TEXT("InputTag.Weapon.Fire")); }
	static FGameplayTag FireAuto() { return FGameplayTag::RequestGameplayTag(TEXT("InputTag.Weapon.FireAuto")); }
	static FGameplayTag Reload() { return FGameplayTag::RequestGameplayTag(TEXT("InputTag.Weapon.Reload")); }
	static FGameplayTag MagazineAmmo() { return FGameplayTag::RequestGameplayTag(TEXT("Salt.ShooterGame.Weapon.MagazineAmmo")); }
}

AOutlandsRaiderController::AOutlandsRaiderController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	// ShooterCore adds these to player controllers only; a native raider carries its own pair.
	Inventory = CreateDefaultSubobject<USaltInventoryManagerComponent>(TEXT("RaiderInventory"));
	QuickBar = CreateDefaultSubobject<USaltQuickBarComponent>(TEXT("RaiderQuickBar"));
}

void AOutlandsRaiderController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (InPawn && SpawnLocation.IsNearlyZero()) SpawnLocation = InPawn->GetActorLocation();
}

void AOutlandsRaiderController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USaltAbilitySystemComponent* ASC = GetSaltASC())
	{
		if (bFirePressed) ReleaseFire(ASC);
		if (bReloadPressed) ASC->AbilityInputTagReleased(OutlandsRaiderTags::Reload());
	}
	Super::EndPlay(EndPlayReason);
}

void AOutlandsRaiderController::SetWaypoints(const TArray<FVector>& InWaypoints)
{
	Waypoints = InWaypoints;
	WaypointIndex = 0;
	const APawn* MyPawn = GetPawn();
	if (!MyPawn || Waypoints.IsEmpty()) return;
	float Best = BIG_NUMBER;
	for (int32 Index = 0; Index < Waypoints.Num(); ++Index)
	{
		const float Distance = FVector::DistSquared2D(Waypoints[Index], MyPawn->GetActorLocation());
		if (Distance < Best)
		{
			Best = Distance;
			WaypointIndex = Index;
		}
	}
	// Head for the next stop rather than the one we are standing beside.
	if (Best < FMath::Square(WaypointRadius * 2.0f)) WaypointIndex = (WaypointIndex + 1) % Waypoints.Num();
}

USaltAbilitySystemComponent* AOutlandsRaiderController::GetSaltASC() const
{
	const USaltPawnExtensionComponent* Extension = USaltPawnExtensionComponent::FindPawnExtensionComponent(GetPawn());
	return Extension ? Extension->GetSaltAbilitySystemComponent() : nullptr;
}

void AOutlandsRaiderController::NotifyContact() const
{
	const AOutlandsGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AOutlandsGameMode>() : nullptr;
	if (UOutlandsRaiderDirector* Director = Mode ? Mode->GetRaiderDirector() : nullptr) Director->NotifyRaiderContact(1.0f);
}

bool AOutlandsRaiderController::EnsureArmed(TSubclassOf<USaltInventoryItemDefinition> Definition)
{
	APawn* MyPawn = GetPawn();
	if (!MyPawn || !Definition || !Inventory || !QuickBar || bDead) return false;
	if (IsArmed()) return true;
	if (!MyPawn->FindComponentByClass<USaltEquipmentManagerComponent>() || !GetSaltASC() || QuickBar->GetSlots().IsEmpty()) return false;
	if (WeaponItem && !Inventory->GetAllItems().Contains(WeaponItem)) WeaponItem = nullptr;
	if (!WeaponItem) WeaponItem = Inventory->FindFirstItemStackByDefinition(Definition);
	if (!WeaponItem) WeaponItem = Inventory->AddItemDefinition(Definition, 1);
	if (!WeaponItem) return false;
	int32 Slot = QuickBar->GetSlots().IndexOfByKey(WeaponItem);
	if (Slot == INDEX_NONE)
	{
		Slot = QuickBar->GetNextFreeItemSlot();
		if (Slot == INDEX_NONE) Slot = 0;
		QuickBar->AddItemToSlot(Slot, WeaponItem);
	}
	if (QuickBar->GetActiveSlotIndex() == Slot)
	{
		// Same slot after a failed equip (e.g. equipment manager arrived late): clear and re-run the equip.
		QuickBar->RemoveItemFromSlot(Slot);
		QuickBar->AddItemToSlot(Slot, WeaponItem);
	}
	QuickBar->SetActiveSlotIndex(Slot);
	if (auto* Equipment = MyPawn->FindComponentByClass<USaltEquipmentManagerComponent>())
		URylraWeaponVisual::Dress(Equipment->GetFirstInstanceOfType(USaltEquipmentInstance::StaticClass()));
	return IsArmed();
}

bool AOutlandsRaiderController::IsArmed() const
{
	const APawn* MyPawn = GetPawn();
	USaltEquipmentManagerComponent* Equipment = MyPawn ? MyPawn->FindComponentByClass<USaltEquipmentManagerComponent>() : nullptr;
	return WeaponItem && Equipment && Equipment->GetFirstInstanceOfType(USaltEquipmentInstance::StaticClass()) != nullptr;
}

FString AOutlandsRaiderController::GetWeaponName() const
{
	if (!WeaponItem) return FString();
	const TSubclassOf<USaltInventoryItemDefinition> Def = WeaponItem->GetItemDef();
	return Def ? Def->GetName() : FString();
}

int32 AOutlandsRaiderController::GetMagazineAmmo() const
{
	return WeaponItem ? WeaponItem->GetStatTagStackCount(OutlandsRaiderTags::MagazineAmmo()) : 0;
}

bool AOutlandsRaiderController::IsFiring() const
{
	return GetWorld() && BurstEndsAt > GetWorld()->GetTimeSeconds();
}

float AOutlandsRaiderController::GetDistanceFromSpawn() const
{
	const APawn* MyPawn = GetPawn();
	return MyPawn ? FVector::Dist2D(MyPawn->GetActorLocation(), SpawnLocation) : 0.0f;
}

FString AOutlandsRaiderController::GetStateName() const
{
	if (bDead) return TEXT("Dead");
	if (Target.IsValid()) return IsFiring() ? TEXT("Firing") : (bTargetVisible ? TEXT("Pursue") : TEXT("Search"));
	return TEXT("Patrol");
}

void AOutlandsRaiderController::SetDead()
{
	if (bDead) return;
	bDead = true;
	SteerDirection = FVector::ZeroVector;
	Target = nullptr;
	BurstEndsAt = -1.0;
	ClearFocus(EAIFocusPriority::Gameplay);
	if (USaltAbilitySystemComponent* ASC = GetSaltASC())
	{
		if (bFirePressed) ReleaseFire(ASC);
		if (bReloadPressed) ASC->AbilityInputTagReleased(OutlandsRaiderTags::Reload());
		bReloadPressed = false;
		ASC->ProcessAbilityInput(0.0f, false);
	}
}

void AOutlandsRaiderController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime); // AAIController: control rotation follows the focus (target or travel direction)
	APawn* MyPawn = GetPawn();
	if (!MyPawn || bDead || !GetWorld()) return;
	const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(MyPawn);
	if (Health && Health->IsDeadOrDying())
	{
		SetDead();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextDecisionAt)
	{
		NextDecisionAt = Now + FMath::Max(0.02f, DecisionIntervalSeconds);
		UpdateSenses(Now, MyPawn);
		UpdateSteering(Now, MyPawn);
	}
	if (!SteerDirection.IsNearlyZero()) MyPawn->AddMovementInput(SteerDirection, 1.0f);
	UpdateWeapon(Now, DeltaTime, MyPawn);
}

bool AOutlandsRaiderController::HasLineOfSight(const APawn* MyPawn, const APawn* Other) const
{
	if (!MyPawn || !Other || !GetWorld()) return false;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OutlandsRaiderSight), false);
	Query.AddIgnoredActor(MyPawn);
	Query.AddIgnoredActor(Other);
	TArray<AActor*> Attached;
	MyPawn->GetAttachedActors(Attached);
	Other->GetAttachedActors(Attached, false);
	Query.AddIgnoredActors(Attached);
	const FVector Eye = MyPawn->GetPawnViewLocation();
	const FVector Chest = Other->GetActorLocation() + FVector(0, 0, 30);
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Chest, ECC_Visibility, Query);
}

bool AOutlandsRaiderController::WhiskerBlocked(const APawn* MyPawn, const FVector& From, const FVector& Direction, float Length) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OutlandsRaiderWhisker), false);
	Query.AddIgnoredActor(MyPawn);
	if (Target.IsValid()) Query.AddIgnoredActor(Target.Get());
	TArray<AActor*> Attached;
	MyPawn->GetAttachedActors(Attached);
	Query.AddIgnoredActors(Attached);
	FHitResult Hit;
	return GetWorld()->LineTraceSingleByChannel(Hit, From, From + Direction * Length, ECC_Visibility, Query);
}

void AOutlandsRaiderController::UpdateSenses(double Now, APawn* MyPawn)
{
	// Keep a visible target. Otherwise consider every living crew member,
	// including guests who approach a patrol while the host stays at camp.
	APawn* Player = nullptr;
	double Closest = FMath::Square(SightRange);
	const float ConeCos = FMath::Cos(FMath::DegreesToRadians(SightConeDegrees * .5f));
	bool bTargetAlive = false;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* Other = It->IsValid() ? It->Get()->GetPawn() : nullptr;
		if (!IsValid(Other)) continue;
		const auto* Health = USaltHealthComponent::FindHealthComponent(Other);
		if (Health && Health->IsDeadOrDying()) continue;
		const bool bCurrent = Target.Get()==Other;
		bTargetAlive |= bCurrent;
		const FVector Delta = Other->GetActorLocation()-MyPawn->GetActorLocation();
		const double Distance = Delta.SizeSquared();
		if (Distance>=FMath::Square(SightRange) || (!bCurrent && Distance>=Closest)) continue;
		if (!bCurrent && FVector::DotProduct(Delta.GetSafeNormal2D(),MyPawn->GetActorForwardVector().GetSafeNormal2D()) <= ConeCos) continue;
		if (!HasLineOfSight(MyPawn,Other)) continue;
		Player = Other;
		Closest = Distance;
		if (bCurrent) break;
	}
	if (!bTargetAlive) Target.Reset();
	if (Player)
	{
		if (!bTargetVisible) NotifyContact(); // sight acquired: combat music right now, not at the director's next sample
		Target = Player;
		bTargetVisible = true;
		LastSeenAt = Now;
		LastSeenLocation = Player->GetActorLocation();
	}
	else
	{
		bTargetVisible = false;
		if (Target.IsValid() && Now - LastSeenAt > LoseTargetSeconds) Target = nullptr;
	}
}

void AOutlandsRaiderController::UpdateSteering(double Now, APawn* MyPawn)
{
	const FVector Location = MyPawn->GetActorLocation();
	FVector Desired = FVector::ZeroVector;
	if (Target.IsValid())
	{
		const FVector Goal = bTargetVisible ? Target->GetActorLocation() : LastSeenLocation;
		const FVector ToGoal = Goal - Location;
		const float Distance = ToGoal.Size2D();
		const FVector Direction = ToGoal.GetSafeNormal2D();
		if (bTargetVisible) SetFocus(Target.Get(), EAIFocusPriority::Gameplay);
		else SetFocalPoint(LastSeenLocation + FVector(0, 0, 60), EAIFocusPriority::Gameplay);
		if (!bTargetVisible)
		{
			Desired = Distance > 200.0f ? Direction : FVector::ZeroVector;
		}
		else if (Distance > PursueMaxDistance)
		{
			Desired = Direction;
		}
		else if (Distance < PursueMinDistance)
		{
			Desired = -Direction;
		}
		else
		{
			if (Now > StrafeFlipAt)
			{
				StrafeFlipAt = Now + FMath::FRandRange(1.5f, 3.0f);
				StrafeSign = -StrafeSign;
			}
			Desired = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal2D() * StrafeSign;
		}
	}
	else
	{
		ClearFocus(EAIFocusPriority::Gameplay);
		if (Waypoints.Num() > 0)
		{
			if (FVector::DistSquared2D(Waypoints[WaypointIndex], Location) < FMath::Square(WaypointRadius))
			{
				WaypointIndex = (WaypointIndex + 1) % Waypoints.Num();
			}
			Desired = (Waypoints[WaypointIndex] - Location).GetSafeNormal2D();
		}
		if (!Desired.IsNearlyZero())
		{
			SetFocalPoint(Location + Desired * 600.0f + FVector(0, 0, MyPawn->BaseEyeHeight), EAIFocusPriority::Gameplay);
		}
	}

	// Three whiskers steer around trees, crates, stalls and camp walls.
	if (!Desired.IsNearlyZero())
	{
		const FVector Up = FVector::UpVector;
		const bool bCenter = WhiskerBlocked(MyPawn, Location, Desired, WhiskerLength);
		const bool bLeft = WhiskerBlocked(MyPawn, Location, Desired.RotateAngleAxis(-35.0f, Up), WhiskerLength * 0.8f);
		const bool bRight = WhiskerBlocked(MyPawn, Location, Desired.RotateAngleAxis(35.0f, Up), WhiskerLength * 0.8f);
		if (bCenter)
		{
			if (!bLeft && bRight) Desired = Desired.RotateAngleAxis(-60.0f, Up);
			else if (bLeft && !bRight) Desired = Desired.RotateAngleAxis(60.0f, Up);
			else if (!bLeft && !bRight) Desired = Desired.RotateAngleAxis(AvoidSign * 60.0f, Up);
			else Desired = Desired.RotateAngleAxis(AvoidSign * 120.0f, Up);
		}
		else if (bLeft && !bRight) Desired = Desired.RotateAngleAxis(25.0f, Up);
		else if (bRight && !bLeft) Desired = Desired.RotateAngleAxis(-25.0f, Up);
	}

	// Stuck: back off in a random direction for a moment and skip the waypoint.
	const float Speed = MyPawn->GetVelocity().Size2D();
	if (!Desired.IsNearlyZero() && Speed < 25.0f)
	{
		if (StuckSince < 0.0) StuckSince = Now;
		else if (Now - StuckSince > 2.0)
		{
			StuckSince = -1.0;
			UnstickUntil = Now + 1.2;
			AvoidSign = -AvoidSign;
			UnstickDirection = Desired.RotateAngleAxis(FMath::FRandRange(90.0f, 180.0f) * (FMath::RandBool() ? 1.0f : -1.0f), FVector::UpVector);
			if (!Target.IsValid() && Waypoints.Num() > 0) WaypointIndex = (WaypointIndex + 1) % Waypoints.Num();
		}
	}
	else
	{
		StuckSince = -1.0;
	}
	if (Now < UnstickUntil) Desired = UnstickDirection;
	SteerDirection = Desired.GetSafeNormal2D();
}

void AOutlandsRaiderController::PressFire(USaltAbilitySystemComponent* ASC)
{
	ASC->AbilityInputTagPressed(OutlandsRaiderTags::Fire());
	ASC->AbilityInputTagPressed(OutlandsRaiderTags::FireAuto());
	bFirePressed = true;
	NotifyContact();
}

void AOutlandsRaiderController::ReleaseFire(USaltAbilitySystemComponent* ASC)
{
	ASC->AbilityInputTagReleased(OutlandsRaiderTags::Fire());
	ASC->AbilityInputTagReleased(OutlandsRaiderTags::FireAuto());
	bFirePressed = false;
}

void AOutlandsRaiderController::UpdateWeapon(double Now, float DeltaTime, APawn* MyPawn)
{
	USaltAbilitySystemComponent* ASC = GetSaltASC();
	if (!ASC) return;
	const bool bArmed = IsArmed();
	const bool bCanFire = bArmed && Target.IsValid() && bTargetVisible &&
		FVector::DistSquared(Target->GetActorLocation(), MyPawn->GetActorLocation()) < FMath::Square(FireRange);
	if (bCanFire && Now >= NextBurstAt && BurstEndsAt < Now)
	{
		BurstEndsAt = Now + FMath::FRandRange(BurstMinSeconds, BurstMaxSeconds);
		NextBurstAt = BurstEndsAt + FireCooldownSeconds;
		NextShotAt = Now;
	}
	if (!bCanFire) BurstEndsAt = -1.0;
	if (Now < BurstEndsAt && Now >= NextShotAt && !bFirePressed)
	{
		// One press per shot works for the semi-auto pistol; the auto tag is held for the burst on auto weapons.
		PressFire(ASC);
		ReleaseAt = Now + 0.12;
		NextShotAt = Now + ShotIntervalSeconds;
		++TriggerPulls;
	}
	if (bFirePressed && Now >= ReleaseAt) ReleaseFire(ASC);
	if (bReloadPressed)
	{
		ASC->AbilityInputTagReleased(OutlandsRaiderTags::Reload());
		bReloadPressed = false;
	}
	else if (bArmed && GetMagazineAmmo() == 0 && Now - ReloadPressedAt > 2.5)
	{
		ReloadPressedAt = Now;
		ASC->AbilityInputTagPressed(OutlandsRaiderTags::Reload());
		bReloadPressed = true;
	}
	// Bots have no PlayerController::PostProcessInput; drive the Salt input queue here.
	ASC->ProcessAbilityInput(DeltaTime, false);
}
