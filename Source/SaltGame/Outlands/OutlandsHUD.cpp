#include "Outlands/OutlandsHUD.h"

#include <concepts>
#include <type_traits>

#include "Camera/PlayerCameraManager.h"
#include "Engine/AssetManager.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Outlands/OutlandsDrugComponent.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsFeedbackComponent.h"
#include "Outlands/OutlandsGameMode.h"
#include "Rylra/RylraGameState.h"
#include "GameFramework/PlayerState.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Outlands/OutlandsHudCards.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsRaiderDirector.h"
#include "Outlands/OutlandsRifleInstance.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsStyle.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Outlands/OutlandsTradeWidget.h"
#include "Outlands/OutlandsTraversalComponent.h"
#include "Outlands/OutlandsWeaponComponent.h"

#include "Rylra/RylraFieldComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsHUD)

namespace OutlandsHudDetail
{
	/** Optional projected labels for checking placement and sight lines. */
	static TAutoConsoleVariable<int32> CVarWorldMarkers(TEXT("Outlands.HUD.WorldMarkers"), 0,
		TEXT("Outlands HUD: draw projected world markers (dealers, extraction, caches, camp). 0 keeps only the compass ticks."), ECVF_Default);
	/** Global HUD scale multiplier on top of the 1440x900 design-space fit (0.75 .. 1.5). */
	static TAutoConsoleVariable<float> CVarScale(TEXT("Outlands.HUD.Scale"), 1.0f,
		TEXT("Outlands HUD: scale multiplier for every Canvas surface (0.75 .. 1.5)."), ECVF_Default);

	// WS2 owns UOutlandsFeedbackComponent. These compile-time probes pick up its displayed
	// values, popups and flashes when the accessors exist and fall back to local state otherwise.
	template <typename T> constexpr bool HasPopups = requires (const T* F) { F->GetPopups(); };
	template <typename T> constexpr bool HasWorldPopups = requires (const T* F) { F->GetWorldPopups(); };
	template <typename P> constexpr bool HasLoc = requires (const P& Popup) { { Popup.Loc } -> std::convertible_to<FVector>; };
	template <typename P> constexpr bool HasLocation = requires (const P& Popup) { { Popup.Location } -> std::convertible_to<FVector>; };
	template <typename P> constexpr bool PopupShape = (HasLoc<P> || HasLocation<P>) && requires (const P& Popup)
	{
		{ Popup.Text } -> std::convertible_to<FString>;
		{ Popup.Color } -> std::convertible_to<FLinearColor>;
		{ Popup.ShownAt } -> std::convertible_to<double>;
	};
	template <typename T> constexpr bool HasDisplayedCredits = requires (const T* F) { { F->GetDisplayedCredits() } -> std::convertible_to<float>; };
	template <typename T> constexpr bool HasCreditsFlash = requires (const T* F) { { F->GetCreditsFlash() } -> std::convertible_to<float>; };
	template <typename T> constexpr bool HasDisplayedResource = requires (const T* F, FName N) { { F->GetDisplayedResource(N) } -> std::convertible_to<float>; };
	template <typename T> constexpr bool HasResourceFlash = requires (const T* F, FName N) { { F->GetResourceFlash(N) } -> std::convertible_to<float>; };
	template <typename T> constexpr bool HasDamageFlash = requires (const T* F) { { F->GetDamageFlash() } -> std::convertible_to<float>; };
	template <typename T> constexpr bool HasHealPulse = requires (const T* F) { { F->GetHealPulse() } -> std::convertible_to<float>; };
	template <typename T> constexpr bool HasLastToolChangedAt = requires (const T* F) { { F->GetLastToolChangedAt() } -> std::convertible_to<double>; };
	template <typename T> constexpr bool HasLetterbox = requires (const T* F) { { F->GetLetterbox() } -> std::convertible_to<float>; };
	template <typename T> constexpr bool HasLetterboxAlpha = requires (const T* F) { { F->GetLetterboxAlpha() } -> std::convertible_to<float>; };
	template <typename T> constexpr bool HasWhiteFlash = requires (const T* F) { { F->GetWhiteFlash() } -> std::convertible_to<float>; };
	template <typename T> constexpr bool HasExtractionFlashAlpha = requires (const T* F) { { F->GetExtractionFlashAlpha() } -> std::convertible_to<float>; };
	template <typename P> constexpr bool HasPopupDuration = requires (const P& Popup) { { Popup.Duration } -> std::convertible_to<float>; };
	template <typename P> constexpr bool HasPopupRise = requires (const P& Popup) { { Popup.Rise } -> std::convertible_to<float>; };
	template <typename P> constexpr bool HasPopupScale = requires (const P& Popup) { { Popup.Scale } -> std::convertible_to<float>; };

	// Each probe returns an unset optional when WS2 has not (yet) exposed the accessor.
	template <typename T> TOptional<float> FeedbackDisplayedCredits(const T* F) { if constexpr (HasDisplayedCredits<T>) { if (F) return static_cast<float>(F->GetDisplayedCredits()); } return TOptional<float>(); }
	template <typename T> TOptional<float> FeedbackCreditsFlash(const T* F) { if constexpr (HasCreditsFlash<T>) { if (F) return static_cast<float>(F->GetCreditsFlash()); } return TOptional<float>(); }
	template <typename T> TOptional<float> FeedbackDisplayedResource(const T* F, FName Name) { if constexpr (HasDisplayedResource<T>) { if (F) return static_cast<float>(F->GetDisplayedResource(Name)); } return TOptional<float>(); }
	template <typename T> TOptional<float> FeedbackResourceFlash(const T* F, FName Name) { if constexpr (HasResourceFlash<T>) { if (F) return static_cast<float>(F->GetResourceFlash(Name)); } return TOptional<float>(); }
	template <typename T> TOptional<float> FeedbackDamageFlash(const T* F) { if constexpr (HasDamageFlash<T>) { if (F) return static_cast<float>(F->GetDamageFlash()); } return TOptional<float>(); }
	template <typename T> TOptional<float> FeedbackHealPulse(const T* F) { if constexpr (HasHealPulse<T>) { if (F) return static_cast<float>(F->GetHealPulse()); } return TOptional<float>(); }
	template <typename T> TOptional<double> FeedbackLastToolChangedAt(const T* F) { if constexpr (HasLastToolChangedAt<T>) { if (F) return static_cast<double>(F->GetLastToolChangedAt()); } return TOptional<double>(); }
	template <typename T> TOptional<float> FeedbackLetterbox(const T* F)
	{
		if constexpr (HasLetterboxAlpha<T>) { if (F) return static_cast<float>(F->GetLetterboxAlpha()); }
		else if constexpr (HasLetterbox<T>) { if (F) return static_cast<float>(F->GetLetterbox()); }
		return TOptional<float>();
	}
	template <typename T> TOptional<float> FeedbackWhiteFlash(const T* F)
	{
		if constexpr (HasExtractionFlashAlpha<T>) { if (F) return static_cast<float>(F->GetExtractionFlashAlpha()); }
		else if constexpr (HasWhiteFlash<T>) { if (F) return static_cast<float>(F->GetWhiteFlash()); }
		return TOptional<float>();
	}

	// WS3 accessors (weapon workbench row flash, build panel pulses), probed the same way.
	template <typename T> constexpr bool HasLastPartChangedAt = requires (const T* W) { { W->GetLastPartChangedAt() } -> std::convertible_to<double>; { W->GetLastPartChangedIndex() } -> std::convertible_to<int32>; };
	template <typename T> TOptional<TPair<double, int32>> WeaponLastPartChanged(const T* W)
	{
		if constexpr (HasLastPartChangedAt<T>) { if (W) return TPair<double, int32>(static_cast<double>(W->GetLastPartChangedAt()), static_cast<int32>(W->GetLastPartChangedIndex())); }
		return TOptional<TPair<double, int32>>();
	}
	template <typename T> constexpr bool HasLastRejectedAt = requires (const T* C) { { C->GetLastRejectedAt() } -> std::convertible_to<double>; };
	template <typename T> constexpr bool HasLastPlacedAt = requires (const T* C) { { C->GetLastPlacedAt() } -> std::convertible_to<double>; };
	template <typename T> TOptional<double> ConstructionLastRejectedAt(const T* C) { if constexpr (HasLastRejectedAt<T>) { if (C) return static_cast<double>(C->GetLastRejectedAt()); } return TOptional<double>(); }
	template <typename T> TOptional<double> ConstructionLastPlacedAt(const T* C) { if constexpr (HasLastPlacedAt<T>) { if (C) return static_cast<double>(C->GetLastPlacedAt()); } return TOptional<double>(); }

	template <typename P> FVector PopupLocation(const P& Popup)
	{
		if constexpr (HasLoc<P>) return Popup.Loc;
		else return Popup.Location;
	}

	template <typename TRange>
	void DrawPopupRange(const FOutlandsCanvasKit& Kit, const TRange& Popups, double Now)
	{
		using TElem = std::remove_cvref_t<decltype(*Popups.begin())>;
		if constexpr (PopupShape<TElem>)
		{
			for (const TElem& Popup : Popups)
			{
				float Duration = 0.9f, RiseTotal = 60.0f, Scale = 1.0f;
				if constexpr (HasPopupDuration<TElem>) Duration = FMath::Max(0.1f, static_cast<float>(Popup.Duration));
				if constexpr (HasPopupRise<TElem>) RiseTotal = static_cast<float>(Popup.Rise);
				if constexpr (HasPopupScale<TElem>) Scale = FMath::Max(0.2f, static_cast<float>(Popup.Scale));
				const float Age = static_cast<float>(Now - Popup.ShownAt);
				if (Age < 0.0f || Age > Duration) continue;
				const FVector Projected = Kit.Canvas->Project(PopupLocation(Popup));
				if (Projected.Z <= 0.0f) continue;
				const float Rise = RiseTotal * OutlandsStyle::EaseOutCubic(Age / Duration);
				const float Alpha = FMath::Min(OutlandsStyle::EaseOutCubic(Age / 0.08f), FMath::Clamp((Duration - Age) / (Duration * 0.33f), 0.0f, 1.0f));
				Kit.Text(Popup.Text, EOutlandsTextRole::Header, 20.0f * Scale, OutlandsStyle::WithAlpha(Popup.Color, Alpha),
					Projected.X / Kit.S, Projected.Y / Kit.S - Rise, EOutlandsTextAlign::Center);
			}
		}
	}

	template <typename T>
	void DrawFeedbackPopups(const FOutlandsCanvasKit& Kit, const T* Feedback, double Now)
	{
		if (!Feedback) return;
		if constexpr (HasWorldPopups<T>) DrawPopupRange(Kit, Feedback->GetWorldPopups(), Now);
		else if constexpr (HasPopups<T>) DrawPopupRange(Kit, Feedback->GetPopups(), Now);
	}

	const FName ResourceKeys[] = { TEXT("Timber"), TEXT("Stone"), TEXT("Scrap"), TEXT("Components") };
	const TCHAR* ResourceLabels[] = { TEXT("TIMBER"), TEXT("STONE"), TEXT("SCRAP"), TEXT("PARTS") };
	constexpr float TweenSeconds = 0.5f;
	constexpr float FlashSeconds = 0.6f;
}

// ---------------------------------------------------------------------------
// Counter tween (local fallback for the feedback component's displayed values)

void FOutlandsHudCounterTween::Observe(int32 Value, double Now)
{
	if (!bPrimed)
	{
		bPrimed = true;
		Target = Value;
		Start = static_cast<float>(Value);
		return;
	}
	if (Value == Target) return;
	Start = Displayed(Now);
	Delta = Value - Target;
	Target = Value;
	ChangedAt = Now;
}

float FOutlandsHudCounterTween::Displayed(double Now) const
{
	const float T = static_cast<float>(Now - ChangedAt) / OutlandsHudDetail::TweenSeconds;
	return FMath::Lerp(Start, static_cast<float>(Target), OutlandsStyle::EaseOutCubic(T));
}

float FOutlandsHudCounterTween::Flash(double Now) const
{
	return FMath::Clamp(1.0f - static_cast<float>(Now - ChangedAt) / OutlandsHudDetail::FlashSeconds, 0.0f, 1.0f);
}

// ---------------------------------------------------------------------------
// Lifecycle

AOutlandsHUD::AOutlandsHUD(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The state machine (cards, markers, tweens) runs from Tick so it also advances in
	// headless runs, where the viewport never calls DrawHUD.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void AOutlandsHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	++TickCount;
	UpdateState();
}

void AOutlandsHUD::BeginPlay()
{
	Super::BeginPlay();
	// The HUD keeps both font objects alive for Canvas and Slate.
	FieldFont = OutlandsStyle::CreateFieldFont(this);
	NotoSansFont = OutlandsStyle::LoadNotoSans();
	OutlandsStyle::SetFonts(FieldFont, NotoSansFont);
	// The key art (1672x941) is only needed by the title and result cards, so it streams in asynchronously.
	const FSoftObjectPath KeyArtPath(TEXT("/Game/Outlands/UI/T_OutlandsKeyArt.T_OutlandsKeyArt"));
	if (UTexture2D* Resident = Cast<UTexture2D>(KeyArtPath.ResolveObject())) KeyArt = Resident;
	else if (UAssetManager::IsInitialized())
	{
		KeyArtHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(KeyArtPath, FStreamableDelegate::CreateWeakLambda(this, [this, KeyArtPath]
		{
			KeyArt = Cast<UTexture2D>(KeyArtPath.ResolveObject());
			KeyArtHandle.Reset();
		}));
	}
	if (!FieldFont || !NotoSansFont)
		UE_LOG(LogTemp, Warning, TEXT("[Outlands HUD] Style fonts unavailable (Condensed %d, NotoSans %d); using the engine font."), FieldFont != nullptr, NotoSansFont != nullptr);

	// Engine on-screen debug text ('Error querying Sample Rate') never belongs in a capture.
	bPreviousScreenMessages = GAreScreenMessagesEnabled;
	if (!FParse::Param(FCommandLine::Get(), TEXT("OutlandsScreenMessages")))
	{
		GAreScreenMessagesEnabled = false;
		bScreenMessagesSuppressed = true;
	}
	// Automation keeps captures comparable: no title card on the validation slot unless asked for.
	bIntroEnabled = FParse::Param(FCommandLine::Get(), TEXT("OutlandsIntro"));
	BindEvents();
}

void AOutlandsHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindEvents();
	if (KeyArtHandle.IsValid())
	{
		KeyArtHandle->CancelHandle();
		KeyArtHandle.Reset();
	}
	if (bScreenMessagesSuppressed) GAreScreenMessagesEnabled = bPreviousScreenMessages;
	bScreenMessagesSuppressed = false;
	if (TradeWidget.IsValid() && TradeViewport.IsValid() && TradeLocalPlayer.IsValid())
		TradeViewport->RemoveViewportWidgetForPlayer(TradeLocalPlayer.Get(), TradeWidget.ToSharedRef());
	TradeWidget.Reset();
	OutlandsStyle::SetFonts(nullptr, nullptr);
	Super::EndPlay(EndPlayReason);
}

void AOutlandsHUD::BindEvents()
{
	UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	if (!Bus) return;
	HarvestImpactHandle = Bus->OnHarvestImpact.AddUObject(this, &AOutlandsHUD::HandleHarvestImpact);
	HarvestWrongToolHandle = Bus->OnHarvestWrongTool.AddUObject(this, &AOutlandsHUD::HandleHarvestWrongTool);
	ToolChangedHandle = Bus->OnToolChanged.AddUObject(this, &AOutlandsHUD::HandleToolChanged);
	CacheLootedHandle = Bus->OnCacheLooted.AddUObject(this, &AOutlandsHUD::HandleCacheLooted);
	MarketShiftHandle = Bus->OnMarketShift.AddUObject(this, &AOutlandsHUD::HandleMarketShift);
	PlayerDamagedHandle = Bus->OnPlayerDamaged.AddUObject(this, &AOutlandsHUD::HandlePlayerDamaged);
	TradeCommittedHandle = Bus->OnTradeCommitted.AddUObject(this, &AOutlandsHUD::HandleTradeCommitted);
	PiecePlacedHandle = Bus->OnPiecePlaced.AddWeakLambda(this, [this](AOutlandsBuilding*, uint8, FTransform) { HandleMarkersDirty(); });
	PieceDismantledHandle = Bus->OnPieceDismantled.AddWeakLambda(this, [this](FVector, bool) { HandleMarkersDirty(); });
	RunEndedHandle = Bus->OnRunEnded.AddWeakLambda(this, [this](const FOutlandsRunSummary&) { HandleMarkersDirty(); });
}

void AOutlandsHUD::UnbindEvents()
{
	UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this);
	if (!Bus) return;
	Bus->OnHarvestImpact.Remove(HarvestImpactHandle);
	Bus->OnHarvestWrongTool.Remove(HarvestWrongToolHandle);
	Bus->OnToolChanged.Remove(ToolChangedHandle);
	Bus->OnCacheLooted.Remove(CacheLootedHandle);
	Bus->OnMarketShift.Remove(MarketShiftHandle);
	Bus->OnPlayerDamaged.Remove(PlayerDamagedHandle);
	Bus->OnTradeCommitted.Remove(TradeCommittedHandle);
	Bus->OnPiecePlaced.Remove(PiecePlacedHandle);
	Bus->OnPieceDismantled.Remove(PieceDismantledHandle);
	Bus->OnRunEnded.Remove(RunEndedHandle);
}

// ---------------------------------------------------------------------------
// Event handlers

void AOutlandsHUD::HandleHarvestImpact(const FHitResult& Hit, AOutlandsResourceSite* Node, int32 Yield, bool bTimber)
{
	LastImpactAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void AOutlandsHUD::HandleHarvestWrongTool(AOutlandsResourceSite* Node)
{
	LastWrongToolAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	LastWrongToolRequired = Node ? Node->GetRequiredTool() : NAME_None;
}

void AOutlandsHUD::HandleToolChanged(uint8 Tool)
{
	LastToolChangedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void AOutlandsHUD::HandleCacheLooted(AOutlandsLootSite* Cache, int32 Taken, bool bEmptied)
{
	HandleMarkersDirty();
}

void AOutlandsHUD::HandleMarketShift(int32 DealerIndex, int32 GoodIndex, bool bShortage)
{
	MarketShiftAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	MarketShiftDealer = DealerIndex;
}

void AOutlandsHUD::HandlePlayerDamaged(float OldHealth, float NewHealth)
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (NewHealth < OldHealth)
	{
		DamageStrength = FMath::Clamp((OldHealth - NewHealth) / 100.0f * 3.0f, 0.25f, 1.0f);
		DamageAt = Now;
	}
	else if (NewHealth > OldHealth) HealAt = Now;
}

void AOutlandsHUD::HandleTradeCommitted(bool bBuy, int32 Units, int32 TotalPrice, int32 GoodIndex, AOutlandsTraderSite* Trader)
{
	CreditsFlashAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void AOutlandsHUD::HandleMarkersDirty()
{
	Markers.Invalidate();
}

// ---------------------------------------------------------------------------
// Hooks

bool AOutlandsHUD::AreScreenMessagesSuppressed() const { return bScreenMessagesSuppressed; }
bool AOutlandsHUD::HasStyleFonts() const { return OutlandsStyle::HasFonts(); }
int32 AOutlandsHUD::GetRaiderMarkerCount() const { return Markers.CountOf(EOutlandsMarkerKind::Raider); }

bool AOutlandsHUD::IsIntroActive() const
{
	if (bIntroDone || IntroStartedAt < 0.0 || !GetWorld()) return false;
	return GetWorld()->GetTimeSeconds() - IntroStartedAt < OutlandsHudCards::IntroSeconds;
}

bool AOutlandsHUD::IsSummaryActive() const
{
	if (SummaryShownAt < 0.0 || !GetWorld()) return false;
	return GetWorld()->GetTimeSeconds() - SummaryShownAt < OutlandsHudCards::SummarySeconds;
}

void AOutlandsHUD::ReplayIntroCard()
{
	if (!GetWorld()) return;
	bIntroEnabled = true;
	bIntroDone = false;
	bIntroDismissed = false;
	IntroStartedAt = GetWorld()->GetTimeSeconds();
}

void AOutlandsHUD::DismissIntro()
{
	if (!GetWorld() || IntroStartedAt < 0.0 || bIntroDone) return;
	bIntroDismissed = true;
	const double Now = GetWorld()->GetTimeSeconds();
	const double FadeStart = IntroStartedAt + OutlandsHudCards::IntroSeconds - OutlandsHudCards::CrossfadeSeconds;
	if (Now < FadeStart) IntroStartedAt = Now - (OutlandsHudCards::IntroSeconds - OutlandsHudCards::CrossfadeSeconds);
}

void AOutlandsHUD::PreviewRunSummary(bool bExtracted)
{
	const AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
	if (!Mode || !GetWorld()) return;
	FOutlandsRunSummary Summary;
	Summary.bExtracted = bExtracted;
	Summary.RunNumber = Mode->GetRunNumber();
	Summary.CreditsBefore = Mode->GetCredits();
	Summary.CachesOpened = Mode->GetCachesOpened();
	Summary.UnitsSold = Mode->GetUnitsSoldThisRun();
	Summary.TradeProfit = Mode->GetTradeProfitThisRun();
	Summary.RaidersDowned = Mode->GetRaidersDowned();
	Summary.BestTrade = Mode->GetBestTradeThisRun();
	Summary.SecondsOnCoast = FMath::Clamp(Mode->GetRunDurationSeconds() - Mode->GetRemainingRunSeconds(), 0.0f, Mode->GetRunDurationSeconds());
	if (bExtracted)
	{
		Summary.CargoPayout = Mode->GetCargoValue();
		Summary.CacheBonus = Mode->GetCachesOpened() * 35;
		Summary.RaiderBounty = Mode->GetRaidersDowned() * Mode->RaiderBountyCredits;
		Summary.CreditsAfter = Summary.CreditsBefore + Summary.CargoPayout + Summary.CacheBonus + Summary.RaiderBounty;
	}
	else Summary.CreditsAfter = FMath::Max(0, Summary.CreditsBefore - 25);
	Summary.bContractComplete = Summary.CreditsAfter >= Mode->GetGoalCredits();
	Summary.EndedAt = GetWorld()->GetTimeSeconds();
	PreviewRunSummaryRecord(Summary);
}

void AOutlandsHUD::PreviewRunSummaryRecord(const FOutlandsRunSummary& Summary)
{
	if (!GetWorld()) return;
	SummaryRecord = Summary;
	SummaryShownAt = GetWorld()->GetTimeSeconds();
}

void AOutlandsHUD::DismissSummary()
{
	SummaryShownAt = -100.0;
}

void AOutlandsHUD::RefreshMarkers()
{
	Markers.Invalidate();
}

// ---------------------------------------------------------------------------
// Trade widget

void AOutlandsHUD::RefreshTradeWidget(bool bShowTrade)
{
	AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(PlayerOwner);
	if (!bShowTrade || !Player)
	{
		if (TradeWidget.IsValid() && TradeViewport.IsValid() && TradeLocalPlayer.IsValid())
			TradeViewport->RemoveViewportWidgetForPlayer(TradeLocalPlayer.Get(), TradeWidget.ToSharedRef());
		TradeWidget.Reset();
		TradeViewport.Reset();
		TradeLocalPlayer.Reset();
		return;
	}
	if (TradeWidget.IsValid() || !Player->GetLocalPlayer() || !GetWorld()->GetGameViewport()) return;
	TradeWidget = SNew(SOutlandsTradeWidget).Player(Player);
	TradeViewport = GetWorld()->GetGameViewport();
	TradeLocalPlayer = Player->GetLocalPlayer();
	TradeViewport->AddViewportWidgetForPlayer(TradeLocalPlayer.Get(), TradeWidget.ToSharedRef(), 100);
	if (FSlateApplication::IsInitialized())
		FSlateApplication::Get().SetKeyboardFocus(TradeWidget, EFocusCause::SetDirectly);
}

// ---------------------------------------------------------------------------
// State

void AOutlandsHUD::UpdateCards(const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode, double Now)
{
	if (bIntroEnabled && !bIntroDone)
	{
		if (IntroStartedAt < 0.0 && Player->GetWorldReadyAt() >= 0.0) IntroStartedAt = Now;
		if (IntroStartedAt >= 0.0)
		{
			const float T = static_cast<float>(Now - IntroStartedAt);
			if (!bIntroDismissed && T > 0.4f && PlayerOwner && PlayerOwner->WasInputKeyJustPressed(EKeys::AnyKey)) DismissIntro();
			if (Now - IntroStartedAt >= OutlandsHudCards::IntroSeconds) bIntroDone = true;
		}
	}
	const FOutlandsRunSummary Last = Mode->GetLastRunSummary();
	if (Last.EndedAt >= 0.0 && Last.EndedAt != LastSeenSummaryEndedAt)
	{
		LastSeenSummaryEndedAt = Last.EndedAt;
		SummaryRecord = Last;
		SummaryShownAt = Now;
		Markers.Invalidate();
	}
	float Alpha = 1.0f;
	if (IsIntroActive()) Alpha = OutlandsHudCards::HudAlphaForCard(static_cast<float>(Now - IntroStartedAt), OutlandsHudCards::IntroSeconds);
	if (IsSummaryActive()) Alpha = FMath::Min(Alpha, OutlandsHudCards::HudAlphaForCard(static_cast<float>(Now - SummaryShownAt), OutlandsHudCards::SummarySeconds));
	HudAlpha = Alpha;
}

void AOutlandsHUD::UpdateObjective(const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode, double Now)
{
	if (Now - ObjectiveUpdatedAt < 1.0 && !ObjectiveText.IsEmpty()) return;
	ObjectiveUpdatedAt = Now;
	auto Where = [](const FOutlandsHudMarker* Marker)
	{
		return Marker ? FString::Printf(TEXT("%s %s"), *OutlandsStyle::FormatDistance(Marker->DistanceCm), OutlandsStyle::CompassName(Marker->BearingYaw)) : FString();
	};
	const int32 Cargo = Mode->GetCargoCount();
	if (Mode->IsExtractionHolding()) ObjectiveText = TEXT("Hold position while the extraction completes");
	else if (Mode->GetCredits() >= Mode->GetGoalCredits())
		ObjectiveText = FString::Printf(TEXT("Contract complete.  Keep trading, extract when ready  %s"), *Where(Markers.Nearest(EOutlandsMarkerKind::Extraction)));
	else if (Mode->GetRemainingRunSeconds() < 120.0f)
		ObjectiveText = FString::Printf(TEXT("Reach extraction  %s"), *Where(Markers.Nearest(EOutlandsMarkerKind::Extraction)));
	else
	{
		// Best sell price for the good you hold most of, across the cached dealer markers.
		int32 BestGood = INDEX_NONE, Held = 0;
		const TArray<FOutlandsGoodState>& Goods = Mode->GetGoods();
		for (int32 Index = 0; Index < Goods.Num(); ++Index) if (Goods[Index].Held > Held) { Held = Goods[Index].Held; BestGood = Index; }
		const FOutlandsHudMarker* BestDealer = nullptr;
		int32 BestPrice = 0;
		if (BestGood != INDEX_NONE)
		{
			for (const FOutlandsHudMarker& Marker : Markers.Get())
			{
				if (Marker.Kind != EOutlandsMarkerKind::Dealer || !Marker.Trader.IsValid()) continue;
				const int32 Price = Mode->GetSellPrice(BestGood, Marker.Trader.Get());
				if (Price > BestPrice) { BestPrice = Price; BestDealer = &Marker; }
			}
		}
		if (Cargo <= 0)
		{
			if (const FOutlandsHudMarker* Cache = Markers.Nearest(EOutlandsMarkerKind::Cache))
				ObjectiveText = FString::Printf(TEXT("Search the sealed cache  %s"), *Where(Cache));
			else
			{
				const FOutlandsHudMarker* Cheapest = nullptr;
				int32 CheapestPrice = MAX_int32;
				for (const FOutlandsHudMarker& Marker : Markers.Get())
				{
					if (Marker.Kind != EOutlandsMarkerKind::Dealer || !Marker.Trader.IsValid()) continue;
					for (int32 Good = 0; Good < Goods.Num(); ++Good)
					{
						const int32 Price = Mode->GetBuyPrice(Good, Marker.Trader.Get());
						if (Price > 0 && Price < CheapestPrice && Mode->GetDealerStock(Good, Marker.Trader.Get()) > 0) { CheapestPrice = Price; Cheapest = &Marker; }
					}
				}
				ObjectiveText = Cheapest ? FString::Printf(TEXT("Buy stock at %s from %d CR  %s"), *Cheapest->Label, CheapestPrice, *Where(Cheapest))
					: TEXT("Find a sealed cache or a dealer with stock");
			}
		}
		else if (Cargo >= Mode->GetMaxCargoUnits())
			ObjectiveText = BestDealer ? FString::Printf(TEXT("Cargo full.  Sell at %s for %d CR  %s"), *BestDealer->Label, BestPrice, *Where(BestDealer)) : TEXT("Cargo full.  Sell at a dealer or extract");
		else
			ObjectiveText = BestDealer ? FString::Printf(TEXT("Carry %s to %s  %d CR each  %s"), *Goods[BestGood].Name.ToString(), *BestDealer->Label, BestPrice, *Where(BestDealer))
				: TEXT("Carry cargo to a dealer");
	}
}

FString AOutlandsHUD::BuildPrompt(const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode) const
{
	const bool bContextOpen = Player->IsWorkbenchOpen() || Player->IsStorageOpen() || Player->IsMarketOpen() || Player->IsInventoryOpen();
	if (bContextOpen) return TEXT("Close");
	if (Mode && Mode->IsExtractionHolding()) return TEXT("Extracting  -  press again to cancel");
	const FString FieldPrompt = Player->Field->GetActionPrompt();
	if (!FieldPrompt.IsEmpty()) return FieldPrompt;
	const AOutlandsBuilding* Building = Player->GetNearbyBuilding();
	const AOutlandsSite* Site = Player->GetNearbySite();
	const APawn* Pawn = Player->GetPawn();
	if (Building && (!Site || (Pawn && FVector::DistSquared(Pawn->GetActorLocation(), Building->GetActorLocation()) < FVector::DistSquared(Pawn->GetActorLocation(), Site->GetActorLocation()))))
	{
		if (Building->IsSecured()) return TEXT("Locked    /    L to release");
		switch (Building->GetRecord().Piece)
		{
		case EOutlandsBuildPiece::Door: return Building->IsDoorOpen() ? TEXT("Close door    /    L to lock") : TEXT("Open door    /    L to lock");
		case EOutlandsBuildPiece::Storage: return TEXT("Open camp storage    /    L to lock");
		case EOutlandsBuildPiece::Workbench: return TEXT("Customize rifle");
		default: return FString();
		}
	}
	if (Site)
	{
		if (Mode && Site->IsA<AOutlandsExtractionSite>() && Mode->GetExtractionHoldSeconds() > 0.0f)
			return FString::Printf(TEXT("Hold to extract  -  %d s"), FMath::CeilToInt(Mode->GetExtractionHoldSeconds()));
		return Site->GetInteractLabel();
	}
	return FString();
}

// ---------------------------------------------------------------------------
// Draw

void AOutlandsHUD::UpdateState()
{
	if (GFrameCounter == LastUpdateFrame) return;
	LastUpdateFrame = GFrameCounter;
	AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(PlayerOwner);
	const AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
	UWorld* World = GetWorld();
	if (!Player || !World)
	{
		RefreshTradeWidget(false);
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (Mode) UpdateCards(Player, Mode, Now);
	const bool bIntro = IsIntroActive();
	const bool bSummary = IsSummaryActive();
	const bool bTrade = Player->IsMarketOpen() || Player->IsInventoryOpen();
	// Keep Slate widgets out of headless sessions.
	if (DrawCount > 0) RefreshTradeWidget(bTrade && !bIntro && !bSummary);

	if (Markers.Refresh(World, Now))
	{
		// WS6 raiders ride the 1 Hz rebuild as compass-only Warning ticks (none while threat is off).
		if (const UOutlandsRaiderDirector* Director = Mode ? Mode->GetRaiderDirector() : nullptr; Director && Director->IsThreatEnabled())
			for (APawn* Raider : Director->GetRaiderPawns()) Markers.AddRaider(Raider);
	}
	FVector ViewLocation;
	FRotator ViewRotation;
	Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const APawn* Pawn = Player->GetPawn();
	Markers.Update(Pawn ? Pawn->GetActorLocation() : ViewLocation, Now);
	if (Mode && Mode->GetMarketRevision() != LastMarketRevision)
	{
		// Polled fallback for the market pulse when the bus event was missed (e.g. HUD spawned late).
		if (LastMarketRevision >= 0 && Now - MarketShiftAt > 1.0) { MarketShiftAt = Now; MarketShiftDealer = Mode->GetEventDealerIndex(); }
		LastMarketRevision = Mode->GetMarketRevision();
	}
	if (Mode) CreditsTween.Observe(Mode->GetCredits(), Now);
	if (Player->Survival)
		for (int32 Index = 0; Index < 4; ++Index) ResourceTweens[Index].Observe(Player->Survival->GetItemCount(OutlandsHudDetail::ResourceKeys[Index]), Now);
	if (Mode) UpdateObjective(Player, Mode, Now);

	// Crosshair state is decided here (one trace per frame) so it is reportable headlessly.
	CachedPrompt = BuildPrompt(Player, Mode);
	CachedTarget = Player->Harvesting ? Player->Harvesting->GetTargetNode() : nullptr;
	const bool bBuild = Player->Construction && Player->Construction->GetIsBuildMode();
	const EOutlandsHeldTool Tool = Player->Harvesting ? Player->Harvesting->GetSelectedTool() : EOutlandsHeldTool::Rifle;
	if (bBuild) LastCrosshairState = 3;
	else if (CachedTarget.IsValid() && Tool != EOutlandsHeldTool::Rifle) LastCrosshairState = 2;
	else if (!CachedPrompt.IsEmpty()) LastCrosshairState = 1;
	else if (Tool == EOutlandsHeldTool::Rifle) LastCrosshairState = 4;
	else LastCrosshairState = 0;
}

void AOutlandsHUD::DrawHUD()
{
	Super::DrawHUD();
	++DrawCount;
	UpdateState();
	AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(PlayerOwner);
	const AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
	UWorld* World = GetWorld();
	if (!Player || !World || !Canvas || !GEngine) return;
	const auto* PublicState = World->GetGameState<ARylraGameState>();
	const double Now = World->GetTimeSeconds();
	const bool bIntro = IsIntroActive();
	const bool bSummary = IsSummaryActive();
	const bool bTrade = Player->IsMarketOpen() || Player->IsInventoryOpen();
	FVector ViewLocation;
	FRotator ViewRotation;
	Player->GetPlayerViewPoint(ViewLocation, ViewRotation);

	FOutlandsCanvasKit Kit;
	Kit.Canvas = Canvas;
	Kit.S = FMath::Clamp(FMath::Min(Canvas->SizeY / 900.0f, Canvas->SizeX / 1440.0f), 0.6f, 1.8f)
		* FMath::Clamp(OutlandsHudDetail::CVarScale.GetValueOnGameThread(), 0.75f, 1.5f);
	Kit.W = Canvas->SizeX / Kit.S;
	Kit.H = Canvas->SizeY / Kit.S;
	Kit.Alpha = HudAlpha;
	Kit.FallbackFont = GEngine->GetMediumFont();

	if (Player->IsFieldOpen()) { Kit.Alpha = 1.f; Player->Field->DrawBook(Kit); return; }
	if (!bTrade && HudAlpha > 0.01f)
	{
		const bool bBuild = Player->Construction && Player->Construction->GetIsBuildMode();
		const bool bContextPanel = Player->IsWorkbenchOpen() || Player->IsStorageOpen();
		const FString& Prompt = CachedPrompt;
		const float Progress = Mode ? Mode->GetExtractionProgress() : PublicState ? PublicState->GetExtractionProgress() : -1.f;
		const bool bHolding = Progress >= 0.0f;
		const float HoldSeconds = Mode ? Mode->GetExtractionHoldSeconds() : 4.f;

		// Body feedback: damage edge, heal glow (feedback component values when present).
		const UOutlandsFeedbackComponent* Feedback = Player->Feedback.Get();
		const float Damage = OutlandsHudDetail::FeedbackDamageFlash(Feedback).Get(DamageStrength * FMath::Clamp(1.0f - static_cast<float>(Now - DamageAt) / 0.6f, 0.0f, 1.0f));
		const float Heal = OutlandsHudDetail::FeedbackHealPulse(Feedback).Get(FMath::Clamp(1.0f - static_cast<float>(Now - HealAt) / 0.4f, 0.0f, 1.0f));
		if (Damage > 0.0f) OutlandsHudCards::DrawEdgeVignette(Kit, OutlandsStyle::Warning, Damage * 0.5f);
		if (Heal > 0.0f) OutlandsHudCards::DrawEdgeVignette(Kit, OutlandsStyle::Ready, Heal * 0.25f);

		// Letterbox: the extraction hold (or a feedback-driven amount when WS2 exposes one).
		float Letterbox = OutlandsHudDetail::FeedbackLetterbox(Feedback).Get(0.0f);
		if (bHolding) Letterbox = FMath::Max(Letterbox, OutlandsStyle::EaseOutCubic(Progress * HoldSeconds / 0.4f));
		OutlandsHudCards::DrawLetterbox(Kit, Letterbox);

		if (!bContextPanel && !bBuild && OutlandsHudDetail::CVarWorldMarkers.GetValueOnGameThread() != 0)
		{
			FOutlandsHudMarkerSet::FWorldDrawParams Params;
			Params.Now = Now;
			Params.ViewYaw = ViewRotation.Yaw;
			Params.EventDealerIndex = MarketShiftDealer;
			Params.MarketShiftAt = MarketShiftAt;
			Markers.DrawWorldMarkers(Kit, Params);
		}
		DrawWorldPopups(Kit, Player, Now);
		Player->Field->DrawStatus(Kit);
		DrawCompass(Kit, Player, Now);
		DrawNotices(Kit, Player, Now);

		DrawCrosshair(Kit, Player, Mode, Prompt, Now);
		if (bHolding) OutlandsHudCards::DrawExtractionHold(Kit, Progress, HoldSeconds, Progress * HoldSeconds);
		DrawContextPanel(Kit, Player);
		DrawPrompt(Kit, Player, Mode, Prompt);
		if (bHolding && Mode) DrawExtractStrip(Kit, Mode, Player, Now);

		const float WhiteFlash = OutlandsHudDetail::FeedbackWhiteFlash(Feedback).Get(0.0f);
		if (WhiteFlash > 0.0f) Kit.Rect(OutlandsStyle::WithAlpha(FLinearColor::White, WhiteFlash), 0, 0, Kit.W, Kit.H);
	}

	if (!Mode) return;
	FOutlandsCanvasKit CardKit = Kit;
	CardKit.Alpha = 1.0f;
	if (bIntro)
	{
		OutlandsHudCards::FIntroInfo Info;
		Info.RunNumber = Mode->GetRunNumber();
		Info.DayNumber = Mode->GetDayNumber();
		Info.RunDurationSeconds = Mode->GetRunDurationSeconds();
		Info.GoalCredits = Mode->GetGoalCredits();
		OutlandsHudCards::DrawIntroCard(CardKit, KeyArt, static_cast<float>(Now - IntroStartedAt), OutlandsHudCards::IntroSeconds, Info);
	}
	else if (bSummary)
	{
		OutlandsHudCards::DrawRunSummary(CardKit, KeyArt, SummaryRecord, static_cast<float>(Now - SummaryShownAt), OutlandsHudCards::SummarySeconds, Mode->GetDayNumber());
	}
}

void AOutlandsHUD::DrawWorldPopups(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, double Now)
{
	OutlandsHudDetail::DrawFeedbackPopups(Kit, Player->Feedback.Get(), Now);
}

void AOutlandsHUD::DrawEconomy(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode, double Now)
{
	const float X = 24.0f, Y = 24.0f, PW = 306.0f;
	const float Heat = Mode->GetHeat();
	const bool bThreat = Heat > 0.001f;
	const float PH = bThreat ? 158.0f : 140.0f;
	Kit.Panel(X, Y, PW, PH, OutlandsStyle::Lantern);
	Kit.Text(TEXT("OUTLANDS"), EOutlandsTextRole::Display, 13.0f, OutlandsStyle::Lantern, X + 17, Y + 11);

	// DAY n  HH:MM from the run clock.
	const float Hours = FMath::Fmod(FMath::Max(0.0f, Mode->GetTimeOfDayHours()), 24.0f);
	const int32 HH = FMath::FloorToInt(Hours);
	const int32 MM = FMath::Clamp(FMath::FloorToInt((Hours - HH) * 60.0f), 0, 59);
	const float Night = Mode->GetNightAlpha();
	Kit.Text(FString::Printf(TEXT("DAY %d   %02d:%02d"), Mode->GetDayNumber(), HH, MM), EOutlandsTextRole::Header, 11.5f,
		OutlandsStyle::Mix(OutlandsStyle::Paper, OutlandsStyle::Tide, Night), X + PW - 14, Y + 12, EOutlandsTextAlign::Right);

	// Credits: feedback-tweened when WS2 exposes it, otherwise the local tween; flash + pop on change.
	const UOutlandsFeedbackComponent* Feedback = Player->Feedback.Get();
	const float Displayed = OutlandsHudDetail::FeedbackDisplayedCredits(Feedback).Get(CreditsTween.Displayed(Now));
	// The feedback flash is signed (negative on a spend); local fallback uses the tween delta for the sign.
	const float SignedFlash = OutlandsHudDetail::FeedbackCreditsFlash(Feedback).Get(
		FMath::Max(CreditsTween.Flash(Now), FMath::Clamp(1.0f - static_cast<float>(Now - CreditsFlashAt) / 0.6f, 0.0f, 1.0f)) * (CreditsTween.Delta < 0 ? -1.0f : 1.0f));
	const float Flash = FMath::Abs(SignedFlash);
	const FLinearColor FlashColor = SignedFlash < 0.0f ? OutlandsStyle::Warning : OutlandsStyle::Lantern;
	const float Pop = 1.0f + 0.15f * OutlandsStyle::EaseOutCubic(Flash);
	Kit.Text(OutlandsStyle::FormatCredits(FMath::RoundToInt(Displayed)), EOutlandsTextRole::Header, 27.0f * Pop,
		OutlandsStyle::Mix(OutlandsStyle::Paper, FlashColor, Flash), X + 17, Y + 32 - (Pop - 1.0f) * 10.0f);
	const int32 Cargo = Mode->GetCargoCount();
	const int32 MaxCargo = Mode->GetMaxCargoUnits();
	Kit.Text(TEXT("CARGO"), EOutlandsTextRole::Caption, 9.0f, OutlandsStyle::Muted, X + PW - 14, Y + 34, EOutlandsTextAlign::Right);
	Kit.Text(FString::Printf(TEXT("%d / %d"), Cargo, MaxCargo), EOutlandsTextRole::Numeral, 15.0f,
		Cargo >= MaxCargo ? OutlandsStyle::Lantern : OutlandsStyle::Paper, X + PW - 14, Y + 46, EOutlandsTextAlign::Right);

	// Run and timer with the urgency ramp.
	const float Remaining = Mode->GetRemainingRunSeconds();
	const FLinearColor TimerColor = Remaining > 300.0f ? OutlandsStyle::Muted : Remaining > 120.0f ? OutlandsStyle::Lantern : OutlandsStyle::Warning;
	const float Pulse = Remaining < 60.0f ? 1.0f + 0.12f * FMath::Abs(FMath::Sin(static_cast<float>(Now) * PI)) : 1.0f;
	Kit.Text(FString::Printf(TEXT("RUN %02d"), Mode->GetRunNumber()), EOutlandsTextRole::Caption, 9.5f, OutlandsStyle::Muted, X + 17, Y + 76);
	Kit.Text(TEXT("LEFT ON THE COAST"), EOutlandsTextRole::Caption, 8.5f, OutlandsStyle::WithAlpha(OutlandsStyle::Muted, 0.7f), X + 17, Y + 90);
	const FVector2D TimerSize = Kit.Text(OutlandsStyle::FormatClock(Remaining), EOutlandsTextRole::Header, 22.0f * Pulse, TimerColor,
		X + PW - 14, Y + 72 - (Pulse - 1.0f) * 8.0f, EOutlandsTextAlign::Right);
	if (Remaining < 60.0f) Kit.Rect(OutlandsStyle::Warning, X + PW - 14 - TimerSize.X, Y + 100, TimerSize.X, 3);

	// Contract progress.
	const float Fraction = FMath::Clamp(static_cast<float>(Mode->GetCredits()) / FMath::Max(1, Mode->GetGoalCredits()), 0.0f, 1.0f);
	Kit.Bar(X + 17, Y + 112, PW - 34, 3, Fraction, OutlandsStyle::Lantern);
	Kit.Text(FString::Printf(TEXT("CONTRACT   %s"), *OutlandsStyle::FormatCredits(Mode->GetGoalCredits())), EOutlandsTextRole::Caption, 9.0f, OutlandsStyle::Muted, X + 17, Y + 120);
	const FString FractionText = Fraction >= 1.0f ? FString(TEXT("COMPLETE")) : FString::Printf(TEXT("%d%%"), FMath::FloorToInt(Fraction * 100.0f));
	Kit.Text(FractionText, EOutlandsTextRole::Numeral, 9.0f,
		Fraction >= 1.0f ? OutlandsStyle::Lantern : OutlandsStyle::Muted, X + PW - 14, Y + 120, EOutlandsTextAlign::Right);

	if (bThreat)
	{
		const FLinearColor ThreatColor = Heat < 0.5f ? OutlandsStyle::Mix(OutlandsStyle::Ready, OutlandsStyle::Lantern, Heat * 2.0f)
			: OutlandsStyle::Mix(OutlandsStyle::Lantern, OutlandsStyle::Warning, (Heat - 0.5f) * 2.0f);
		const float ThreatPulse = Heat > 0.75f ? 0.7f + 0.3f * FMath::Abs(FMath::Sin(static_cast<float>(Now) * 4.0f)) : 1.0f;
		Kit.Bar(X + 17, Y + 136, PW - 34, 3, Heat, OutlandsStyle::WithAlpha(ThreatColor, ThreatPulse));
		Kit.Text(TEXT("THREAT"), EOutlandsTextRole::Caption, 9.0f, OutlandsStyle::WithAlpha(ThreatColor, ThreatPulse), X + 17, Y + 142);
		Kit.Text(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Heat * 100.0f)), EOutlandsTextRole::Numeral, 9.0f, OutlandsStyle::WithAlpha(ThreatColor, ThreatPulse), X + PW - 14, Y + 142, EOutlandsTextAlign::Right);
	}

	// Objective line.
	float NextY = Y + PH + 8.0f;
	if (!ObjectiveText.IsEmpty())
	{
		Kit.Panel(X, NextY, PW, 30);
		Kit.Triangle(OutlandsStyle::Lantern, FVector2D(X + 14, NextY + 9), FVector2D(X + 14, NextY + 21), FVector2D(X + 22, NextY + 15));
		const float Size = Kit.Measure(ObjectiveText, EOutlandsTextRole::Caption, 10.5f).X > PW - 46.0f ? 9.0f : 10.5f;
		Kit.Text(ObjectiveText, EOutlandsTextRole::Caption, Size, OutlandsStyle::Paper, X + 30, NextY + (Size > 10.0f ? 9.0f : 10.0f));
		NextY += 38.0f;
	}

	if (Player->DrugEffects && Player->DrugEffects->GetActiveGoodIndex() != INDEX_NONE)
	{
		const bool bRecovery = Player->DrugEffects->GetEffectRemainingSeconds() <= 0;
		const FLinearColor Accent = bRecovery ? OutlandsStyle::Warning : OutlandsStyle::Ready;
		Kit.Panel(X, NextY, PW, 84, Accent, bRecovery ? TEXT("RECOVERY") : TEXT("DRUG EFFECT ACTIVE"));
		Kit.Wrapped(Player->DrugEffects->GetStatusText(), EOutlandsTextRole::Body, 12.0f, OutlandsStyle::Paper, X + 17, NextY + 28, PW - 34, 18.0f);
	}
}

void AOutlandsHUD::DrawCompass(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, double Now)
{
	constexpr float Range = OutlandsStyle::CompassHalfAngle;
	constexpr float Scale = OutlandsStyle::CompassUnitsPerDegree;
	const float CX = Kit.W * 0.5f;
	const float Heading = FRotator::ClampAxis(Player->GetControlRotation().Yaw);
	const int32 Middle = FMath::RoundToInt(Heading / 5.f) * 5;
	for (int32 Angle = Middle - 50; Angle <= Middle + 50; Angle += 5)
	{
		// Keep the tape continuous when the camera crosses north.
		const int32 Bearing = (Angle + 360) % 360;
		const float Delta = Angle - Heading;
		const float X = CX + Delta * Scale;
		const bool bDirection = Bearing % 45 == 0;
		const bool bLabel = bDirection || Bearing % 10 == 0;
		const float Alpha = (1.f - FMath::SmoothStep(33.f, Range, FMath::Abs(Delta))) * (bDirection ? .97f : bLabel ? .81f : .52f);
		const auto Tint = OutlandsStyle::WithAlpha(OutlandsStyle::Paper, Alpha);
		Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, Alpha*.76f), X, 7, 1.6f, bLabel ? 9 : 5);
		Kit.Rect(Tint, X-.7f, 6, 1.3f, bLabel ? 9 : 5);
		if (bLabel)
			Kit.Text(bDirection ? FString(OutlandsStyle::CompassName(Bearing)) : FString::FromInt(Bearing),
				EOutlandsTextRole::Field, bDirection ? 15.f : 12.f, Tint, X, 15.f, EOutlandsTextAlign::Center);
	}
	Kit.Triangle(OutlandsStyle::InkSolid, FVector2D(CX-6,5), FVector2D(CX+6,5), FVector2D(CX,14));
	Kit.Triangle(OutlandsStyle::Paper, FVector2D(CX-4,6), FVector2D(CX+4,6), FVector2D(CX,12));
	if (const auto* State=GetWorld()->GetGameState<ARylraGameState>(); State && Player->GetPawn())
	{
		for (const auto& Peer : State->GetCrew())
		{
			if (!Peer.Member || Peer.Member==Player->PlayerState) continue;
			const FVector Direction=Peer.Location-Player->GetPawn()->GetActorLocation();
			const float Delta=FRotator::NormalizeAxis(Direction.Rotation().Yaw-Heading);
			if (FMath::Abs(Delta)>Range || Direction.Size2D()<250.) continue;
			const FVector2D Point(CX+Delta*Scale,39);
			Kit.Polygon(OutlandsStyle::InkSolid,Point,5,4);
			Kit.Polygon(FLinearColor(.41f,.89f,.53f),Point,3.5f,4);
		}
	}
	if (Player->IsControlsHelpVisible()) Markers.DrawCompassTicks(Kit, Heading, CX, 48, 55, Range, Scale);
}

void AOutlandsHUD::DrawNotices(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, double Now)
{
	const TArray<FOutlandsNotice> Notices = Player->GetNotices();
	const float CX = Kit.W * 0.5f;
	float Y = 92.0f;
	for (const FOutlandsNotice& Notice : Notices)
	{
		const float T = static_cast<float>(Now - Notice.ShownAt);
		const float In = OutlandsStyle::EaseOutCubic(T / 0.18f);
		const float Out = OutlandsStyle::EaseInCubic(FMath::Clamp((Notice.Duration - T) / 0.35f, 0.0f, 1.0f));
		const float Alpha = In * Out;
		if (Alpha <= 0.01f) continue;
		FOutlandsCanvasKit CardKit = Kit;
		CardKit.Alpha *= Alpha;
		const FLinearColor Accent = OutlandsStyle::NoticeAccent(Notice.Kind);
		const bool bGain = Notice.Kind == EOutlandsNoticeKind::Gain && !Notice.Resource.IsNone();
		const FString Body = Notice.Text;
		const float BodyWidth = CardKit.Measure(Body, EOutlandsTextRole::Body, 13.0f).X;
		const bool bWrap = BodyWidth > 470.0f;
		const float Width = bGain ? 220.0f : FMath::Clamp(BodyWidth + 50.0f, 260.0f, 520.0f);
		const float Height = bWrap ? 56.0f : 38.0f;
		const float Slide = (1.0f - In) * -14.0f;
		const float Left = CX - Width * 0.5f;
		CardKit.Panel(Left, Y + Slide, Width, Height, Accent);
		if (bGain)
		{
			const FVector2D AmountSize = CardKit.Text(FString::Printf(TEXT("%+d"), Notice.Amount), EOutlandsTextRole::Header, 15.0f, Accent, Left + 18, Y + Slide + 10);
			CardKit.Text(Notice.Resource.ToString().ToUpper(), EOutlandsTextRole::Caption, 11.0f, OutlandsStyle::Paper, Left + 18 + AmountSize.X + 9, Y + Slide + 13);
		}
		else if (bWrap) CardKit.Wrapped(Body, EOutlandsTextRole::Body, 13.0f, OutlandsStyle::Paper, Left + 18, Y + Slide + 9, Width - 34, 19.0f);
		else CardKit.Text(Body, EOutlandsTextRole::Body, 13.0f, OutlandsStyle::Paper, Left + 18, Y + Slide + 10);
		Y += Height + 8.0f;
	}
}

void AOutlandsHUD::DrawResources(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, double Now)
{
	const float H = Kit.H;
	const UOutlandsFeedbackComponent* Feedback = Player->Feedback.Get();
	Kit.Panel(24, H - 108, 384, 62);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const float X = 41 + Index * 94;
		const float Displayed = OutlandsHudDetail::FeedbackDisplayedResource(Feedback, OutlandsHudDetail::ResourceKeys[Index]).Get(ResourceTweens[Index].Displayed(Now));
		const float SignedFlash = OutlandsHudDetail::FeedbackResourceFlash(Feedback, OutlandsHudDetail::ResourceKeys[Index]).Get(
			ResourceTweens[Index].Flash(Now) * (ResourceTweens[Index].Delta < 0 ? -1.0f : 1.0f));
		const float Flash = FMath::Abs(SignedFlash);
		const FLinearColor FlashColor = SignedFlash < 0.0f ? OutlandsStyle::Warning : OutlandsStyle::Ready;
		if (Flash > 0.0f) Kit.Rect(OutlandsStyle::WithAlpha(FlashColor, 0.18f * Flash), X - 8, H - 106, 86, 58);
		Kit.Text(OutlandsStyle::FormatNumber(FMath::RoundToInt(Displayed)), EOutlandsTextRole::Numeral, 22.0f,
			OutlandsStyle::Mix(OutlandsStyle::Paper, FlashColor, Flash), X, H - 101);
		Kit.Text(OutlandsHudDetail::ResourceLabels[Index], EOutlandsTextRole::Caption, 9.0f, OutlandsStyle::Muted, X, H - 70);
	}
	struct FHint { const TCHAR* Key; const TCHAR* Action; };
	static const FHint Hints[] = { { TEXT("E"), TEXT("USE") }, { TEXT("I"), TEXT("INVENTORY") }, { TEXT("F"), TEXT("BUILD") }, { TEXT("H"), TEXT("HELP") } };
	float X = 26.0f;
	for (const FHint& Hint : Hints)
	{
		X += Kit.KeyCap(Hint.Key, X, H - 38, 18.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Paper, 0.85f)) + 7.0f;
		X += Kit.Text(Hint.Action, EOutlandsTextRole::Caption, 9.5f, OutlandsStyle::Muted, X, H - 35).X + 18.0f;
	}
}

void AOutlandsHUD::DrawToolBar(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, double Now)
{
	const float H = Kit.H;
	const EOutlandsHeldTool Tool = Player->Harvesting->GetSelectedTool();
	const EOutlandsHeldTool Tools[] = { EOutlandsHeldTool::Axe, EOutlandsHeldTool::Pickaxe, EOutlandsHeldTool::Rifle };
	const TCHAR* ToolLabels[] = { TEXT("HATCHET"), TEXT("PICKAXE"), TEXT("RIFLE") };
	const float ToolX = Kit.W - 470.0f;
	Kit.Panel(ToolX, H - 108, 376, 84);
	const double ChangedAt = FMath::Max(LastToolChangedAt, OutlandsHudDetail::FeedbackLastToolChangedAt(Player->Feedback.Get()).Get(-100.0));
	const float Pulse = 1.0f + 0.08f * FMath::Clamp(1.0f - static_cast<float>(Now - ChangedAt) / 0.15f, 0.0f, 1.0f);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const bool bSelected = Tool == Tools[Index];
		const float CellX = ToolX + 8 + Index * 122;
		Kit.Rect(bSelected ? OutlandsStyle::CellSelected : OutlandsStyle::Cell, CellX, H - 100, 116, 28);
		if (bSelected) Kit.Rect(OutlandsStyle::Lantern, CellX, H - 100, 2, 28);
		const float Size = bSelected ? 11.0f * Pulse : 11.0f;
		Kit.Text(FString::FromInt(Index + 1), EOutlandsTextRole::Header, Size, bSelected ? OutlandsStyle::Lantern : OutlandsStyle::Muted, CellX + 10, H - 92 - (Size - 11.0f));
		Kit.Text(ToolLabels[Index], EOutlandsTextRole::Caption, Size, bSelected ? OutlandsStyle::Paper : OutlandsStyle::Muted, CellX + 28, H - 92 - (Size - 11.0f));
	}
	if (Tool == EOutlandsHeldTool::Rifle)
	{
		const int32 Capacity = FMath::Max(1, Player->ModularWeapon->GetMagazineCapacity());
		const int32 Loaded = FMath::Clamp(Player->ModularWeapon->GetLoadedAmmo(), 0, Capacity);
		const int32 Pips = FMath::Min(Capacity, 50);
		const float Stride = FMath::Min(7.0f, 350.0f / Pips);
		for (int32 Index = 0; Index < Pips; ++Index)
		{
			const bool bFilled = Index < FMath::RoundToInt(static_cast<float>(Loaded) / Capacity * Pips);
			Kit.Rect(bFilled ? OutlandsStyle::Paper : OutlandsStyle::WithAlpha(OutlandsStyle::Line, 2.0f), ToolX + 17 + Index * Stride, H - 60, Stride - 2.0f, 9);
		}
		Kit.Text(FString::Printf(TEXT("%d / %d"), Player->ModularWeapon->GetLoadedAmmo(), Player->ModularWeapon->GetSpareAmmo()), EOutlandsTextRole::Numeral, 12.0f,
			Loaded == 0 ? OutlandsStyle::Warning : OutlandsStyle::Paper, ToolX + 17, H - 46);
		Kit.KeyCap(TEXT("R"), ToolX + 290, H - 48, 16.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Paper, 0.85f));
		Kit.Text(TEXT("RELOAD"), EOutlandsTextRole::Caption, 9.0f, OutlandsStyle::Muted, ToolX + 312, H - 45);
	}
	else
	{
		Kit.Text(TEXT("HOLD"), EOutlandsTextRole::Caption, 9.0f, OutlandsStyle::Muted, ToolX + 17, H - 56);
		Kit.KeyCap(TEXT("LMB"), ToolX + 52, H - 59, 16.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Paper, 0.85f));
		Kit.Text(Tool == EOutlandsHeldTool::Axe ? TEXT("Chop timber") : TEXT("Mine stone and ore"), EOutlandsTextRole::Body, 12.0f, OutlandsStyle::Paper, ToolX + 92, H - 58);
		if (Player->Harvesting->IsSwinging())
			Kit.Bar(ToolX + 8, H - 31, 360, 2, Player->Harvesting->GetSwingProgress(), OutlandsStyle::Lantern, FLinearColor::Transparent);
	}
}

void AOutlandsHUD::DrawCrosshair(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode, const FString& Prompt, double Now)
{
	const FVector2D C(Kit.W * 0.5f, Kit.H * 0.5f);
	const AOutlandsResourceSite* Target = CachedTarget.Get();
	if (LastCrosshairState == 3)
	{
		Kit.Rect(OutlandsStyle::Paper, C.X - 7, C.Y, 15, 1);
		Kit.Rect(OutlandsStyle::Paper, C.X, C.Y - 7, 1, 15);
	}
	else if (LastCrosshairState == 2 && Target)
	{
		const float SinceImpact = static_cast<float>(Now - LastImpactAt);
		const float Pulse = 1.0f + 0.6f * OutlandsStyle::EaseOutCubic(1.0f - FMath::Clamp(SinceImpact / 0.15f, 0.0f, 1.0f));
		const bool bWrongTool = Now - LastWrongToolAt < 0.6;
		const FLinearColor Tick = bWrongTool ? OutlandsStyle::Warning : OutlandsStyle::Lantern;
		const float Gap = 6.0f * Pulse, Len = 6.0f;
		Kit.Rect(Tick, C.X - Gap - Len, C.Y - 0.5f, Len, 1.5f);
		Kit.Rect(Tick, C.X + Gap, C.Y - 0.5f, Len, 1.5f);
		Kit.Rect(Tick, C.X - 0.5f, C.Y - Gap - Len, 1.5f, Len);
		Kit.Rect(Tick, C.X - 0.5f, C.Y + Gap, 1.5f, Len);
		const int32 Hits = FMath::Clamp(Target->GetHitsRemaining(), 0, 12);
		const float Total = Hits * 10.0f - 4.0f;
		const float X0 = C.X - Total * 0.5f;
		for (int32 Index = 0; Index < Hits; ++Index) Kit.Rect(OutlandsStyle::Lantern, X0 + Index * 10.0f, C.Y + 22, 6, 6);
		if (SinceImpact < 0.3f) Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::Warning, 1.0f - SinceImpact / 0.3f), X0 + Hits * 10.0f, C.Y + 22, 6, 6);
		const FString Required = Target->GetRequiredTool() == TEXT("Axe") ? TEXT("HATCHET") : TEXT("PICKAXE");
		Kit.Text(FString::Printf(TEXT("%s   %s"), *Target->ResourceType.ToString().ToUpper(), *Required), EOutlandsTextRole::Caption, 10.5f,
			OutlandsStyle::Paper, C.X, C.Y + 34, EOutlandsTextAlign::Center);
		if (bWrongTool)
			Kit.Text(FString::Printf(TEXT("USE %s"), LastWrongToolRequired == TEXT("Axe") ? TEXT("HATCHET") : TEXT("PICKAXE")), EOutlandsTextRole::Header, 11.0f,
				OutlandsStyle::Warning, C.X, C.Y + 50, EOutlandsTextAlign::Center);
	}
	else if (LastCrosshairState == 1)
	{
		const float R = 12.0f, L = 6.0f, T = 1.5f;
		const FLinearColor B = OutlandsStyle::Lantern;
		Kit.Rect(B, C.X - R, C.Y - R, L, T); Kit.Rect(B, C.X - R, C.Y - R, T, L);
		Kit.Rect(B, C.X + R - L, C.Y - R, L, T); Kit.Rect(B, C.X + R - T, C.Y - R, T, L);
		Kit.Rect(B, C.X - R, C.Y + R - T, L, T); Kit.Rect(B, C.X - R, C.Y + R - L, T, L);
		Kit.Rect(B, C.X + R - L, C.Y + R - T, L, T); Kit.Rect(B, C.X + R - T, C.Y + R - L, T, L);
		Kit.Rect(OutlandsStyle::Paper, C.X - 1, C.Y - 1, 2, 2);
	}
	else if (LastCrosshairState == 4)
	{
		// Salt uses the full cone angle for spread and halves it when tracing a shot.
		const auto* Rifle = Player->ModularWeapon->GetEquippedRifle();
		const float Spread = Rifle ? Rifle->GetCalculatedSpreadAngle() * Rifle->GetCalculatedSpreadAngleMultiplier() : 0;
		const float Fov = Player->PlayerCameraManager ? Player->PlayerCameraManager->GetFOVAngle() : 90.f;
		const float Radius = Kit.W * .5f * FMath::Tan(FMath::DegreesToRadians(Spread * .5f))
			/ FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Fov, 5.f, 170.f) * .5f));
		const float Gap = FMath::Clamp(Radius, 7.f, 70.f);
		const auto Shadow = OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, .49f);
		const auto Light = OutlandsStyle::WithAlpha(OutlandsStyle::Paper, .9f);
		for (const FVector2D Axis : {FVector2D(1,0), FVector2D(-1,0), FVector2D(0,1), FVector2D(0,-1)})
		{
			Kit.Line(Shadow,C+Axis*(Gap-1),C+Axis*(Gap+7),3.f);
			Kit.Line(Light,C+Axis*Gap,C+Axis*(Gap+6),1.4f);
		}
		Kit.Polygon(Shadow,C,2.2f,12);
		Kit.Polygon(Light,C,1.3f,12);
	}
	else
	{
		Kit.Polygon(OutlandsStyle::WithAlpha(OutlandsStyle::Paper, 0.3f), C, 4.0f, 12);
		Kit.Rect(OutlandsStyle::Paper, C.X - 1, C.Y - 1, 2, 2);
	}
}

void AOutlandsHUD::DrawContextPanel(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player)
{
	const float X = Kit.W - 376.0f;
	const float ContentWidth = 316.0f;
	const FName* ResourceKeys = OutlandsHudDetail::ResourceKeys;
	const TCHAR* const* ResourceLabels = OutlandsHudDetail::ResourceLabels;
	if (Player->Construction && Player->Construction->GetIsBuildMode())
	{
		using Font=EOutlandsTextRole;
		using Align=EOutlandsTextAlign;
		const auto Paper=OutlandsStyle::Paper;
		const auto Muted=OutlandsStyle::Muted;
		const auto Highlight=FLinearColor(.44f,.74f,.95f);
		const auto* Builder=Player->Construction.Get();
		const auto Selected=Builder->GetSelectedPiece();
		const int32 Index=static_cast<int32>(Selected);
		const float Left=X+15;
		const float Right=X+337;
		const auto Name=UOutlandsConstructionComponent::GetPieceDisplayName(Selected);
		Kit.Rect(OutlandsStyle::Ink,X,26,352,486);
		Kit.Text(TEXT("CONSTRUCTION"),Font::Field,19,Paper,Left,36);
		Kit.Text(TEXT("F   CLOSE"),Font::Field,12,Muted,Right,44,Align::Right);
		const FName Art[]={"Foundation","Wall","Doorway","Door","Floor","Stairs","Crate","Bench"};
		for (int32 I=0; I<UE_ARRAY_COUNT(Art); ++I)
		{
			const float SX=Left+(I%4)*81.5f, SY=78+(I/4)*81.5f;
			const bool Active=Index==I;
			Kit.Rect(Active ? OutlandsStyle::CellSelected : OutlandsStyle::Cell,SX,SY,77,77);
			Player->Field->DrawItem(Kit,Art[I],SX+10,SY+10,58);
			Kit.Text(FString::FromInt(I+1),Font::Field,11,Active ? Paper : Muted,SX+5,SY+1);
			if (Active) Kit.Rect(Highlight,SX,SY+74,77,3);
		}
		Kit.Text(Name.ToUpper(),Font::Field,18,Paper,Left,248);
		if (const int32 Max=Builder->GetBaseStrength(); Max>0)
		{
			const int32 Strength=Builder->GetPreviewStrength();
			Kit.Text(FString::Printf(TEXT("SUPPORT    %d / %d"),Strength,Max),Font::Field,11,Paper,Right,248,Align::Right);
			Kit.Bar(Right-103,269,103,4,float(Strength)/Max,Builder->GetSupportColor());
		}
		static const TCHAR* Hints[] = {
			TEXT("Level ground   /   3 m grid"), TEXT("Snap to a deck edge."),
			TEXT("Frame an entrance on a deck."), TEXT("Fit inside a doorway."),
			TEXT("Rest the floor on a wall."), TEXT("Start on a foundation or floor."),
			TEXT("Store supplies and trade cargo."), TEXT("Research and fit rifle parts.") };
		Kit.Text(Hints[Index],Font::Field,13,Muted,Left,280);
		Kit.Rect(OutlandsStyle::Line,Left,311,322,1);
		const auto Cost=UOutlandsConstructionComponent::GetPieceCost(Selected);
		int32 Row=0;
		for (int32 I=0; I<4; ++I)
		{
			const int32 Required=Cost.FindRef(ResourceKeys[I]);
			if (!Required) continue;
			const int32 Held=Player->Survival->GetItemCount(ResourceKeys[I]);
			const float At=Left+Row++*108;
			Player->Field->DrawItem(Kit,ResourceKeys[I],At,326,32);
			Kit.Text(ResourceLabels[I],Font::Field,10,Muted,At+36,320);
			Kit.Text(FString::Printf(TEXT("%d / %d"),Held,Required),Font::Field,13,
				Held>=Required ? OutlandsStyle::Ready : OutlandsStyle::Warning,At+36,338);
		}
		const double Now=GetWorld()->GetTimeSeconds();
		const float Rejected=FMath::Clamp(1.f-float(Now-Builder->GetLastRejectedAt())/.4f,0.f,1.f);
		const float Placed=FMath::Clamp(1.f-float(Now-Builder->GetLastPlacedAt())/.4f,0.f,1.f);
		const auto Ink=Builder->IsPreviewPlaceable() ? OutlandsStyle::Ready : OutlandsStyle::Warning;
		Kit.Rect(OutlandsStyle::Mix(OutlandsStyle::Cell,Ink,.24f*FMath::Max(Rejected,Placed)),Left,370,322,49);
		Kit.Rect(Ink,Left,370,3,49);
		Kit.Wrapped(Builder->GetStatusText(),Font::Field,12,Ink,Left+11,377,302,17);
		Kit.Text(TEXT("LMB   Place        R   Rotate        Wheel   Select"),Font::Field,12,Paper,Left,431);
		Kit.Text(TEXT("X   Repair          T   Reinforce"),Font::Field,12,Paper,Left,454);
		Kit.Text(TEXT("Backspace   Dismantle"),Font::Field,12,Muted,Left,478);
		Kit.Text(TEXT("1–8   Select"),Font::Field,12,Muted,Right,478,Align::Right);
	}
	else if (Player->IsWorkbenchOpen())
	{
		Kit.Panel(X, 24, 352, 520, OutlandsStyle::Lantern, TEXT("1-5 OR [ / ] SELECT"));
		Kit.Text(TEXT("RIFLE WORKBENCH"), EOutlandsTextRole::Header, 15.0f, OutlandsStyle::Lantern, X + 18, 52);
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		const TOptional<TPair<double, int32>> PartChanged = OutlandsHudDetail::WeaponLastPartChanged(Player->ModularWeapon.Get());
		for (int32 Slot = 0; Slot < 5; ++Slot)
		{
			const float Y = 86 + Slot * 78;
			const bool bSelected = Player->GetSelectedPartIndex() == Slot;
			// Lantern flash on the row whose module was just fitted or removed (WS3 accessor).
			float RowFlash = 0.0f;
			if (PartChanged.IsSet() && PartChanged->Value == Slot)
				RowFlash = FMath::Clamp(1.0f - static_cast<float>(Now - PartChanged->Key) / 0.4f, 0.0f, 1.0f);
			const FLinearColor RowBase = bSelected ? OutlandsStyle::CellSelected : OutlandsStyle::WithAlpha(OutlandsStyle::Cell, 0.6f);
			Kit.Rect(OutlandsStyle::Mix(RowBase, OutlandsStyle::Lantern * 0.6f, RowFlash), X + 12, Y - 5, 328, 74);
			if (bSelected) Kit.Rect(OutlandsStyle::Lantern, X + 12, Y - 5, 2, 74);
			TArray<FString> Lines;
			Player->ModularWeapon->GetPartSummary(Slot).ParseIntoArray(Lines, TEXT(" | "), true);
			if (Lines.Num() == 3)
			{
				const FName Parts[]={TEXT("OpticModule"),TEXT("MuzzleModule"),TEXT("MagazineModule"),TEXT("StockModule"),TEXT("BarrelModule")};
				Player->Field->DrawItem(Kit,Parts[Slot],X+286,Y+1,39);
				Kit.Text(FString::FromInt(Slot + 1), EOutlandsTextRole::Header, 12.0f, bSelected ? OutlandsStyle::Lantern : OutlandsStyle::Muted, X + 23, Y + 1);
				Kit.Text(Lines[0], EOutlandsTextRole::Field, 16.0f, OutlandsStyle::Paper, X + 42, Y-2);
				Kit.Text(Lines[1], EOutlandsTextRole::Caption, 10.0f, Lines[1].StartsWith(TEXT("FITTED")) ? OutlandsStyle::Ready : OutlandsStyle::Muted, X + 23, Y + 24);
				const float DetailSize=FMath::Min(12.f,12.f*301.f/FMath::Max(1.f,float(Kit.Measure(Lines[2],EOutlandsTextRole::Field,12.f).X)));
				Kit.Text(Lines[2],EOutlandsTextRole::Field,DetailSize,OutlandsStyle::Paper,X+23,Y+45);
			}
		}
		float KeyX = X + 18;
		KeyX += Kit.KeyCap(TEXT("C"), KeyX, 486, 20.0f) + 8;
		Kit.Text(TEXT("INSTALL / REMOVE"), EOutlandsTextRole::Caption, 10.0f, OutlandsStyle::Paper, KeyX, 490);
		KeyX += 130;
		KeyX += Kit.KeyCap(TEXT("E"), KeyX, 486, 20.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Paper, 0.85f)) + 8;
		Kit.Text(TEXT("CLOSE"), EOutlandsTextRole::Caption, 10.0f, OutlandsStyle::Muted, KeyX, 490);
		Kit.Text(FString::Printf(TEXT("MAGAZINE   %d ROUNDS"), Player->ModularWeapon->GetMagazineCapacity()), EOutlandsTextRole::Caption, 9.0f, OutlandsStyle::Muted, X + 18, 516);
	}
	else if (Player->IsStorageOpen() && Player->GetContextBuilding())
	{
		const FGuid Id = Player->GetContextBuilding()->GetRecord().Id;
		const auto Items = Player->Field->StorageItems();
		const auto Stored = Player->Survival->GetStoredInventory(Id);
		const int32 Cursor = FMath::Clamp(Player->Field->StorageCursor(),0,FMath::Max(Items.Num()-1,0));
		const int32 First = FMath::Clamp(Cursor-5,0,FMath::Max(0,Items.Num()-10));
		Kit.Panel(X,24,352,485,OutlandsStyle::Lantern,TEXT("CAMP STORAGE"));
		Kit.Text(TEXT("SUPPLIES"),EOutlandsTextRole::Caption,12,OutlandsStyle::Paper,X+20,66);
		Kit.Text(TEXT("PACK      CRATE"),EOutlandsTextRole::Caption,11,OutlandsStyle::Paper,X+330,66,EOutlandsTextAlign::Right);
		for (int32 I=First; I<FMath::Min(First+10,Items.Num()); ++I)
		{
			const float Y=96+(I-First)*29;
			const FName Item=Items[I];
			if (I==Cursor) Kit.Rect(OutlandsStyle::CellSelected,X+12,Y-4,327,28);
			const auto Color = I==Cursor ? OutlandsStyle::Lantern : OutlandsStyle::Paper;
			Player->Field->DrawItem(Kit,Item,X+19,Y-4,23);
			Kit.Text(URylraFieldComponent::Describe(Item),EOutlandsTextRole::Field,13,Color,X+49,Y);
			Kit.Text(FString::FromInt(Player->Survival->GetItemCount(Item)),EOutlandsTextRole::Caption,12,Color,X+264,Y,EOutlandsTextAlign::Right);
			Kit.Text(FString::FromInt(Stored.FindRef(Item)),EOutlandsTextRole::Caption,12,Color,X+330,Y,EOutlandsTextAlign::Right);
		}
		Kit.Text(FString::Printf(TEXT("%d ITEM TYPES    /    %d CARGO IN CRATE"),Items.Num(),Player->Survival->GetStoredCargoCount(Id)),EOutlandsTextRole::Caption,10,OutlandsStyle::Muted,X+18,391);
		Kit.Text(TEXT("Up / down   Select     Left / right   Move one"),EOutlandsTextRole::Field,12,OutlandsStyle::Paper,X+18,424);
		Kit.Text(TEXT("B  Deposit all     V  Take all     E  Close"),EOutlandsTextRole::Caption,12,OutlandsStyle::Lantern,X+18,460);
	}
	else if (Player->IsControlsHelpVisible())
	{
		struct FRow { const TCHAR* Key; const TCHAR* Action; const TCHAR* Group; };
		const bool bSolo = Player->GetNetMode()==NM_Standalone;
		const bool bGuest = !Player->HasAuthority();
		const FRow Rows[] = {
			{ TEXT("WASD"), TEXT("Move"), TEXT("MOVE") }, { TEXT("MOUSE"), TEXT("Look"), nullptr }, { TEXT("SPACE"), TEXT("Jump, vault low obstacles"), nullptr },
			{ TEXT("1 2 3"), TEXT("Hatchet, pickaxe, rifle"), TEXT("TOOLS") }, { TEXT("LMB"), TEXT("Hold to swing or fire"), nullptr }, { TEXT("R"), TEXT("Reload rifle"), nullptr },
			{ TEXT("E"), TEXT("Salvage, loot, trade, use"), TEXT("FIELD") }, { TEXT("F"), TEXT("Build a camp"), nullptr },
			{ TEXT("I"), TEXT("Open pack"), nullptr }, { TEXT("TAB"), TEXT("Craft, camp and research"), nullptr }, { TEXT("M"), TEXT("Open chart"), nullptr }, { TEXT("4 5 6"), TEXT("Eat, drink, dress wound"), nullptr }, { TEXT("SHIFT"), TEXT("Sprint"), nullptr },
			{ TEXT("P"), TEXT("Shoulder / first person"), TEXT("VIEW") },
			{ bGuest ? TEXT("M") : TEXT("F5"), bGuest ? TEXT("Locate your crew") : TEXT("Save"), TEXT("SYSTEM") },
			{ bSolo ? TEXT("F9") : TEXT("ESC"), bSolo ? TEXT("Restore last save") : bGuest ? TEXT("Leave camp") : TEXT("Invite or close camp"), nullptr },
			{ TEXT("H"), TEXT("Close this guide"), nullptr } };
		const int32 Count = UE_ARRAY_COUNT(Rows);
		const float Height = 84 + Count * 28 + 40;
		Kit.Panel(X, 24, 352, Height, OutlandsStyle::Lantern, TEXT("SALT REACH   /   CONTROLS"));
		Kit.Text(TEXT("FIELD GUIDE"), EOutlandsTextRole::Header, 15.0f, OutlandsStyle::Lantern, X + 18, 52);
		float Y = 84;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Rows[Index].Group) Kit.Text(Rows[Index].Group, EOutlandsTextRole::Caption, 8.5f, OutlandsStyle::WithAlpha(OutlandsStyle::Lantern, 0.8f), X + 18 + ContentWidth, Y + 6, EOutlandsTextAlign::Right);
			const bool bLast = Index == Count - 1;
			const float CapW = Kit.KeyCap(Rows[Index].Key, X + 18, Y, 20.0f, bLast ? OutlandsStyle::WithAlpha(OutlandsStyle::Paper, 0.85f) : OutlandsStyle::Lantern);
			Kit.Text(Rows[Index].Action, EOutlandsTextRole::Body, 12.5f, bLast ? OutlandsStyle::Muted : OutlandsStyle::Paper, X + 18 + CapW + 10, Y + 2);
			Y += 28;
		}
		Kit.Text(bSolo ? TEXT("Esc   Play with friends or save and quit.") : TEXT("The host saves your camp and kit."), EOutlandsTextRole::Body, 11.5f, OutlandsStyle::Muted, X + 18, Y + 8);
	}
}

void AOutlandsHUD::DrawPrompt(const FOutlandsCanvasKit& Kit, const AOutlandsPlayerController* Player, const AOutlandsGameMode* Mode, const FString& Prompt)
{
	const bool bBuild = Player->Construction && Player->Construction->GetIsBuildMode();
	const bool bContextOpen = Player->IsWorkbenchOpen() || Player->IsStorageOpen() || Player->IsMarketOpen() || Player->IsInventoryOpen();
	const float CX = Kit.W * 0.5f, H = Kit.H;
	if (!Prompt.IsEmpty() && !bBuild && !bContextOpen)
	{
		const float Width=Kit.Measure(Prompt,EOutlandsTextRole::Field,14.f).X+60.f;
		const float Left=CX-.5f*Width;
		const float Top=H*.5f+46.f;
		Kit.Rect(FLinearColor(.009f,.009f,.008f,.66f),Left,Top,Width,36);
		Kit.KeyCap(TEXT("E"),Left+7,Top+7,22,Mode && Mode->IsExtractionHolding()?OutlandsStyle::Ready:OutlandsStyle::Paper);
		Kit.Text(Prompt,EOutlandsTextRole::Field,14,OutlandsStyle::Paper,Left+40,Top+7);
	}
	if (!bContextOpen && !bBuild && Player->Traversal && (Player->Traversal->IsVaulting() || Player->Traversal->CanVault()))
	{
		Kit.Panel(CX - 108, H - 219, 216, 36);
		if (Player->Traversal->IsVaulting())
		{
			Kit.Text(TEXT("VAULTING"), EOutlandsTextRole::Caption, 12.0f, OutlandsStyle::Lantern, CX, H - 209, EOutlandsTextAlign::Center);
			Kit.Bar(CX - 90, H - 190, 180, 2, Player->Traversal->GetVaultProgress(), OutlandsStyle::Lantern, FLinearColor::Transparent);
		}
		else
		{
			const float CapW = Kit.KeyCap(TEXT("SPACE"), CX - 60, H - 212, 22.0f);
			Kit.Text(TEXT("VAULT"), EOutlandsTextRole::Caption, 12.0f, OutlandsStyle::Lantern, CX - 60 + CapW + 12, H - 207);
		}
	}
}

void AOutlandsHUD::DrawExtractStrip(const FOutlandsCanvasKit& Kit, const AOutlandsGameMode* Mode, const AOutlandsPlayerController* Player, double Now)
{
	const float Remaining = Mode->GetRemainingRunSeconds();
	if (Remaining >= 30.0f || Mode->IsExtractionHolding() || IsSummaryActive()) return;
	// A 24 px strip above the panels (they start at y=24) so nothing overlaps; the text sits 7 px down so its cap height
	// clears the window edge (the rendered review showed the glyph tops clipped at y=5).
	const float Blink = 0.34f + 0.14f * FMath::Abs(FMath::Sin(static_cast<float>(Now) * 3.0f));
	Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::Warning, Blink), 0, 0, Kit.W, 24);
	Kit.Rect(OutlandsStyle::Warning, 0, 23, Kit.W, 1);
	const float CX = Kit.W * 0.5f;
	Kit.Text(TEXT("EXTRACT NOW"), EOutlandsTextRole::Display, 11.5f, OutlandsStyle::Paper, CX, 7, EOutlandsTextAlign::Center);
	Kit.Text(OutlandsStyle::FormatClock(Remaining), EOutlandsTextRole::Header, 11.0f, OutlandsStyle::Paper, CX - 110, 7.5f, EOutlandsTextAlign::Right);
	if (const FOutlandsHudMarker* Extraction = Markers.Nearest(EOutlandsMarkerKind::Extraction))
	{
		Kit.Text(FString::Printf(TEXT("%s  %s"), *OutlandsStyle::FormatDistance(Extraction->DistanceCm), OutlandsStyle::CompassName(Extraction->BearingYaw)),
			EOutlandsTextRole::Numeral, 11.0f, OutlandsStyle::Paper, CX + 110, 7.5f);
	}
}
