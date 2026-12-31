#include "Outlands/OutlandsTraversalComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Character/SaltHealthComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSurvivalComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsTraversalComponent)

namespace OutlandsTraversal
{
	constexpr float MaxHeight = 135.0f;
	constexpr float MaxDistance = 320.0f;
	constexpr float MaxDrop = 65.0f;
	constexpr uint8 VaultMovementMode = 1;

	FGameplayTagContainer ActionTags()
	{
		return FGameplayTagContainer(FGameplayTag::RequestGameplayTag(TEXT("Ability.Type.Action")));
	}

	FCollisionQueryParams Query(const ACharacter* Character)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(OutlandsVault), false, Character);
		TArray<AActor*> Attached;
		Character->GetAttachedActors(Attached, true, true);
		Params.AddIgnoredActors(Attached);
		return Params;
	}

	// All three segments are checked with the same standing capsule used in play.
	FVector Position(const TArray<FVector>& Route, float Alpha)
	{
		int32 Segment;
		float Local;
		if (Alpha < 0.25f) { Segment = 0; Local = Alpha / 0.25f; }
		else if (Alpha < 0.72f) { Segment = 1; Local = (Alpha - 0.25f) / 0.47f; }
		else { Segment = 2; Local = (Alpha - 0.72f) / 0.28f; }
		Local = FMath::SmoothStep(0.0f, 1.0f, Local);
		return FMath::Lerp(Route[Segment], Route[Segment + 1], Local);
	}
}

UOutlandsTraversalComponent::UOutlandsTraversalComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	VaultPose = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Outlands/Animations/AS_Vault.AS_Vault")));
}

ACharacter* UOutlandsTraversalComponent::GetEligibleCharacter() const
{
	const AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner());
	ACharacter* Character = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
	if (!IsValid(Character) || !Character->HasAuthority() || !Player->Survival->IsWorldReady() ||
		Player->IsMoveInputIgnored() || Player->Construction->GetIsBuildMode() ||
		Player->IsMarketOpen() || Player->IsInventoryOpen() || Player->IsStorageOpen() || Player->IsWorkbenchOpen() ||
		Character->bIsCrouched || !Character->CanJump() || !Character->GetCharacterMovement()->IsMovingOnGround()) return nullptr;
	const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(Character);
	return Health && Health->IsDeadOrDying() ? nullptr : Character;
}

bool UOutlandsTraversalComponent::FindRoute(TArray<FVector>& Route) const
{
	ACharacter* Character = GetEligibleCharacter();
	if (IsVaulting() || !Character)
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("[Outlands vault] Ineligible character"));
		return false;
	}
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Start = Character->GetActorLocation();
	const FVector Feet = Start - FVector(0, 0, HalfHeight);
	const FVector Forward = FRotator(0, Character->GetControlRotation().Yaw, 0).Vector();
	const FCollisionQueryParams Params = OutlandsTraversal::Query(Character);
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	UWorld* World = GetWorld();
	const float MinHeight = FMath::Max(45.0f, Movement->MaxStepHeight + 5.0f);
	FHitResult Front;
	const FVector Probe = Feet + FVector(0, 0, MinHeight + 8.0f);
	if (!World->SweepSingleByChannel(Front, Probe, Probe + Forward * (Radius + 85.0f), FQuat::Identity,
		ECC_Pawn, FCollisionShape::MakeSphere(8.0f), Params, Responses) || Front.bStartPenetrating ||
		!Front.GetComponent() || Front.GetComponent()->GetCollisionObjectType() == ECC_Pawn ||
		Front.GetComponent()->IsSimulatingPhysics() || Front.GetComponent()->GetComponentVelocity().SizeSquared() > 100.0f ||
		FVector::DotProduct(Front.ImpactNormal, -Forward) < 0.35f)
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("[Outlands vault] Front rejected: %s velocity=%s"), *Front.ToString(), Front.GetComponent() ? *Front.GetComponent()->GetComponentVelocity().ToString() : TEXT("none"));
		return false;
	}
	// Probe just behind the near face. Tall walls and overhangs cannot become vaults.
	FHitResult Top;
	const FVector TopXY = Front.ImpactPoint + Forward * 18.0f;
	if (!World->LineTraceSingleByChannel(Top, FVector(TopXY.X, TopXY.Y, Feet.Z + OutlandsTraversal::MaxHeight + 4),
		FVector(TopXY.X, TopXY.Y, Feet.Z + MinHeight), ECC_Pawn, Params, Responses) ||
		Top.bStartPenetrating || !Movement->IsWalkable(Top) || Top.GetComponent() != Front.GetComponent() ||
		Top.ImpactPoint.Z > Feet.Z + OutlandsTraversal::MaxHeight)
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("[Outlands vault] Top rejected: %s"), *Top.ToString());
		return false;
	}
	const float NearDistance = FVector::DotProduct(Front.ImpactPoint - Feet, Forward);
	for (float Distance = NearDistance + Radius * 2 + 24; Distance <= OutlandsTraversal::MaxDistance; Distance += 24)
	{
		const FVector LandingXY = Feet + Forward * Distance;
		FHitResult Ground;
		if (!World->LineTraceSingleByChannel(Ground, FVector(LandingXY.X, LandingXY.Y, Feet.Z + OutlandsTraversal::MaxHeight + 4),
			FVector(LandingXY.X, LandingXY.Y, Feet.Z - OutlandsTraversal::MaxDrop), ECC_Pawn, Params, Responses) ||
			Ground.bStartPenetrating || !Movement->IsWalkable(Ground) || !Ground.GetComponent() ||
			Ground.GetComponent()->GetCollisionObjectType() == ECC_Pawn ||
			Ground.ImpactPoint.Z > Feet.Z + Movement->MaxStepHeight)
		{
			UE_LOG(LogTemp, VeryVerbose, TEXT("[Outlands vault] Ground rejected distance %.1f: %s"), Distance, *Ground.ToString());
			continue;
		}
		const FVector End = Ground.ImpactPoint + FVector(0, 0, HalfHeight + 3);
		// A clear airborne arc must not turn a person behind a railing into a hurdle.
		TArray<FHitResult> People;
		if (World->SweepMultiByObjectType(People, Start, End, FQuat::Identity,
			FCollisionObjectQueryParams(ECC_Pawn), Shape, Params))
		{
			UE_LOG(LogTemp, VeryVerbose, TEXT("[Outlands vault] Pawn corridor blocked: %s"), People.IsEmpty() ? TEXT("none") : *People[0].ToString());
			return false;
		}
		const float ClearZ = FMath::Max(Top.ImpactPoint.Z + HalfHeight + 8, End.Z);
		TArray<FVector> Candidate { Start, FVector(Start.X, Start.Y, ClearZ), FVector(End.X, End.Y, ClearZ), End };
		bool bClear = !World->OverlapBlockingTestByChannel(End, FQuat::Identity, ECC_Pawn, Shape, Params, Responses);
		UE_LOG(LogTemp, VeryVerbose, TEXT("[Outlands vault] Landing %.1f clear=%d start=%s end=%s"), Distance, bClear, *Start.ToString(), *End.ToString());
		for (int32 Segment = 0; bClear && Segment < 3; ++Segment)
		{
			FHitResult Hit;
			bClear = !World->SweepSingleByChannel(Hit, Candidate[Segment], Candidate[Segment + 1], FQuat::Identity,
				ECC_Pawn, Shape, Params, Responses);
			if (!bClear) UE_LOG(LogTemp, VeryVerbose, TEXT("[Outlands vault] Segment %d blocked: %s"), Segment, *Hit.ToString());
		}
		if (bClear) { Route = MoveTemp(Candidate); return true; }
	}
	return false;
}

bool UOutlandsTraversalComponent::CanVault() const
{
	TArray<FVector> Route;
	return FindRoute(Route);
}

bool UOutlandsTraversalComponent::TryVault()
{
	TArray<FVector> Route;
	if (!FindRoute(Route)) return false;
	UAnimSequence* Animation = VaultPose.LoadSynchronous();
	if (!Animation || Animation->HasRootMotion() || !Animation->Notifies.IsEmpty()) return false;
	AOutlandsPlayerController* Player = CastChecked<AOutlandsPlayerController>(GetOwner());
	ACharacter* Character = CastChecked<ACharacter>(Player->GetPawn());
	UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim) return false;
	VaultPawn = Character;
	ActiveRoute = MoveTemp(Route);
	DepartureTransform = Character->GetActorTransform();
	bOriginalControllerYaw = Character->bUseControllerRotationYaw;
	Character->bUseControllerRotationYaw = false;
	Character->SetActorRotation(FRotator(0, (ActiveRoute.Last() - ActiveRoute[0]).Rotation().Yaw, 0));
	if (UAbilitySystemComponent* Abilities = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Character))
	{
		const FGameplayTagContainer Tags = OutlandsTraversal::ActionTags();
		Abilities->BlockAbilitiesWithTags(Tags);
		Abilities->CancelAbilities(&Tags);
		BlockedAbilities = Abilities;
	}
	Elapsed = 0.0f;
	Duration = FMath::Clamp(FVector::Dist2D(ActiveRoute[0], ActiveRoute[3]) / 360.0f, 0.65f, 0.9f);
	Character->StopJumping();
	Character->ConsumeMovementInputVector();
	Character->GetCharacterMovement()->StopMovementImmediately();
	Character->GetCharacterMovement()->SetMovementMode(MOVE_Custom, OutlandsTraversal::VaultMovementMode);
	Player->SetIgnoreMoveInput(true);
	bOwnsMoveInputLock = true;
	Player->Harvesting->SetInteractionBlocked(true);
	VaultMontage = Anim->PlaySlotAnimationAsDynamicMontage(Animation, TEXT("FullBody"), 0.08f, 0.12f,
		Animation->GetPlayLength() / Duration);
	if (!VaultMontage)
	{
		FinishVault(false);
		return false;
	}
	return true;
}

float UOutlandsTraversalComponent::GetVaultProgress() const
{
	return IsVaulting() ? FMath::Clamp(Elapsed / Duration, 0.0f, 1.0f) : 0.0f;
}

FTransform UOutlandsTraversalComponent::GetSaveTransform() const
{
	if (IsVaulting()) return DepartureTransform;
	const AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner());
	return Player && Player->GetPawn() ? Player->GetPawn()->GetActorTransform() : FTransform::Identity;
}

void UOutlandsTraversalComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsVaulting())
	{
		if (bOwnsMoveInputLock) FinishVault(false);
		return;
	}
	ACharacter* Character = VaultPawn.Get();
	const AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner());
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(Character);
	if (!Player || Player->GetPawn() != Character || (Health && Health->IsDeadOrDying()) ||
		Movement->MovementMode != MOVE_Custom || Movement->CustomMovementMode != OutlandsTraversal::VaultMovementMode)
	{
		FinishVault(false);
		return;
	}
	// Substep to preserve the checked corners even if a frame spans two segments.
	float Remaining = FMath::Min(DeltaTime, Duration - Elapsed);
	while (Remaining > KINDA_SMALL_NUMBER)
	{
		const float Step = FMath::Min(Remaining, 1.0f / 120.0f);
		Elapsed += Step;
		Remaining -= Step;
		const FVector Target = OutlandsTraversal::Position(ActiveRoute, Elapsed / Duration);
		FHitResult Hit;
		Movement->SafeMoveUpdatedComponent(Target - Character->GetActorLocation(), Character->GetActorQuat(), true, Hit);
		if (Hit.bBlockingHit || Hit.bStartPenetrating)
		{
			FinishVault(false);
			return;
		}
	}
	if (Elapsed >= Duration - KINDA_SMALL_NUMBER) FinishVault(true);
}

void UOutlandsTraversalComponent::FinishVault(bool bLanded)
{
	if (ACharacter* Character = VaultPawn.Get())
	{
		Character->bUseControllerRotationYaw = bOriginalControllerYaw;
		if (UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance(); Anim && VaultMontage)
			Anim->Montage_Stop(0.12f, VaultMontage);
		UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		if (Movement->MovementMode == MOVE_Custom && Movement->CustomMovementMode == OutlandsTraversal::VaultMovementMode)
		{
			Movement->StopMovementImmediately();
			// Falling performs a fresh floor check, including when support moved away.
			Movement->SetMovementMode(MOVE_Falling);
		}
		Character->StopJumping();
	}
	VaultPawn.Reset();
	VaultMontage = nullptr;
	ActiveRoute.Reset();
	if (UAbilitySystemComponent* Abilities = BlockedAbilities.Get())
		Abilities->UnBlockAbilitiesWithTags(OutlandsTraversal::ActionTags());
	BlockedAbilities.Reset();
	if (AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner()))
	{
		if (bOwnsMoveInputLock) Player->SetIgnoreMoveInput(false);
		Player->Harvesting->SetInteractionBlocked(Player->Construction->GetIsBuildMode() || Player->IsInventoryOpen() ||
			Player->IsMarketOpen() || Player->IsStorageOpen() || Player->IsWorkbenchOpen());
		if (bLanded) Player->Survival->MarkDirty();
	}
	bOwnsMoveInputLock = false;
}

void UOutlandsTraversalComponent::CancelVault()
{
	if (IsVaulting() || bOwnsMoveInputLock) FinishVault(false);
}

void UOutlandsTraversalComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelVault();
	Super::EndPlay(EndPlayReason);
}
