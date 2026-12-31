#include "Outlands/OutlandsRifleInstance.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "Cosmetics/SaltPawnComponent_CharacterParts.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "Rylra/RylraOperator.h"

void UOutlandsRifleInstance::OnEquipped()
{
	Super::OnEquipped();
	URylraWeaponVisual::Dress(this);
	if (!DropBlockedASC.IsValid())
	{
		if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetPawn()))
		{
			// This persistent rifle is owned by the survival loadout. Salt's drop action
			// deletes the inventory entry, so prevent it for this weapon while equipped.
			ASC->BlockAbilitiesWithTags(FGameplayTagContainer(FGameplayTag::RequestGameplayTag(TEXT("Ability.Type.Action.Drop"))));
			DropBlockedASC = ASC;
		}
	}
}

void UOutlandsRifleInstance::RestoreAnimationLayer()
{
	const ACharacter* Body = Cast<ACharacter>(GetPawn());
	if (!Body || !Body->GetMesh()) return;
	const auto* Parts = Body->FindComponentByClass<USaltPawnComponent_CharacterParts>();
	const auto Anim = PickBestAnimLayer(true,Parts ? Parts->GetCombinedTags(FGameplayTag()) : FGameplayTagContainer());
	if (Anim) Body->GetMesh()->LinkAnimClassLayers(Anim);
}

void UOutlandsRifleInstance::ReleaseDropBlock()
{
	if (UAbilitySystemComponent* ASC = DropBlockedASC.Get())
		ASC->UnBlockAbilitiesWithTags(FGameplayTagContainer(FGameplayTag::RequestGameplayTag(TEXT("Ability.Type.Action.Drop"))));
	DropBlockedASC.Reset();
}

void UOutlandsRifleInstance::OnUnequipped()
{
	ReleaseDropBlock();
	Super::OnUnequipped();
}

void UOutlandsRifleInstance::Configure(const FOutlandsWeaponConfig& Config)
{
	if (!bCapturedDefaults)
	{
		BaseRange = MaxDamageRange;
		BaseAimSpread = SpreadAngleMultiplier_Aiming;
		BaseRecoveryDelay = SpreadRecoveryCooldownDelay;
		BaseStandingSpread = SpreadAngleMultiplier_StandingStill;
		BaseSpreadCurve = *HeatToSpreadCurve.GetRichCurveConst();
		bCapturedDefaults = true;
	}

	// All edits are on this equipped UObject, never on an item/weapon class default.
	ModuleSpreadScale = (Config.Muzzle ? 0.75f : 1.0f) * (Config.Stock ? 0.85f : 1.0f);
	RangeScale = Config.Barrel ? 1.4f : 1.0f;
	MaxDamageRange = BaseRange * RangeScale;
	SpreadAngleMultiplier_Aiming = BaseAimSpread * (Config.Optic ? 0.65f : 1.0f);
	SpreadRecoveryCooldownDelay = BaseRecoveryDelay * (Config.Stock ? 0.6f : 1.0f);
	SpreadAngleMultiplier_StandingStill = BaseStandingSpread * (Config.Barrel ? 0.85f : 1.0f);
	HeatToSpreadCurve.ExternalCurve = nullptr;
	HeatToSpreadCurve.EditorCurveData = BaseSpreadCurve;
	for (auto It = HeatToSpreadCurve.EditorCurveData.GetKeyHandleIterator(); It; ++It)
	{
		FRichCurveKey& Key = HeatToSpreadCurve.EditorCurveData.GetKey(*It);
		Key.Value *= ModuleSpreadScale;
		Key.ArriveTangent *= ModuleSpreadScale;
		Key.LeaveTangent *= ModuleSpreadScale;
	}
	RebuildModuleMeshes(Config);
}

float UOutlandsRifleInstance::GetDistanceAttenuation(float Distance, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags) const
{
	return Super::GetDistanceAttenuation(Distance / RangeScale, SourceTags, TargetTags);
}

void UOutlandsRifleInstance::DestroyEquipmentActors()
{
	ReleaseDropBlock();
	ClearModuleMeshes();
	Super::DestroyEquipmentActors();
}

void UOutlandsRifleInstance::ClearModuleMeshes()
{
	for (UStaticMeshComponent* Component : ModuleMeshes)
	{
		if (IsValid(Component)) Component->DestroyComponent();
	}
	ModuleMeshes.Reset();
	VisibleModuleCount = 0;
}

void UOutlandsRifleInstance::RebuildModuleMeshes(const FOutlandsWeaponConfig& Config)
{
	ClearModuleMeshes();

	const TArray<AActor*> Actors = GetSpawnedActors();
	if (Actors.IsEmpty() || !IsValid(Actors[0])) return;
	AActor* WeaponActor = Actors[0];
	USkeletalMeshComponent* Mesh = WeaponActor->FindComponentByClass<USkeletalMeshComponent>();
	if (!Mesh || !Mesh->GetSkeletalMeshAsset()) return;

	// Each authored mesh contains its bevels, recesses, fasteners and material slots.
	// Local coordinates are centimeters with +X forward, matching the rifle bones.
	auto AddModule = [&](const TCHAR* Name, FName Socket, const FVector& Location)
	{
		const FString Path = FString::Printf(TEXT("/Game/Outlands/Weapons/Modules/%s_Mesh.%s_Mesh"), Name, Name);
		UStaticMesh* Module = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!Module || !Mesh->DoesSocketExist(Socket))
		{
			UE_LOG(LogTemp, Warning, TEXT("[Outlands rifle] Missing authored module %s or socket %s"), Name, *Socket.ToString());
			return;
		}
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(WeaponActor);
		WeaponActor->AddInstanceComponent(Part);
		Part->SetStaticMesh(Module);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetupAttachment(Mesh, Socket);
		Part->SetRelativeLocation(Location);
		Part->SetRelativeScale3D(FVector::OneVector);
		Part->RegisterComponent();
		ModuleMeshes.Add(Part);
		++VisibleModuleCount;
	};
	if (Config.Optic) AddModule(TEXT("SM_OutlandsOptic"), TEXT("Root"), FVector(9.0f, 0.0f, 11.7f));
	if (Config.Muzzle) AddModule(TEXT("SM_OutlandsMuzzle"), TEXT("Muzzle"), FVector::ZeroVector);
	if (Config.Magazine) AddModule(TEXT("SM_OutlandsMagazine"), TEXT("Magazine"), FVector::ZeroVector);
	if (Config.Stock) AddModule(TEXT("SM_OutlandsStock"), TEXT("Root"), FVector::ZeroVector);
	if (Config.Barrel) AddModule(TEXT("SM_OutlandsBarrel"), TEXT("Barrel"), FVector::ZeroVector);
}
