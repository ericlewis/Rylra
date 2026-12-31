#include "Outlands/OutlandsSite.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "MetaHumanCharacterActorInterface.h"
#include "MetaHumanCrowdPipeline.h"
#include "Rylra/RylraTraders.h"
#include "MetaHumanInstance.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsRaiderDirector.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Outlands/OutlandsRunTypes.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsSite)

namespace OutlandsDealer
{
	constexpr float BumpDuration = 0.65f;
	// WS6 dealer life tuning.
	constexpr float GreetDistance = 750.0f;      // first entry barks a greeting
	constexpr float GreetResetDistance = 1800.0f; // leaving this far re-arms the greeting
	constexpr int32 HotCargoUnits = 8;            // carrying this much cargo swaps the greeting for a warning
	constexpr float RaiderBarkRange = 3000.0f;    // a live raider this close makes the dealer nervous
	constexpr float RaiderBarkCooldown = 20.0f;
	constexpr float EventLightCandelas = 4.0f;
	constexpr float EventLightRadius = 900.0f;
	constexpr float EventLightPulseSeconds = 1.6f;
	constexpr int32 BigTradeCredits = 300;
	constexpr float MaxGestureSeconds = 3.5f;     // gestures are a beat, not a performance: the idle resumes by then
}

AOutlandsSite::AOutlandsSite()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetRelativeScale3D(FVector(1.5f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		VisualMesh = Cube.Object;
		Mesh->SetStaticMesh(VisualMesh);
	}

	MarkerText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("MarkerText"));
	MarkerText->SetupAttachment(Mesh);
	MarkerText->SetRelativeLocation(FVector(0.0f, 0.0f, 115.0f));
	MarkerText->SetWorldSize(32.0f);
	MarkerText->SetHorizontalAlignment(EHTA_Center);
	MarkerText->SetTextRenderColor(FColor(255, 210, 105));
	SetMarker(TEXT("SITE"));
}

void AOutlandsSite::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (VisualMesh)
	{
		Mesh->SetStaticMesh(VisualMesh);
	}
	if (VisualMaterial)
	{
		Mesh->SetMaterial(0, VisualMaterial);
	}
}

FString AOutlandsSite::GetInteractLabel() const
{
	return TEXT("Use site");
}

void AOutlandsSite::SetMarker(const FString& Text)
{
	// Unreal omits render-only components when loading a dedicated server level.
	if (MarkerText) MarkerText->SetText(FText::AsCultureInvariant(Text));
}

void AOutlandsSite::SetMarkerHiddenInGame(bool bHideMarker)
{
	bMarkerHiddenInGame = bHideMarker;
	if (MarkerText) MarkerText->SetHiddenInGame(bHideMarker);
}

AOutlandsLootSite::AOutlandsLootSite()
{
	SetMarker(TEXT("SEALED CACHE"));
}

namespace
{
	void SetCacheIndicator(UStaticMeshComponent* Mesh, bool bStocked)
	{
		const int32 Slot=Mesh->GetMaterialIndex(TEXT("Salt_reserve"));
		if (Slot==INDEX_NONE) return;
		if (auto* Gauge=Mesh->CreateDynamicMaterialInstance(Slot))
			Gauge->SetScalarParameterValue(TEXT("Reserve"),bStocked ? 1.f : 0.f);
	}
}

void AOutlandsLootSite::Restock(int32 InGoodIndex, int32 InUnits, const FText& GoodName)
{
	GoodIndex = InGoodIndex;
	Units = FMath::Max(0, InUnits);
	StockName = GoodName;
	SetCacheIndicator(Mesh,Units>0);
	SetMarker(Units > 0 ? TEXT("SEALED CACHE") : TEXT("EMPTY CACHE"));
}

int32 AOutlandsLootSite::TakeUnits(int32 MaxUnits)
{
	const int32 Taken = FMath::Min(Units, FMath::Max(0, MaxUnits));
	Units -= Taken;
	SetCacheIndicator(Mesh,Units>0);
	if (Units == 0)
	{
		SetMarker(TEXT("EMPTY CACHE"));
	}
	return Taken;
}

FString AOutlandsLootSite::GetInteractLabel() const
{
	if (Units>0 && !Outpost.IsNone()) return FString::Printf(TEXT("Search %s supplies"),*Outpost.ToString());
	return Units > 0 ? TEXT("Search sealed cache") : TEXT("Empty   /   Restocks next morning");
}

AOutlandsTraderSite::AOutlandsTraderSite()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	Mesh->SetRelativeScale3D(FVector(2.0f, 1.0f, 2.0f));
	SetMarker(TEXT("YARD EXCHANGE"));
}

void AOutlandsTraderSite::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	SetMarker(GetDealerName().ToUpper());
}

FString AOutlandsTraderSite::DealerNameForIndex(int32 Index)
{
	static const TCHAR* Names[] = { TEXT("Yard Exchange"), TEXT("Tide Exchange"), TEXT("Grove Exchange") };
	return Names[FMath::Clamp(Index, 0, 2)];
}

FString AOutlandsTraderSite::DealerPersonNameForIndex(int32 Index)
{
	static const TCHAR* Names[] = { TEXT("Mara"), TEXT("Rook"), TEXT("Vale") };
	return Names[FMath::Clamp(Index, 0, 2)];
}

FString AOutlandsTraderSite::GetDealerName() const
{
	return DealerNameForIndex(DealerIndex);
}

FString AOutlandsTraderSite::GetDealerPersonName() const
{
	return DealerPersonNameForIndex(DealerIndex);
}

void AOutlandsTraderSite::ConfigureDealer(int32 Index, bool bBuildStall)
{
	DealerIndex = FMath::Clamp(Index, 0, 2);
	SetMarker(GetDealerName().ToUpper());
	if (MarkerText && FApp::CanEverRender())
	{
		MarkerText->SetVisibility(true);
		MarkerText->SetHiddenInGame(bMarkerHiddenInGame);
		MarkerText->SetWorldScale3D(FVector(0.48f));
		MarkerText->SetWorldLocation(GetActorLocation() + FVector(0, 0, 120));
		MarkerText->SetWorldRotation(FRotator(0, -90, 0));
		MarkerText->SetTextRenderColor(DealerIndex == 1 ? FColor(114, 208, 221) : DealerIndex == 2 ? FColor(164, 217, 142) : FColor(255, 210, 105));
		SpawnDealerCharacter();
		EnsureEventLight();
		EnsureBarkText();
	}
	if (!bBuildStall || !StallParts.IsEmpty()) return;

	// Existing imported, collidable wood crates supply the new stalls. The old
	// yard keeps its authored counter/canopy; its hidden interaction proxy stays.
	Mesh->SetWorldScale3D(FVector::OneVector);
	Mesh->SetVisibility(false);
	Mesh->SetHiddenInGame(true);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UStaticMesh* Crate = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Outlands/Presentation/SM_CoastalLootCrate.SM_CoastalLootCrate"));
	UStaticMesh* Planks = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Outlands/Art/Props/modular_wooden_pier/modular_wooden_pier_4k/StaticMeshes/modular_wooden_pier_planks.modular_wooden_pier_planks"));
	const auto AddPart = [this](UStaticMesh* Art, const FVector& CenterAtBase, float Span, float Yaw, FVector TargetSize = FVector::ZeroVector)
	{
		if (!Art) return;
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
		AddInstanceComponent(Part);
		Part->SetupAttachment(Mesh);
		Part->SetStaticMesh(Art);
		Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Part->SetCollisionProfileName(TEXT("BlockAll"));
		const FBox Bounds = Art->GetBoundingBox();
		const float UniformScale = Span / FMath::Max(1.0f, Bounds.GetSize().GetMax());
		const FVector Size = Bounds.GetSize().ComponentMax(FVector(1.0f));
		const FVector Scale = TargetSize.IsNearlyZero() ? FVector(UniformScale) : TargetSize / Size;
		const FVector Center = Bounds.GetCenter();
		const FRotator Rotation(0.0f, Yaw, 0.0f);
		Part->SetRelativeRotation(Rotation);
		Part->SetRelativeScale3D(Scale);
		Part->SetRelativeLocation(CenterAtBase - Rotation.RotateVector(FVector(Center.X, Center.Y, Bounds.Min.Z) * Scale));
		Part->RegisterComponent();
		StallParts.Add(Part);
	};
	AddPart(Crate, FVector(-105, 0, -110), 100.0f, -4.0f, FVector(100,90,92));
	AddPart(Crate, FVector(0, 0, -110), 100.0f, 2.0f, FVector(100,90,92));
	AddPart(Crate, FVector(105, 0, -110), 100.0f, -1.0f, FVector(100,90,92));
	AddPart(Planks, FVector(0, 0, -18), 315.0f, 0.0f, FVector(315, 100, 8));
	AddPart(Crate, FVector(-115, 95, -110), 82.0f, 12.0f);
	AddPart(Crate, FVector(-112, 95, -42), 68.0f, -8.0f);
	AddPart(Crate, FVector(115, 85, -110), 75.0f, -12.0f);
	if (MarkerText)
	{
		MarkerText->SetWorldScale3D(FVector(0.48f));
		MarkerText->SetWorldLocation(GetActorLocation() + FVector(0, 0, 100));
	}
}

FString AOutlandsTraderSite::GetInteractLabel() const
{
	return FString::Printf(TEXT("Trade with %s / %s"), *GetDealerPersonName(), *GetDealerName());
}

void AOutlandsTraderSite::SpawnDealerCharacter()
{
	if (IsValid(DealerCharacter) || !GetWorld() || !GetWorld()->IsGameWorld()) return;
	if (DealerAppearance.IsNull())
	{
		DealerAppearance = TSoftObjectPtr<UMetaHumanInstance>(FSoftObjectPath(RylraTraders::Appearances[DealerIndex]));
	}
	UMetaHumanInstance* Appearance = DealerAppearance.LoadSynchronous();
	const FMetaHumanCrowdAssemblyOutput* Assembly = Appearance
		? Appearance->GetAssemblyOutput().GetPtr<FMetaHumanCrowdAssemblyOutput>() : nullptr;
	if (!Assembly || !Assembly->ActorFaceMesh || Assembly->ActorClothing.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("[Outlands NPC] %s: clothed MetaHuman assembly failed: %s"),
			*GetDealerPersonName(), *DealerAppearance.ToString());
		return;
	}
	UAnimSequence* Idle = Assembly->AnimBPAnimations.FindRef(TEXT("idle"));
	if (!Idle)
	{
		UE_LOG(LogTemp, Error, TEXT("[Outlands NPC] %s: prebuilt MetaHuman idle animation missing"), *GetDealerPersonName());
		return;
	}
	// The sample's Mass high-resolution actor owns crowd locomotion. Stationary
	// shopkeepers use Epic's plain assembly actor and the same merged idle clip.
	UClass* CharacterClass = LoadClass<AActor>(nullptr, RylraTraders::ActorClass);
	if (!CharacterClass || !CharacterClass->ImplementsInterface(UMetaHumanCharacterActorInterface::StaticClass()))
	{
		UE_LOG(LogTemp, Error, TEXT("[Outlands NPC] MetaHuman assembly actor unavailable"));
		return;
	}
	FObjectProperty* InstanceProperty = FindFProperty<FObjectProperty>(CharacterClass, TEXT("MetaHuman Instance"));
	if (!InstanceProperty || !InstanceProperty->PropertyClass->IsChildOf(UMetaHumanInstance::StaticClass()))
	{
		UE_LOG(LogTemp, Error, TEXT("[Outlands NPC] %s: assembly actor is missing its typed MetaHuman Instance property"),
			*GetDealerPersonName());
		return;
	}
	// The yard's high counter would hide a person behind it, so Mara stands at
	// its open southwest side. The two low counters have room directly behind.
	FVector FootLocation = GetActorLocation() + (DealerIndex == 0
		? FVector(-35, -76, 0) : GetActorRotation().RotateVector(FVector(0, 110, 0)));
	FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(OutlandsDealerGround), true, this);
	FHitResult Ground;
	// Start below the canopy/counter top, above the deck and landscape.
	const FVector TraceStart(FootLocation.X, FootLocation.Y, GetActorLocation().Z - 35.0f);
	if (!GetWorld()->LineTraceSingleByChannel(Ground, TraceStart, TraceStart - FVector(0, 0, 500), ECC_WorldStatic, GroundQuery))
	{
		UE_LOG(LogTemp, Error, TEXT("[Outlands NPC] %s: no walkable floor at stall"), *GetDealerPersonName());
		return;
	}
	FootLocation.Z = Ground.ImpactPoint.Z + 1.0f;
	DealerHomeYaw = DealerIndex == 0 ? -90.0f : GetActorRotation().Yaw - 90.0f;
	FActorSpawnParameters Spawn;
	Spawn.Owner = this;
	Spawn.Name = FName(*FString::Printf(TEXT("Outlands_NPC_%s"), *GetDealerPersonName()));
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Spawn.bDeferConstruction = true;
	DealerCharacter = GetWorld()->SpawnActor<AActor>(CharacterClass, FootLocation, FRotator(0, DealerHomeYaw, 0), Spawn);
	if (!DealerCharacter) return;
	DealerCharacter->Tags.Add(TEXT("OutlandsDealer"));
	// BP_CrowdActor assembles in BeginPlay. Seed its appearance before finishing
	// construction so BeginPlay never sees null; the interface setter also tries
	// to populate SCS mesh components, which do not exist on a deferred actor yet.
	InstanceProperty->SetObjectPropertyValue_InContainer(DealerCharacter, Appearance);
	DealerCharacter->FinishSpawning(FTransform(FRotator(0, DealerHomeYaw, 0), FootLocation));
	if (IMetaHumanCharacterActorInterface::Execute_GetMetaHumanInstance(DealerCharacter) != Appearance)
	{
		UE_LOG(LogTemp, Error, TEXT("[Outlands NPC] %s: appearance was not retained during actor construction"),
			*GetDealerPersonName());
		DealerCharacter->Destroy();
		DealerCharacter = nullptr;
		return;
	}
	// The stock assembly actor uses its +Y-facing Body mesh as the actor root.
	// Match the sample character's -90-degree visual rotation without changing
	// our +X-facing actor, foot position, or the attached face/outfit/hair poses.
	USkeletalMeshComponent* BodyRoot = Cast<USkeletalMeshComponent>(DealerCharacter->GetRootComponent());
	if (!BodyRoot || BodyRoot->GetFName() != TEXT("Body"))
	{
		UE_LOG(LogTemp, Error, TEXT("[Outlands NPC] %s: assembly actor no longer has the expected Body root"),
			*GetDealerPersonName());
		DealerCharacter->Destroy();
		DealerCharacter = nullptr;
		return;
	}
	const FTransform ActorTransform = DealerCharacter->GetActorTransform();
	USceneComponent* GroundRoot = NewObject<USceneComponent>(DealerCharacter, TEXT("DealerRoot"));
	DealerCharacter->AddInstanceComponent(GroundRoot);
	GroundRoot->SetWorldTransform(ActorTransform);
	DealerCharacter->SetRootComponent(GroundRoot);
	GroundRoot->RegisterComponent();
	BodyRoot->AttachToComponent(GroundRoot, FAttachmentTransformRules::KeepWorldTransform);
	BodyRoot->SetRelativeRotation(FRotator(0, -90, 0));
	DealerVisualRoot = BodyRoot;

	int32 AnimatedMeshCount = 0;
	TInlineComponentArray<USkeletalMeshComponent*> CharacterMeshes(DealerCharacter);
	for (USkeletalMeshComponent* CharacterMesh : CharacterMeshes)
	{
		// A single stable capsule owns contact. Animated clothing and hair must
		// never add moving collision surfaces or receive player physics impulses.
		CharacterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// The hidden body still drives visible clothing. Its pose must continue
		// ticking when body geometry has been merged into the outfit meshes.
		if (CharacterMesh->GetFName() == TEXT("Body") || CharacterMesh->GetFName() == TEXT("Face"))
		{
			CharacterMesh->SetLeaderPoseComponent(nullptr);
			CharacterMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			CharacterMesh->PlayAnimation(Idle, true);
			CharacterMesh->SetPosition(Idle->GetPlayLength() * (0.13f + 0.27f * DealerIndex), false);
			CharacterMesh->SetPlayRate(0.97f + 0.025f * DealerIndex);
			++AnimatedMeshCount;
		}
	}
	DealerCollision = NewObject<UCapsuleComponent>(DealerCharacter, TEXT("DealerCollision"));
	DealerCharacter->AddInstanceComponent(DealerCollision);
	DealerCollision->SetupAttachment(DealerCharacter->GetRootComponent());
	DealerCollision->InitCapsuleSize(34.0f, 88.0f);
	DealerCollision->SetRelativeLocation(FVector(0, 0, 88));
	DealerCollision->SetCollisionProfileName(TEXT("Pawn"));
	DealerCollision->SetCollisionObjectType(ECC_Pawn);
	DealerCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	DealerCollision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	DealerCollision->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	DealerCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	DealerCollision->SetGenerateOverlapEvents(false);
	DealerCollision->CanCharacterStepUpOn = ECB_No;
	DealerCollision->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.0f));
	DealerCollision->OnComponentHit.AddDynamic(this, &ThisClass::OnDealerBumped);
	DealerCollision->RegisterComponent();
	DealerCharacter->SetActorEnableCollision(true);
	SetMarker(FString::Printf(TEXT("%s\n%s"), *GetDealerPersonName(), *GetDealerName()));
	MarkerText->SetWorldScale3D(FVector(0.45f));
	MarkerText->SetWorldLocation(FootLocation + FVector(0, 0, 220));
	// WS6 dealer life: gestures interrupt this idle on the Body mesh and resume it afterwards.
	DealerIdle = Idle;
	NextIdleNudgeAt = GetWorld()->GetTimeSeconds() + FMath::FRandRange(20.0f, 40.0f);
	UE_LOG(LogTemp, Display, TEXT("[Outlands NPC] %s ready: instance=%s actor=%s idle=%s animated_meshes=%d location=%s hair_cards=%d"),
		*GetDealerPersonName(), *Appearance->GetPathName(), *DealerCharacter->GetPathName(), *Idle->GetPathName(),
		AnimatedMeshCount, *FootLocation.ToCompactString(), Assembly->ActorGrooms.Num());
}

bool AOutlandsTraderSite::IsDealerReacting() const
{
	return IsValid(DealerCharacter) && GetWorld() &&
		GetWorld()->GetTimeSeconds() - DealerBumpStartTime < OutlandsDealer::BumpDuration;
}

void AOutlandsTraderSite::OnDealerBumped(UPrimitiveComponent* HitComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
	const ACharacter* Character = Cast<ACharacter>(OtherActor);
	if (!bDealerBumpArmed || !IsValid(DealerVisualRoot) || !Character || !Character->IsPlayerControlled() ||
		OtherComponent != Character->GetCapsuleComponent() || HitComponent != DealerCollision || FMath::Abs(Hit.Normal.Z) > 0.65f) return;
	// Swept character movement sends blocking hits even without rigid-body
	// simulation. Its velocity may already be clipped by the time we receive it.
	const FVector SweepDelta = Hit.TraceEnd - Hit.TraceStart;
	const float Speed = FMath::Max(Character->GetVelocity().Size2D(),
		SweepDelta.Size2D() / FMath::Max(GetWorld()->GetDeltaSeconds(), 0.001f));
	if (Speed < 30.0f) return;
	DealerBumpDirection = (DealerCharacter->GetActorLocation() - Character->GetActorLocation()).GetSafeNormal2D();
	if (DealerBumpDirection.IsNearlyZero()) return;
	DealerBumpStartTime = GetWorld()->GetTimeSeconds();
	DealerBumpAngle = FMath::GetMappedRangeValueClamped(FVector2D(150, 650), FVector2D(2.5f, 4.0f), Speed);
	bDealerBumpArmed = false;
	UE_LOG(LogTemp, Display, TEXT("[Outlands NPC] %s bumped: speed=%.0f lean=%.1f"), *GetDealerPersonName(), Speed, DealerBumpAngle);
}

void AOutlandsTraderSite::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	{
		// WS6 dealer life runs even before the MetaHuman assembles (bark expiry, event light).
		const APlayerController* LifePlayer = GetWorld()->GetFirstPlayerController();
		TickDealerLife(DeltaSeconds, LifePlayer ? LifePlayer->GetPawn() : nullptr, LifePlayer);
	}
	if (!IsValid(DealerCharacter)) return;
	const float BumpAge = GetWorld()->GetTimeSeconds() - DealerBumpStartTime;
	const bool bReacting = BumpAge < OutlandsDealer::BumpDuration;
	if (IsValid(DealerVisualRoot))
	{
		const float Phase = FMath::Clamp(BumpAge / OutlandsDealer::BumpDuration, 0.0f, 1.0f);
		const float Lean = bReacting ? FMath::Sin(PI * Phase) * FMath::Square(1.0f - Phase) * 2.0f : 0.0f;
		const FVector LocalAway = DealerCharacter->GetActorQuat().UnrotateVector(DealerBumpDirection);
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, LocalAway).GetSafeNormal();
		const FQuat Recoil = bReacting ? FQuat(Axis, FMath::DegreesToRadians(DealerBumpAngle * Lean)) : FQuat::Identity;
		// Lean the entire assembled hierarchy about the feet, leaving the actor
		// and collision planted. The merged idle continues underneath the recoil.
		DealerVisualRoot->SetRelativeRotation(Recoil * FRotator(0, -90, 0).Quaternion());
	}
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	if (!Pawn) return;
	const FVector ToPlayer = Pawn->GetActorLocation() - DealerCharacter->GetActorLocation();
	if (!bDealerBumpArmed && !bReacting && IsValid(DealerCollision))
	{
		const ACharacter* Character = Cast<ACharacter>(Pawn);
		const float PlayerRadius = Character ? Character->GetCapsuleComponent()->GetScaledCapsuleRadius() : 40.0f;
		const float RearmDistance = DealerCollision->GetScaledCapsuleRadius() + PlayerRadius + 18.0f;
		bDealerBumpArmed = ToPlayer.SizeSquared2D() > FMath::Square(RearmDistance);
	}
	float TargetYaw = DealerHomeYaw;
	const float YawOffset = FMath::FindDeltaAngleDegrees(DealerHomeYaw, ToPlayer.Rotation().Yaw);
	if (ToPlayer.SizeSquared2D() < FMath::Square(750.0f) && FMath::Abs(YawOffset) < 65.0f)
		TargetYaw += YawOffset;
	const float CurrentYaw = DealerCharacter->GetActorRotation().Yaw;
	if (!bReacting && FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentYaw, TargetYaw)) > 7.0f)
		DealerCharacter->SetActorRotation(FRotator(0, FMath::FixedTurn(CurrentYaw, TargetYaw, 20.0f * DeltaSeconds), 0));
	MarkerText->SetVisibility(ToPlayer.SizeSquared2D() < FMath::Square(1800.0f));
	MarkerText->SetWorldLocation(DealerCharacter->GetActorLocation() + FVector(0, 0, 220));
	FVector ViewLocation;
	FRotator ViewRotation;
	Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
	MarkerText->SetWorldRotation(FRotator(0, (ViewLocation - MarkerText->GetComponentLocation()).Rotation().Yaw, 0));
}

void AOutlandsTraderSite::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this))
	{
		Bus->OnTradeCommitted.Remove(TradeHandle);
		Bus->OnMarketShift.Remove(MarketHandle);
		Bus->OnRunEnded.Remove(RunEndHandle);
	}
	TradeHandle.Reset();
	MarketHandle.Reset();
	RunEndHandle.Reset();
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(GestureTimer);
	if (GestureLoadHandle.IsValid())
	{
		GestureLoadHandle->ReleaseHandle();
		GestureLoadHandle.Reset();
	}
	if (IsValid(DealerCharacter)) DealerCharacter->Destroy();
	DealerCharacter = nullptr;
	DealerCollision = nullptr;
	DealerVisualRoot = nullptr;
	DealerIdle = nullptr;
	ActiveGesture = nullptr;
	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------
// Dealer life (WS6): barks, gestures, stall event light
// ---------------------------------------------------------------------------

void AOutlandsTraderSite::BeginPlay()
{
	Super::BeginPlay();
	if (!FApp::CanEverRender())
	{
		SetActorTickEnabled(false);
		return;
	}
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this))
	{
		TradeHandle = Bus->OnTradeCommitted.AddUObject(this, &ThisClass::HandleTradeCommitted);
		MarketHandle = Bus->OnMarketShift.AddUObject(this, &ThisClass::HandleMarketShift);
		RunEndHandle = Bus->OnRunEnded.AddUObject(this, &ThisClass::HandleRunEnded);
	}
	PreloadGestureClips();
	EnsureBarkText();
}

FLinearColor AOutlandsTraderSite::GetDealerColor() const
{
	return DealerIndex == 1 ? FLinearColor(0.447f, 0.816f, 0.867f) : DealerIndex == 2 ? FLinearColor(0.643f, 0.851f, 0.557f) : FLinearColor(1.0f, 0.824f, 0.412f);
}

FString AOutlandsTraderSite::GoodNameForIndex(int32 GoodIndex) const
{
	const AOutlandsGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AOutlandsGameMode>() : nullptr;
	if (Mode && Mode->GetGoods().IsValidIndex(GoodIndex)) return Mode->GetGoods()[GoodIndex].Name.ToString();
	static const TCHAR* Fallback[] = { TEXT("Ember"), TEXT("Ghostleaf"), TEXT("Signal") };
	return GoodIndex >= 0 && GoodIndex < 3 ? Fallback[GoodIndex] : TEXT("cargo");
}

void AOutlandsTraderSite::Bark(const FString& Line, float Seconds, EOutlandsDealerGesture Gesture)
{
	if (Line.IsEmpty() || !GetWorld()) return;
	CurrentBark = Line;
	BarkShownAt = GetWorld()->GetTimeSeconds();
	BarkDuration = Seconds > 0.0f ? Seconds : 4.0f;
	++BarkCount;
	UpdateBarkText(GetWorld()->GetFirstPlayerController());
	if (Gesture != EOutlandsDealerGesture::None) PlayGesture(Gesture);
	UE_LOG(LogTemp, Verbose, TEXT("[Outlands NPC] %s barks: %s"), *GetDealerPersonName(), *Line);
}

void AOutlandsTraderSite::BarkKind(EOutlandsBarkKind Kind, const FString& GoodName)
{
	LastBarkKind = Kind;
	const FString Line = UOutlandsDealerBarks::PickBarkLine(DealerIndex, Kind, LastVariant, GoodName);
	const float Seconds = (Kind == EOutlandsBarkKind::Shortage || Kind == EOutlandsBarkKind::Surplus || Kind == EOutlandsBarkKind::RunEnd) ? 6.0f : 4.0f;
	Bark(Line, Seconds, UOutlandsDealerBarks::DefaultGestureForKind(Kind));
}

void AOutlandsTraderSite::BarkForTest(int32 LineIndex)
{
	switch (LineIndex)
	{
	case 0: Bark(UOutlandsDealerBarks::GetBarkLine(DealerIndex, EOutlandsBarkKind::Greeting, 0, FString()), 4.0f, EOutlandsDealerGesture::ThumbsUp); LastBarkKind = EOutlandsBarkKind::Greeting; break;
	case 1: Bark(UOutlandsDealerBarks::GetBarkLine(DealerIndex, EOutlandsBarkKind::TradeBig, 0, FString()), 4.0f, EOutlandsDealerGesture::TaDa); LastBarkKind = EOutlandsBarkKind::TradeBig; break;
	case 2: Bark(UOutlandsDealerBarks::GetBarkLine(DealerIndex, EOutlandsBarkKind::Shortage, 0, GoodNameForIndex(2)), 6.0f, EOutlandsDealerGesture::None); LastBarkKind = EOutlandsBarkKind::Shortage; break;
	default: Bark(UOutlandsDealerBarks::GetBarkLine(DealerIndex, EOutlandsBarkKind::Greeting, LineIndex, FString()), 4.0f, EOutlandsDealerGesture::None); LastBarkKind = EOutlandsBarkKind::Greeting; break;
	}
}

bool AOutlandsTraderSite::PlayGesture(EOutlandsDealerGesture Gesture)
{
	if (Gesture == EOutlandsDealerGesture::None || !IsValid(DealerVisualRoot) || !DealerIdle || !GetWorld()) return false;
	// Never a synchronous load here: a trade bark during the suites' ready phase used to flush the async
	// loader for seconds (AS_Ta_Da compression). The clips arrive from PreloadGestureClips; until then the
	// bark shows without a gesture.
	UAnimSequence* Clip = Gesture == EOutlandsDealerGesture::TaDa ? TaDaClip.Get() : ThumbsUpClip.Get();
	if (!Clip)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Outlands NPC] %s: gesture clip %d not loaded yet"), *GetDealerPersonName(), static_cast<int32>(Gesture));
		return false;
	}
	if (!IsGesturing())
	{
		IdlePositionAtGesture = DealerVisualRoot->GetPosition();
	}
	ActiveGesture = Clip;
	GestureStartedAt = GetWorld()->GetTimeSeconds();
	// Only the Body plays the gesture; clothing follows its pose and the Face keeps its idle.
	DealerVisualRoot->PlayAnimation(Clip, false);
	DealerVisualRoot->SetPlayRate(1.0f);
	const float Length = FMath::Clamp(Clip->GetPlayLength(), 0.2f, OutlandsDealer::MaxGestureSeconds);
	GetWorld()->GetTimerManager().SetTimer(GestureTimer, this, &ThisClass::ResumeIdle, Length, false);
	return true;
}

bool AOutlandsTraderSite::IsGesturing() const
{
	return ActiveGesture != nullptr && GetWorld() && GetWorld()->GetTimerManager().IsTimerActive(GestureTimer);
}

void AOutlandsTraderSite::ResumeIdle()
{
	ActiveGesture = nullptr;
	if (!IsValid(DealerVisualRoot) || !DealerIdle || !GetWorld()) return;
	const float Rate = 0.97f + 0.025f * DealerIndex;
	const float Elapsed = static_cast<float>(GetWorld()->GetTimeSeconds() - GestureStartedAt);
	const float Length = FMath::Max(0.01f, DealerIdle->GetPlayLength());
	// Resume the merged idle where it would have been, so the loop phase never pops.
	DealerVisualRoot->PlayAnimation(DealerIdle, true);
	DealerVisualRoot->SetPosition(FMath::Fmod(IdlePositionAtGesture + Elapsed * Rate, Length), false);
	DealerVisualRoot->SetPlayRate(Rate);
}

FString AOutlandsTraderSite::GetDealerBodyAnimationName() const
{
	if (!IsValid(DealerVisualRoot)) return FString();
	const UAnimSingleNodeInstance* Single = DealerVisualRoot->GetSingleNodeInstance();
	const UAnimationAsset* Asset = Single ? Single->GetAnimationAsset() : nullptr;
	return Asset ? Asset->GetName() : FString();
}

bool AOutlandsTraderSite::IsDealerBodyPlaying() const
{
	return IsValid(DealerVisualRoot) && DealerVisualRoot->IsPlaying();
}

void AOutlandsTraderSite::PreloadGestureClips()
{
	// Game worlds only, once, asynchronously: the suites trade during their ready phase and a synchronous
	// LoadObject there stalled a frame for ~4 s (the held-fire check in test_contraband.py).
	if (GestureLoadHandle.IsValid() || AreGestureClipsLoaded() || !GetWorld() || !GetWorld()->IsGameWorld()) return;
	TArray<FSoftObjectPath> Paths;
	Paths.Add(FSoftObjectPath(UOutlandsDealerBarks::GestureAnimationPath(EOutlandsDealerGesture::ThumbsUp)));
	Paths.Add(FSoftObjectPath(UOutlandsDealerBarks::GestureAnimationPath(EOutlandsDealerGesture::TaDa)));
	GestureLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleGestureClipsLoaded), FStreamableManager::DefaultAsyncLoadPriority, false, false, TEXT("OutlandsDealerGestures"));
	if (!GestureLoadHandle.IsValid()) HandleGestureClipsLoaded(); // already resident
}

void AOutlandsTraderSite::HandleGestureClipsLoaded()
{
	ThumbsUpClip = Cast<UAnimSequence>(FSoftObjectPath(UOutlandsDealerBarks::GestureAnimationPath(EOutlandsDealerGesture::ThumbsUp)).ResolveObject());
	TaDaClip = Cast<UAnimSequence>(FSoftObjectPath(UOutlandsDealerBarks::GestureAnimationPath(EOutlandsDealerGesture::TaDa)).ResolveObject());
	if (!ThumbsUpClip || !TaDaClip)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Outlands NPC] %s: gesture clips missing after preload (thumbs %d, ta-da %d)"), *GetDealerPersonName(), ThumbsUpClip != nullptr, TaDaClip != nullptr);
	}
}

void AOutlandsTraderSite::EnsureBarkText()
{
	if (BarkText || !GetWorld() || !GetWorld()->IsGameWorld()) return;
	BarkText = NewObject<UTextRenderComponent>(this, TEXT("BarkText"));
	AddInstanceComponent(BarkText);
	BarkText->SetupAttachment(Mesh);
	if (MarkerText)
	{
		if (MarkerText->Font) BarkText->SetFont(MarkerText->Font);
		if (MarkerText->TextMaterial) BarkText->SetTextMaterial(MarkerText->TextMaterial);
	}
	BarkText->SetWorldSize(22.0f);
	BarkText->SetHorizontalAlignment(EHTA_Center);
	BarkText->SetVerticalAlignment(EVRTA_TextBottom);
	BarkText->SetTextRenderColor(GetDealerColor().ToFColor(true));
	BarkText->SetHiddenInGame(false);
	BarkText->SetVisibility(false);
	BarkText->SetCastShadow(false);
	BarkText->RegisterComponent();
	BarkText->SetWorldScale3D(FVector::OneVector);
}

void AOutlandsTraderSite::UpdateBarkText(const APlayerController* Player)
{
	if (!BarkText) return;
	if (CurrentBark.IsEmpty())
	{
		if (BarkText->IsVisible()) BarkText->SetVisibility(false);
		return;
	}
	// Wrap long lines once near the middle so the label stays a short balloon, not a banner.
	FString Shown = CurrentBark;
	if (Shown.Len() > 26)
	{
		const int32 Middle = Shown.Len() / 2;
		int32 Best = INDEX_NONE;
		for (int32 Index = 0; Index < Shown.Len(); ++Index)
		{
			if (Shown[Index] == TEXT(' ') && (Best == INDEX_NONE || FMath::Abs(Index - Middle) < FMath::Abs(Best - Middle))) Best = Index;
		}
		if (Best != INDEX_NONE) Shown[Best] = TEXT('\n');
	}
	const FText Wanted = FText::FromString(FString::Printf(TEXT("\"%s\""), *Shown));
	if (!BarkText->Text.EqualTo(Wanted)) BarkText->SetText(Wanted);
	const FVector Anchor = IsValid(DealerCharacter) ? DealerCharacter->GetActorLocation() + FVector(0, 0, 250) : GetActorLocation() + FVector(0, 0, 200);
	BarkText->SetWorldLocation(Anchor);
	if (Player)
	{
		FVector ViewLocation;
		FRotator ViewRotation;
		Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
		BarkText->SetWorldRotation(FRotator(0, (ViewLocation - Anchor).Rotation().Yaw, 0));
		// The 22 m rule is about the player, not the camera (which lags a frame behind a teleport and sits behind the pawn).
		const FVector Listener = Player->GetPawn() ? Player->GetPawn()->GetActorLocation() : ViewLocation;
		// While this dealer's trade card is open the card quotes the line itself; the world label would loom behind it.
		const AOutlandsPlayerController* Outlands = Cast<AOutlandsPlayerController>(Player);
		const bool bCardOpenHere = Outlands && Outlands->IsMarketOpen() && Outlands->GetNearbySite() == this;
		BarkText->SetVisibility(!bCardOpenHere && FVector::DistSquared(Listener, Anchor) < FMath::Square(2200.0f));
	}
	else if (!BarkText->IsVisible())
	{
		BarkText->SetVisibility(true);
	}
}

void AOutlandsTraderSite::EnsureEventLight()
{
	// Game worlds only: editor recipes call ConfigureDealer on the map actor and must not persist a light.
	if (EventLight || !GetWorld() || !GetWorld()->IsGameWorld()) return;
	EventLight = NewObject<UPointLightComponent>(this, TEXT("EventLight"));
	AddInstanceComponent(EventLight);
	EventLight->SetupAttachment(Mesh);
	EventLight->SetMobility(EComponentMobility::Movable);
	EventLight->SetIntensityUnits(ELightUnits::Candelas);
	EventLight->SetIntensity(OutlandsDealer::EventLightCandelas);
	EventLight->SetAttenuationRadius(OutlandsDealer::EventLightRadius);
	EventLight->SetLightColor(FLinearColor(1.0f, 0.62f, 0.22f));
	EventLight->SetCastShadows(false);
	EventLight->SetVisibility(false);
	EventLight->RegisterComponent();
	EventLight->SetWorldLocation(GetActorLocation() + FVector(0, -125, 115));
	bEventLightActive = false;
}

void AOutlandsTraderSite::SetEventLightActive(bool bActive)
{
	bEventLightActive = bActive;
	if (EventLight)
	{
		EventLight->SetVisibility(bActive);
		EventLight->SetIntensity(OutlandsDealer::EventLightCandelas);
	}
}

void AOutlandsTraderSite::HandleTradeCommitted(bool bBuy, int32 Units, int32 TotalPrice, int32 GoodIndex, AOutlandsTraderSite* Trader)
{
	if (Trader != this) return;
	if (bBuy) BarkKind(EOutlandsBarkKind::TradeBuy, GoodNameForIndex(GoodIndex));
	else BarkKind(TotalPrice >= OutlandsDealer::BigTradeCredits ? EOutlandsBarkKind::TradeBig : EOutlandsBarkKind::TradeSell, GoodNameForIndex(GoodIndex));
}

void AOutlandsTraderSite::HandleMarketShift(int32 EventDealerIndex, int32 EventGoodIndex, bool bShortage)
{
	const bool bMine = EventDealerIndex == DealerIndex;
	SetEventLightActive(bMine);
	if (bMine) BarkKind(bShortage ? EOutlandsBarkKind::Shortage : EOutlandsBarkKind::Surplus, GoodNameForIndex(EventGoodIndex));
}

void AOutlandsTraderSite::HandleRunEnded(const FOutlandsRunSummary& Summary)
{
	BarkKind(EOutlandsBarkKind::RunEnd, FString());
	bGreeted = false;
	bHotWarned = false;
}

void AOutlandsTraderSite::TickDealerLife(float DeltaSeconds, const APawn* PlayerPawn, const APlayerController* Player)
{
	UWorld* World = GetWorld();
	if (!World) return;
	const double Now = World->GetTimeSeconds();
	const AOutlandsGameMode* Mode = World->GetAuthGameMode<AOutlandsGameMode>();

	// Bark expiry: GetCurrentBark() is empty while the dealer is silent.
	if (!CurrentBark.IsEmpty() && Now - BarkShownAt > BarkDuration)
	{
		CurrentBark.Empty();
		UpdateBarkText(Player);
	}
	else if (!CurrentBark.IsEmpty())
	{
		UpdateBarkText(Player);
	}

	// Stall event light follows the market event (also covers the initial BeginPlay reroll, which does not broadcast).
	const bool bEvent = Mode && Mode->GetEventDealerIndex() == DealerIndex;
	if (bEvent != bEventLightActive) SetEventLightActive(bEvent);
	if (bEventLightActive && EventLight)
	{
		const float Pulse = 0.7f + 0.3f * FMath::Sin(static_cast<float>(Now) * 2.0f * PI / OutlandsDealer::EventLightPulseSeconds);
		EventLight->SetIntensity(OutlandsDealer::EventLightCandelas * Pulse);
	}

	if (!PlayerPawn || !IsValid(DealerCharacter)) return;
	const FVector Anchor = DealerCharacter->GetActorLocation();
	const float Dist2 = FVector::DistSquared2D(PlayerPawn->GetActorLocation(), Anchor);

	// Approach latch: greet on first entry, re-arm once the player wanders off.
	if (!bGreeted && Dist2 < FMath::Square(OutlandsDealer::GreetDistance))
	{
		bGreeted = true;
		const bool bHot = Mode && Mode->GetCargoCount() >= OutlandsDealer::HotCargoUnits;
		if (bHot && !bHotWarned)
		{
			bHotWarned = true;
			BarkKind(EOutlandsBarkKind::Hot, FString());
		}
		else
		{
			BarkKind(EOutlandsBarkKind::Greeting, FString());
		}
	}
	else if (bGreeted && Dist2 > FMath::Square(OutlandsDealer::GreetResetDistance))
	{
		bGreeted = false;
		bHotWarned = false;
	}

	// Market open/close at this stall (polled; the controller's SetMarketOpen is frozen).
	if (const AOutlandsPlayerController* Outlands = Cast<AOutlandsPlayerController>(Player))
	{
		const bool bOpenHere = Outlands->IsMarketOpen() && (bMarketWasOpenHere || Outlands->GetNearbySite() == this);
		if (bOpenHere != bMarketWasOpenHere)
		{
			bMarketWasOpenHere = bOpenHere;
			BarkKind(bOpenHere ? EOutlandsBarkKind::MarketOpen : EOutlandsBarkKind::MarketClose, FString());
		}
	}

	// Raiders near the stall make the dealer nervous (market still opens; suites run with threat off).
	if (Now >= NextRaiderScanAt)
	{
		NextRaiderScanAt = Now + 1.0;
		const UOutlandsRaiderDirector* Director = Mode ? Mode->GetRaiderDirector() : nullptr;
		if (Director && Director->GetRaiderCount() > 0 && Now - RaiderBarkAt > OutlandsDealer::RaiderBarkCooldown &&
			Director->GetNearestRaiderDistance(Anchor) < OutlandsDealer::RaiderBarkRange && Dist2 < FMath::Square(OutlandsDealer::GreetResetDistance))
		{
			RaiderBarkAt = Now;
			BarkKind(EOutlandsBarkKind::Raiders, FString());
		}
	}

	// Idle variation: a gentle play-rate nudge every 20-40 s keeps three identical loops from marching in step.
	if (Now >= NextIdleNudgeAt && IsValid(DealerVisualRoot) && !IsGesturing())
	{
		NextIdleNudgeAt = Now + FMath::FRandRange(20.0f, 40.0f);
		DealerVisualRoot->SetPlayRate(FMath::FRandRange(0.93f, 1.03f));
	}
}

AOutlandsExtractionSite::AOutlandsExtractionSite()
{
	Mesh->SetRelativeScale3D(FVector(2.0f, 2.0f, 0.35f));
	MarkerText->SetRelativeLocation(FVector(0.0f, 0.0f, 180.0f));
	SetMarker(TEXT("EXTRACTION"));
}

FString AOutlandsExtractionSite::GetInteractLabel() const
{
	return TEXT("Extract and bank cargo");
}

AOutlandsResourceSite::AOutlandsResourceSite()
{
	HarvestCollider = CreateDefaultSubobject<UCapsuleComponent>(TEXT("HarvestCollider"));
	HarvestCollider->SetupAttachment(Mesh);
	HarvestCollider->InitCapsuleSize(HarvestCollisionRadius, HarvestCollisionHalfHeight);
	HarvestCollider->SetRelativeLocation(HarvestCollisionOffset);
	HarvestCollider->SetCollisionProfileName(TEXT("BlockAll"));
	HarvestCollider->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HarvestCollider->SetGenerateOverlapEvents(false);
	SetMarker(TEXT("MATERIALS"));
}

void AOutlandsResourceSite::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (!bStockedStateCaptured)
	{
		StockedMeshCollision = Mesh->GetCollisionEnabled();
		bStockedMeshVisible = Mesh->IsVisible();
		bStockedStateCaptured = true;
	}
	ApplyResourceState();
}

FString AOutlandsResourceSite::GetInteractLabel() const
{
	if (RemainingUnits <= 0) return TEXT("Deposit depleted");
	if (!RequiredTool.IsNone())
	{
		const TCHAR* Node = ResourceType == TEXT("Timber") ? TEXT("tree") : TEXT("rock");
		return FString::Printf(TEXT("Hit %s with %s (%d hits left)"),
			Node, *RequiredTool.ToString(), GetHitsRemaining());
	}
	return FString::Printf(TEXT("Gather %s (%d left)"), *ResourceType.ToString(), RemainingUnits);
}

int32 AOutlandsResourceSite::Harvest()
{
	if (!HasAuthority() || !RequiredTool.IsNone()) return 0;
	return ConsumeUnits();
}

int32 AOutlandsResourceSite::HitWithTool(FName ToolType)
{
	if (!HasAuthority() || RequiredTool.IsNone() || ToolType != RequiredTool) return 0;
	return ConsumeUnits();
}

int32 AOutlandsResourceSite::GetHitsRemaining() const
{
	return FMath::DivideAndRoundUp(FMath::Max(0, RemainingUnits), FMath::Max(1, UnitsPerHarvest));
}

int32 AOutlandsResourceSite::ConsumeUnits()
{
	const int32 Taken = FMath::Min(FMath::Max(0, RemainingUnits), FMath::Max(1, UnitsPerHarvest));
	// The depletion event fires while the stocked mesh is still visible (before RestoreUnits hides it).
	if (Taken > 0 && RemainingUnits - Taken <= 0)
		if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnNodeDepleting.Broadcast(this, LastHitFrom);
	if (Taken > 0) RestoreUnits(RemainingUnits - Taken);
	return Taken;
}

void AOutlandsResourceSite::RestoreUnits(int32 Units)
{
	if (RemainingUnits > 0 && Mesh->IsVisible())
	{
		// Capture a map-authored collision change before a newly depleted node hides.
		// The art recipe uses this path after setting Mesh to NoCollision.
		StockedMeshCollision = Mesh->GetCollisionEnabled();
		bStockedMeshVisible = true;
		bStockedStateCaptured = true;
	}
	RemainingUnits = FMath::Max(0, Units);
	ApplyResourceState();
}

void AOutlandsResourceSite::ApplyResourceState()
{
	const float Radius = FMath::Max(1.0f, HarvestCollisionRadius);
	HarvestCollider->SetCapsuleSize(Radius, FMath::Max(Radius, HarvestCollisionHalfHeight));
	HarvestCollider->SetRelativeLocation(HarvestCollisionOffset);
	const bool bToolNode = !RequiredTool.IsNone();
	const bool bStocked = RemainingUnits > 0;
	HarvestCollider->SetCollisionEnabled(bToolNode && bStocked
		? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (bToolNode)
	{
		Mesh->SetVisibility(bStocked && bStockedMeshVisible);
		Mesh->SetCollisionEnabled(bStocked ? StockedMeshCollision : ECollisionEnabled::NoCollision);
	}
	else
	{
		Mesh->SetVisibility(bStockedMeshVisible);
		Mesh->SetCollisionEnabled(StockedMeshCollision);
	}
	SetMarker(RemainingUnits > 0 ? ResourceType.ToString().ToUpper() : TEXT("DEPLETED"));
}
