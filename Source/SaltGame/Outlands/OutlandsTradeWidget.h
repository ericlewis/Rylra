#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class ARylraGameState;
class AOutlandsPlayerController;
class AOutlandsTraderSite;
class USoundBase;

/**
 * A local presentation of the existing inventory and dealer transactions, drawn in the
 * Outlands identity: accent dealer tile, condensed numerals, price trends, the market
 * countdown bar, a transaction flash, Salt UI button sounds and a short backdrop fade.
 */
class SOutlandsTradeWidget final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOutlandsTradeWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AOutlandsPlayerController>, Player)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	ARylraGameState* GetMode() const;
	AOutlandsTraderSite* GetTrader() const;
	bool IsMarket() const;
	int32 GetSelectedIndex() const;
	int32 GetDealerIndex() const;
	bool CanBuy() const;
	bool CanSell() const;
	bool CanUse() const;
	int32 GetTransferQuantity(bool bBuy) const;
	FText GetTradeLabel(bool bBuy) const;
	FText GetTradeTooltip(bool bBuy) const;
	/** 0..1 for 0.4 s after a buy/sell. */
	float GetTradeFlash() const;
	float GetDisplayedCredits() const;
	float GetMarketCountdownFraction() const;
	FReply SetQuantity(int32 Quantity);
	FReply Close();
	TSharedRef<SWidget> MakeDealerTile();
	TSharedRef<SWidget> MakeGoodCard(int32 Index);
	TSharedRef<SWidget> MakeQuantityButton(int32 Quantity, const FString& Label);
	TSharedRef<SWidget> MakeDealerCard(int32 DealerIndex);
	TSharedRef<SWidget> MakeMarketCountdown();

	TWeakObjectPtr<AOutlandsPlayerController> Player;
	FButtonStyle QuietButtonStyle;
	FButtonStyle PrimaryButtonStyle;
	FButtonStyle CardButtonStyle;
	TStrongObjectPtr<USoundBase> HoverSound;
	TStrongObjectPtr<USoundBase> ClickSound;
	TStrongObjectPtr<USoundBase> BackSound;
	double LastTradeAt = -100.0;
	double CurrentTime = 0.0;
	int32 LastCredits = INDEX_NONE;
	float DisplayedCredits = 0.0f;
	float CreditsFrom = 0.0f;
	double CreditsChangedAt = -100.0;
	float Opacity = 0.0f;
};
