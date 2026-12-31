#include "Outlands/OutlandsTradeWidget.h"

#include <concepts>

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Character/SaltHealthComponent.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Outlands/OutlandsDrugComponent.h"
#include "Outlands/OutlandsFeedbackComponent.h"
#include "Rylra/RylraGameState.h"
#include "Engine/World.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsStyle.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Rendering/DrawElementTypes.h"
#include "Sound/SoundBase.h"
#include "Sound/SlateSound.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace OutlandsTradeUI
{
	// One palette with the Canvas HUD (OutlandsStyle); the card itself is opaque ink.
	const FLinearColor Paper = OutlandsStyle::Paper;
	const FLinearColor Muted = OutlandsStyle::Muted;
	const FLinearColor Gold = OutlandsStyle::Lantern;
	const FLinearColor Ink = OutlandsStyle::InkSolid;
	const FLinearColor Panel(0.050f, 0.066f, 0.062f);
	const FLinearColor Line(0.12f, 0.16f, 0.14f);
	const FLinearColor Accents[] = { FLinearColor(0.90f, 0.49f, 0.30f), FLinearColor(0.48f, 0.75f, 0.54f), FLinearColor(0.66f, 0.60f, 0.86f) };
	const TCHAR* Kinds[] = { TEXT("STIMULANT"), TEXT("RELAXANT"), TEXT("HALLUCINOGEN") };
	const TCHAR* Summaries[] = { TEXT("A short burst of speed"), TEXT("Restore health over time"), TEXT("Speed and altered vision") };
	const TCHAR* Locations[] = { TEXT("YARD / COVERED MARKET"), TEXT("TIDE / BEACH PATH"), TEXT("GROVE / FOREST CLEARING") };
	constexpr float TradeFlashSeconds = 0.4f;
	constexpr float CreditsTweenSeconds = 0.5f;
	constexpr float FadeInSeconds = 0.15f;

	// WS2 owns the feedback component; use its displayed credits when the accessor exists.
	template <typename T> constexpr bool HasDisplayedCredits = requires (const T* F) { { F->GetDisplayedCredits() } -> std::convertible_to<float>; };
	template <typename T> TOptional<float> FeedbackDisplayedCredits(const T* F)
	{
		if constexpr (HasDisplayedCredits<T>) { if (F) return static_cast<float>(F->GetDisplayedCredits()); }
		return TOptional<float>();
	}

	/** Small product silhouettes drawn at Slate resolution rather than enlarged raster icons. */
	class SProductIcon final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SProductIcon) : _ProductIndex(0) {}
			SLATE_ARGUMENT(int32, ProductIndex)
		SLATE_END_ARGS()
		void Construct(const FArguments& Args) { ProductIndex = FMath::Clamp(Args._ProductIndex, 0, 2); }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(46, 52); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
			FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool) const override
		{
			const FVector2D Scale = Geometry.GetLocalSize() / FVector2D(46, 52);
			const FLinearColor Color = Accents[ProductIndex] * Style.GetColorAndOpacityTint();
			auto Stroke = [&](TArray<FVector2D> Points, float Alpha = 1.0f, float Width = 1.6f)
			{
				for (FVector2D& Point : Points) Point *= Scale;
				FLinearColor Tint = Color;
				Tint.A *= Alpha;
				FSlateDrawElement::MakeLines(Elements, Layer + 1, Geometry.ToPaintGeometry(), Points,
					ESlateDrawEffect::None, Tint, true, Width);
			};
			auto Fill = [&](float X, float Y, float Width, float Height, float Alpha)
			{
				FLinearColor Tint = Color;
				Tint.A *= Alpha;
				FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(
					FVector2D(Width, Height) * Scale, FSlateLayoutTransform(FVector2D(X, Y) * Scale)),
					FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Tint);
			};
			if (ProductIndex == 0)
			{
				// Glass vial, crimped cap and a visible fill line.
				Fill(17, 8, 12, 5, 0.60f);
				Stroke({{17, 8}, {29, 8}, {29, 13}, {17, 13}, {17, 8}});
				Stroke({{19, 13}, {19, 17}, {14, 21}, {14, 40}, {17, 43}, {29, 43}, {32, 40}, {32, 21}, {27, 17}, {27, 13}});
				Fill(16, 29, 14, 10, 0.28f);
				Stroke({{16, 29}, {30, 29}}, 0.75f);
				Stroke({{18, 22}, {18, 26}}, 0.65f, 1.2f);
			}
			else if (ProductIndex == 1)
			{
				// Sealed packet with a single leaf and its central vein.
				Fill(12, 11, 22, 30, 0.08f);
				Stroke({{10, 8}, {36, 8}, {34, 44}, {12, 44}, {10, 8}}, 0.9f);
				Stroke({{12, 13}, {34, 13}}, 0.5f, 1.2f);
				Stroke({{14, 39}, {32, 39}}, 0.5f, 1.2f);
				Stroke({{18, 33}, {15, 28}, {18, 22}, {24, 19}, {31, 18}, {29, 25}, {25, 31}, {18, 33}});
				Stroke({{16, 35}, {28, 22}}, 0.9f, 1.3f);
				Stroke({{20, 30}, {20, 25}}, 0.65f, 1.0f);
				Stroke({{23, 27}, {27, 27}}, 0.65f, 1.0f);
			}
			else
			{
				// Two-tone capsule, rotated within its foil backing.
				Stroke({{12, 8}, {34, 8}, {37, 11}, {37, 41}, {34, 44}, {12, 44}, {9, 41}, {9, 11}, {12, 8}}, 0.35f, 1.0f);
				auto Rotate = [](double X, double Y) { return FVector2D(23 + (X + Y) * 0.7071, 26 + (Y - X) * 0.7071); };
				TArray<FVector2D> Capsule;
				for (int32 Step = 0; Step <= 12; ++Step)
				{
					const double Angle = -HALF_PI + Step * PI / 12;
					Capsule.Add(Rotate(7 + 6 * FMath::Cos(Angle), 6 * FMath::Sin(Angle)));
				}
				for (int32 Step = 0; Step <= 12; ++Step)
				{
					const double Angle = HALF_PI + Step * PI / 12;
					Capsule.Add(Rotate(-7 + 6 * FMath::Cos(Angle), 6 * FMath::Sin(Angle)));
				}
				const FVector2D FirstPoint = Capsule[0];
				Capsule.Add(FirstPoint);
				Stroke(Capsule);
				Stroke({Rotate(0, -6), Rotate(0, 6)}, 0.85f, 1.2f);
				for (int32 Stripe = 2; Stripe <= 8; Stripe += 3)
					Stroke({Rotate(Stripe, -3.5), Rotate(Stripe, 3.5)}, 0.45f, 1.7f);
				Stroke({Rotate(-8, -3), Rotate(-3, -3)}, 0.6f, 1.0f);
			}
			return Layer + 1;
		}
	private:
		int32 ProductIndex = 0;
	};

	FSlateFontInfo Font(int32 Size, bool bBold = false) { return OutlandsStyle::MakeFont(bBold ? EOutlandsTextRole::Caption : EOutlandsTextRole::Body, Size); }
	FSlateFontInfo Numeral(int32 Size, bool bBlack = false) { return OutlandsStyle::MakeFont(bBlack ? EOutlandsTextRole::Display : EOutlandsTextRole::Header, Size); }
	FText Text(const FString& Value) { return FText::FromString(Value); }
	TSharedRef<STextBlock> Label(const FString& Value, int32 Size, const FLinearColor& Color, bool bBold = false)
	{
		return SNew(STextBlock).Text(Text(Value)).Font(Font(Size, bBold)).ColorAndOpacity(Color);
	}
	TSharedRef<SWidget> Hairline(const FLinearColor& Color)
	{
		return SNew(SBox).HeightOverride(1)[ SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Color) ];
	}
	FSlateSound MakeSound(USoundBase* Sound)
	{
		FSlateSound Result;
		Result.SetResourceObject(Sound);
		return Result;
	}
}

void SOutlandsTradeWidget::Construct(const FArguments& InArgs)
{
	using namespace OutlandsTradeUI;
	Player = InArgs._Player;
	HoverSound.Reset(LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/Sounds/UI/ButtonHover.ButtonHover")));
	ClickSound.Reset(LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/Sounds/UI/ButtonClick.ButtonClick")));
	BackSound.Reset(LoadObject<USoundBase>(nullptr, TEXT("/Game/Rylra/Audio/SW_Latch.SW_Latch")));
	const FSlateSound Hover = MakeSound(HoverSound.Get());
	const FSlateSound Click = MakeSound(ClickSound.Get());
	QuietButtonStyle = FButtonStyle()
		.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.09f, 0.12f, 0.105f), 5.0f))
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.15f, 0.19f, 0.16f), 5.0f))
		.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.19f, 0.23f, 0.19f), 5.0f))
		.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.06f, 0.08f, 0.07f), 5.0f))
		.SetNormalPadding(FMargin(14, 11)).SetPressedPadding(FMargin(14, 12, 14, 10))
		.SetHoveredSound(Hover).SetPressedSound(Click);
	PrimaryButtonStyle = QuietButtonStyle;
	PrimaryButtonStyle.SetNormal(FSlateRoundedBoxBrush(Gold, 5.0f))
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1.0f, 0.76f, 0.38f), 5.0f))
		.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.76f, 0.50f, 0.18f), 5.0f));
	CardButtonStyle = QuietButtonStyle;
	CardButtonStyle.SetNormal(FSlateRoundedBoxBrush(FLinearColor::White, 5.0f))
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1.3f, 1.3f, 1.3f), 5.0f))
		.SetPressed(FSlateRoundedBoxBrush(FLinearColor(1.5f, 1.5f, 1.5f), 5.0f))
		.SetNormalPadding(FMargin(16, 15)).SetPressedPadding(FMargin(16, 16, 16, 14));
	if (const ARylraGameState* Mode = GetMode())
	{
		LastCredits = Mode->GetCredits();
		DisplayedCredits = CreditsFrom = static_cast<float>(LastCredits);
	}
	SetRenderOpacity(0.0f);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.005f, 0.008f, 0.008f, 0.79f))
		.Padding(24)
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			[
				SNew(SBox).WidthOverride(1080).HeightOverride(720)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink).Padding(0)
					]
					// Accent bar down the left edge, in the dealer's colour.
					+ SOverlay::Slot().HAlign(HAlign_Left)
					[
						SNew(SBox).WidthOverride(4)
						[
							SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
							.BorderBackgroundColor_Lambda([this] { return IsMarket() ? OutlandsStyle::DealerAccent[GetDealerIndex()] : OutlandsStyle::Lantern; })
						]
					]
					+ SOverlay::Slot().Padding(FMargin(34, 24, 30, 24))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[ MakeDealerTile() ]
							+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("SALT REACH   /   EXCHANGE"), 10, Gold, true) ]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
								[
									SNew(STextBlock).Font(Numeral(24, true)).ColorAndOpacity(Paper)
									.Text_Lambda([this] { const auto* Trader = GetTrader(); return Text(IsMarket() && Trader ? FString::Printf(TEXT("%s / %s"), *Trader->GetDealerPersonName(), *Trader->GetDealerName()) : TEXT("Your inventory")); })
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)
								[
									// Pitch line: the dealer's live bark (WS6) while one is showing, otherwise the market headline.
									SNew(STextBlock).Font(Font(12))
									.ColorAndOpacity_Lambda([this] { const auto* Trader = GetTrader(); return IsMarket() && Trader && !Trader->GetCurrentBark().IsEmpty() ? OutlandsStyle::DealerAccent[GetDealerIndex()] : Muted; })
									.Text_Lambda([this]
									{
										const auto* Mode = GetMode();
										const auto* Trader = GetTrader();
										if (IsMarket() && Trader && !Trader->GetCurrentBark().IsEmpty()) return Text(FString::Printf(TEXT("%s: \"%s\""), *Trader->GetDealerPersonName(), *Trader->GetCurrentBark()));
										return Text(IsMarket() && Mode ? Mode->GetMarketHeadline(GetTrader()) : TEXT("Carry it, trade it, or stash it safely at camp."));
									})
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18, 0)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock).Font(Numeral(23)).Justification(ETextJustify::Right)
									.ColorAndOpacity_Lambda([this] { return OutlandsStyle::Mix(Gold, Paper, GetTradeFlash()); })
									.Text_Lambda([this] { return Text(OutlandsStyle::FormatCredits(FMath::RoundToInt(GetDisplayedCredits()))); })
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
								[
									SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(Muted).Justification(ETextJustify::Right)
									.Text_Lambda([this] { const auto* Mode = GetMode(); return Text(Mode ? FString::Printf(TEXT("CARGO   %d / %d"), Mode->GetCargoCount(), Mode->GetMaxCargoUnits()) : FString()); })
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(SButton).ButtonStyle(&QuietButtonStyle).IsFocusable(false)
								.OnClicked(this, &SOutlandsTradeWidget::Close)
								[ Label(TEXT("Close  Esc"), 13, Paper) ]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 16)[ Hairline(Line) ]
						+ SVerticalBox::Slot().FillHeight(1)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBox).WidthOverride(302)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[ Label(TEXT("CONTRABAND"), 11, Muted, true) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 9)[ MakeGoodCard(0) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 9)[ MakeGoodCard(1) ]
									+ SVerticalBox::Slot().AutoHeight()[ MakeGoodCard(2) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(2, 12, 0, 0)[ Label(TEXT("Click a product or press 1 / 2 / 3"), 11, Muted) ]
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1).Padding(24, 0, 0, 0)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock).Font(Font(11, true))
									.ColorAndOpacity_Lambda([this] { return Accents[GetSelectedIndex()]; })
									.Text_Lambda([this] { return Text(Kinds[GetSelectedIndex()]); })
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 8)
								[
									SNew(STextBlock).Font(Numeral(30, true)).ColorAndOpacity(Paper)
									.Text_Lambda([this] { const auto* Mode = GetMode(); return Mode && Mode->GetGoods().IsValidIndex(GetSelectedIndex()) ? Mode->GetGoods()[GetSelectedIndex()].Name : FText::GetEmpty(); })
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SBox).HeightOverride(48)
									[
										SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Muted).AutoWrapText(true)
										.Text_Lambda([this] { return Text(UOutlandsDrugComponent::GetEffectDescription(GetSelectedIndex())); })
									]
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 10)
								[
									SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(18, 12))
									.BorderBackgroundColor_Lambda([this] { return OutlandsStyle::Mix(Panel, OutlandsStyle::Lantern * 0.45f, GetTradeFlash()); })
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot().FillWidth(1)
										[
											SNew(SVerticalBox)
											+ SVerticalBox::Slot().AutoHeight()
											[
												SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(Muted)
												.Text_Lambda([this] { return Text(IsMarket() ? TEXT("BUY / UNIT") : TEXT("IN YOUR CARGO")); })
											]
											+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)
											[
												SNew(STextBlock).Font(Numeral(21)).ColorAndOpacity(Paper)
												.Text_Lambda([this] { const auto* Mode = GetMode(); if (!Mode) return FText::GetEmpty(); return Text(IsMarket() ? FString::Printf(TEXT("%d CR"), Mode->GetBuyPrice(GetSelectedIndex(), GetTrader())) : FString::Printf(TEXT("%d units"), Mode->GetGoods().IsValidIndex(GetSelectedIndex()) ? Mode->GetGoods()[GetSelectedIndex()].Held : 0)); })
											]
										]
										+ SHorizontalBox::Slot().FillWidth(1)
										[
											SNew(SVerticalBox)
											+ SVerticalBox::Slot().AutoHeight()
											[
												SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(Muted)
												.Text_Lambda([this] { return Text(IsMarket() ? TEXT("SELL / UNIT") : TEXT("USE COST")); })
											]
											+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)
											[
												SNew(STextBlock).Font(Numeral(21))
												.ColorAndOpacity_Lambda([this]
												{
													const auto* Mode = GetMode();
													if (!IsMarket() || !Mode || !Mode->GetGoods().IsValidIndex(GetSelectedIndex())) return Paper;
													const int32 Base = FMath::Max(1, Mode->GetGoods()[GetSelectedIndex()].BasePrice);
													const int32 Sell = Mode->GetSellPrice(GetSelectedIndex(), GetTrader());
													return Sell > Base * 1.05f ? OutlandsStyle::Ready : Sell < Base * 0.95f ? OutlandsStyle::Warning : Paper;
												})
												.Text_Lambda([this] { const auto* Mode = GetMode(); return Text(IsMarket() && Mode ? FString::Printf(TEXT("%d CR"), Mode->GetSellPrice(GetSelectedIndex(), GetTrader())) : TEXT("1 unit")); })
											]
										]
										+ SHorizontalBox::Slot().FillWidth(1)
										[
											SNew(SVerticalBox)
											+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("AVAILABILITY"), 10, Muted, true) ]
											+ SVerticalBox::Slot().AutoHeight().Padding(0, 9, 0, 0)
											[
												SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Muted)
												.Text_Lambda([this] { const auto* Mode = GetMode(); return Text(IsMarket() && Mode ? FString::Printf(TEXT("%d in stock"), Mode->GetDealerStock(GetSelectedIndex(), GetTrader())) : TEXT("Visit a dealer")); })
											]
										]
									]
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SHorizontalBox).Visibility_Lambda([this] { return IsMarket() ? EVisibility::Visible : EVisibility::Collapsed; })
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)[ Label(TEXT("QUANTITY"), 11, Muted, true) ]
									+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ MakeQuantityButton(1, TEXT("1")) ]
									+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ MakeQuantityButton(5, TEXT("5")) ]
									+ SHorizontalBox::Slot().AutoWidth()[ MakeQuantityButton(MAX_int32, TEXT("Max")) ]
									+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(14, 0, 0, 0)[ Label(TEXT("Q to cycle"), 11, Muted) ]
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 0)
									[
										SNew(SButton).ButtonStyle(&PrimaryButtonStyle).IsFocusable(false).HAlign(HAlign_Center)
										.Visibility_Lambda([this] { return IsMarket() ? EVisibility::Visible : EVisibility::Collapsed; })
										.IsEnabled_Lambda([this] { return CanBuy(); })
										.ToolTipText_Lambda([this] { return GetTradeTooltip(true); })
										.OnClicked_Lambda([this] { if (Player.IsValid()) Player->OnBuy(); return FReply::Handled(); })
										[ SNew(STextBlock).Text_Lambda([this] { return GetTradeLabel(true); }).Font(Font(15, true)).ColorAndOpacity(Ink) ]
									]
									+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 0)
									[
										SNew(SButton).ButtonStyle(&QuietButtonStyle).IsFocusable(false).HAlign(HAlign_Center)
										.Visibility_Lambda([this] { return IsMarket() ? EVisibility::Visible : EVisibility::Collapsed; })
										.IsEnabled_Lambda([this] { return CanSell(); })
										.ToolTipText_Lambda([this] { return GetTradeTooltip(false); })
										.OnClicked_Lambda([this] { if (Player.IsValid()) Player->OnSell(); return FReply::Handled(); })
										[ SNew(STextBlock).Text_Lambda([this] { return GetTradeLabel(false); }).Font(Font(15, true)).ColorAndOpacity(Paper) ]
									]
									+ SHorizontalBox::Slot().FillWidth(1)
									[
										SNew(SButton).ButtonStyle(&QuietButtonStyle).IsFocusable(false).HAlign(HAlign_Center)
										.IsEnabled_Lambda([this] { return CanUse(); })
										.ToolTipText_Lambda([this] { return OutlandsTradeUI::Text(CanUse() ? TEXT("Use one unit (U)") : Player.IsValid() && Player->DrugEffects->GetActiveGoodIndex() != INDEX_NONE ? TEXT("Wait for the current effect and recovery to finish.") : TEXT("You need a unit of this product in your cargo.")); })
										.OnClicked_Lambda([this] { if (Player.IsValid()) Player->OnConsume(); return FReply::Handled(); })
										[ Label(TEXT("Use one  U"), 15, Paper, true) ]
									]
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
								[
									SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Muted).AutoWrapText(true)
									.Text_Lambda([this] { return Text(IsMarket() ? TEXT("Trades stop at your funds, cargo space or the dealer's stock.") : TEXT("Using a unit consumes it. You can use again after recovery ends.")); })
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
								[
									SNew(SBox).MinDesiredHeight(44).VAlign(VAlign_Top)
									[
										SNew(STextBlock).Font(Font(13)).WrapTextAt(694).AutoWrapText(true)
										.ColorAndOpacity_Lambda([this] { return Player.IsValid() && !Player->GetVisibleToast().IsEmpty() ? Paper : Gold; })
										.Text_Lambda([this] { if (!Player.IsValid()) return FText::GetEmpty(); const FString Toast = Player->GetVisibleToast(); if (!Toast.IsEmpty()) return Text(Toast); return Text(Player->DrugEffects->GetActiveGoodIndex() != INDEX_NONE ? Player->DrugEffects->GetStatusText() : IsMarket() && GetMode() ? GetMode()->GetMarketHeadline(GetTrader()) : TEXT("Carry it, trade it, or stash it safely at camp.")); })
									]
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 10)[ MakeMarketCountdown() ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1)[ Label(TEXT("DEALERS ON THE COAST"), 11, Muted, true) ]
							+ SHorizontalBox::Slot().AutoWidth()[ Label(TEXT("Walk up and press E to trade"), 11, Muted) ]
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 10, 0)[ MakeDealerCard(0) ]
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 10, 0)[ MakeDealerCard(1) ]
							+ SHorizontalBox::Slot().FillWidth(1)[ MakeDealerCard(2) ]
						]
					]
				]
			]
		]
	];
}

void SOutlandsTradeWidget::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	using namespace OutlandsTradeUI;
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	CurrentTime = InCurrentTime;
	Opacity = FMath::Min(1.0f, Opacity + InDeltaTime / FadeInSeconds);
	SetRenderOpacity(OutlandsStyle::EaseOutCubic(Opacity));
	if (const ARylraGameState* Mode = GetMode())
	{
		const int32 Credits = Mode->GetCredits();
		if (LastCredits == INDEX_NONE)
		{
			LastCredits = Credits;
			DisplayedCredits = CreditsFrom = static_cast<float>(Credits);
		}
		else if (Credits != LastCredits)
		{
			CreditsFrom = DisplayedCredits;
			CreditsChangedAt = InCurrentTime;
			LastTradeAt = InCurrentTime;
			LastCredits = Credits;
		}
		DisplayedCredits = FMath::Lerp(CreditsFrom, static_cast<float>(Credits), OutlandsStyle::EaseOutCubic(static_cast<float>(InCurrentTime - CreditsChangedAt) / CreditsTweenSeconds));
	}
}

float SOutlandsTradeWidget::GetTradeFlash() const
{
	return FMath::Clamp(1.0f - static_cast<float>(CurrentTime - LastTradeAt) / OutlandsTradeUI::TradeFlashSeconds, 0.0f, 1.0f);
}

float SOutlandsTradeWidget::GetDisplayedCredits() const
{
	const TOptional<float> Feedback = Player.IsValid() ? OutlandsTradeUI::FeedbackDisplayedCredits(Player->Feedback.Get()) : TOptional<float>();
	return Feedback.Get(DisplayedCredits);
}

float SOutlandsTradeWidget::GetMarketCountdownFraction() const
{
	const ARylraGameState* Mode = GetMode();
	if (!Mode) return 0.0f;
	return FMath::Clamp(Mode->GetSecondsToMarketChange() / FMath::Max(1.0f, Mode->MarketRefreshSeconds), 0.0f, 1.0f);
}

TSharedRef<SWidget> SOutlandsTradeWidget::MakeDealerTile()
{
	using namespace OutlandsTradeUI;
	return SNew(SBox).WidthOverride(72).HeightOverride(72)
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(0)
			.BorderBackgroundColor_Lambda([this] { return IsMarket() ? OutlandsStyle::DealerAccent[GetDealerIndex()] : OutlandsStyle::Tide; })
		]
		+ SOverlay::Slot().Padding(3)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(0).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.22f))
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(Numeral(34, true)).ColorAndOpacity(Ink)
			.Text_Lambda([this]
			{
				if (!IsMarket()) { const auto* Mode = GetMode(); return Text(Mode ? FString::FromInt(Mode->GetCargoCount()) : FString()); }
				const auto* Trader = GetTrader();
				const FString Person = Trader ? Trader->GetDealerPersonName() : FString();
				return Text(Person.IsEmpty() ? TEXT("?") : Person.Left(1).ToUpper());
			})
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 5)
		[
			SNew(STextBlock).Font(Font(8, true)).ColorAndOpacity(FLinearColor(0, 0, 0, 0.7f))
			.Text_Lambda([this] { return Text(IsMarket() ? TEXT("DEALER") : TEXT("CARGO")); })
		]
	];
}

TSharedRef<SWidget> SOutlandsTradeWidget::MakeMarketCountdown()
{
	using namespace OutlandsTradeUI;
	return SNew(SVerticalBox).Visibility_Lambda([this] { return IsMarket() ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(OutlandsStyle::Tide)
				.Text_Lambda([this] { const auto* Mode = GetMode(); return Text(FString::Printf(TEXT("PRICES SHIFT IN  %s"), *OutlandsStyle::FormatClock(Mode ? Mode->GetSecondsToMarketChange() : 0.0f))); })
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(Muted)
				.Text_Lambda([this] { const auto* Mode = GetMode(); return Text(Mode ? FString::Printf(TEXT("MARKET REVISION %02d"), Mode->GetMarketRevision()) : FString()); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([this] { return FMath::Max(0.001f, GetMarketCountdownFraction()); }))
				[ SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(OutlandsStyle::Tide) ]
				+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([this] { return FMath::Max(0.001f, 1.0f - GetMarketCountdownFraction()); }))
				[ SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Line) ]
			]
		];
}

TSharedRef<SWidget> SOutlandsTradeWidget::MakeGoodCard(int32 Index)
{
	using namespace OutlandsTradeUI;
	return SNew(SButton).ButtonStyle(&CardButtonStyle).IsFocusable(false)
		.ButtonColorAndOpacity_Lambda([this, Index]
		{
			const bool bSelected = GetSelectedIndex() == Index;
			const FLinearColor Base = bSelected ? FLinearColor(0.15f, 0.19f, 0.16f) : Panel;
			return bSelected ? OutlandsStyle::Mix(Base, OutlandsStyle::Lantern * 0.55f, GetTradeFlash()) : Base;
		})
		.OnClicked_Lambda([this, Index] { if (Player.IsValid()) Player->SelectContextIndex(Index); return FReply::Handled(); })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)
			[
				SNew(SBox).WidthOverride(46).HeightOverride(52)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Accents[Index] * 0.20f)
					.Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[ SNew(SProductIcon).ProductIndex(Index) ]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(STextBlock).Font(Numeral(17)).ColorAndOpacity(Paper)
						.Text_Lambda([this, Index] { const auto* Mode = GetMode(); return Mode && Mode->GetGoods().IsValidIndex(Index) ? Mode->GetGoods()[Index].Name : FText::GetEmpty(); })
					]
					+ SHorizontalBox::Slot().AutoWidth()[ Label(FString::FromInt(Index + 1), 12, Muted, true) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Label(Summaries[Index], 11, Muted) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
					[
						SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(Accents[Index])
						.Text_Lambda([this, Index] { const auto* Mode = GetMode(); return Text(FString::Printf(TEXT("%02d CARRIED"), Mode && Mode->GetGoods().IsValidIndex(Index) ? Mode->GetGoods()[Index].Held : 0)); })
					]
					+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right)
					[
						// Sell price trend against the base price (Ready = sells high here, Warning = sells low) and the dealer's stock.
						SNew(STextBlock).Font(Font(10, true))
						.Visibility_Lambda([this] { return IsMarket() ? EVisibility::Visible : EVisibility::Collapsed; })
						.ColorAndOpacity_Lambda([this, Index]
						{
							const auto* Mode = GetMode();
							if (!Mode || !Mode->GetGoods().IsValidIndex(Index)) return Muted;
							const int32 Base = FMath::Max(1, Mode->GetGoods()[Index].BasePrice);
							const int32 Sell = Mode->GetSellPrice(Index, GetTrader());
							return Sell > Base * 1.05f ? OutlandsStyle::Ready : Sell < Base * 0.95f ? OutlandsStyle::Warning : Muted;
						})
						.Text_Lambda([this, Index]
						{
							const auto* Mode = GetMode();
							if (!Mode || !Mode->GetGoods().IsValidIndex(Index)) return FText::GetEmpty();
							const int32 Base = FMath::Max(1, Mode->GetGoods()[Index].BasePrice);
							const int32 Sell = Mode->GetSellPrice(Index, GetTrader());
							const int32 Percent = FMath::RoundToInt((static_cast<float>(Sell) / Base - 1.0f) * 100.0f);
							// Short form: the product card is 250 px wide and "03 CARRIED  SELL +34%  STOCK 8" clipped its last digit.
							return Text(FString::Printf(TEXT("%+d%%  x%d"), Percent, Mode->GetDealerStock(Index, GetTrader())));
						})
					]
				]
			]
		];
}

TSharedRef<SWidget> SOutlandsTradeWidget::MakeQuantityButton(int32 Quantity, const FString& LabelText)
{
	using namespace OutlandsTradeUI;
	return SNew(SBox).WidthOverride(84)
	[
		SNew(SButton).ButtonStyle(&QuietButtonStyle).IsFocusable(false).HAlign(HAlign_Center).ContentPadding(FMargin(8, 7))
		.OnClicked(this, &SOutlandsTradeWidget::SetQuantity, Quantity)
		[
			SNew(STextBlock).Text(Text(LabelText)).Font(Numeral(13))
			.ColorAndOpacity_Lambda([this, Quantity] { return Player.IsValid() && Player->GetTradeQuantity() == Quantity ? Gold : Muted; })
		]
	];
}

TSharedRef<SWidget> SOutlandsTradeWidget::MakeDealerCard(int32 DealerIndex)
{
	using namespace OutlandsTradeUI;
	const FLinearColor Accent = OutlandsStyle::DealerAccent[FMath::Clamp(DealerIndex, 0, 2)];
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(14, 11))
		.BorderBackgroundColor_Lambda([this, DealerIndex] { return IsMarket() && GetDealerIndex() == DealerIndex ? FLinearColor(0.085f, 0.105f, 0.10f) : Panel; })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
			[
				SNew(SBox).WidthOverride(3)[ SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Accent) ]
			]
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1)[ Label(Locations[DealerIndex], 10, Accent, true) ]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBorder).Padding(FMargin(6, 1)).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.Visibility_Lambda([this, DealerIndex] { const auto* Mode = GetMode(); return Mode && Mode->GetEventDealerIndex() == DealerIndex ? EVisibility::Visible : EVisibility::Collapsed; })
						.BorderBackgroundColor_Lambda([this] { const auto* Mode = GetMode(); return Mode && Mode->IsEventShortage() ? OutlandsStyle::Warning : OutlandsStyle::Ready; })
						[
							SNew(STextBlock).Font(Font(9, true)).ColorAndOpacity(Ink)
							.Text_Lambda([this] { const auto* Mode = GetMode(); return Text(Mode && Mode->IsEventShortage() ? TEXT("SHORTAGE") : TEXT("SURPLUS")); })
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
				[
					SNew(STextBlock).Font(Font(15, true)).ColorAndOpacity(Paper)
					.Text_Lambda([this, DealerIndex]
					{
						if (!Player.IsValid() || !Player->GetPawn()) return FText::GetEmpty();
						for (TActorIterator<AOutlandsTraderSite> It(Player->GetWorld()); It; ++It)
						{
							if (It->DealerIndex != DealerIndex) continue;
							if (IsMarket() && *It == GetTrader()) return Text(It->GetDealerPersonName() + TEXT(" / Trading here"));
							const FVector Delta = It->GetActorLocation() - Player->GetPawn()->GetActorLocation();
							return Text(FString::Printf(TEXT("%s / %d m %s"), *It->GetDealerPersonName(), FMath::RoundToInt32(Delta.Size2D() / 100.0), OutlandsStyle::CompassName(Delta.Rotation().Yaw)));
						}
						return Text(TEXT("Unavailable"));
					})
				]
			]
		];
}

ARylraGameState* SOutlandsTradeWidget::GetMode() const
{
	return Player.IsValid() ? Player->GetWorld()->GetGameState<ARylraGameState>() : nullptr;
}
AOutlandsTraderSite* SOutlandsTradeWidget::GetTrader() const
{
	return Player.IsValid() ? Cast<AOutlandsTraderSite>(Player->GetNearbySite()) : nullptr;
}
bool SOutlandsTradeWidget::IsMarket() const { return Player.IsValid() && Player->IsMarketOpen(); }
int32 SOutlandsTradeWidget::GetSelectedIndex() const { return Player.IsValid() ? FMath::Clamp(Player->GetSelectedGoodIndex(), 0, 2) : 0; }
int32 SOutlandsTradeWidget::GetDealerIndex() const { const auto* Trader = GetTrader(); return Trader ? FMath::Clamp(Trader->DealerIndex, 0, 2) : 0; }

int32 SOutlandsTradeWidget::GetTransferQuantity(bool bBuy) const
{
	const auto* Mode = GetMode();
	const auto* Trader = GetTrader();
	if (!IsMarket() || !Mode || !Trader || !Mode->GetGoods().IsValidIndex(GetSelectedIndex()) ||
		!Player->Survival || !Player->Survival->IsWorldReady()) return 0;
	const auto* Health = USaltHealthComponent::FindHealthComponent(Player->GetPawn());
	if (!Health || Health->IsDeadOrDying()) return 0;
	const int32 Price = bBuy ? Mode->GetBuyPrice(GetSelectedIndex(), Trader) : Mode->GetSellPrice(GetSelectedIndex(), Trader);
	if (Price <= 0) return 0;
	const int32 Stock = Mode->GetDealerStock(GetSelectedIndex(), Trader);
	int32 Units = Player->GetTradeQuantity();
	if (bBuy)
	{
		Units = FMath::Min(Units, Mode->GetMaxCargoUnits() - Mode->GetCargoCount());
		Units = FMath::Min(Units, Mode->GetCredits() / Price);
		Units = FMath::Min(Units, Stock);
	}
	else
	{
		Units = FMath::Min(Units, Mode->GetGoods()[GetSelectedIndex()].Held);
		// Match the dealer inventory and credit bounds in GameMode::TradeQuantity.
		Units = FMath::Min(Units, 48 - Stock);
		Units = FMath::Min(Units, (MAX_int32 - Mode->GetCredits()) / Price);
	}
	return FMath::Max(0, Units);
}
bool SOutlandsTradeWidget::CanBuy() const { return GetTransferQuantity(true) > 0; }
bool SOutlandsTradeWidget::CanSell() const { return GetTransferQuantity(false) > 0; }
bool SOutlandsTradeWidget::CanUse() const
{
	const auto* Mode = GetMode();
	return Player.IsValid() && Player->DrugEffects && Player->DrugEffects->GetActiveGoodIndex() == INDEX_NONE &&
		Mode && Mode->GetGoods().IsValidIndex(GetSelectedIndex()) && Mode->GetGoods()[GetSelectedIndex()].Held > 0;
}
FText SOutlandsTradeWidget::GetTradeLabel(bool bBuy) const
{
	const auto* Mode = GetMode();
	const int32 Quantity = GetTransferQuantity(bBuy);
	const int32 Price = Mode ? bBuy ? Mode->GetBuyPrice(GetSelectedIndex(), GetTrader()) : Mode->GetSellPrice(GetSelectedIndex(), GetTrader()) : 0;
	if (Quantity <= 0) return OutlandsTradeUI::Text(bBuy ? TEXT("Buy") : TEXT("Sell"));
	return OutlandsTradeUI::Text(FString::Printf(TEXT("%s %d / %d CR"), bBuy ? TEXT("Buy") : TEXT("Sell"), Quantity, Quantity * Price));
}
FText SOutlandsTradeWidget::GetTradeTooltip(bool bBuy) const
{
	using namespace OutlandsTradeUI;
	const auto* Mode = GetMode();
	const auto* Trader = GetTrader();
	if (!IsMarket() || !Mode || !Trader) return Text(TEXT("Visit a dealer to trade."));
	if (GetTransferQuantity(bBuy) > 0) return Text(bBuy ? TEXT("Buy the shown quantity and total (B)") : TEXT("Sell the shown quantity and total (V)"));
	const int32 Stock = Mode->GetDealerStock(GetSelectedIndex(), Trader);
	if (bBuy)
	{
		if (Stock <= 0) return Text(TEXT("Sold out. Try another dealer or wait for a shipment."));
		if (Mode->GetCargoCount() >= Mode->GetMaxCargoUnits()) return Text(TEXT("Cargo full. Sell or store some first."));
		if (Mode->GetCredits() < Mode->GetBuyPrice(GetSelectedIndex(), Trader)) return Text(TEXT("Not enough credits to buy one unit."));
	}
	else
	{
		if (Mode->GetGoods().IsValidIndex(GetSelectedIndex()) && Mode->GetGoods()[GetSelectedIndex()].Held <= 0) return Text(TEXT("You have none of this product to sell."));
		if (Stock >= 48) return Text(TEXT("This dealer's storage is full. Try another market."));
	}
	return Text(TEXT("Trading is currently unavailable."));
}
FReply SOutlandsTradeWidget::SetQuantity(int32 Quantity)
{
	if (Player.IsValid()) for (int32 Step = 0; Step < 3 && Player->GetTradeQuantity() != Quantity; ++Step) Player->CycleTradeQuantity();
	return FReply::Handled();
}
FReply SOutlandsTradeWidget::Close()
{
	if (BackSound.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().PlaySound(OutlandsTradeUI::MakeSound(BackSound.Get()));
	if (Player.IsValid()) Player->CloseContextPanels();
	return FReply::Handled();
}
FReply SOutlandsTradeWidget::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (!Player.IsValid() || Event.IsRepeat()) return FReply::Handled();
	const FKey Key = Event.GetKey();
	// Preserve the controller's save/restore commands while the menu owns focus.
	if (Key == EKeys::F5 || Key == EKeys::F9) return FReply::Unhandled();
	if (Key == EKeys::Escape || Key == EKeys::E) return Close();
	if (Key == EKeys::I) Player->ToggleInventory();
	else if (Key == EKeys::One) Player->SelectContextIndex(0);
	else if (Key == EKeys::Two) Player->SelectContextIndex(1);
	else if (Key == EKeys::Three) Player->SelectContextIndex(2);
	else if (Key == EKeys::Q && IsMarket()) Player->CycleTradeQuantity();
	else if (Key == EKeys::B && CanBuy()) Player->OnBuy();
	else if (Key == EKeys::V && CanSell()) Player->OnSell();
	else if (Key == EKeys::U && CanUse()) Player->OnConsume();
	return FReply::Handled();
}
FReply SOutlandsTradeWidget::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return FReply::Handled();
}
