#include "Outlands/OutlandsWeaponComponent.h"

#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsRifleInstance.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Rylra/RylraOperator.h"
#include "Character/SaltHeroComponent.h"
#include "Character/SaltPawnExtensionComponent.h"
#include "Equipment/SaltEquipmentManagerComponent.h"
#include "Equipment/SaltQuickBarComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameModes/SaltExperienceManagerComponent.h"
#include "Inventory/InventoryFragment_SetStats.h"
#include "Inventory/SaltInventoryItemDefinition.h"
#include "Inventory/SaltInventoryItemInstance.h"
#include "Inventory/SaltInventoryManagerComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace OutlandsRifle
{
	FGameplayTag AmmoTag() { return FGameplayTag::RequestGameplayTag(TEXT("Salt.ShooterGame.Weapon.MagazineAmmo")); }
	FGameplayTag CapacityTag() { return FGameplayTag::RequestGameplayTag(TEXT("Salt.ShooterGame.Weapon.MagazineSize")); }
	FGameplayTag SpareTag() { return FGameplayTag::RequestGameplayTag(TEXT("Salt.ShooterGame.Weapon.SpareAmmo")); }
	const TCHAR* Names[] = { TEXT("Optic"), TEXT("Muzzle brake"), TEXT("Extended magazine"), TEXT("Stabilized stock"), TEXT("Long barrel") };
	const TCHAR* Effects[] = { TEXT("35% tighter aimed spread"), TEXT("25% tighter shot spread"), TEXT("50% more magazine capacity"), TEXT("15% tighter spread   /   40% less recovery time"), TEXT("40% more range   /   15% less spread at rest") };
	const FName Modules[] = { TEXT("OpticModule"), TEXT("MuzzleModule"), TEXT("MagazineModule"), TEXT("StockModule"), TEXT("BarrelModule") };
	const int32 ScrapCosts[] = { 12, 10, 14, 12, 16 };
	int32& Part(FOutlandsWeaponConfig& Config, int32 Slot)
	{
		switch (Slot)
		{
		case 0: return Config.Optic;
		case 1: return Config.Muzzle;
		case 2: return Config.Magazine;
		case 3: return Config.Stock;
		default: return Config.Barrel;
		}
	}
	uint32 Signature(const FOutlandsWeaponConfig& Config)
	{
		return !!Config.Optic | (!!Config.Muzzle << 1) | (!!Config.Magazine << 2) | (!!Config.Stock << 3) | (!!Config.Barrel << 4);
	}
	void SetStack(USaltInventoryItemInstance* Item, FGameplayTag Tag, int32 Value)
	{
		const int32 Difference = Value - Item->GetStatTagStackCount(Tag);
		if (Difference > 0) Item->AddStatTagStack(Tag, Difference);
		else if (Difference < 0) Item->RemoveStatTagStack(Tag, -Difference);
	}
}

UOutlandsWeaponComponent::UOutlandsWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.25f;
	RifleDefinition = TSoftClassPtr<USaltInventoryItemDefinition>(FSoftObjectPath(
		TEXT("/Game/Outlands/Weapons/ID_OutlandsRifle.ID_OutlandsRifle_C")));
}

void UOutlandsWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetOwner()->HasAuthority())
	{
		auto* Rifle = GetEquippedRifle();
		RifleItem = Rifle ? Cast<USaltInventoryItemInstance>(Rifle->GetInstigator()) : nullptr;
		const auto* Bag = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
		if (Rifle && Bag && Bag->IsWorldReady())
		{
			const auto Config = Bag->GetWeaponConfig();
			const auto Current = OutlandsRifle::Signature(Config);
			if (ConfiguredRifle.Get()!=Rifle || Current!=ConfigSignature)
			{
				Rifle->Configure(Config);
				ConfiguredRifle = Rifle;
				ConfigSignature = Current;
			}
		}
		return;
	}
	EnsureRifle();
	UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	if (Survival && Survival->IsWorldReady() && (ConfiguredRifle.Get() != GetEquippedRifle()
		|| ConfigSignature != OutlandsRifle::Signature(Survival->GetWeaponConfig())))
	{
		ApplyConfiguration();
	}
	ApplyPendingAmmo();
	NormalizeAmmoToCapacity();
	if (Survival && RifleItem && !bPendingAmmo)
	{
		const int32 Loaded = GetLoadedAmmo();
		const int32 Spare = GetSpareAmmo();
		if (bObservedAmmo && (Loaded != LastLoadedAmmo || Spare != LastSpareAmmo))
			Survival->MarkDirty();
		LastLoadedAmmo = Loaded;
		LastSpareAmmo = Spare;
		bObservedAmmo = true;
	}
}

void UOutlandsWeaponComponent::EnsureRifle()
{
	AController* Controller = Cast<AController>(GetOwner());
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	if (!Pawn || !Survival || !Survival->IsWorldReady()) return;
	const USaltPawnExtensionComponent* Extension = Pawn->FindComponentByClass<USaltPawnExtensionComponent>();
	const USaltHeroComponent* Hero = Pawn->FindComponentByClass<USaltHeroComponent>();
	if (!Extension || !Extension->GetSaltAbilitySystemComponent() || !Hero || (Controller->IsLocalController() && !Hero->IsReadyToBindInputs())) return;
	AGameStateBase* State = GetWorld()->GetGameState();
	USaltExperienceManagerComponent* Experience = State ? State->FindComponentByClass<USaltExperienceManagerComponent>() : nullptr;
	if (!Experience || !Experience->IsExperienceLoaded()) return;
	USaltQuickBarComponent* QuickBar = GetOwner()->FindComponentByClass<USaltQuickBarComponent>();
	USaltInventoryManagerComponent* Inventory = GetOwner()->FindComponentByClass<USaltInventoryManagerComponent>();
	if (!QuickBar || !Inventory || !Pawn->FindComponentByClass<USaltEquipmentManagerComponent>() || QuickBar->GetSlots().IsEmpty()) return;
	if (EquippedPawn.Get() == Pawn)
	{
		// Do not manufacture replacement rifles when the player uses Salt's drop action.
		// A pickup updates the inventory, while the initial loadout is granted once per pawn.
		if (RifleItem && !Inventory->GetAllItems().Contains(RifleItem)) RifleItem = nullptr;
		if (!RifleItem && !RifleDefinition.IsNull())
			RifleItem = Inventory->FindFirstItemStackByDefinition(RifleDefinition.Get());
		return;
	}

	// Switching Salt body styles can reinitialize the animation instance. Do this
	// before the quickbar links the equipped layer, even on a fast first spawn.
	ARylraOperator::Equip(Controller);
	TSubclassOf<USaltInventoryItemDefinition> Definition = RifleDefinition.LoadSynchronous();
	if (!Definition)
	{
		StatusText = TEXT("Rifle assets missing: run create_modular_rifle.py after the C++ build.");
		return;
	}
	RifleItem = Inventory->FindFirstItemStackByDefinition(Definition);
	if (!RifleItem) RifleItem = Inventory->AddItemDefinition(Definition, 1);
	if (!RifleItem) return;

	int32 Slot = QuickBar->GetSlots().IndexOfByKey(RifleItem);
	if (Slot == INDEX_NONE)
	{
		Slot = QuickBar->GetNextFreeItemSlot();
		if (Slot == INDEX_NONE)
		{
			Slot = 0;
			if (USaltInventoryItemInstance* Previous = QuickBar->RemoveItemFromSlot(Slot))
				Inventory->RemoveItemInstance(Previous);
		}
	}
	else
	{
		// A controller survives death; recreate equipment on the new pawn.
		QuickBar->RemoveItemFromSlot(Slot);
	}
	QuickBar->AddItemToSlot(Slot, RifleItem);
	QuickBar->SetActiveSlotIndex(Slot);
	EquippedPawn = Pawn;
	ConfiguredRifle.Reset();
	ApplyConfiguration();
	StatusText = TEXT("Field rifle ready. Fit modules at a workbench.");
}

UOutlandsRifleInstance* UOutlandsWeaponComponent::GetEquippedRifle() const
{
	const AController* Controller = Cast<AController>(GetOwner());
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	USaltEquipmentManagerComponent* Equipment = Pawn ? Pawn->FindComponentByClass<USaltEquipmentManagerComponent>() : nullptr;
	return Equipment ? Equipment->GetFirstInstanceOfType<UOutlandsRifleInstance>() : nullptr;
}

bool UOutlandsWeaponComponent::IsRifleReady() const { return RifleItem && GetEquippedRifle(); }
int32 UOutlandsWeaponComponent::GetMagazineCapacity() const { return RifleItem ? RifleItem->GetStatTagStackCount(OutlandsRifle::CapacityTag()) : 0; }
int32 UOutlandsWeaponComponent::GetLoadedAmmo() const { return bPendingAmmo ? PendingLoadedAmmo : (RifleItem ? RifleItem->GetStatTagStackCount(OutlandsRifle::AmmoTag()) : 0); }
int32 UOutlandsWeaponComponent::GetSpareAmmo() const { return bPendingAmmo ? PendingSpareAmmo : (RifleItem ? RifleItem->GetStatTagStackCount(OutlandsRifle::SpareTag()) : 0); }

void UOutlandsWeaponComponent::RestoreAmmo(int32 Loaded, int32 Spare)
{
	if (!GetOwner()->HasAuthority()) return;
	PendingLoadedAmmo = FMath::Max(0, Loaded);
	PendingSpareAmmo = FMath::Max(0, Spare);
	bPendingAmmo = true;
	// Also refresh capacity if this load just changed the module configuration.
	ApplyConfiguration();
	ApplyPendingAmmo();
}

void UOutlandsWeaponComponent::ApplyPendingAmmo()
{
	if (!bPendingAmmo || !IsRifleReady() || GetMagazineCapacity() <= 0) return;
	const UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	if (!Survival || !Survival->IsWorldReady()
		|| ConfigSignature != OutlandsRifle::Signature(Survival->GetWeaponConfig())) return;
	const int32 Loaded = FMath::Min(PendingLoadedAmmo, GetMagazineCapacity());
	const int64 SpareWithExcess = static_cast<int64>(PendingSpareAmmo) + PendingLoadedAmmo - Loaded;
	const int32 Spare = static_cast<int32>(FMath::Min<int64>(SpareWithExcess, MAX_int32));
	OutlandsRifle::SetStack(RifleItem, OutlandsRifle::AmmoTag(), Loaded);
	OutlandsRifle::SetStack(RifleItem, OutlandsRifle::SpareTag(), Spare);
	bPendingAmmo = false;
	LastLoadedAmmo = Loaded;
	LastSpareAmmo = Spare;
	bObservedAmmo = true;
}

void UOutlandsWeaponComponent::NormalizeAmmoToCapacity()
{
	if (!RifleItem || bPendingAmmo || GetMagazineCapacity() <= 0) return;
	// A reload started before a magazine change may finish after the workbench closes.
	// Keep the same total ammunition while enforcing the newly fitted capacity.
	const int32 Excess = FMath::Max(0, GetLoadedAmmo() - GetMagazineCapacity());
	if (Excess > 0)
	{
		RifleItem->RemoveStatTagStack(OutlandsRifle::AmmoTag(), Excess);
		const int64 Spare = static_cast<int64>(GetSpareAmmo()) + Excess;
		OutlandsRifle::SetStack(RifleItem, OutlandsRifle::SpareTag(), static_cast<int32>(FMath::Min<int64>(Spare, MAX_int32)));
	}
}

void UOutlandsWeaponComponent::ApplyConfiguration()
{
	UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	if (!GetOwner()->HasAuthority() || !Survival || !Survival->IsWorldReady() || !RifleItem) return;
	const FOutlandsWeaponConfig Config = Survival->GetWeaponConfig();
	const UInventoryFragment_SetStats* Stats = RifleItem->FindFragmentByClass<UInventoryFragment_SetStats>();
	const int32 BaseCapacity = Stats ? Stats->GetItemStatByTag(OutlandsRifle::CapacityTag()) : 0;
	if (BaseCapacity <= 0) return;
	const int32 Capacity = Config.Magazine ? FMath::RoundToInt(BaseCapacity * 1.5f) : BaseCapacity;
	OutlandsRifle::SetStack(RifleItem, OutlandsRifle::CapacityTag(), Capacity);
	NormalizeAmmoToCapacity();
	if (UOutlandsRifleInstance* Rifle = GetEquippedRifle())
	{
		Rifle->Configure(Config);
		ConfiguredRifle = Rifle;
	}
	ConfigSignature = OutlandsRifle::Signature(Config);
}

bool UOutlandsWeaponComponent::CraftOrTogglePart(int32 Slot)
{
	if (!GetOwner()->HasAuthority() || Slot < 0 || Slot > 4) return false;
	UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	if (!Survival || !Survival->IsWorldReady() || !RifleItem)
	{
		StatusText = TEXT("Rifle loadout is not ready yet.");
		return false;
	}
	FOutlandsWeaponConfig Config = Survival->GetWeaponConfig();
	int32& Installed = OutlandsRifle::Part(Config, Slot);
	if (Installed)
	{
		Installed = 0;
		Survival->AddItem(OutlandsRifle::Modules[Slot], 1);
		StatusText = FString::Printf(TEXT("%s removed; module returned to inventory."), OutlandsRifle::Names[Slot]);
	}
	else
	{
		TMap<FName, int32> Cost;
		if (Survival->GetItemCount(OutlandsRifle::Modules[Slot]) > 0)
			Cost.Add(OutlandsRifle::Modules[Slot], 1);
		else
		{
			Cost.Add(TEXT("Scrap"), OutlandsRifle::ScrapCosts[Slot]);
			Cost.Add(TEXT("Components"), Slot == 0 || Slot == 4 ? 3 : 2);
		}
		if (!Survival->TrySpendItems(Cost))
		{
			StatusText = FString::Printf(TEXT("Need %d scrap and %d components for %s."), OutlandsRifle::ScrapCosts[Slot], Slot == 0 || Slot == 4 ? 3 : 2, OutlandsRifle::Names[Slot]);
			return false;
		}
		Installed = 1;
		StatusText = FString::Printf(TEXT("%s fitted. %s."), OutlandsRifle::Names[Slot], OutlandsRifle::Effects[Slot]);
	}
	Survival->SetWeaponConfig(Config);
	ApplyConfiguration();
	// WS3: stamp the row for the HUD flash and clank the bench.
	LastPartChangedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	LastPartChangedIndex = Slot;
	bLastPartInstalled = Installed != 0;
	PlayPartChangedSound(bLastPartInstalled);
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnWeaponPartChanged.Broadcast(Slot, bLastPartInstalled);
	return true;
}

void UOutlandsWeaponComponent::PlayPartChangedSound(bool bInstalled) const
{
	// Local fallback only while nothing answers OnWeaponPartChanged on the bus (the soundscape binds PartFitted/PartRemoved);
	// Outlands.Construction.LocalFeedback 0 never / 1 always / -1 auto.
	if (!GetWorld() || !GetWorld()->IsGameWorld()) return;
	const UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	if (!AOutlandsBuilding::ShouldPlayLocally(Bus && Bus->OnWeaponPartChanged.IsBound())) return;
	static const TCHAR* SwapPath = TEXT("/Game/Audio/Sounds/Foley_Misc/Salt_WeaponSwap_01.Salt_WeaponSwap_01");
	static const TCHAR* ClankPath = TEXT("/Game/Audio/Sounds/Impacts/Salt_ImpactPlaster_03.Salt_ImpactPlaster_03");
	if (USoundBase* Swap = LoadObject<USoundBase>(nullptr, SwapPath))
		UGameplayStatics::PlaySound2D(this, Swap, 0.9f, bInstalled ? 1.0f : 0.88f);
	if (USoundBase* Clank = LoadObject<USoundBase>(nullptr, ClankPath))
		UGameplayStatics::PlaySound2D(this, Clank, 0.35f, bInstalled ? 1.3f : 1.1f);
}

FString UOutlandsWeaponComponent::GetPartSummary(int32 Slot) const
{
	if (Slot < 0 || Slot > 4) return FString();
	const UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	FOutlandsWeaponConfig Config = Survival ? Survival->GetWeaponConfig() : FOutlandsWeaponConfig();
	const bool Installed = OutlandsRifle::Part(Config, Slot) != 0;
	const FString Action = Installed ? TEXT("FITTED - remove") : (Survival && Survival->GetItemCount(OutlandsRifle::Modules[Slot]) > 0
		? TEXT("OWNED - install") : FString::Printf(TEXT("%d scrap + %d components"), OutlandsRifle::ScrapCosts[Slot], Slot == 0 || Slot == 4 ? 3 : 2));
	return FString::Printf(TEXT("%s | %s | %s"), OutlandsRifle::Names[Slot], *Action, OutlandsRifle::Effects[Slot]);
}
