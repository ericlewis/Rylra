#include "Rylra/RylraFieldComponent.h"
#include "Character/SaltHealthComponent.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Rylra/RylraCampActor.h"

const TArray<FRylraRecipe>& URylraFieldComponent::Recipes()
{
	// Queue entries reserve the ingredients up front. Production pauses when the
	// worker moves out of reach or the appliance loses its heat source.
	static const TArray<FRylraRecipe> Book = {
		{"Dressing", TEXT("Field dressing"),1,2,{{"Fiber",3}},NAME_None,0,TEXT("Stops bleeding and restores 20 health.")},
		{"Fire", TEXT("Stone hearth"),1,3,{{"Stone",4},{"Timber",3}},NAME_None,0,TEXT("Place outdoors or on a deck. Add timber for warmth, cooking and clean water.")},
		{"Water", TEXT("Drinking water"),2,5,{{"Brine",2},{"Timber",1}},"Heat",0,TEXT("Steam and condense two flasks of shore water. Each restores 38 water.")},
		{"Meal", TEXT("Smoked catch"),2,5,{{"Catch",1},{"Timber",1}},"Heat",0,TEXT("A hot meal restores 35 food and warms you.")},
		{"Repair", TEXT("Tool wrap"),1,3,{{"Fiber",2},{"Stone",1}},NAME_None,0,TEXT("Restores the condition of both gathering tools.")},
		{"Basket", TEXT("Tidal trap"),1,3,{{"Timber",4},{"Fiber",3}},NAME_None,0,TEXT("Set near the shoreline. Collect fish every 45 seconds.")},
		{"Catchment", TEXT("Rain collector"),1,4,{{"Scrap",4},{"Fiber",2}},NAME_None,0,TEXT("Collects drinking water when exposed to the sky in a storm.")},
		{"Locker", TEXT("Camp locker"),1,4,{{"Scrap",5},{"Timber",5},{"Components",1}},NAME_None,0,TEXT("Claim a return point and supply timber for nearby structure upkeep.")},
		{"Planter", TEXT("Raised bed"),1,4,{{"Timber",6},{"Fiber",3}},NAME_None,0,TEXT("Plant seeds from trees. Irrigate by hand or wait for rain.")},
		{"Coat", TEXT("Waxed coat"),1,5,{{"Fiber",9},{"Scrap",1}},NAME_None,0,TEXT("Wear for insulation on wet or cold nights.")},
		{"Still", TEXT("Barrel furnace"),1,6,{{"Stone",8},{"Scrap",5},{"Timber",2}},NAME_None,0,TEXT("Burn timber to refine ore and produce charcoal. Also serves as a hearth.")},
		{"Ingot", TEXT("Refined stock"),2,7,{{"Ore",3},{"Timber",2}},"HotStill",0,TEXT("Process mineral deposits at a burning furnace.")},
		{"Salts", TEXT("Filter salts"),1,3,{{"Charcoal",1},{"Fiber",1}},"Heat",0,TEXT("Reduces dust exposure. Leave the transformer yard before treating it.")},
		{"Lock", TEXT("Padlock"),1,3,{{"Scrap",3},{"Components",1}},NAME_None,0,TEXT("Stand near a door or crate and use L to secure it. Use L again to recover the lock.")},
		{"Study", TEXT("Workshop plans"),1,6,{{"Components",2},{"Scrap",4}},"Bench",0,TEXT("Unlock reinforced gear, fuel and generators at a workbench.")},
		{"Mask", TEXT("Dust hood"),1,5,{{"Fiber",4},{"Charcoal",2},{"Scrap",2}},"Bench",1,TEXT("Wear to slow contamination near the relay yard.")},
		{"Plates", TEXT("Salvage vest"),1,7,{{"Ingot",2},{"Fiber",4}},"Bench",1,TEXT("Absorbs part of incoming impacts until its lining wears out.")},
		{"Fuel", TEXT("Fuel can"),2,5,{{"Charcoal",2},{"Timber",3}},"HotStill",1,TEXT("Provides 150 seconds of generator power per can.")},
		{"Generator", TEXT("Portable generator"),1,8,{{"Ingot",4},{"Components",2},{"Scrap",4}},"Bench",1,TEXT("Power equipment within 8 metres. Feed fuel with E, toggle with T.")},
		{"Lamp", TEXT("Caged work light"),1,3,{{"Scrap",2},{"Components",1}},"Bench",1,TEXT("Switch on near a live circuit to light the camp.")},
		{"Repeater", TEXT("Junction box"),1,4,{{"Ingot",1},{"Components",1}},"Bench",1,TEXT("Extends the nearest live circuit by another 8 metres.")},
		{"GridStudy", TEXT("Relay schematics"),1,10,{{"Components",3},{"Ingot",2}},"PoweredBench",1,TEXT("Use a powered workbench to learn the old coastal radio circuit.")},
		{"Receiver", TEXT("Marine transceiver"),1,8,{{"Components",3},{"Ingot",2},{"Scrap",5}},"PoweredBench",2,TEXT("Deploy on a live circuit. Transmit a signal to bring supply traffic back.")},
		{"Breaker", TEXT("Pulse breaker"),1,6,{{"Ingot",2},{"Components",2}},"Bench",1,TEXT("Single-use demolition tool. Place it, press E and get clear. Five-second delay.")},
	};
	return Book;
}

const FRylraRecipe* URylraFieldComponent::FindRecipe(FName Item)
{
	return Recipes().FindByPredicate([Item](const FRylraRecipe& R) { return R.Item == Item; });
}

FString URylraFieldComponent::Describe(FName Item)
{
	if (const auto* R = FindRecipe(Item)) return R->Label;
	if (Item == "Brine") return TEXT("Shore water");
	if (Item == "Catch") return TEXT("Fresh catch");
	if (Item == "Seed") return TEXT("Seeds");
	if (Item == "Produce") return TEXT("Greens");
	if (Item == "Recovery") return TEXT("Lost kit");
	if (Item == "Salvage") return TEXT("Salvage");
	if (Item == "Heat") return TEXT("a lit hearth or furnace");
	if (Item == "HotStill") return TEXT("a burning furnace");
	if (Item == "Bench") return TEXT("a workbench");
	if (Item == "PoweredBench") return TEXT("a powered workbench");
	return FName::NameToDisplayString(Item.ToString(),false);
}

bool URylraFieldComponent::CanMake(const FRylraRecipe& Recipe, FString& Why) const
{
	if (State.Research < Recipe.Tier) Why = Recipe.Tier == 1 ? TEXT("Study workshop plans first") : TEXT("Study relay schematics first");
	else if ((Recipe.Item == "Study" || Recipe.Item == "GridStudy") &&
		(State.Research > Recipe.Tier || State.Orders.ContainsByPredicate([&Recipe](const FRylraOrder& O){ return O.Recipe == Recipe.Item; })))
		Why = TEXT("Already studied or in progress");
	else if (State.Orders.Num() >= 5) Why = TEXT("Queue full");
	else if (!Recipe.Station.IsNone() && !Near(Recipe.Station)) Why = TEXT("Requires ") + Describe(Recipe.Station);
	else if (!Bag->CanAfford(Recipe.Cost)) Why = TEXT("Missing materials");
	else return true;
	return false;
}

bool URylraFieldComponent::QueueRecipe(FName Item)
{
	const FRylraRecipe* R = FindRecipe(Item);
	if (!R || !Ready() || State.bRespawning) return false;
	FString Why;
	if (!CanMake(*R, Why))
	{
		Message(Why, false);
		return false;
	}
	if (!Player->HasAuthority()) { Player->ServerPack(ERylraPackAction::Craft,Item); return true; }
	if (!Bag->TrySpendItems(R->Cost)) return false;
	FRylraOrder& Order = State.Orders.AddDefaulted_GetRef();
	Order.Recipe = R->Item;
	Order.Left = R->Seconds;
	Message(TEXT("Queued  /  ") + R->Label);
	return true;
}

bool URylraFieldComponent::CancelLast()
{
	if (!Ready() || State.Orders.IsEmpty()) return false;
	const auto* R = FindRecipe(State.Orders.Last().Recipe);
	if (!R) return false;
	if (!Player->HasAuthority()) { Player->ServerPack(ERylraPackAction::Cancel,NAME_None); return true; }
	State.Orders.Pop();
	for (const auto& Pair : R->Cost) Bag->AddItem(Pair.Key, Pair.Value);
	Message(TEXT("Returned materials for ") + R->Label);
	return true;
}

void URylraFieldComponent::AdvanceQueue(float Dt)
{
	if (State.Orders.IsEmpty()) return;
	FRylraOrder& Order = State.Orders[0];
	const FRylraRecipe* R = FindRecipe(Order.Recipe);
	if (!R || (!R->Station.IsNone() && !Near(R->Station))) return;
	Order.Left -= Dt;
	if (Order.Left > 0.f) return;
	State.Orders.RemoveAt(0);
	if (R->Item == "Study" || R->Item == "GridStudy") State.Research = R->Tier+1;
	else Bag->AddItem(R->Item,R->Yield);
	Message(TEXT("Ready  /  ") + R->Label);
}

bool URylraFieldComponent::UseItem(FName Item)
{
	if (!Ready() || State.bRespawning || Bag->GetItemCount(Item) < 1) return false;
	if (ARylraCampActor::HasModel(Item) && Item != "Recovery" && Item != "Salvage")
	{
		Close();
		Player->CloseContextPanels();
		if (Player->Construction->GetIsBuildMode()) Player->Construction->ToggleBuildMode();
		Placement = Item;
		PlacementYaw = 0;
		UpdatePreview();
		if (!IsValid(Preview)) { Close(); return false; }
		return true;
	}
	if (!Player->HasAuthority()) { Player->ServerPack(ERylraPackAction::Consume,Item); return true; }
	const USaltHealthComponent* HP = USaltHealthComponent::FindHealthComponent(Player->GetPawn());
	if (!HP || HP->IsDeadOrDying()) return false;
	const bool bUseful = (Item == "Water" && State.Water < 100) ||
		((Item == "Meal" || Item == "Produce" || Item == "Ration") && State.Food < 100) ||
		(Item == "Salts" && State.Exposure > 0) || (Item == "Repair" && State.ToolWear > 0) ||
		(Item == "Dressing" && (State.Bleeding > 0 || HP->GetHealth() < HP->GetMaxHealth())) ||
		(Item == "Mask" && !State.bMask) || (Item == "Coat" && !State.bCoat) || (Item == "Plates" && State.Armor < 55);
	if (!bUseful) { Message(TEXT("No use for that right now."), false); return false; }
	if (!Bag->TrySpendItems({{Item,1}})) return false;
	if (Item == "Water") State.Water = FMath::Min(100.f,State.Water + 38.f);
	if (Item == "Meal" || Item == "Produce" || Item == "Ration")
	{
		State.Food = FMath::Min(100.f,State.Food + (Item == "Meal" ? 35.f : 24.f));
		if (Item == "Meal") State.Warmth = FMath::Min(100.f,State.Warmth+14.f);
		if (Item == "Produce") State.Water = FMath::Min(100.f,State.Water+9.f);
	}
	if (Item == "Salts") State.Exposure = FMath::Max(0.f, State.Exposure-55.f);
	if (Item == "Repair") State.ToolWear = 0;
	if (Item == "Dressing") { State.Bleeding = 0; ChangeHealth(20.f); }
	if (Item == "Mask") State.bMask = true;
	if (Item == "Coat") State.bCoat = true;
	if (Item == "Plates") State.Armor = 55.f;
	Message(TEXT("Used  /  ") + Describe(Item));
	return true;
}
