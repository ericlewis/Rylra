#include "Outlands/OutlandsHudCards.h"

#include "Engine/Texture.h"

namespace OutlandsHudCards
{
	float HudAlphaForCard(float T, float Duration)
	{
		const float FadeStart = Duration - CrossfadeSeconds;
		if (T < FadeStart) return 0.0f;
		if (T >= Duration) return 1.0f;
		return OutlandsStyle::EaseInOut((T - FadeStart) / CrossfadeSeconds);
	}

	float CardAlpha(float T, float Duration)
	{
		const float In = OutlandsStyle::EaseOutCubic(T / 0.3f);
		return FMath::Min(In, 1.0f - HudAlphaForCard(T, Duration));
	}

	void DrawKeyArt(const FOutlandsCanvasKit& Kit, UTexture* KeyArt, const FLinearColor& Tint, float Zoom)
	{
		if (!KeyArt) return;
		const float TextureAspect = 1672.0f / 941.0f;
		const float ScreenAspect = Kit.W / FMath::Max(1.0f, Kit.H);
		float Width = Kit.W * Zoom;
		float Height = Kit.H * Zoom;
		if (ScreenAspect > TextureAspect) Height = Width / TextureAspect;
		else Width = Height * TextureAspect;
		Kit.Texture(KeyArt, (Kit.W - Width) * 0.5f, (Kit.H - Height) * 0.5f, Width, Height, Tint);
	}

	static void DisplayText(const FOutlandsCanvasKit& Kit, const FString& Text, float Size, const FLinearColor& Color, float X, float Y, float Alpha)
	{
		// A 2 px ink offset under the wordmark reads as an outline at display sizes.
		Kit.Text(Text, EOutlandsTextRole::Display, Size, OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, 0.9f * Alpha), X + 2.0f, Y + 2.0f, EOutlandsTextAlign::Center, false);
		Kit.Text(Text, EOutlandsTextRole::Display, Size, OutlandsStyle::WithAlpha(Color, Alpha), X, Y, EOutlandsTextAlign::Center, true);
	}

	static FString Spaced(const FString& Text)
	{
		FString Result;
		for (int32 Index = 0; Index < Text.Len(); ++Index)
		{
			Result.AppendChar(Text[Index]);
			if (Index + 1 < Text.Len()) Result.AppendChar(TEXT(' '));
		}
		return Result;
	}

	void DrawIntroCard(const FOutlandsCanvasKit& Kit, UTexture* KeyArt, float T, float Duration, const FIntroInfo& Info)
	{
		const float Alpha = CardAlpha(T, Duration);
		if (Alpha <= 0.001f) return;
		const float CX = Kit.W * 0.5f;
		Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, Alpha), 0, 0, Kit.W, Kit.H);
		const float Zoom = 1.0f + 0.06f * FMath::Clamp(T / Duration, 0.0f, 1.0f);
		DrawKeyArt(Kit, KeyArt, FLinearColor(0.62f, 0.66f, 0.72f, Alpha * 0.85f), Zoom);
		// Storm grade: darken the lower half so the captions sit on ink.
		for (int32 Step = 0; Step < 6; ++Step)
			Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, Alpha * 0.11f * (Step + 1)), 0, Kit.H * (0.55f + Step * 0.075f), Kit.W, Kit.H);
		DrawLetterbox(Kit, Alpha);
		const float TitleY = Kit.H * 0.36f;
		DisplayText(Kit, TEXT("SALT REACH"), 72.0f, OutlandsStyle::Paper, CX, TitleY, Alpha);
		const float RuleReveal = OutlandsStyle::EaseOutCubic((T - 0.25f) / 0.6f);
		Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::Lantern, Alpha), CX - 90.0f * RuleReveal, TitleY + 92.0f, 180.0f * RuleReveal, 3.0f);
		const float CaptionAlpha = Alpha * OutlandsStyle::EaseOutCubic((T - 0.45f) / 0.5f);
		const FString Caption = FString::Printf(TEXT("%s   /   RUN %02d   /   DAY %d   /   %s   /   CONTRACT %s"),
			*Info.Location, Info.RunNumber, Info.DayNumber, *OutlandsStyle::FormatClock(Info.RunDurationSeconds), *OutlandsStyle::FormatCredits(Info.GoalCredits));
		Kit.Text(Caption, EOutlandsTextRole::Caption, 13.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Paper, CaptionAlpha), CX, TitleY + 108.0f, EOutlandsTextAlign::Center);
		Kit.Text(Spaced(TEXT("MEADOW REACH")), EOutlandsTextRole::Caption, 9.5f, OutlandsStyle::WithAlpha(OutlandsStyle::Muted, CaptionAlpha), CX, TitleY + 132.0f, EOutlandsTextAlign::Center);
		const float Blink = 0.55f + 0.45f * FMath::Abs(FMath::Sin(T * 2.4f));
		Kit.Text(TEXT("PRESS ANY KEY"), EOutlandsTextRole::Caption, 10.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Muted, CaptionAlpha * Blink), CX, Kit.H - 96.0f, EOutlandsTextAlign::Center);
	}

	static int32 CountUp(int32 Target, float T, float Delay = 0.3f, float Seconds = 1.2f)
	{
		return FMath::RoundToInt(Target * OutlandsStyle::EaseOutCubic((T - Delay) / Seconds));
	}

	void DrawRunSummary(const FOutlandsCanvasKit& Kit, UTexture* KeyArt, const FOutlandsRunSummary& Summary, float T, float Duration, int32 NextDayNumber)
	{
		const float Alpha = CardAlpha(T, Duration);
		if (Alpha <= 0.001f) return;
		const float CX = Kit.W * 0.5f;
		const FLinearColor Accent = Summary.bExtracted ? OutlandsStyle::Lantern : OutlandsStyle::Warning;
		Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, Alpha), 0, 0, Kit.W, Kit.H);
		DrawKeyArt(Kit, KeyArt, FLinearColor(0.35f, 0.38f, 0.42f, Alpha * 0.55f), 1.04f);
		Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, Alpha * 0.55f), 0, 0, Kit.W, Kit.H);
		DrawLetterbox(Kit, Alpha);

		const float CardW = 560.0f;
		const float CardX = CX - CardW * 0.5f;
		float Y = Kit.H * 0.17f;
		Kit.Text(FString::Printf(TEXT("RUN %02d   /   %s"), Summary.RunNumber, Summary.bContractComplete ? TEXT("CONTRACT COMPLETE") : TEXT("MEADOW REACH")),
			EOutlandsTextRole::Caption, 11.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Muted, Alpha), CX, Y, EOutlandsTextAlign::Center);
		Y += 24.0f;
		DisplayText(Kit, Summary.bExtracted ? TEXT("EXTRACTED") : TEXT("YOU DIED"), 48.0f, Accent, CX, Y, Alpha);
		Y += 72.0f;
		Kit.Rect(OutlandsStyle::WithAlpha(Accent, Alpha), CX - 70.0f, Y, 140.0f, 3.0f);
		Y += 16.0f;
		const int32 Total = Summary.bExtracted ? Summary.CargoPayout + Summary.CacheBonus + Summary.RaiderBounty : Summary.CreditsAfter - Summary.CreditsBefore;
		const int32 Shown = CountUp(Total, T);
		Kit.Text(FString(Shown >= 0 ? TEXT("+") : TEXT("")) + OutlandsStyle::FormatNumber(Shown) + TEXT(" CR"),
			EOutlandsTextRole::Header, 40.0f, OutlandsStyle::WithAlpha(Summary.bExtracted ? OutlandsStyle::Paper : OutlandsStyle::Warning, Alpha), CX, Y, EOutlandsTextAlign::Center);
		Y += 58.0f;
		if (!Summary.bExtracted)
		{
			Kit.Text(TEXT("Cargo lost. Find your dropped kit on the map [M]."), EOutlandsTextRole::Body, 13.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Muted, Alpha), CX, Y, EOutlandsTextAlign::Center);
			Y += 30.0f;
		}
		if (Summary.bContractComplete)
		{
			const float BadgeW = 196.0f;
			Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::Lantern, Alpha), CX - BadgeW * 0.5f, Y, BadgeW, 24.0f);
			Kit.Text(TEXT("CONTRACT COMPLETE"), EOutlandsTextRole::Header, 11.0f, OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, Alpha), CX, Y + 6.0f, EOutlandsTextAlign::Center, false);
			Y += 36.0f;
		}
		Y += 6.0f;
		struct FLine { FString Label; FString Value; FLinearColor Color; };
		TArray<FLine> Lines;
		if (Summary.bExtracted)
		{
			Lines.Add({ TEXT("CARGO"), FString::Printf(TEXT("+%s"), *OutlandsStyle::FormatNumber(CountUp(Summary.CargoPayout, T))), OutlandsStyle::Ready });
			Lines.Add({ TEXT("CACHES"), FString::Printf(TEXT("+%s"), *OutlandsStyle::FormatNumber(CountUp(Summary.CacheBonus, T, 0.4f))), OutlandsStyle::Ready });
			if (Summary.RaiderBounty > 0)
				Lines.Add({ TEXT("RAIDERS"), FString::Printf(TEXT("+%s"), *OutlandsStyle::FormatNumber(CountUp(Summary.RaiderBounty, T, 0.5f))), OutlandsStyle::Ready });
		}
		Lines.Add({ TEXT("CACHES OPENED"), FString::FromInt(CountUp(Summary.CachesOpened, T, 0.5f)), OutlandsStyle::Paper });
		Lines.Add({ TEXT("UNITS SOLD"), FString::FromInt(CountUp(Summary.UnitsSold, T, 0.6f)), OutlandsStyle::Paper });
		Lines.Add({ TEXT("TRADE PROFIT"), FString::Printf(TEXT("%s CR"), *OutlandsStyle::FormatNumber(CountUp(Summary.TradeProfit, T, 0.6f))),
			Summary.TradeProfit >= 0 ? OutlandsStyle::Paper : OutlandsStyle::Warning });
		Lines.Add({ TEXT("BEST TRADE"), Summary.BestTrade.IsEmpty() ? TEXT("none") : Summary.BestTrade, OutlandsStyle::Paper });
		Lines.Add({ TEXT("TIME ALIVE"), OutlandsStyle::FormatClock(Summary.SecondsOnCoast), OutlandsStyle::Paper });
		Lines.Add({ TEXT("CREDITS"), FString::Printf(TEXT("%s  >  %s"), *OutlandsStyle::FormatNumber(Summary.CreditsBefore),
			*OutlandsStyle::FormatNumber(CountUp(Summary.CreditsAfter - Summary.CreditsBefore, T, 0.7f) + Summary.CreditsBefore)), OutlandsStyle::Lantern });
		const float RowH = 26.0f;
		Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::Ink, Alpha * 0.8f), CardX, Y - 8.0f, CardW, Lines.Num() * RowH + 16.0f);
		Kit.Rect(OutlandsStyle::WithAlpha(Accent, Alpha), CardX, Y - 8.0f, 3.0f, Lines.Num() * RowH + 16.0f);
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			const float RowAlpha = Alpha * OutlandsStyle::EaseOutCubic((T - 0.2f - Index * 0.08f) / 0.35f);
			const float RowY = Y + Index * RowH;
			Kit.Text(Lines[Index].Label, EOutlandsTextRole::Caption, 10.5f, OutlandsStyle::WithAlpha(OutlandsStyle::Muted, RowAlpha), CardX + 22.0f, RowY + 6.0f);
			const bool bLong = Lines[Index].Value.Len() > 14;
			Kit.Text(Lines[Index].Value, bLong ? EOutlandsTextRole::Body : EOutlandsTextRole::Numeral, bLong ? 13.0f : 15.0f,
				OutlandsStyle::WithAlpha(Lines[Index].Color, RowAlpha), CardX + CardW - 22.0f, RowY + (bLong ? 5.0f : 3.0f), EOutlandsTextAlign::Right);
			if (Index + 1 < Lines.Num())
				Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::Line, RowAlpha), CardX + 18.0f, RowY + RowH - 1.0f, CardW - 36.0f, 1.0f);
		}
		Y += Lines.Num() * RowH + 30.0f;
		const float FooterAlpha = Alpha * OutlandsStyle::EaseOutCubic((T - (Duration - 2.2f)) / 0.5f);
		Kit.Text(FString::Printf(TEXT("RETURN %02d   /   DAY %d"), Summary.RunNumber + 1, NextDayNumber), EOutlandsTextRole::Caption, 12.0f,
			OutlandsStyle::WithAlpha(OutlandsStyle::Lantern, FooterAlpha), CX, FMath::Max(Y, Kit.H - 110.0f), EOutlandsTextAlign::Center);
	}

	void DrawLetterbox(const FOutlandsCanvasKit& Kit, float Amount)
	{
		if (Amount <= 0.001f) return;
		const float Height = 60.0f * FMath::Clamp(Amount, 0.0f, 1.0f);
		Kit.Rect(OutlandsStyle::InkSolid, 0, 0, Kit.W, Height);
		Kit.Rect(OutlandsStyle::InkSolid, 0, Kit.H - Height, Kit.W, Height);
	}

	void DrawExtractionHold(const FOutlandsCanvasKit& Kit, float Progress, float HoldSeconds, float SecondsHeld)
	{
		const FVector2D Center(Kit.W * 0.5f, Kit.H * 0.5f);
		const float Reveal = OutlandsStyle::EaseOutCubic(SecondsHeld / 0.35f);
		const float Radius = 70.0f * (0.85f + 0.15f * Reveal);
		Kit.Ring(OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, 0.6f * Reveal), Center + FVector2D(1, 1), Radius, 48, 3.0f);
		Kit.Ring(OutlandsStyle::WithAlpha(OutlandsStyle::Line, Reveal), Center, Radius, 48, 3.0f);
		Kit.Ring(OutlandsStyle::WithAlpha(OutlandsStyle::Ready, Reveal), Center, Radius, 48, 3.5f, 0.0f, FMath::Clamp(Progress, 0.0f, 1.0f));
		const float Remaining = FMath::Max(0.0f, HoldSeconds * (1.0f - Progress));
		Kit.Text(TEXT("EXTRACTING"), EOutlandsTextRole::Caption, 10.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Ready, Reveal), Center.X, Center.Y - Radius - 22.0f, EOutlandsTextAlign::Center);
		Kit.Text(FString::Printf(TEXT("%.1f"), Remaining), EOutlandsTextRole::Header, 20.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Paper, Reveal), Center.X, Center.Y + Radius + 8.0f, EOutlandsTextAlign::Center);
		Kit.Text(TEXT("E  CANCEL"), EOutlandsTextRole::Caption, 9.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Muted, Reveal), Center.X, Center.Y + Radius + 34.0f, EOutlandsTextAlign::Center);
	}

	void DrawEdgeVignette(const FOutlandsCanvasKit& Kit, const FLinearColor& Color, float Strength)
	{
		if (Strength <= 0.001f) return;
		for (int32 Step = 0; Step < 4; ++Step)
		{
			const float Band = 18.0f;
			const float A = Strength * 0.16f * (4 - Step);
			const FLinearColor C = OutlandsStyle::WithAlpha(Color, A);
			Kit.Rect(C, 0, Step * Band, Kit.W, Band);
			Kit.Rect(C, 0, Kit.H - (Step + 1) * Band, Kit.W, Band);
			Kit.Rect(C, Step * Band, 0, Band, Kit.H);
			Kit.Rect(C, Kit.W - (Step + 1) * Band, 0, Band, Kit.H);
		}
	}
}
