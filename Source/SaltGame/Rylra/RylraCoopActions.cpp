#include "Outlands/OutlandsPlayerController.h"

#include "Character/SaltHealthComponent.h"
#include "Engine/World.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsDrugComponent.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Outlands/OutlandsTraversalComponent.h"
#include "Outlands/OutlandsWeaponComponent.h"
#include "Rylra/RylraCampActor.h"
#include "Rylra/RylraFieldComponent.h"

// Salt exposes development console RPCs. They are local-only in a hosted camp.
void AOutlandsPlayerController::ServerCheat_Implementation(const FString& Msg)
{
	if (IsLocalController()) Super::ServerCheat_Implementation(Msg);
}

void AOutlandsPlayerController::ServerCheatAll_Implementation(const FString& Msg)
{
	if (GetNetMode() == NM_Standalone) Super::ServerCheatAll_Implementation(Msg);
}

bool AOutlandsPlayerController::CanAct() const
{
	if (!HasAuthority() || !Survival->IsWorldReady() || !IsValid(GetPawn()) || Traversal->IsVaulting()) return false;
	const auto* Health = USaltHealthComponent::FindHealthComponent(GetPawn());
	return Health && !Health->IsDeadOrDying() && Health->GetHealth() > 0.f;
}

void AOutlandsPlayerController::ServerBuild_Implementation(EOutlandsBuildPiece Piece, FVector_NetQuantize10 Location, uint8 QuarterTurns)
{
	if (!CanAct() || QuarterTurns > 3 || Piece > EOutlandsBuildPiece::Workbench || Location.ContainsNaN()) return;
	// A client requests a cell. Scale, costs, support, occupancy and the new ID
	// are always determined here against the current state of the camp.
	const double Cell = AOutlandsBuilding::GridSize * .5;
	const FVector Point(FMath::GridSnap(Location.X,Cell),FMath::GridSnap(Location.Y,Cell),Location.Z);
	if (!Point.Equals(Location,1.0)) return;
	const bool bPlaced = Construction->PlacePieceAtTransform(FTransform(FRotator(0,90*QuarterTurns,0),Point),Piece);
	ClientBuildResult(bPlaced, false, Construction->GetStatusText());
}

void AOutlandsPlayerController::ServerStructure_Implementation(ERylraStructureAction Action, AOutlandsBuilding* Building)
{
	if (!CanAct() || !IsValid(Building) || Building->GetWorld() != GetWorld() || !Building->GetIsReplicated()) return;
	if (Action == ERylraStructureAction::Dismantle)
	{
		const bool bRemoved = Construction->DemolishBuilding(Building);
		ClientBuildResult(false, bRemoved, Construction->GetStatusText());
		return;
	}
	if (Action == ERylraStructureAction::Repair || Action == ERylraStructureAction::Reinforce)
	{
		if (!Field->RepairStructure(Building,Action == ERylraStructureAction::Reinforce))
			ShowToast(TEXT("Check the piece, your materials and distance."));
		return;
	}
	if (GetNearbyBuilding() != Building || !Field->CanReachBuilding(Building,410.f)) return;
	if (Action == ERylraStructureAction::Lock) Field->ToggleLock(Building);
	else if (Action == ERylraStructureAction::Door && !Building->ToggleDoor()) ShowToast(TEXT("The door is locked."));
}

void AOutlandsPlayerController::ServerTransfer_Implementation(FGuid Id, FName Item, bool bDeposit)
{
	if (!CanAct()) return;
	if (Item.IsNone()) Survival->TransferStorage(Id,bDeposit);
	else if (!Survival->MoveStack(Id,Item,1,bDeposit)) ShowToast(TEXT("The crate or stack has changed."));
}

void AOutlandsPlayerController::ServerPack_Implementation(ERylraPackAction Action, FName Item)
{
	if (!CanAct()) return;
	switch (Action)
	{
	case ERylraPackAction::Craft: Field->QueueRecipe(Item); break;
	case ERylraPackAction::Cancel: Field->CancelLast(); break;
	case ERylraPackAction::Consume:
		if (!ARylraCampActor::HasModel(Item)) Field->UseItem(Item);
		break;
	case ERylraPackAction::Shore: Field->GatherShore(); break;
	}
}

void AOutlandsPlayerController::ServerPlaceDevice_Implementation(FName Kind, FVector_NetQuantize10 Point, float Yaw)
{
	if (!CanAct() || Point.ContainsNaN() || !FMath::IsFinite(Yaw) || FMath::Abs(Yaw)>360.f) return;
	if (Field->PlaceSite(Kind,Point,Yaw)) ClientPlacedDevice(Kind);
	else ShowToast(TEXT("Find a level, unoccupied spot within reach."));
}

void AOutlandsPlayerController::ServerUseDevice_Implementation(FGuid Id, bool bSecondary)
{
	if (!CanAct() || !Id.IsValid() || Field->ClosestSiteId() != Id) return;
	Field->UseSite(bSecondary);
}

void AOutlandsPlayerController::ServerSite_Implementation(FName SiteName)
{
	if (!CanAct()) return;
	auto* Site = GetNearbySite();
	if (!Site || Site->GetFName() != SiteName || Site->IsA<AOutlandsTraderSite>()) return;
	if (auto* Mode = GetWorld()->GetAuthGameMode<AOutlandsGameMode>()) Mode->TryInteract(this,Site);
}

void AOutlandsPlayerController::ServerTrade_Implementation(int32 GoodIndex, int32 Amount, bool bBuy)
{
	if (!CanAct() || (Amount != 1 && Amount != 5 && Amount != MAX_int32)) return;
	if (auto* Mode = GetWorld()->GetAuthGameMode<AOutlandsGameMode>()) Mode->TradeQuantity(this,GoodIndex,bBuy,Amount);
}

void AOutlandsPlayerController::ServerFitPart_Implementation(AOutlandsBuilding* Workbench, int32 Slot)
{
	if (!CanAct() || !Field->CanReachBuilding(Workbench,410.f) || GetNearbyBuilding() != Workbench ||
		Workbench->GetRecord().Piece != EOutlandsBuildPiece::Workbench || Slot < 0 || Slot >= 5) return;
	ModularWeapon->CraftOrTogglePart(Slot);
	ShowToast(ModularWeapon->GetStatusText());
}

void AOutlandsPlayerController::ServerConsumeCargo_Implementation(int32 GoodIndex)
{
	if (CanAct()) DrugEffects->TryConsume(GoodIndex);
}

void AOutlandsPlayerController::ClientNotice_Implementation(const FString& Text, EOutlandsNoticeKind Kind, float Duration)
{
	ShowNotice(Text,Kind,Duration);
}

void AOutlandsPlayerController::ClientHealthFeedback_Implementation(float Before, float After)
{
	if (auto* Bus = UOutlandsEventBus::Get(this)) Bus->OnPlayerDamaged.Broadcast(Before,After);
}

void AOutlandsPlayerController::ClientGain_Implementation(FName Resource, int32 Amount)
{
	AddResourceGain(Resource,Amount);
}

void AOutlandsPlayerController::ClientBuildResult_Implementation(bool bPlaced, bool bRemoved, const FString& Message)
{
	Construction->ReceiveBuildResult(bPlaced,bRemoved,Message);
	ShowNotice(Message,bPlaced || bRemoved ? EOutlandsNoticeKind::Success : EOutlandsNoticeKind::Warning,2.5f);
}

void AOutlandsPlayerController::ClientPlacedDevice_Implementation(FName Kind)
{
	Field->FinishPlacement(Kind);
}
