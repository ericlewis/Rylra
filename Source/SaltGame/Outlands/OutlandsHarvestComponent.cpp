#include "Outlands/OutlandsHarvestComponent.h"

#include "AbilitySystem/SaltAbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Character/SaltHealthComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Equipment/SaltEquipmentInstance.h"
#include "Equipment/SaltEquipmentManagerComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsRifleInstance.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

#include "Rylra/RylraFieldComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsHarvestComponent)

namespace OutlandsHarvest
{
	constexpr float Reach = 250.0f;
	constexpr float SweepRadius = 16.0f;
	constexpr float SwingDuration = 0.85f;
	constexpr float ImpactTime = 0.30f;

	FGameplayTagContainer WeaponTags()
	{
		FGameplayTagContainer Tags;
		for (const TCHAR* Tag : { TEXT("Ability.Type.Action.WeaponFire"), TEXT("Ability.Type.Action.Reload"),
			TEXT("Ability.Type.Action.ADS"), TEXT("Ability.Type.Action.Melee") })
			Tags.AddTag(FGameplayTag::RequestGameplayTag(FName(Tag)));
		return Tags;
	}

	void ReleaseWeaponInputs(UAbilitySystemComponent* ASC, bool bClearPending)
	{
		if (USaltAbilitySystemComponent* SaltASC = Cast<USaltAbilitySystemComponent>(ASC))
		{
			for (const TCHAR* Tag : { TEXT("InputTag.Weapon.Fire"), TEXT("InputTag.Weapon.FireAuto"),
				TEXT("InputTag.Weapon.Reload"), TEXT("InputTag.Weapon.ADS"), TEXT("InputTag.Ability.Melee") })
				SaltASC->AbilityInputTagReleased(FGameplayTag::RequestGameplayTag(FName(Tag)));
			if (bClearPending) SaltASC->ClearAbilityInput();
		}
		if (ASC && bClearPending)
		{
			const FGameplayTagContainer Tags = WeaponTags();
			for (FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
				if (Spec.Ability && Spec.Ability->GetAssetTags().HasAny(Tags)) Spec.InputPressed = false;
		}
	}

	bool IsFirePhysicallyHeld(const APlayerController* Controller)
	{
		return Controller && (Controller->IsInputKeyDown(EKeys::LeftMouseButton) ||
			Controller->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) > 0.15f);
	}

	bool IsCleanSwingAnimation(const UAnimMontage* Montage)
	{
		if (!Montage || Montage->GetPlayLength() <= 0.0f || !Montage->Notifies.IsEmpty() || Montage->SlotAnimTracks.IsEmpty()) return false;
		for (const FSlotAnimationTrack& Slot : Montage->SlotAnimTracks)
		{
			if (Slot.AnimTrack.AnimSegments.IsEmpty()) return false;
			for (const FAnimSegment& Segment : Slot.AnimTrack.AnimSegments)
			{
				const UAnimSequence* Sequence = Cast<UAnimSequence>(Segment.GetAnimReference());
				if (!Sequence || !Sequence->Notifies.IsEmpty() || Sequence->HasRootMotion()) return false;
			}
		}
		return true;
	}
}

UOutlandsHarvestComponent::UOutlandsHarvestComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	AxeMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Rylra/Scans/wooden_axe_02/SM_wooden_axe_02/StaticMeshes/SM_wooden_axe_02.SM_wooden_axe_02")));
	PickaxeMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Rylra/Scans/picke_dirty_01/SM_picke_dirty_01/StaticMeshes/SM_picke_dirty_01.SM_picke_dirty_01")));
	SwingAnimation = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Outlands/Tools/Animations/AM_MM_Outlands_Harvest.AM_MM_Outlands_Harvest")));
	// Load linked animation blueprints only after the experience has registered its tags.
	ToolLayer = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/ABP_UnarmedAnimLayers.ABP_UnarmedAnimLayers_C")));
	// Centre the grip of each scan on hand_r. The axe blade faces a quarter turn
	// from the point of the pick in the source models.
	HandTransform = FTransform(FRotator(0,180,180), FVector(-6.5,1.75,0));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Effect(TEXT("/Game/Effects/Particles/Impacts/NS_ImpactConcrete.NS_ImpactConcrete"));
	static ConstructorHelpers::FObjectFinder<USoundBase> TimberSound(TEXT("/Game/Audio/Sounds/SFX/Salt_MeleeImpact_01.Salt_MeleeImpact_01"));
	static ConstructorHelpers::FObjectFinder<USoundBase> StoneSound(TEXT("/Game/Audio/Sounds/Impacts/Salt_ImpactPlaster_02.Salt_ImpactPlaster_02"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Whoosh(TEXT("/Game/Audio/Sounds/SFX/Salt_MeleeWhoosh_01.Salt_MeleeWhoosh_01"));
	ImpactEffect = Effect.Object;
	TimberImpactSound = TimberSound.Object;
	StoneImpactSound = StoneSound.Object;
	SwingSound = Whoosh.Object;
}

ACharacter* UOutlandsHarvestComponent::GetLivingCharacter() const
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	ACharacter* Character = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	if (!IsValid(Character)) return nullptr;
	if (const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(Character))
		if (Health->IsDeadOrDying()) return nullptr;
	return Character;
}

FName UOutlandsHarvestComponent::GetToolName() const
{
	return SelectedTool == EOutlandsHeldTool::Axe ? FName(TEXT("Axe")) :
		SelectedTool == EOutlandsHeldTool::Pickaxe ? FName(TEXT("Pickaxe")) : NAME_None;
}

bool UOutlandsHarvestComponent::SelectTool(EOutlandsHeldTool Tool)
{
	if (Tool != EOutlandsHeldTool::Rifle && Tool != EOutlandsHeldTool::Axe && Tool != EOutlandsHeldTool::Pickaxe) return false;
	if (Tool == EOutlandsHeldTool::Rifle)
	{
		const bool bChanged = SelectedTool != EOutlandsHeldTool::Rifle;
		RestoreRifle(true);
		if (bChanged && !GetOwner()->HasAuthority()) ServerSelectTool(Tool);
		if (bChanged) if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnToolChanged.Broadcast(static_cast<uint8>(SelectedTool));
		return true;
	}
	ACharacter* Character = GetLivingCharacter();
	const UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	if (!Character || !Survival || !Survival->IsWorldReady() ||
		!Character->GetMesh() || !Character->GetMesh()->DoesSocketExist(TEXT("hand_r")) ||
		!UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Character)) return false;
	if (SelectedTool == Tool && ToolPawn.Get() == Character && IsValid(ToolMesh)) return true;
	UStaticMesh* MeshAsset = Tool == EOutlandsHeldTool::Axe ? AxeMesh.LoadSynchronous() : PickaxeMesh.LoadSynchronous();
	UAnimMontage* Animation = SwingAnimation.LoadSynchronous();
	if (!MeshAsset || !OutlandsHarvest::IsCleanSwingAnimation(Animation))
	{
		SetFeedback(TEXT("Tool art is not ready"));
		return false;
	}
	RestoreRifle(false);
	SelectedTool = Tool;
	if (!GetOwner()->HasAuthority()) ServerSelectTool(Tool);
	ToolPawn = Character;
	LoadedSwingAnimation = Animation;
	ToolMesh = MakeHandTool(Character,Tool);
	UpdateWeaponBlock();
	HideEquipment();
	LastYieldText.Reset();
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnToolChanged.Broadcast(static_cast<uint8>(SelectedTool));
	return true;
}

UStaticMeshComponent* UOutlandsHarvestComponent::MakeHandTool(ACharacter* Character, EOutlandsHeldTool Tool) const
{
	if (!Character || Tool==EOutlandsHeldTool::Rifle) return nullptr;
	auto* MeshAsset = Tool == EOutlandsHeldTool::Axe ? AxeMesh.LoadSynchronous() : PickaxeMesh.LoadSynchronous();
	if (!MeshAsset) return nullptr;
	auto* Mesh = NewObject<UStaticMeshComponent>(Character, NAME_None, RF_Transient);
	Character->AddInstanceComponent(Mesh);
	Mesh->SetStaticMesh(MeshAsset);
	Mesh->bForceMipStreaming = true;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetupAttachment(Character->GetMesh(), TEXT("hand_r"));
	const bool bAxe = Tool==EOutlandsHeldTool::Axe;
	const float Scale = bAxe ? .91f : .66f;
	const auto Grip = HandTransform.GetRotation() * FRotator(0,bAxe ? -90.f : 0.f,0).Quaternion();
	Mesh->SetRelativeTransform(FTransform(Grip,HandTransform.GetLocation(),FVector(Scale)));
	Mesh->RegisterComponent();
	return Mesh;
}

void UOutlandsHarvestComponent::ApplyToolPose(ACharacter* Character,bool bToolInHand) const
{
	auto* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh || !Mesh->GetAnimInstance()) return;
	if (bToolInHand)
	{
		UClass* Layer = ToolLayer.LoadSynchronous();
		if (Layer && !Mesh->GetLinkedAnimLayerInstanceByClass(Layer)) Mesh->LinkAnimClassLayers(Layer);
	}
	else if (auto* Items = Character->FindComponentByClass<USaltEquipmentManagerComponent>())
	{
		if (auto* Rifle = Items->GetFirstInstanceOfType<UOutlandsRifleInstance>()) Rifle->RestoreAnimationLayer();
	}
}

void UOutlandsHarvestComponent::PlayCrewSwing(ACharacter* Character) const
{
	if (Character && Character->GetMesh())
		if (auto* Anim = Character->GetMesh()->GetAnimInstance())
			if (auto* Montage = SwingAnimation.LoadSynchronous())
				Anim->Montage_Play(Montage,Montage->GetPlayLength()/OutlandsHarvest::SwingDuration,EMontagePlayReturnType::MontageLength,0.f,false);
}

void UOutlandsHarvestComponent::UpdateWeaponBlock()
{
	if (SelectedTool == EOutlandsHeldTool::Rifle && !bAwaitingFireRelease && !bInteractionBlocked)
	{
		ReleaseWeaponBlock();
		return;
	}
	ACharacter* Character = GetLivingCharacter();
	UAbilitySystemComponent* ASC = Character ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Character) : nullptr;
	if (ASC != BlockedASC.Get())
	{
		ReleaseWeaponBlock();
		if (ASC)
		{
			const FGameplayTagContainer Tags = OutlandsHarvest::WeaponTags();
			ASC->BlockAbilitiesWithTags(Tags);
			ASC->CancelAbilities(&Tags);
			OutlandsHarvest::ReleaseWeaponInputs(ASC, true);
			BlockedASC = ASC;
		}
	}
	if (BlockedASC.IsValid()) OutlandsHarvest::ReleaseWeaponInputs(BlockedASC.Get(), false);
}

void UOutlandsHarvestComponent::SetInteractionBlocked(bool bBlocked)
{
	if (bInteractionBlocked == bBlocked) return;
	bInteractionBlocked = bBlocked;
	if (bBlocked)
	{
		SetSwingHeld(false);
		CancelSwing();
	}
	else
	{
		bAwaitingFireRelease = OutlandsHarvest::IsFirePhysicallyHeld(Cast<APlayerController>(GetOwner()));
	}
	UpdateWeaponBlock();
}

void UOutlandsHarvestComponent::ReleaseWeaponBlock()
{
	if (UAbilitySystemComponent* ASC = BlockedASC.Get())
	{
		OutlandsHarvest::ReleaseWeaponInputs(ASC, true);
		ASC->UnBlockAbilitiesWithTags(OutlandsHarvest::WeaponTags());
	}
	BlockedASC.Reset();
}

void UOutlandsHarvestComponent::HideEquipment()
{
	ACharacter* Character = ToolPawn.Get();
	USaltEquipmentManagerComponent* Equipment = Character ? Character->FindComponentByClass<USaltEquipmentManagerComponent>() : nullptr;
	if (!Equipment) return;
	for (USaltEquipmentInstance* Instance : Equipment->GetEquipmentInstancesOfType(USaltEquipmentInstance::StaticClass()))
	{
		if (!Instance) continue;
		for (AActor* Actor : Instance->GetSpawnedActors())
		{
			if (!IsValid(Actor)) continue;
			const TWeakObjectPtr<AActor> Key(Actor);
			if (!HiddenEquipment.Contains(Key))
			{
				HiddenEquipment.Add(Key, Actor->IsHidden());
				if (Instance->IsA<UOutlandsRifleInstance>()) ApplyToolPose(Character,true);
			}
			Actor->SetActorHiddenInGame(true);
		}
	}
}

void UOutlandsHarvestComponent::RestoreEquipment()
{
	if (!HiddenEquipment.IsEmpty()) ApplyToolPose(ToolPawn.Get(),false);
	for (const TPair<TWeakObjectPtr<AActor>, bool>& Entry : HiddenEquipment)
		if (AActor* Actor = Entry.Key.Get()) Actor->SetActorHiddenInGame(Entry.Value);
	HiddenEquipment.Reset();
}

void UOutlandsHarvestComponent::CancelSwing()
{
	bSwingHeld = false;
	bSwinging = false;
	bImpactApplied = false;
	if (ACharacter* Character = ToolPawn.Get())
		if (UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr)
			if (LoadedSwingAnimation && Anim->Montage_IsActive(LoadedSwingAnimation)) Anim->Montage_Stop(0.1f, LoadedSwingAnimation);
}

void UOutlandsHarvestComponent::RestoreRifle(bool bWaitForFireRelease)
{
	CancelSwing();
	RestoreEquipment();
	if (IsValid(ToolMesh)) ToolMesh->DestroyComponent();
	ToolMesh = nullptr;
	ToolPawn.Reset();
	LoadedSwingAnimation = nullptr;
	SelectedTool = EOutlandsHeldTool::Rifle;
	bAwaitingFireRelease = bWaitForFireRelease && OutlandsHarvest::IsFirePhysicallyHeld(Cast<APlayerController>(GetOwner()));
	if (!bAwaitingFireRelease && !bInteractionBlocked) ReleaseWeaponBlock();
}

bool UOutlandsHarvestComponent::TraceTarget(FHitResult& Hit) const
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	ACharacter* Character = GetLivingCharacter();
	if (!Controller || !Character || !GetWorld()) return false;
	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const float TraceLength = FVector::Distance(ViewLocation, Character->GetActorLocation()) + OutlandsHarvest::Reach;
	const FVector End = ViewLocation + ViewRotation.Vector() * TraceLength;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(OutlandsHarvestTarget), false, Character);
	TArray<AActor*> Attached;
	Character->GetAttachedActors(Attached, true, true);
	Params.AddIgnoredActors(Attached);
	FHitResult LineHit;
	const bool bLineBlocked = GetWorld()->LineTraceSingleByChannel(LineHit, ViewLocation, End, ECC_Visibility, Params);
	if (bLineBlocked && (Cast<AOutlandsResourceSite>(LineHit.GetActor()) ||
		URylraFieldComponent::CanStrike(LineHit.GetActor()))) Hit = LineHit;
	else
	{
		// Near misses may assist harvesting. Destruction requires a direct hit.
		const FVector SweepEnd = bLineBlocked ? LineHit.ImpactPoint : End;
		if (!GetWorld()->SweepSingleByChannel(Hit, ViewLocation, SweepEnd, FQuat::Identity, ECC_Visibility,
			FCollisionShape::MakeSphere(OutlandsHarvest::SweepRadius), Params)) return false;
		if (!Cast<AOutlandsResourceSite>(Hit.GetActor())) return false;
	}
	AOutlandsResourceSite* Node = Cast<AOutlandsResourceSite>(Hit.GetActor());
	if ((Node && Node->GetRequiredTool().IsNone()) || Hit.bStartPenetrating ||
		FVector::DistSquared(Character->GetActorLocation(), Hit.ImpactPoint) > FMath::Square(OutlandsHarvest::Reach)) return false;
	// The third-person camera can see around a corner that the character cannot reach.
	FHitResult ReachHit;
	const FVector ReachStart = Character->GetActorLocation() + FVector(0, 0, 35);
	if (GetWorld()->LineTraceSingleByChannel(ReachHit, ReachStart, Hit.ImpactPoint, ECC_Visibility, Params) && ReachHit.GetActor() != Hit.GetActor())
		return false;
	return true;
}

AOutlandsResourceSite* UOutlandsHarvestComponent::GetTargetNode() const
{
	FHitResult Hit;
	return TraceTarget(Hit) ? Cast<AOutlandsResourceSite>(Hit.GetActor()) : nullptr;
}

bool UOutlandsHarvestComponent::BeginSwing()
{
	if (const URylraFieldComponent* Field = GetOwner()->FindComponentByClass<URylraFieldComponent>(); Field && !Field->CanHarvest()) return false;
	ACharacter* Character = GetLivingCharacter();
	const UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	if (bInteractionBlocked || SelectedTool == EOutlandsHeldTool::Rifle || !Character || Character != ToolPawn.Get() ||
		!Survival || !Survival->IsWorldReady() || !IsValid(ToolMesh) || !LoadedSwingAnimation || bSwinging ||
		GetWorld()->GetTimeSeconds() < NextSwingAt) return false;
	UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
	if (!Anim) return false;
	const float PlayRate = LoadedSwingAnimation->GetPlayLength() / OutlandsHarvest::SwingDuration;
	if (Anim->Montage_Play(LoadedSwingAnimation, PlayRate, EMontagePlayReturnType::MontageLength, 0.0f, false) <= 0.0f) return false;
	SwingStartedAt = GetWorld()->GetTimeSeconds();
	NextSwingAt = SwingStartedAt + OutlandsHarvest::SwingDuration;
	bSwinging = true;
	++SwingNumber;
	bImpactApplied = false;
	// Whoosh audio and the anticipation shake belong to the feedback/soundscape listeners of OnSwingStarted.
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnSwingStarted.Broadcast(ToolMesh->GetComponentLocation());
	return true;
}

void UOutlandsHarvestComponent::SetSwingHeld(bool bHeld)
{
	bSwingHeld = bHeld && SelectedTool != EOutlandsHeldTool::Rifle;
	if (bSwingHeld) BeginSwing();
}

float UOutlandsHarvestComponent::GetSwingProgress() const
{
	return bSwinging && GetWorld() ? FMath::Clamp(float((GetWorld()->GetTimeSeconds() - SwingStartedAt) / OutlandsHarvest::SwingDuration), 0.0f, 1.0f) : 0.0f;
}

void UOutlandsHarvestComponent::SetFeedback(const FString& Text)
{
	LastYieldText = Text;
	if (AOutlandsPlayerController* Controller = Cast<AOutlandsPlayerController>(GetOwner())) Controller->ShowToast(Text);
}

void UOutlandsHarvestComponent::ApplyImpact()
{
	UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	ACharacter* Character = GetLivingCharacter();
	if (!Survival || !Survival->IsWorldReady() || !Character) return;
	FHitResult Hit;
	if (!TraceTarget(Hit)) return;
	if (!Character->HasAuthority()) ServerImpact(SelectedTool,Hit.ImpactPoint);
	else ResolveImpact(Hit);
}

void UOutlandsHarvestComponent::ServerSelectTool_Implementation(EOutlandsHeldTool Tool)
{
	if (const auto* Player = Cast<AOutlandsPlayerController>(GetOwner()); Player && Player->CanAct())
		SelectTool(Tool);
}

void UOutlandsHarvestComponent::ServerImpact_Implementation(EOutlandsHeldTool Tool, FVector_NetQuantize10 Point)
{
	const auto* PC = CastChecked<AOutlandsPlayerController>(GetOwner());
	auto* Body = GetLivingCharacter();
	if (!PC->CanAct() || !Body || bInteractionBlocked || Tool != SelectedTool || SelectedTool == EOutlandsHeldTool::Rifle ||
		Body != ToolPawn.Get() || !PC->Field->CanHarvest() || Point.ContainsNaN() || GetWorld()->GetTimeSeconds() < NextRemoteImpact) return;
	const FVector Origin = Body->GetActorLocation() + FVector(0,0,35);
	const FVector Aim = (Point-Origin).GetSafeNormal();
	if (FVector::DistSquared(Point, Body->GetActorLocation()) > FMath::Square(OutlandsHarvest::Reach+1.f) ||
		FVector::DotProduct(PC->GetControlRotation().Vector(),Aim) < 0.f) return;
	// A shoulder camera can see around a wall. Re-trace from the server's pawn.
	// Never accept a client-supplied actor, yield or damage amount.
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RylraTool),false,Body);
	TArray<AActor*> Attached;
	Body->GetAttachedActors(Attached,true,true);
	Query.AddIgnoredActors(Attached);
	FHitResult Verified;
	if (!GetWorld()->LineTraceSingleByChannel(Verified,Origin,Point+Aim*8.,ECC_Visibility,Query) ||
		Verified.bStartPenetrating || !Verified.ImpactPoint.Equals(Point,20.f)) return;
	NextRemoteImpact = GetWorld()->GetTimeSeconds() + OutlandsHarvest::SwingDuration - .05f;
	++SwingNumber;
	PlayCrewSwing(Body);
	ResolveImpact(Verified);
}

void UOutlandsHarvestComponent::ClientHit_Implementation(FVector_NetQuantize10 Point, FVector_NetQuantizeNormal Normal, int32 Yield, bool bTimber)
{
	LastImpactTime = GetWorld()->GetTimeSeconds();
	LastImpactPoint = Point;
	LastImpactNormal = Normal;
	LastYield = Yield;
	bLastImpactTimber = bTimber;
	bLastImpactWrongTool = false;
	FHitResult Hit;
	if (TraceTarget(Hit) && Hit.ImpactPoint.Equals(Point,40.f))
		if (auto* Bus = UOutlandsEventBus::Get(this))
			if (auto* Node = Cast<AOutlandsResourceSite>(Hit.GetActor())) Bus->OnHarvestImpact.Broadcast(Hit,Node,Yield,bTimber);
}

void UOutlandsHarvestComponent::ResolveImpact(const FHitResult& Hit)
{
	auto* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	auto* Character = GetLivingCharacter();
	if (!Survival || !Character || !Character->HasAuthority()) return;
	AOutlandsResourceSite* Node = Cast<AOutlandsResourceSite>(Hit.GetActor());
	if (!Node)
	{
		if (auto* Field = GetOwner()->FindComponentByClass<URylraFieldComponent>())
			Field->Strike(Hit, SelectedTool==EOutlandsHeldTool::Axe ? ERylraStrike::Axe : ERylraStrike::Pick);
		return;
	}
	UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	if (Node->GetRequiredTool() != GetToolName())
	{
		SetFeedback(FString::Printf(TEXT("Use %s on this deposit"), *Node->GetRequiredTool().ToString()));
		bLastImpactWrongTool = true;
		if (Bus) Bus->OnHarvestWrongTool.Broadcast(Node);
		return;
	}
	Node->LastHitFrom = Character->GetActorLocation();
	const int32 Yield = Node->HitWithTool(GetToolName());
	if (Yield <= 0) return;
	Survival->AddItem(Node->ResourceType, Yield);
	LastYieldText = FString::Printf(TEXT("+%d %s"), Yield, *Node->ResourceType.ToString());
	if (AOutlandsPlayerController* Controller = Cast<AOutlandsPlayerController>(GetOwner())) Controller->AddResourceGain(Node->ResourceType, Yield);
	const bool bTimber = Node->ResourceType == FName(TEXT("Timber"));
	if (URylraFieldComponent* Field = GetOwner()->FindComponentByClass<URylraFieldComponent>()) Field->OnImpact(bTimber,Node->ResourceType);
	// Impact record for the HUD crosshair and the feedback validation; the sound/VFX pack lives in
	// UOutlandsFeedbackComponent (and the soundscape) as OnHarvestImpact listeners.
	LastImpactTime = GetWorld()->GetTimeSeconds();
	LastImpactPoint = Hit.ImpactPoint;
	LastImpactNormal = Hit.ImpactNormal;
	LastYield = Yield;
	bLastImpactTimber = bTimber;
	bLastImpactWrongTool = false;
	if (!CastChecked<APlayerController>(GetOwner())->IsLocalController()) ClientHit(Hit.ImpactPoint,Hit.ImpactNormal,Yield,bTimber);
	else if (Bus) Bus->OnHarvestImpact.Broadcast(Hit, Node, Yield, bTimber);
}

float UOutlandsHarvestComponent::GetSecondsSinceImpact() const
{
	return GetWorld() && LastImpactTime > -99.0 ? static_cast<float>(GetWorld()->GetTimeSeconds() - LastImpactTime) : 1000.0f;
}

void UOutlandsHarvestComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bInteractionBlocked)
	{
		UpdateWeaponBlock();
		return;
	}
	if (SelectedTool == EOutlandsHeldTool::Rifle)
	{
		if (bAwaitingFireRelease && (!GetLivingCharacter() || !OutlandsHarvest::IsFirePhysicallyHeld(Cast<APlayerController>(GetOwner()))))
		{
			bAwaitingFireRelease = false;
			ReleaseWeaponBlock();
		}
		UpdateWeaponBlock();
		return;
	}
	if (GetLivingCharacter() != ToolPawn.Get() || !ToolPawn.IsValid() || !IsValid(ToolMesh))
	{
		RestoreRifle(false);
		return;
	}
	UpdateWeaponBlock();
	HideEquipment();
	if (bSwinging)
	{
		UAnimInstance* Anim = ToolPawn->GetMesh()->GetAnimInstance();
		const double Elapsed = GetWorld()->GetTimeSeconds() - SwingStartedAt;
		// Interruption cancels a pending hit. No timer may harvest after a death or tool swap.
		if (!Anim || !Anim->Montage_IsActive(LoadedSwingAnimation)) bSwinging = false;
		else if (!bImpactApplied && Elapsed >= OutlandsHarvest::ImpactTime)
		{
			bImpactApplied = true;
			ApplyImpact();
		}
		if (Elapsed >= OutlandsHarvest::SwingDuration) bSwinging = false;
	}
	if (bSwingHeld && !bSwinging) BeginSwing();
}

void UOutlandsHarvestComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bInteractionBlocked = false;
	RestoreRifle(false);
	Super::EndPlay(EndPlayReason);
}
