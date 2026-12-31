#include "Rylra/RylraCamera.h"

#include "Camera/SaltCameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Cosmetics/SaltPawnComponent_CharacterParts.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Character.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Outlands/OutlandsRifleInstance.h"
#include "Outlands/OutlandsWeaponComponent.h"
#include "Rylra/RylraFieldComponent.h"
#include "Rylra/RylraOperator.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraCamera)

ARylraCamera::ARylraCamera(const FObjectInitializer& Init) : Super(Init)
{
	SetHidden(false);
	Fitting=CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("EquipmentView"));
	Fitting->SetupAttachment(GetRootComponent());
	Fitting->SetAbsolute(true,true,true);
	Fitting->bCaptureEveryFrame=false;
	Fitting->bCaptureOnMovement=false;
	Fitting->bConsiderUnrenderedOpaquePixelAsFullyTranslucent=true;
	Fitting->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Fitting->CaptureSource=ESceneCaptureSource::SCS_SceneColorHDR;
	Fitting->FOVAngle=16.0f;
	Fitting->ShowFlags.SetAtmosphere(false);
	Fitting->ShowFlags.SetFog(false);
	Fitting->ShowFlags.SetVolumetricFog(false);
	Fitting->ShowFlags.SetPostProcessing(false);
	Fitting->ShowFlags.SetPostProcessMaterial(false);
	Fitting->ShowFlags.SetMotionBlur(false);
	Fitting->ShowFlags.SetTemporalAA(false);
	Fitting->ShowFlags.SetScreenPercentage(false);
	Fitting->ShowFlags.SetScreenSpaceReflections(false);
	Fitting->ShowFlags.SetDynamicShadows(false);
	KeyLight=CreateDefaultSubobject<UPointLightComponent>(TEXT("EquipmentKey"));
	RimLight=CreateDefaultSubobject<UPointLightComponent>(TEXT("EquipmentRim"));
	for (auto* Light : {KeyLight.Get(),RimLight.Get()})
	{
		Light->SetupAttachment(GetRootComponent());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetAbsolute(true,true,true);
		Light->SetLightingChannels(false,false,true);
		Light->SetUseInverseSquaredFalloff(false);
		Light->SetLightFalloffExponent(1.3f);
		Light->SetAttenuationRadius(580);
		Light->SetCastShadows(false);
		Light->SetVisibility(false);
	}
	KeyLight->SetLightColor(FLinearColor(1.f,.88f,.73f));
	KeyLight->SetIntensity(4.5f);
	RimLight->SetLightColor(FLinearColor(.55f,.78f,1.f));
	RimLight->SetIntensity(4.85f);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> AxeScan(TEXT("/Game/Rylra/Scans/wooden_axe_02/SM_wooden_axe_02/StaticMeshes/SM_wooden_axe_02.SM_wooden_axe_02"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PickScan(TEXT("/Game/Rylra/Scans/picke_dirty_01/SM_picke_dirty_01/StaticMeshes/SM_picke_dirty_01.SM_picke_dirty_01"));
	Hatchet = AxeScan.Object;
	Pick = PickScan.Object;
	Rain = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Squall"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Drops(TEXT("/Game/Rylra/Weather/SM_Drizzle/StaticMeshes/SM_Drizzle.SM_Drizzle"));
	Rain->SetStaticMesh(Drops.Object);
	Rain->SetupAttachment(GetRootComponent());
	Rain->SetAbsolute(true,true,true);
	Rain->SetCastShadow(false);
	Rain->SetCanEverAffectNavigation(false);
	Rain->SetForceDisableNanite(true);
	Rain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Rain->SetBoundsScale(1.8f);
	Rain->SetVisibility(false);
	HandTool = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FirstPersonTool"));
	Equipment = CreateDefaultSubobject<URylraWeaponVisual>(TEXT("FirstPersonItem"));
	Sleeves = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("FirstPersonSleeves"));
	Gloves = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonGloves"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Cuffs(TEXT("/Game/Rylra/Operator/SK_FieldSleeves.SK_FieldSleeves"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> GloveArt(TEXT("/Game/AAAModularSoldier/Modules/ModularSoldierVol_1/Meshes_UE5/MidBodyPart/Gloves/SK_Gloves1A.SK_Gloves1A"));
	Sleeves->SetSkinnedAssetAndUpdate(Cuffs.Object);
	Gloves->SetSkeletalMeshAsset(GloveArt.Object);
	UMeshComponent* ViewMeshes[]={ HandTool.Get(), Equipment.Get(), Sleeves.Get(), Gloves.Get() };
	for (UMeshComponent* Part : ViewMeshes)
	{
		Part->SetupAttachment(GetRootComponent());
		Part->SetAbsolute(true,true,true);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		Part->bForceMipStreaming = true;
		Part->SetVisibility(false);
	}
}

void ARylraCamera::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	Super::UpdateViewTarget(OutVT,DeltaTime);
	auto* PC = Cast<AOutlandsPlayerController>(PCOwner);
	ACharacter* Body = PC ? PC->GetCharacter() : nullptr;
	if (!Body || OutVT.Target!=Body || !PC->IsLocalController())
	{
		KeyLight->SetVisibility(false);
		RimLight->SetVisibility(false);
		HandTool->SetVisibility(false);
		Rain->SetVisibility(false);
		Equipment->SetVisibility(false,true);
		Sleeves->SetVisibility(false);
		Gloves->SetVisibility(false);
		LastMagazine=INDEX_NONE;
		return;
	}
	// The normal shoulder shot, collision and aiming transitions come from Salt.
	FMinimalViewInfo& View = OutVT.POV;
	UpdateEquipmentView(PC,Body,View);
	View.bUseFirstPersonParameters = PC->IsFirstPerson();
	if (PC->IsFirstPerson())
	{
		const float Speed = Body->GetVelocity().Size2D();
		const float Weight = Body->GetCharacterMovement()->IsMovingOnGround() ? FMath::Min(Speed/460.f,1.f) : 0.f;
		Amplitude = FMath::FInterpTo(Amplitude,Weight,DeltaTime,9);
		Stride += DeltaTime*FMath::Clamp(Speed/53.f,2.f,12.f);
		const float Offset = Body->GetPawnViewLocation().Z-Body->GetActorLocation().Z;
		EyeHeight = EyeHeight == 0 ? Offset : FMath::FInterpTo(EyeHeight,Offset,DeltaTime,15);
		View.Location = Body->GetActorLocation() + FVector(0,0,EyeHeight + Amplitude*.95f*FMath::Sin(2*Stride));
		View.Rotation = PC->GetControlRotation();
		View.Rotation.Roll += Amplitude*.2f*FMath::Sin(Stride);
		View.FOV = FMath::Clamp(View.FOV+10,65.f,104.f);
		View.FirstPersonFOV = 82.f;
		View.FirstPersonScale = .32f;
	}
	else
	{
		EyeHeight = 0;
		Amplitude = 0;
	}
	SetActorLocationAndRotation(View.Location,View.Rotation);
	const float RainLevel = PC->Field->HasCover() ? 0.f : PC->Field->GetStorm();
	Rain->SetVisibility(RainLevel > .055f);
	if (Rain->IsVisible())
	{
		if (!RainMaterial) RainMaterial = Rain->CreateDynamicMaterialInstance(0);
		if (RainMaterial) RainMaterial->SetScalarParameterValue(TEXT("Squall"),RainLevel);
		// A volume in world space keeps the rain direction independent of view yaw and pitch.
		if (FVector::DistSquared(Rain->GetComponentLocation(),View.Location)>FMath::Square(320.f))
			Rain->SetWorldLocation(View.Location,false,nullptr,ETeleportType::TeleportPhysics);
	}
	const bool bDraw = PC->IsFirstPerson() && !PC->IsAnyPanelOpen() && !PC->Field->IsPlacing() && !PC->Construction->GetIsBuildMode();
	const bool bGear = PC->Harvesting->GetSelectedTool()==EOutlandsHeldTool::Rifle;
	const float Side = Amplitude*1.7f*FMath::Sin(Stride);
	const float Lift = Amplitude*1.2f*FMath::Cos(2*Stride);
	if (bDraw && !bGear)
	{
		const bool bAxe = PC->Harvesting->GetSelectedTool()==EOutlandsHeldTool::Axe;
		UStaticMesh* Scan = bAxe ? Hatchet.Get() : Pick.Get();
		if (HandTool->GetStaticMesh()!=Scan) HandTool->SetStaticMesh(Scan);
		HandTool->SetWorldScale3D(FVector(bAxe ? .91f : .66f));
		const float Phase = PC->Harvesting->GetSwingProgress();
		// Pull back, cross the centre at the tool's contact time (0.30 / 0.85), then recover.
		const float Pull = FMath::Sin(PI*FMath::Min(Phase/.3f,1.f));
		const float Cut = FMath::SmoothStep(.15f,.37f,Phase)*(1-FMath::SmoothStep(.42f,.98f,Phase));
		const FVector Grip(52.f+Cut*14-Pull*6, 32.f+Side-Cut*21, (bAxe ? -47.f : -56.f)+Lift+Pull*9+Cut*13);
		const float Idle = FMath::Sin(2.35f*GetWorld()->GetTimeSeconds())*(1.f-Cut);
		const FRotator Tilt(-17.f+Pull*32.f-Cut*44.f,-25.f,-8.f-Cut*9.f+.68f*Idle);
		HandTool->SetWorldLocationAndRotation(View.Location+View.Rotation.RotateVector(Grip),View.Rotation.Quaternion()*Tilt.Quaternion()*FRotator(0,bAxe?-90.f:0.f,0).Quaternion());
	}
	HandTool->SetVisibility(bDraw && !bGear);
	const bool bShowRifle = bDraw && bGear && PC->ModularWeapon->IsRifleReady();
	URylraWeaponVisual* Held=nullptr;
	if (bShowRifle)
	{
		if (!Equipment->GetSkeletalMeshAsset()) Equipment->SetModel(false,true);
		float Aim=0.f;
		if (const auto* Camera=USaltCameraComponent::FindCameraComponent(Body))
		{
			FGameplayTag Tag;
			float Weight=0;
			Camera->GetBlendInfo(Weight,Tag);
			if (Tag==FGameplayTag::RequestGameplayTag(TEXT("Salt.Weapon.SteadyAimingCamera"))) Aim=Weight;
		}
		const int32 Ammo=PC->ModularWeapon->GetLoadedAmmo();
		if (LastMagazine>Ammo) Kick=1.f;
		LastMagazine=Ammo;
		const FVector Grip=FMath::Lerp(FVector(42,18+Side,-21+Lift),FVector(48,0,-20.f),Aim);
		const FRotator Tilt(Kick*1.05f,-100.f+Aim*10.f,3.f*(1.f-Aim));
		Equipment->SetWorldLocationAndRotation(View.Location+View.Rotation.RotateVector(Grip+FVector(-2.4f*Kick,0,.29f*Kick)),
			View.Rotation.Quaternion()*Tilt.Quaternion());
		Kick=FMath::FInterpTo(Kick,0.f,DeltaTime,10.f);
		if (const auto* Rifle=PC->ModularWeapon->GetEquippedRifle())
			for (AActor* Actor : Rifle->GetSpawnedActors())
				if (IsValid(Actor) && (Held=Actor->FindComponentByClass<URylraWeaponVisual>())) break;
		if (Held)
		{
			// Reuse Salt's evaluated hand pose in the camera rifle's coordinate
			// system, including the support arm's movement through a reload.
			if (ArmPose.Get()!=Body->GetMesh())
			{
				ArmPose=Body->GetMesh();
				ArmPose->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				Gloves->SetLeaderPoseComponent(ArmPose.Get());
			}
			const FTransform Relative=Body->GetMesh()->GetComponentTransform().GetRelativeTransform(Held->GetComponentTransform());
			const FTransform Pose=Relative*Equipment->GetComponentTransform();
			Sleeves->SetWorldTransform(Pose);
			Gloves->SetWorldTransform(Pose);
			// The natural third-person shoulders would pass through the camera in
			// this projection. Pivot each skinned arm about its animated wrist.
			// This keeps the support hand fixed on the rail and preserves bone lengths.
			Sleeves->CopyPoseFromSkeletalComponent(ArmPose.Get());
			auto PlaceElbow=[&](FName Arm, FName Elbow, FName Wrist, float SideSign)
			{
				const auto* Leader=ArmPose.Get();
				const FVector Hand=Leader->GetSocketTransform(Wrist,RTS_Component).GetLocation();
				const FVector Lower=Leader->GetSocketTransform(Elbow,RTS_Component).GetLocation();
				const FVector Current=(Lower-Hand).GetSafeNormal();
				const FVector Direction=View.Rotation.RotateVector(FVector(-.53f,.43f*SideSign,-.83f).GetSafeNormal());
				const FVector Target=Pose.InverseTransformVectorNoScale(Direction);
				const FQuat Pivot=FQuat::FindBetweenNormals(Current,Target);
				FTransform Upper=Leader->GetSocketTransform(Arm,RTS_Component);
				Upper.SetRotation(Pivot*Upper.GetRotation());
				Upper.SetLocation(Hand+Pivot.RotateVector(Upper.GetLocation()-Hand));
				Sleeves->SetBoneTransformByName(Arm,Upper,EBoneSpaces::ComponentSpace);
			};
			PlaceElbow(TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),-1.f);
			PlaceElbow(TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r"),1.f);
			Sleeves->RefreshBoneTransforms();
		}
	}
	else { LastMagazine=INDEX_NONE; Kick=0; }
	Sleeves->SetVisibility(Held!=nullptr);
	Gloves->SetVisibility(Held!=nullptr);
	Equipment->SetVisibility(bShowRifle,true);
}

void ARylraCamera::UpdateEquipmentView(AOutlandsPlayerController* PC,ACharacter* Body,FMinimalViewInfo& View)
{
	const bool bBook=PC->Field && PC->Field->IsOpen();
	const bool bShow=bBook && PC->Field->HasEquipmentView();
	KeyLight->SetVisibility(bShow);
	RimLight->SetVisibility(bShow);
	if (!bBook)
	{
		CaptureAfter=0;
		return;
	}
	if (!FieldGlass)
		FieldGlass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Rylra/FieldUI/M_FieldGlass.M_FieldGlass"));
	if (FieldGlass)
	{
		View.PostProcessSettings.AddBlendable(FieldGlass.Get(),1.f);
		View.PostProcessBlendWeight=1.f;
	}
	if (!bShow || GetWorld()->GetTimeSeconds()<CaptureAfter) return;
	CaptureAfter=GetWorld()->GetTimeSeconds()+1./24.;

	// Render only the current outfit and held item. The capture is local, keeps
	// the original skeleton and never creates a second playable pawn.
	if (!PortraitBuffer)
	{
		PortraitBuffer=NewObject<UTextureRenderTarget2D>(this);
		PortraitBuffer->ClearColor=FLinearColor(0,0,0,1);
		PortraitBuffer->InitCustomFormat(720,1152,PF_FloatRGBA,true);
		PortraitBuffer->UpdateResourceImmediate(true);
		Fitting->TextureTarget=PortraitBuffer;
		if (auto* Master=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Rylra/FieldUI/M_Operator.M_Operator")))
		{
			Portrait=UMaterialInstanceDynamic::Create(Master,this);
			Portrait->SetTextureParameterValue(TEXT("Operator"),PortraitBuffer);
		}
	}
	Fitting->ClearShowOnlyComponents();
	auto ShowMesh=[this](UMeshComponent* Part)
	{
		if (!IsValid(Part) || !Part->IsVisible()) return;
		Part->SetLightingChannels(true,false,true);
		Fitting->ShowOnlyComponent(Part);
	};
	auto AddActor=[&](AActor* Actor)
	{
		if (!IsValid(Actor) || Actor->IsHidden()) return;
		TInlineComponentArray<UMeshComponent*> Parts(Actor);
		for (auto* Part : Parts) ShowMesh(Part);
	};
	if (auto* Outfit=Body->FindComponentByClass<USaltPawnComponent_CharacterParts>())
		for (AActor* Part : Outfit->GetCharacterPartActors()) AddActor(Part);
	if (auto* Tool=PC->Harvesting->GetToolMeshComponent()) ShowMesh(Tool);
	else if (auto* Item=PC->ModularWeapon->GetEquippedRifle())
		for (AActor* Weapon : Item->GetSpawnedActors()) AddActor(Weapon);
	const FRotator Orbit(0,Body->GetActorRotation().Yaw+PC->Field->PortraitYaw(),0);
	const FVector Center=Body->GetMesh()->GetComponentLocation()+FVector(0,0,94);
	Fitting->SetWorldLocationAndRotation(Center+Orbit.Vector()*480,FRotator(0,Orbit.Yaw+180,0));
	KeyLight->SetWorldLocation(Center+Orbit.RotateVector(FVector(165,108,153)));
	RimLight->SetWorldLocation(Center+Orbit.RotateVector(FVector(-80,-172,111)));
	Fitting->CaptureScene();
}
