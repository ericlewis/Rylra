#include "Rylra/RylraOperator.h"

#include "Components/StaticMeshComponent.h"
#include "Character/SaltHealthComponent.h"
#include "Cosmetics/SaltControllerComponent_CharacterParts.h"
#include "Cosmetics/SaltPawnComponent_CharacterParts.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Equipment/SaltEquipmentInstance.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "Outlands/OutlandsRaiderController.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraOperator)

const TArray<FSoftObjectPath>& ARylraOperator::PatrolKit()
{
	static const TArray<FSoftObjectPath> Meshes=[]()
	{
		TArray<FSoftObjectPath> Result;
		for (const TCHAR* Part : {
			TEXT("MidBodyPart/Shirt/SK_ShirtSleevesB"),TEXT("MidBodyPart/TacticalVest/SK_Vest"),
			TEXT("MidBodyPart/TacticalVest/SK_VestPresetK_M4Mag"),TEXT("MidBodyPart/TacticalShoulders/SK_Shoulders"),
			TEXT("LowBodyPart/SK_PantsA"),TEXT("LowBodyPart/SK_Boots"),TEXT("MidBodyPart/Gloves/SK_Gloves1A"),
			TEXT("MidBodyPart/WarBelt/SK_WarBelt"),TEXT("UpBodyPart/Helmet/SK_HelmetA"),
			TEXT("MidBodyPart/WarBelt/SK_TBeltPresetB"),TEXT("UpBodyPart/Balaclava/SK_BalaclavaA"),
			TEXT("UpBodyPart/Helmet/SK_HelmetPresetB"),TEXT("UpBodyPart/Helmet/SK_NVGPresetD"),
			TEXT("UpBodyPart/Glasses/SK_GlassesTacticalA")})
		{
			const FString Package=FString(TEXT("/Game/AAAModularSoldier/Modules/ModularSoldierVol_1/Meshes_UE5/"))+Part;
			Result.Emplace(Package+TEXT(".")+FPackageName::GetShortName(Package));
		}
		return Result;
	}();
	return Meshes;
}

ARylraOperator::ARylraOperator()
{
	Uniform = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Uniform"));
	SetRootComponent(Uniform);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Suit(TEXT("/Game/AAAModularSoldier/Modules/ModularSoldierVol_1/Meshes_UE5/SK_SOF_A_ue5.SK_SOF_A_ue5"));
	Uniform->SetSkeletalMeshAsset(Suit.Object);
	Uniform->SetCanEverAffectNavigation(false);
	Uniform->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Uniform->SetGenerateOverlapEvents(false);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Webbing(TEXT("/Game/Rylra/Horizon/Materials/M_Horizon_gasket.M_Horizon_gasket"));
	Uniform->SetMaterialByName(TEXT("MI_PatchesKORD_ColorA"),Webbing.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PackArt(TEXT("/Game/Rylra/Horizon/Kit/SM_Lifeline/StaticMeshes/SM_Lifeline.SM_Lifeline"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BadgeArt(TEXT("/Game/Rylra/Horizon/Kit/SM_VisorLink/StaticMeshes/SM_VisorLink.SM_VisorLink"));
	Lifeline=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lifeline"));
	Helmet=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HelmetTelemetry"));
	Lifeline->SetupAttachment(Uniform,TEXT("spine_04"));
	Helmet->SetupAttachment(Uniform,TEXT("head"));
	Lifeline->SetStaticMesh(PackArt.Object);
	Helmet->SetStaticMesh(BadgeArt.Object);
	for (UStaticMeshComponent* Device : {Lifeline.Get(),Helmet.Get()})
	{
		Device->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Device->SetGenerateOverlapEvents(false);
		Device->SetCanEverAffectNavigation(false);
	}
}

void ARylraOperator::Equip(AController* Controller)
{
	if (!Controller || !Controller->HasAuthority() || !Controller->GetPawn()) return;
	auto* Wearer = Controller->GetPawn()->FindComponentByClass<USaltPawnComponent_CharacterParts>();
	if (!Wearer) return;
	for (AActor* Part : Wearer->GetCharacterPartActors())
		if (IsValid(Part) && Part->IsA<ARylraOperator>()) return;
	FSaltCharacterPart Kit;
	Kit.PartClass = StaticClass();
	if (auto* Loadout = Controller->FindComponentByClass<USaltControllerComponent_CharacterParts>())
	{
		// Keep the component's list in sync so Salt reapplies the same suit after death.
		Loadout->RemoveAllCharacterParts();
		Loadout->AddCharacterPart(Kit);
	}
	else
	{
		Wearer->RemoveAllCharacterParts();
		Wearer->AddCharacterPart(Kit);
	}
}

void ARylraOperator::BeginPlay()
{
	Super::BeginPlay();
	if (const ACharacter* Body = Cast<ACharacter>(GetParentActor()))
	{
		const bool bPatrol=Body->GetController() && Body->GetController()->IsA<AOutlandsRaiderController>();
		if (bPatrol)
		{
			// The director requests these as one async group before a squad can spawn.
			// Keep the stock Salt pawn and a single pose evaluation for all the pieces.
			for (int32 Index=0;Index<PatrolKit().Num();++Index)
			{
				auto* PartMesh=Cast<USkeletalMesh>(PatrolKit()[Index].ResolveObject());
				if (!ensure(PartMesh)) continue;
				auto* Part=Index==0 ? Uniform.Get() : NewObject<USkeletalMeshComponent>(this,NAME_None,RF_Transient);
				Part->EmptyOverrideMaterials();
				Part->SetSkeletalMeshAsset(PartMesh);
				if (Index==0) continue;
				Part->SetupAttachment(Uniform);
				Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Part->SetGenerateOverlapEvents(false);
				Part->SetCanEverAffectNavigation(false);
				AddInstanceComponent(Part);
				Part->RegisterComponent();
			}
		}
		TInlineComponentArray<USkeletalMeshComponent*> Parts(this);
		for (auto* Part : Parts) Part->SetLeaderPoseComponent(Body->GetMesh());
		// Convert the artist's component-space mounting points into bone-local poses.
		// Using the reference skeleton avoids baking the first frame of an idle or reload.
		const auto& Bones=Uniform->GetSkeletalMeshAsset()->GetRefSkeleton();
		auto Attach=[&](USceneComponent* Device,FVector Location,FQuat Rotation=FRotator(0,90,0).Quaternion())
		{
			FTransform Joint=FTransform::Identity;
			for (int32 I=Bones.FindBoneIndex(Device->GetAttachSocketName()); I!=INDEX_NONE; I=Bones.GetParentIndex(I))
				Joint*=Bones.GetRefBonePose()[I];
			Device->SetRelativeTransform(FTransform(Rotation,Location).GetRelativeTransform(Joint));
		};
		Attach(Lifeline,FVector(0,bPatrol ? -16.5 : -24.,130.3));
		Lifeline->SetRelativeScale3D(FVector(.68f));
		for (FName Slot : {FName(TEXT("Salt_arc")), FName(TEXT("Salt_ice")), FName(TEXT("Salt_display")), FName(TEXT("Salt_fire"))})
		{
			if (Lifeline->GetMaterialIndex(Slot)!=INDEX_NONE)
				Lifeline->SetMaterialByName(Slot,Lifeline->GetMaterial(Lifeline->GetMaterialIndex(TEXT("Salt_gasket"))));
		}
		Attach(Helmet,FVector(0,-15.45,171.4));
		Helmet->SetVisibility(false);
		if (!bPatrol)
		{
			// One visual on the pack while the hands are busy. The actual item
			// remains in Salt's quickbar, sharing ammo, upgrades and abilities.
			Carried=NewObject<URylraWeaponVisual>(this,TEXT("PackRifle"),RF_Transient);
			AddInstanceComponent(Carried);
			Carried->SetupAttachment(Uniform,TEXT("spine_04"));
			Carried->RegisterComponent();
			Carried->SetModel(false,false);
			Attach(Carried,FVector(-25,-18.7,135),FRotationMatrix::MakeFromYZ(FVector(-.14,0,-1),FVector(1,0,-.14)).ToQuat());
			Carried->SetVisibility(false,true);
			if (auto* Bus=UOutlandsEventBus::Get(this))
				Bus->OnToolChanged.AddWeakLambda(this,[this](uint8)
				{
					const auto* Wearer = Cast<APawn>(GetParentActor());
					const auto* OwnerController = Wearer ? Wearer->GetController() : nullptr;
					const auto* Tools = OwnerController ? OwnerController->FindComponentByClass<UOutlandsHarvestComponent>() : nullptr;
					if (Tools) Carried->SetVisibility(Tools->GetSelectedTool()!=EOutlandsHeldTool::Rifle,true);
				});
		}
		const FLinearColor Under(.034f,.045f,.052f), Outer(.089f,.121f,.131f);
		const FLinearColor Ceramic=bPatrol ? FLinearColor(.28f,.104f,.042f) : FLinearColor(.265f,.262f,.17f);
		const FLinearColor Trim=bPatrol ? FLinearColor(.33f,.13f,.046f) : FLinearColor(.13f,.156f,.115f);
		for (auto* Part : Parts)
		for (const auto& Slot : Part->GetMaterialSlotNames())
		{
			const FString Name=Slot.ToString();
			const bool bPlate=Name.StartsWith(TEXT("MI_HeadGear")) || Name.StartsWith(TEXT("MI_Unloading"));
			const bool bBag=Name.StartsWith(TEXT("MI_Pouches"));
			if (!bPlate && !bBag && !Name.StartsWith(TEXT("MI_Pants")) && !Name.StartsWith(TEXT("MI_Shirt")) && !Name.StartsWith(TEXT("MI_Glove"))) continue;
			if (auto* Fabric=Part->CreateDynamicMaterialInstance(Part->GetMaterialIndex(Slot)))
			{
				Fabric->SetVectorParameterValue(TEXT("Tile A tint"),bPlate ? Ceramic : Under);
				Fabric->SetVectorParameterValue(TEXT("Tile B tint"),bBag ? Trim : Outer);
				Fabric->SetVectorParameterValue(TEXT("Tile C tint"),bPlate ? Trim : Under);
				Fabric->SetVectorParameterValue(TEXT("Tile D tint"),bPlate ? Under : Outer);
			}
		}
		Gauge=Lifeline->CreateDynamicMaterialInstance(Lifeline->GetMaterialIndex(TEXT("Salt_reserve")));
		if (auto* Health=USaltHealthComponent::FindHealthComponent(Body))
		{
			Health->OnHealthChanged.AddUniqueDynamic(this,&ThisClass::HealthChanged);
			HealthChanged(Health,0,0,nullptr);
		}
		UE_LOG(LogTemp,Display,TEXT("[Rylra] Uniform %s follows %s"), *GetNameSafe(Uniform->GetSkeletalMeshAsset()), *GetNameSafe(Body));
	}
}

void ARylraOperator::ShowCrewGear(const UOutlandsHarvestComponent* Tools,uint8 Tool,uint8 Swing)
{
	auto* Body = Cast<ACharacter>(GetParentActor());
	if (!Body || !Tools || Body->IsLocallyControlled() || !Carried) return;
	const bool bInitial = LastTool==MAX_uint8;
	if (Tool!=LastTool)
	{
		if (IsValid(CrewTool)) CrewTool->DestroyComponent();
		CrewTool = Tools->MakeHandTool(Body,static_cast<EOutlandsHeldTool>(Tool));
		Carried->SetVisibility(CrewTool!=nullptr,true);
		if (!CrewTool && !bInitial) Tools->ApplyToolPose(Body,false);
		LastTool = Tool;
	}
	// Replicated equipment can bind its rifle layer after the crew update.
	// Recheck the layer while carrying a hand tool, including on late joins.
	if (CrewTool) Tools->ApplyToolPose(Body,true);
	if (!bInitial && CrewTool && Swing!=LastSwing) Tools->PlayCrewSwing(Body);
	LastSwing = Swing;
}

void ARylraOperator::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsValid(CrewTool)) CrewTool->DestroyComponent();
	if (auto* Bus=UOutlandsEventBus::Get(this)) Bus->OnToolChanged.RemoveAll(this);
	Super::EndPlay(Reason);
}

void ARylraOperator::HealthChanged(USaltHealthComponent* Health, float, float, AActor*)
{
	if (Gauge) Gauge->SetScalarParameterValue(TEXT("Reserve"),Health->GetHealthNormalized());
}

URylraWeaponVisual::URylraWeaponVisual()
{
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> RifleArt(TEXT("/Game/m4a1_Gun/Meshes/SK_m4a1.SK_m4a1"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> MagArt(TEXT("/Game/m4a1_Gun/Meshes/SM_m4_Mag.SM_m4_Mag"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Finish(TEXT("/Game/m4a1_Gun/Materials/Material_Instances/MI_m4_Body_Winter.MI_m4_Body_Winter"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> PistolArt(TEXT("/Game/V100/New_Redux/Skeletal/SK_RV100_Merged.SK_RV100_Merged"));
	LongGun = RifleArt.Object;
	Sidearm = PistolArt.Object;
	Magazine = MagArt.Object;
	Ceramic = Finish.Object;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
}

void URylraWeaponVisual::SetModel(bool bSidearm, bool bViewModel)
{
	SetSkeletalMeshAsset(bSidearm ? Sidearm : LongGun);
	if (bSidearm) return;
	SetMaterial(2,Ceramic);
	auto* Part = NewObject<UStaticMeshComponent>(GetOwner(),NAME_None,RF_Transient);
	GetOwner()->AddInstanceComponent(Part);
	Part->SetStaticMesh(Magazine);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetupAttachment(this,TEXT("MagazineSocket"));
	if (bViewModel)
	{
		Part->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		Part->SetCastShadow(false);
	}
	Part->RegisterComponent();
}

void URylraWeaponVisual::Dress(USaltEquipmentInstance* Item)
{
	if (!Item) return;
	for (AActor* Actor : Item->GetSpawnedActors())
	{
		if (!IsValid(Actor) || Actor->FindComponentByClass<URylraWeaponVisual>()) continue;
		auto* Rig = Actor->FindComponentByClass<USkeletalMeshComponent>();
		if (!Rig || !Rig->GetSkeletalMeshAsset()) continue;
		const FName Name = Rig->GetSkeletalMeshAsset()->GetFName();
		if (Name != TEXT("SK_Rifle") && Name != TEXT("SK_Pistol")) continue;
		auto* Skin = NewObject<URylraWeaponVisual>(Actor,NAME_None,RF_Transient);
		Actor->AddInstanceComponent(Skin);
		Skin->SetupAttachment(Rig);
		// Align the artwork with the supporting hand in Salt's two-handed pose.
		if (Name==TEXT("SK_Rifle")) Skin->SetRelativeLocation(FVector(0,0,-3.1));
		Skin->RegisterComponent();
		Skin->SetModel(Name==TEXT("SK_Pistol"),false);
		// The Salt animation rig owns the cue sockets. Hide its surface only.
		Rig->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Rig->SetVisibility(false,false);
		Rig->SetCastShadow(false);
		UE_LOG(LogTemp,Display,TEXT("[Rylra] %s visual on %s"), *GetNameSafe(Skin->GetSkeletalMeshAsset()), *GetNameSafe(Actor));
	}
}
