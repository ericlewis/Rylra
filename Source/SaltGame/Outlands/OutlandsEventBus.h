#pragma once

// Owned by WS0 (frozen). The presentation event bus: every gameplay system
// broadcasts here and every presentation system (feedback, soundscape, sky,
// HUD, raiders) listens. Plain C++ multicast delegates; bind with AddUObject /
// AddWeakLambda in BeginPlay and Remove(Handle) in EndPlay.

#include "Engine/HitResult.h"
#include "Outlands/OutlandsRunTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "OutlandsEventBus.generated.h"

class AOutlandsBuilding;
class AOutlandsLootSite;
class AOutlandsResourceSite;
class AOutlandsTraderSite;

// Harvesting
DECLARE_MULTICAST_DELEGATE_FourParams(FOutlandsHarvestImpactEvent, const FHitResult& /*Hit*/, AOutlandsResourceSite* /*Node*/, int32 /*Yield*/, bool /*bTimber*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOutlandsNodeEvent, AOutlandsResourceSite* /*Node*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOutlandsLocationEvent, FVector /*Location*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOutlandsNodeDepletingEvent, AOutlandsResourceSite* /*Node*/, FVector /*FromLocation*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOutlandsToolEvent, uint8 /*EOutlandsHeldTool*/);
// Trade and economy
DECLARE_MULTICAST_DELEGATE_FiveParams(FOutlandsTradeEvent, bool /*bBuy*/, int32 /*Units*/, int32 /*TotalPrice*/, int32 /*GoodIndex*/, AOutlandsTraderSite* /*Trader*/);
DECLARE_MULTICAST_DELEGATE(FOutlandsSimpleEvent);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOutlandsCacheEvent, AOutlandsLootSite* /*Cache (null for drop stashes)*/, int32 /*Taken*/, bool /*bEmptied*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOutlandsMarketShiftEvent, int32 /*EventDealerIndex*/, int32 /*EventGoodIndex*/, bool /*bShortage*/);
// Run loop
DECLARE_MULTICAST_DELEGATE_OneParam(FOutlandsRunEndedEvent, const FOutlandsRunSummary& /*Summary*/);
// Construction
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOutlandsPiecePlacedEvent, AOutlandsBuilding* /*Building*/, uint8 /*EOutlandsBuildPiece*/, FTransform /*Transform*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOutlandsPieceDismantledEvent, FVector /*Center*/, bool /*bMetal (storage/workbench)*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOutlandsDoorEvent, AOutlandsBuilding* /*Door*/, bool /*bOpen*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOutlandsPartChangedEvent, int32 /*Slot 0..4*/, bool /*bInstalled*/);
// Drugs
DECLARE_MULTICAST_DELEGATE_OneParam(FOutlandsGoodEvent, int32 /*GoodIndex*/);
// Survival and presentation
DECLARE_MULTICAST_DELEGATE_TwoParams(FOutlandsResourceChangedEvent, FName /*Item*/, int32 /*Delta*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOutlandsNoticeEvent, const FOutlandsNotice& /*Notice*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOutlandsTimeOfDayEvent, float /*Hours*/, float /*NightAlpha*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOutlandsThreatEvent, float /*Heat 0..1*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOutlandsHealthEvent, float /*OldHealth*/, float /*NewHealth*/);

/**
 * World-scoped presentation bus. Exists in game and PIE worlds only.
 * Get(this) returns null outside those worlds, so always null-check before Broadcast.
 */
UCLASS()
class SALTGAME_API UOutlandsEventBus : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	/** The bus of the world the context object lives in, or null. */
	static UOutlandsEventBus* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// --- Harvesting (UOutlandsHarvestComponent / AOutlandsResourceSite) ---
	/** An authoritative axe/pickaxe hit that yielded resources. */
	FOutlandsHarvestImpactEvent OnHarvestImpact;
	/** The swing connected but the held tool does not match the node. */
	FOutlandsNodeEvent OnHarvestWrongTool;
	/** A swing montage started; the location is the tool mesh. */
	FOutlandsLocationEvent OnSwingStarted;
	/** The node's last units are being consumed; fires BEFORE the depleted mesh hides. */
	FOutlandsNodeDepletingEvent OnNodeDepleting;
	/** The held tool changed (uint8 of EOutlandsHeldTool: 0 Rifle, 1 Axe, 2 Pickaxe). */
	FOutlandsToolEvent OnToolChanged;

	// --- Trade and caches (AOutlandsGameMode) ---
	FOutlandsTradeEvent OnTradeCommitted;
	FOutlandsSimpleEvent OnTradeRejected;
	FOutlandsCacheEvent OnCacheLooted;
	FOutlandsMarketShiftEvent OnMarketShift;

	// --- Run loop (AOutlandsGameMode) ---
	FOutlandsSimpleEvent OnExtractionStarted;
	FOutlandsSimpleEvent OnExtractionCancelled;
	/** Fires before the post-run save; GetLastRunSummary() returns the same summary afterwards. */
	FOutlandsRunEndedEvent OnRunEnded;

	// --- Construction (UOutlandsConstructionComponent / AOutlandsBuilding) ---
	FOutlandsPiecePlacedEvent OnPiecePlaced;
	FOutlandsSimpleEvent OnPlacementRejected;
	FOutlandsPieceDismantledEvent OnPieceDismantled;
	FOutlandsDoorEvent OnDoorToggled;
	/** A rifle module was fitted (true) or removed (false) at the workbench (slot 0 Optic .. 4 Barrel). WS7 ledger. */
	FOutlandsPartChangedEvent OnWeaponPartChanged;

	// --- Drugs (UOutlandsDrugComponent) ---
	FOutlandsGoodEvent OnDrugConsumed;
	FOutlandsGoodEvent OnDrugWoreOff;
	FOutlandsSimpleEvent OnRecoveryFinished;

	// --- Survival, notices, world state ---
	/** Inventory delta (positive on AddItem, negative on TrySpendItems); only after the world is ready. */
	FOutlandsResourceChangedEvent OnResourceChanged;
	/** A new notice entered the controller queue (merged gain updates do not re-fire). */
	FOutlandsNoticeEvent OnNoticeShown;
	/** Fires every tick the run clock advances, and once on SetTimeOfDayHours. */
	FOutlandsTimeOfDayEvent OnTimeOfDayChanged;
	FOutlandsThreatEvent OnThreatChanged;
	FOutlandsLocationEvent OnRaiderKilled;
	/** Any player health change (New < Old is damage, New > Old is healing). */
	FOutlandsHealthEvent OnPlayerDamaged;
	FOutlandsSimpleEvent OnSaveCompleted;
};
