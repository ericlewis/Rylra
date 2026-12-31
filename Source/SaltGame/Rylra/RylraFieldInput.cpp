#include "Rylra/RylraFieldComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsCoast.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Outlands/OutlandsTraversalComponent.h"
#include "Rylra/RylraCampActor.h"

void URylraFieldComponent::Close()
{
	if (IsOpen() && Player)
	{
		Player->SetIgnoreMoveInput(false);
		Player->SetIgnoreLookInput(false);
		Player->SetShowMouseCursor(false);
		Player->SetInputMode(FInputModeGameOnly());
		BookScale = 0;
	}
	Page = -1;
	FieldHits.Reset();
	bTurning = bSearching = false;
	Search.Reset();
	Placement = NAME_None;
	if (IsValid(Preview)) Preview->Destroy();
	Preview = nullptr;
	bValidPreview = false;
}

void URylraFieldComponent::TogglePage(int32 NewPage)
{
	if (!Ready() || State.bRespawning) return;
	if (Page == NewPage) { Close(); return; }
	if (!IsOpen())
	{
		Player->CloseContextPanels();
		Player->Traversal->CancelVault();
		if (Player->Construction->GetIsBuildMode()) Player->Construction->ToggleBuildMode();
		Player->Harvesting->SetSwingHeld(false);
		Player->Harvesting->CancelSwing();
		Player->SetIgnoreMoveInput(true);
		Player->SetIgnoreLookInput(true);
		Player->SetShowMouseCursor(true);
		FInputModeGameAndUI Input;
		Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Input.SetHideCursorDuringCapture(false);
		Player->SetInputMode(Input);
	}
	Page = NewPage;
	ChartSize = 0;
	if (Page == 3 && !Survey) CreateSurvey();
	Category = Page==2 ? 3 : 0;
	RecipeCursor = 0;
	Search.Reset();
	bSearching = bTurning = false;
	FieldHits.Reset();
	BookScale = 0;
	Cursor = 0;
	SetSprintHeld(false);
}

TArray<FName> URylraFieldComponent::PackItems() const
{
	TArray<FName> Items;
	if (!Bag) return Items;
	for (const auto& Pair : Bag->GetInventory()) if (Pair.Value>0) Items.Add(Pair.Key);
	Items.Sort(FNameLexicalLess());
	return Items;
}

int32 URylraFieldComponent::RecipeGroup(FName Id)
{
	if (Id=="Study" || Id=="GridStudy" || Id=="Ingot") return 5;
	if (Id=="Generator" || Id=="Lamp" || Id=="Receiver" || Id=="Repeater" || Id=="Fuel") return 4;
	if (ARylraCampActor::HasModel(Id)) return 3;
	if (Id=="Mask" || Id=="Plates" || Id=="Repair" || Id=="Coat" || Id=="Lock") return 2;
	return 1;
}

TArray<FName> URylraFieldComponent::RecipeItems() const
{
	TArray<FName> Items;
	for (const auto& Recipe : Recipes())
	{
		if (Category==3)
		{
			// The camp page keeps every deployable, in its original keyboard order.
			if (!ARylraCampActor::HasModel(Recipe.Item)) continue;
		}
		else if (Category && Category!=RecipeGroup(Recipe.Item)) continue;
		if (!Search.IsEmpty() && !Recipe.Label.Contains(Search)) continue;
		Items.Add(Recipe.Item);
	}
	return Items;
}

TArray<FName> URylraFieldComponent::PageItems() const
{
	return Page==0 ? PackItems() : Page==3 ? TArray<FName>() : RecipeItems();
}

void URylraFieldComponent::ActivateSelection()
{
	const auto Items=PageItems();
	if (!Items.IsValidIndex(Cursor)) return;
	const FName Item=Items[Cursor];
	if (Page==0 || (ARylraCampActor::HasModel(Item) && Bag->GetItemCount(Item)>0))
	{
		UseItem(Item);
		Cursor=FMath::Clamp(Cursor,0,FMath::Max(0,PageItems().Num()-1));
	}
	else QueueRecipe(Item);
}

bool URylraFieldComponent::DismissSearch()
{
	if (!HasEquipmentView() || (!bSearching && Search.IsEmpty())) return false;
	bSearching=false;
	Search.Reset();
	Cursor=RecipeCursor=0;
	return true;
}

bool URylraFieldComponent::SearchKey(const FKey& Key,EInputEvent Event)
{
	if (!HasEquipmentView() || !bSearching || Key.IsMouseButton() || Key==EKeys::MouseScrollUp || Key==EKeys::MouseScrollDown) return false;
	if (Event!=IE_Pressed && Event!=IE_Repeat) return true;
	if (Key==EKeys::Enter || Key==EKeys::Tab)
	{
		bSearching=false;
		return true;
	}
	if (Key==EKeys::BackSpace)
	{
		if (Search.Len()) Search.LeftChopInline(1);
	}
	else if (Key==EKeys::Delete) Search.Reset();
	else
	{
		const FString Typed=Key==EKeys::SpaceBar ? TEXT(" ") : Key.GetDisplayName().ToString();
		if (Search.Len()<28 && Typed.Len()==1 && (FChar::IsAlnum(Typed[0]) || Typed[0]==' ')) Search+=Typed.ToLower();
	}
	Cursor=RecipeCursor=0;
	return true;
}

void URylraFieldComponent::ChooseBelt(int32 Slot)
{
	if (Slot<3)
	{
		const EOutlandsHeldTool Tools[]={EOutlandsHeldTool::Axe,EOutlandsHeldTool::Pickaxe,EOutlandsHeldTool::Rifle};
		Player->Harvesting->SelectTool(Tools[Slot]);
		return;
	}
	const FName Id=Slot==5 ? "Dressing" : Slot==4 ? "Water" :
		Bag->GetItemCount("Meal") ? "Meal" : Bag->GetItemCount("Produce") ? "Produce" : "Ration";
	if (!Bag->GetItemCount(Id)) Message(TEXT("No ")+Describe(Id)+TEXT(" in your pack."),false);
	else UseItem(Id);
}

bool URylraFieldComponent::HandleKey(const FKey& Key, EInputEvent Event)
{
	if (Key==EKeys::LeftMouseButton && Event==IE_Released) bTurning=false;
	if (Event!=IE_Released && SearchKey(Key,Event)) return true;
	if (Key == EKeys::LeftShift || Key == EKeys::RightShift)
	{
		SetSprintHeld(Event != IE_Released && !IsOpen());
		return true;
	}
	if (!Ready() || Event == IE_Released) return false;
	const bool bPress = Event == IE_Pressed;
	if (Key == EKeys::Tab || Key == EKeys::M || Key == EKeys::I)
	{
		if (bPress)
		{
			if (Key==EKeys::Tab && IsOpen()) Close();
			else TogglePage(Key==EKeys::M ? 3 : Key==EKeys::I ? 0 : 1);
		}
		return true;
	}
	if (IsOpen())
	{
		if (bPress && HasEquipmentView() && Key==EKeys::Slash)
		{
			Page=1;
			bSearching=true;
			Category=Cursor=RecipeCursor=0;
		}
		else if (bPress && (Key==EKeys::Q || (Key==EKeys::Left && Page!=0))) TogglePage((Page+3)%4);
		else if (bPress && (Key==EKeys::E || (Key==EKeys::Right && Page!=0))) TogglePage((Page+1)%4);
		else if (bPress && (Key==EKeys::One || Key==EKeys::Two || Key==EKeys::Three || Key==EKeys::Four))
		{
			const int32 To = Key==EKeys::One ? 0 : Key==EKeys::Two ? 1 : Key==EKeys::Three ? 2 : 3;
			if (To!=Page) TogglePage(To);
		}
		else if ((bPress || Event==IE_DoubleClick) && Key==EKeys::LeftMouseButton) ChooseAtPointer(Event==IE_DoubleClick);
		else if (HasEquipmentView() && bPress && Key==EKeys::RightMouseButton) ChooseAtPointer(true);
		else if (Page==3 && bPress && Key==EKeys::RightMouseButton) PinLabel.Reset();
		else if (Page==3 && bPress && Key==EKeys::T) PinNearest(TEXT("Timber"));
		else if (Page==3 && bPress && Key==EKeys::S) PinNearest(TEXT("Stone"));
		else if (Page==3 && bPress && Key==EKeys::X) PinNearest(TEXT("Scrap"));
		else if (Page==3 && bPress && Key==EKeys::C) PinNearest(TEXT("Components"));
		else if (Page==3 && bPress && (Key==EKeys::MouseScrollDown || Key==EKeys::MouseScrollUp || Key==EKeys::SpaceBar))
			bRegional = Key==EKeys::SpaceBar ? !bRegional : Key==EKeys::MouseScrollDown;
		else if (bPress && (Key==EKeys::Enter || Key==EKeys::SpaceBar)) ActivateSelection();
		else if (bPress && Key==EKeys::BackSpace) CancelLast();
		else
		{
			const bool bScroll=Key==EKeys::MouseScrollUp || Key==EKeys::MouseScrollDown;
			if (HasEquipmentView() && bScroll && BookScale>0)
			{
				float X,Y;
				if (Player->GetMousePosition(X,Y))
				{
					const FVector2D P=(FVector2D(X,Y)-BookOrigin)/BookScale;
					for (const auto& Hit : FieldHits)
					{
						if (!Hit.Area.IsInside(P)) continue;
						if (Hit.Action==EFieldAction::Recipe && Page==0) { Page=Category==3 ? 2 : 1; Cursor=RecipeCursor; }
						else if (Hit.Action==EFieldAction::Item && Page!=0) { RecipeCursor=Cursor; Page=0; Cursor=Hit.Index; }
						break;
					}
				}
			}
			const int32 N=PageItems().Num();
			if (N>0)
			{
				int32 Step=0;
				if (Key==EKeys::W || Key==EKeys::Up) Step=Page==0 ? -6 : -1;
				if (Key==EKeys::S || Key==EKeys::Down) Step=Page==0 ? 6 : 1;
				if (Key==EKeys::MouseScrollUp || Key==EKeys::Left || Key==EKeys::A) Step=-1;
				if (Key==EKeys::MouseScrollDown || Key==EKeys::Right || Key==EKeys::D) Step=1;
				if (Step) Cursor=(Cursor+N+Step%N)%N;
			}
		}
		return true;
	}
	if (IsPlacing())
	{
		if (bPress && (Key==EKeys::RightMouseButton || Key==EKeys::F)) Close();
		else if (bPress && Key==EKeys::R) PlacementYaw += 45;
		else if (bPress && (Key==EKeys::LeftMouseButton || Key==EKeys::Enter))
		{
			UpdatePreview();
			if (!Preview || !bValidPreview || !PlaceSite(Placement,Preview->GetActorLocation(),Preview->GetActorRotation().Yaw))
				Message(TEXT("Find a level, unoccupied spot within reach."),false);
		}
		else if (Key==EKeys::W || Key==EKeys::A || Key==EKeys::S || Key==EKeys::D || Key.IsAxis1D()) return false;
		return true;
	}
	if (Player->Construction->GetIsBuildMode())
	{
		if (bPress && (Key==EKeys::X || Key==EKeys::T))
		{
			if (!RepairStructure(Player->Construction->GetTargetBuilding(),Key==EKeys::T))
				Message(TEXT("Aim at a damaged piece with timber or reinforce with 2 refined stock."),false);
			return true;
		}
		return false;
	}
	if (Player->IsStorageOpen() && Player->GetContextBuilding())
	{
		if (Key==EKeys::Up || Key==EKeys::Down || Key==EKeys::Left || Key==EKeys::Right)
		{
			const auto Items=StorageItems();
			if (!Items.IsEmpty())
			{
				CrateCursor = FMath::Clamp(CrateCursor,0,Items.Num()-1);
				if (Key==EKeys::Up || Key==EKeys::Down) CrateCursor=(CrateCursor+Items.Num()+(Key==EKeys::Down ? 1 : -1))%Items.Num();
				else Bag->MoveStack(Player->GetContextBuilding()->GetRecord().Id,Items[CrateCursor],1,Key==EKeys::Right);
			}
			return true;
		}
	}
	if (Player->IsAnyPanelOpen()) return false;
	if (Key==EKeys::L) { if (bPress) ToggleLock(Player->GetNearbyBuilding()); return true; }
	if (Key==EKeys::T && Closest()!=INDEX_NONE) { if (bPress) UseSite(true); return true; }
	if (Key==EKeys::Four || Key==EKeys::Five || Key==EKeys::Six)
	{
		if (bPress)
		{
			const FName Item = Key==EKeys::Six ? "Dressing" : Key==EKeys::Five ? "Water" :
				Bag->GetItemCount("Meal") ? "Meal" : Bag->GetItemCount("Produce") ? "Produce" : "Ration";
			if (!UseItem(Item) && !Bag->GetItemCount(Item)) Message(TEXT("No ") + Describe(Item) + TEXT(" in your pack."),false);
		}
		return true;
	}
	return false;
}

FString URylraFieldComponent::GetActionPrompt() const
{
	if (!Ready() || IsPlacing() || IsOpen()) return {};
	const int32 Index = Closest();
	if (Index == INDEX_NONE)
	{
		if (State.ScavengeTime<=0 && FMath::Abs(OutlandsCoast::DistanceToBank(GetWorld(), Player->GetPawn()->GetActorLocation()))<590)
			return TEXT("Collect shore water and check tide pools");
		return {};
	}
	const auto& Site = Shared().State.Sites[Index];
	const auto K = Site.Kind;
	if (K=="Recovery") return GetNetMode()==NM_Standalone ? TEXT("Recover your field kit") : TEXT("Recover lost field kit");
	if (K=="Salvage") return TEXT("Collect salvage");
	if (K=="Breaker") return Site.bActive ? FString::Printf(TEXT("Disarm    %.1fs"),Site.Fuel) : TEXT("Arm pulse breaker    /    5s     T  Pack");
	if (K=="Locker") return FString::Printf(TEXT("Set home    T  Supply upkeep  /  %ds"), FMath::CeilToInt(Site.Fuel));
	if ((K=="Fire" || K=="Still") && Site.Stock>0) return FString::Printf(TEXT("Collect %d charcoal"),Site.Stock);
	if (K=="Receiver" && Site.Stock>0) return TEXT("Collect supply delivery");
	if (K=="Fire" || K=="Still")
		return FString::Printf(TEXT("Stoke  /  2 timber   %ds     T  Pack"),FMath::CeilToInt(Site.Fuel));
	if (K=="Planter")
	{
		if (!Site.bActive) return TEXT("Sow seed     T  Pack");
		if (Site.Progress>=1) return TEXT("Harvest greens");
		return FString::Printf(TEXT("Water crop     %d%%  /  %s"), FMath::RoundToInt(Site.Progress*100), Site.Fuel>0 ? TEXT("DAMP") : TEXT("DRY"));
	}
	if (K=="Catchment" || K=="Basket")
		return FString::Printf(TEXT("Collect %d %s     T  Pack"), Site.Stock, K=="Basket" ? TEXT("fish") : TEXT("water"));
	if (K=="Generator") return FString::Printf(TEXT("Add fuel  /  %ds     T  Switch %s"), FMath::CeilToInt(Site.Fuel), Site.bActive ? TEXT("off") : TEXT("on"));
	if (K=="Receiver" && Site.bActive) return FString::Printf(TEXT("Calling coast  /  %ds   %s"),FMath::CeilToInt(46-Site.Progress),Site.bPowered ? TEXT("LIVE") : TEXT("PAUSED"));
	return FString::Printf(TEXT("%s  /  %s     T  Pack"), K=="Receiver" ? TEXT("Signal") : K=="Lamp" ? TEXT("Switch") : TEXT("Check circuit"), Site.bPowered ? TEXT("LIVE") : TEXT("NO POWER"));
}

FString URylraFieldComponent::GetObjective() const
{
	if (State.Bleeding > 0) return TEXT("Stop bleeding with a dressing  [6]");
	if (State.Exposure > 30) return TEXT("Leave the transformer yard and use filter salts");
	if (State.Warmth < 20) return TEXT("Warm up by a lit hearth or furnace");
	if (State.Water < 22) return TEXT("Collect shore water and distil it at a fire");
	if (State.Food < 22) return TEXT("Search a crate or cook a catch by the fire");
	if (State.ToolWear >= 95) return TEXT("Make a tool wrap before the next harvest");
	const auto Has = [this](FName K){ return Shared().State.Sites.ContainsByPredicate([K](const FRylraSite& S){return S.Kind==K;}); };
	if (!Has("Fire") && !Has("Still"))
	{
		if (Bag->GetItemCount("Fire") > 0) return TEXT("Place your hearth from the pack  [I]");
		if (Bag->GetItemCount("Timber") < 3) return TEXT("Equip the hatchet [1]. Hold LMB on a tree trunk to gather timber.");
		if (Bag->GetItemCount("Stone") < 4) return TEXT("Equip the pick [2]. Hold LMB on a boulder to gather stone.");
		return TEXT("Craft a stone hearth. Open [Tab] and select Camp [3].");
	}
	if (!State.Home.IsValid()) return TEXT("Set a camp locker as your return point");
	if (State.Research < 1) return TEXT("Build a workbench [F] and study workshop plans");
	if (!Has("Generator")) return TEXT("Refine ore and build a generator");
	if (State.Research < 2) return TEXT("Power a bench and study relay schematics");
	if (!Shared().State.bRelay) return TEXT("Send a supply call from a powered transceiver");
	return TEXT("Relay online  /  Keep your camp supplied");
}

bool URylraFieldComponent::ChooseAtPointer(bool bQuick)
{
	float X=0,Y=0;
	if (BookScale<=0 || !Player->GetMousePosition(X,Y)) return false;
	const FVector2D P=(FVector2D(X,Y)-BookOrigin)/BookScale;
	if (Page==3)
	{
		if (P.Y>=63 && P.Y<=108 && P.X>=30 && P.X<586)
		{
			const int32 To=FMath::FloorToInt32((P.X-30)/139.);
			if (To!=Page) TogglePage(To);
			return true;
		}
		return PinChartPoint(P);
	}
	bSearching=false;
	for (const FFieldHit Hit : FieldHits)
	{
		if (!Hit.Area.IsInside(P)) continue;
		switch (Hit.Action)
		{
		case EFieldAction::Page:
			if (Hit.Index!=Page) TogglePage(Hit.Index);
			break;
		case EFieldAction::Category:
			Category=Hit.Index;
			Page=Category==3 ? 2 : 1;
			Cursor=RecipeCursor=0;
			break;
		case EFieldAction::Search:
			bSearching=true;
			Page=1;
			Category=Cursor=RecipeCursor=0;
			break;
		case EFieldAction::Clear:
			DismissSearch();
			break;
		case EFieldAction::Turn:
			bTurning=true;
			DragX=X;
			break;
		case EFieldAction::Recipe:
		case EFieldAction::Item:
		{
			const int32 Selected=Hit.Action==EFieldAction::Item ? 0 : Category==3 ? 2 : 1;
			const auto Live=Selected==0 ? PackItems() : RecipeItems();
			const int32 Index=Live.IndexOfByKey(Hit.Id);
			if (Index==INDEX_NONE) break;
			if (Page!=0) RecipeCursor=Cursor;
			Page=Selected;
			Cursor=Index;
			if (bQuick) ActivateSelection();
			break;
		}
		case EFieldAction::Confirm:
		{
			const auto Live=PageItems();
			if (Live.IsValidIndex(Cursor) && Live[Cursor]==Hit.Id) ActivateSelection();
			break;
		}
		case EFieldAction::Cancel: CancelLast(); break;
		case EFieldAction::Gear:
			if (Bag->GetItemCount(Hit.Id)>0) UseItem(Hit.Id);
			else
			{
				Search.Reset();
				Page=1;
				Category=2;
				Cursor=FMath::Max(0,RecipeItems().IndexOfByKey(Hit.Id));
			}
			break;
		case EFieldAction::Belt: ChooseBelt(Hit.Index); break;
		case EFieldAction::Close: Close(); break;
		}
		return true;
	}
	return false;
}
