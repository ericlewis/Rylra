#pragma once

#include "Components/SlateWrapperTypes.h"
#include "Outlands/OutlandsHudMarkers.h"
#include "Outlands/OutlandsRunTypes.h"
#include "UI/SaltHUD.h"
#include "OutlandsHUD.generated.h"

class AOutlandsGameMode;
class AOutlandsLootSite;
class AOutlandsPlayerController;
class AOutlandsResourceSite;
class AOutlandsTraderSite;
class SOutlandsTradeWidget;
class UFont;
class UGameViewportClient;
class ULocalPlayer;
class UTexture2D;
struct FOutlandsCanvasKit;
struct FHitResult;
struct FStreamableHandle;

/** Eased counter used when the feedback component does not expose displayed values. */
struct FOutlandsHudCounterTween
{
	int32 Target = 0;
	float Start = 0.0f;
	double ChangedAt = -100.0;
	int32 Delta = 0;
	bool bPrimed = false;
	void Observe(int32 Value, double Now);
	float Displayed(double Now) const;
	float Flash(double Now) const;
};

/**
 * Native HUD for the coastal survival loop: the Outlands style kit applied to the
 * economy/compass/resource/tool surfaces, a three-deep notice stack, compass and
 * world markers with distance, run-clock urgency, extraction hold ring, the
 * run-start title card and the counting-up result card, and the crosshair states.
 * Every draw survives headless (-nullrhi) ticks.
 */
UCLASS()
class SALTGAME_API AOutlandsHUD : public ASaltHUD
{
	GENERATED_BODY()
public:
	AOutlandsHUD(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// --- Test and review hooks ---
	/** Cached compass/world markers (dealers, extraction, stocked caches, storage, workbench, live raiders). */
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") int32 GetMarkerCount() const { return Markers.Num(); }
	/** Raider pawns currently ticked on the compass (0 unless the WS6 threat director is enabled). */
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") int32 GetRaiderMarkerCount() const;
	/** True once the key art texture has streamed in (intro/result cards draw ink-only before that). */
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") bool HasKeyArt() const { return KeyArt != nullptr; }
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") bool IsIntroActive() const;
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") bool IsSummaryActive() const;
	/** 0 while a card holds the screen, 1 during normal play. */
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") float GetHudAlpha() const { return HudAlpha; }
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") FString GetObjectiveText() const { return ObjectiveText; }
	/** 0 idle, 1 interact, 2 harvest, 3 build, 4 rifle (from the last draw). */
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") int32 GetCrosshairState() const { return LastCrosshairState; }
	/** Number of completed DrawHUD passes (0 under -nullrhi, where the viewport never draws). */
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") int32 GetDrawCount() const { return DrawCount; }
	/** Number of state updates (actor Tick); the HUD state machine runs even when nothing renders. */
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") int32 GetTickCount() const { return TickCount; }
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") bool AreScreenMessagesSuppressed() const;
	UFUNCTION(BlueprintPure, Category="Outlands|HUD") bool HasStyleFonts() const;
	/** Shows the run-start title card again (review hook). */
	UFUNCTION(BlueprintCallable, Category="Outlands|HUD") void ReplayIntroCard();
	UFUNCTION(BlueprintCallable, Category="Outlands|HUD") void DismissIntro();
	/** Shows a result card built from the current economy (review hook; does not end the run). */
	UFUNCTION(BlueprintCallable, Category="Outlands|HUD") void PreviewRunSummary(bool bExtracted);
	UFUNCTION(BlueprintCallable, Category="Outlands|HUD") void PreviewRunSummaryRecord(const FOutlandsRunSummary& Summary);
	UFUNCTION(BlueprintCallable, Category="Outlands|HUD") void DismissSummary();
	/** Forces the marker cache to rebuild on the next draw. */
	UFUNCTION(BlueprintCallable, Category="Outlands|HUD") void RefreshMarkers();

private:
	/** Per-frame state (cards, markers, tweens, objective, trade widget); idempotent within a frame. */
	void UpdateState();
	void RefreshTradeWidget(bool bShowTrade);
	void BindEvents();
	void UnbindEvents();
	void HandleHarvestImpact(const FHitResult& Hit, AOutlandsResourceSite* Node, int32 Yield, bool bTimber);
	void HandleHarvestWrongTool(AOutlandsResourceSite* Node);
	void HandleToolChanged(uint8 Tool);
	void HandleCacheLooted(AOutlandsLootSite* Cache, int32 Taken, bool bEmptied);
	void HandleMarketShift(int32 DealerIndex, int32 GoodIndex, bool bShortage);
	void HandlePlayerDamaged(float OldHealth, float NewHealth);
	void HandleTradeCommitted(bool bBuy, int32 Units, int32 TotalPrice, int32 GoodIndex, AOutlandsTraderSite* Trader);
	void HandleMarkersDirty();

	void UpdateCards(const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode, double Now);
	void UpdateObjective(const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode, double Now);
	void DrawEconomy(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode, double Now);
	void DrawCompass(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, double Now);
	void DrawNotices(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, double Now);
	void DrawResources(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, double Now);
	void DrawToolBar(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, double Now);
	void DrawCrosshair(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode, const FString& Prompt, double Now);
	void DrawContextPanel(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player);
	void DrawPrompt(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode, const FString& Prompt);
	void DrawExtractStrip(const FOutlandsCanvasKit& Kit, const AOutlandsGameMode* Mode, const AOutlandsPlayerController* Player, double Now);
	void DrawWorldPopups(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, double Now);
	FString BuildPrompt(const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode) const;

	TSharedPtr<SOutlandsTradeWidget> TradeWidget;
	TWeakObjectPtr<UGameViewportClient> TradeViewport;
	TWeakObjectPtr<ULocalPlayer> TradeLocalPlayer;

	UPROPERTY(Transient) TObjectPtr<UFont> FieldFont;
	UPROPERTY(Transient) TObjectPtr<UFont> NotoSansFont;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> KeyArt;
	TSharedPtr<FStreamableHandle> KeyArtHandle;

	FOutlandsHudMarkerSet Markers;
	FDelegateHandle HarvestImpactHandle, HarvestWrongToolHandle, ToolChangedHandle, CacheLootedHandle, MarketShiftHandle,
		PlayerDamagedHandle, TradeCommittedHandle, PiecePlacedHandle, PieceDismantledHandle, RunEndedHandle;

	bool bPreviousScreenMessages = true;
	bool bScreenMessagesSuppressed = false;
	bool bIntroEnabled = true;
	bool bIntroDone = false;
	bool bIntroDismissed = false;
	double IntroStartedAt = -1.0;
	FOutlandsRunSummary SummaryRecord;
	double SummaryShownAt = -100.0;
	double LastSeenSummaryEndedAt = -1.0;
	float HudAlpha = 1.0f;
	int32 DrawCount = 0;
	int32 TickCount = 0;
	uint64 LastUpdateFrame = 0;
	int32 LastCrosshairState = 0;

	FString ObjectiveText;
	double ObjectiveUpdatedAt = -100.0;
	FString CachedPrompt;
	TWeakObjectPtr<AOutlandsResourceSite> CachedTarget;
	double MarketShiftAt = -100.0;
	int32 MarketShiftDealer = INDEX_NONE;
	int32 LastMarketRevision = -1;
	double LastImpactAt = -100.0;
	double LastWrongToolAt = -100.0;
	FName LastWrongToolRequired;
	double LastToolChangedAt = -100.0;
	double DamageAt = -100.0;
	float DamageStrength = 0.0f;
	double HealAt = -100.0;
	double CreditsFlashAt = -100.0;
	FOutlandsHudCounterTween CreditsTween;
	FOutlandsHudCounterTween ResourceTweens[4];
};
