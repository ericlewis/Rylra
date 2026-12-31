#include "Outlands/OutlandsStyle.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GlobalRenderResources.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "UObject/WeakObjectPtr.h"

namespace OutlandsStyle
{
	const FLinearColor Ink(.021f,.021f,.020f,.81f);
	const FLinearColor InkSolid(.014f,.015f,.014f,1.f);
	const FLinearColor Band(.085f,.079f,.067f,.84f);
	const FLinearColor Cell(.122f,.114f,.098f,.65f);
	const FLinearColor CellSelected(.036f,.148f,.254f,.90f);
	const FLinearColor Line(.62f,.59f,.50f,.20f);
	const FLinearColor Paper(.94f,.92f,.86f,1.f);
	const FLinearColor Muted(.66f,.637f,.582f,1.f);
	const FLinearColor Lantern(1.f,.668f,.333f,1.f);
	const FLinearColor Tide(114.0f / 255.0f, 208.0f / 255.0f, 221.0f / 255.0f, 1.0f);
	const FLinearColor Grove(164.0f / 255.0f, 217.0f / 255.0f, 142.0f / 255.0f, 1.0f);
	const FLinearColor Yard(255.0f / 255.0f, 210.0f / 255.0f, 105.0f / 255.0f, 1.0f);
	const FLinearColor Ready(.52f,.79f,.248f,1.f);
	const FLinearColor Warning(1.f,.33f,.16f,1.f);
	const FLinearColor DealerAccent[3] = { Yard, Tide, Grove };

	static TWeakObjectPtr<UFont> GFieldFont;
	static TWeakObjectPtr<UFont> GNotoSans;

	const FLinearColor& NoticeAccent(EOutlandsNoticeKind Kind)
	{
		switch (Kind)
		{
		case EOutlandsNoticeKind::Gain: return Ready;
		case EOutlandsNoticeKind::Success: return Lantern;
		case EOutlandsNoticeKind::Market: return Tide;
		case EOutlandsNoticeKind::Warning: return Warning;
		default: return Muted;
		}
	}

	FLinearColor WithAlpha(const FLinearColor& Color, float Alpha)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Color.A * Alpha);
	}

	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float Alpha)
	{
		return FMath::Lerp(A, B, FMath::Clamp(Alpha, 0.0f, 1.0f));
	}

	UFont* CreateFieldFont(UObject* Owner)
	{
		// Canvas needs a UFont even when Slate already owns the composite font.
		UFont* Font = NewObject<UFont>(Owner, NAME_None, RF_Transient);
		Font->FontCacheType = EFontCacheType::Runtime;
		Font->RuntimeFontSource = ERuntimeFontSource::CoreStyleDefault;
		return Font;
	}

	UFont* LoadNotoSans()
	{
		return LoadObject<UFont>(nullptr, TEXT("/Game/UI/Foundation/Fonts/NotoSans.NotoSans"));
	}

	void SetFonts(UFont* Condensed, UFont* NotoSans)
	{
		GFieldFont = Condensed;
		GNotoSans = NotoSans;
	}

	bool HasFonts()
	{
		return GFieldFont.IsValid() && GNotoSans.IsValid();
	}

	FSlateFontInfo MakeFont(EOutlandsTextRole Role, float Size, bool bInkOutline)
	{
		const float Pixels = FMath::Max(4.0f, Size);
		const FFontOutlineSettings Outline = bInkOutline ? FFontOutlineSettings(1, InkSolid) : FFontOutlineSettings();
		const bool bBody = Role == EOutlandsTextRole::Body || Role == EOutlandsTextRole::Caption;
		UFont* Font = bBody ? GNotoSans.Get() : GFieldFont.Get();
		const FName Typeface = bBody ? (Role == EOutlandsTextRole::Body ? TEXT("Regular") : TEXT("Bold")) : TEXT("BoldCondensed");
		if (Font) return FSlateFontInfo(Font, Pixels, Typeface, Outline);
		FSlateFontInfo Info = FCoreStyle::GetDefaultFontStyle(Typeface, FMath::RoundToInt(Pixels));
		Info.OutlineSettings = Outline;
		return Info;
	}

	FVector2D MeasureText(const FString& Text, const FSlateFontInfo& Font)
	{
		if (Text.IsEmpty()) return FVector2D::ZeroVector;
		if (FSlateApplication::IsInitialized())
		{
			if (FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer())
			{
				return FVector2D(Renderer->GetFontMeasureService()->Measure(Text, Font));
			}
		}
		return FVector2D(Text.Len() * Font.Size * 0.6f, Font.Size * 1.3f);
	}

	float EaseOutCubic(float T)
	{
		T = FMath::Clamp(T, 0.0f, 1.0f);
		return 1.0f - FMath::Cube(1.0f - T);
	}

	float EaseInCubic(float T)
	{
		T = FMath::Clamp(T, 0.0f, 1.0f);
		return T * T * T;
	}

	float EaseInOut(float T)
	{
		T = FMath::Clamp(T, 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	FString FormatNumber(int32 Value)
	{
		return FText::AsNumber(Value).ToString();
	}

	FString FormatCredits(int32 Value)
	{
		return FormatNumber(Value) + TEXT(" CR");
	}

	FString FormatClock(float Seconds)
	{
		const int32 Whole = FMath::Max(0, FMath::FloorToInt(Seconds));
		return FString::Printf(TEXT("%02d:%02d"), Whole / 60, Whole % 60);
	}

	FString FormatDistance(float Centimetres)
	{
		return FString::Printf(TEXT("%dm"), FMath::Max(0, FMath::RoundToInt(Centimetres / 100.0f)));
	}

	const TCHAR* CompassName(float YawDegrees)
	{
		static const TCHAR* Names[] = { TEXT("N"), TEXT("NE"), TEXT("E"), TEXT("SE"), TEXT("S"), TEXT("SW"), TEXT("W"), TEXT("NW") };
		return Names[FMath::RoundToInt(FRotator::ClampAxis(YawDegrees) / 45.0f) % 8];
	}
}

FLinearColor FOutlandsCanvasKit::Tint(const FLinearColor& Color) const
{
	return OutlandsStyle::WithAlpha(Color, Alpha);
}

void FOutlandsCanvasKit::Rect(const FLinearColor& Color, float X, float Y, float Width, float Height) const
{
	if (!Canvas || Width <= 0.0f || Height <= 0.0f || Color.A * Alpha <= 0.001f) return;
	FCanvasTileItem Item(ToScreen(X, Y), FVector2D(Width * S, Height * S), Tint(Color));
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void FOutlandsCanvasKit::Line(const FLinearColor& Color, const FVector2D& A, const FVector2D& B, float Thickness) const
{
	if (!Canvas || Color.A * Alpha <= 0.001f) return;
	Canvas->K2_DrawLine(ToScreen(A.X, A.Y), ToScreen(B.X, B.Y), FMath::Max(1.0f, Thickness * S), Tint(Color));
}

void FOutlandsCanvasKit::Triangle(const FLinearColor& Color, const FVector2D& A, const FVector2D& B, const FVector2D& C) const
{
	if (!Canvas || Color.A * Alpha <= 0.001f) return;
	FCanvasTriangleItem Item(ToScreen(A.X, A.Y), ToScreen(B.X, B.Y), ToScreen(C.X, C.Y), GWhiteTexture);
	Item.SetColor(Tint(Color));
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void FOutlandsCanvasKit::Polygon(const FLinearColor& Color, const FVector2D& Center, float Radius, int32 Sides, float RotationDegrees) const
{
	if (!Canvas || Sides < 3 || Radius <= 0.0f || Color.A * Alpha <= 0.001f) return;
	FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
	Item.TriangleList.Reset();
	const FVector2D C = ToScreen(Center.X, Center.Y);
	const float R = Radius * S;
	const float Start = FMath::DegreesToRadians(RotationDegrees);
	for (int32 Index = 0; Index < Sides; ++Index)
	{
		const float A0 = Start + UE_TWO_PI * Index / Sides;
		const float A1 = Start + UE_TWO_PI * (Index + 1) / Sides;
		FCanvasUVTri Tri;
		Tri.V0_Pos = C;
		Tri.V1_Pos = C + FVector2D(FMath::Cos(A0), FMath::Sin(A0)) * R;
		Tri.V2_Pos = C + FVector2D(FMath::Cos(A1), FMath::Sin(A1)) * R;
		Tri.V0_UV = Tri.V1_UV = Tri.V2_UV = FVector2D::ZeroVector;
		Tri.V0_Color = Tri.V1_Color = Tri.V2_Color = FLinearColor::White;
		Item.TriangleList.Add(Tri);
	}
	Item.SetColor(Tint(Color));
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void FOutlandsCanvasKit::Ring(const FLinearColor& Color, const FVector2D& Center, float Radius, int32 Segments, float Thickness, float StartFraction, float EndFraction) const
{
	if (!Canvas || Segments < 3 || Radius <= 0.0f || EndFraction <= StartFraction) return;
	const int32 First = FMath::Clamp(FMath::FloorToInt(StartFraction * Segments), 0, Segments);
	const int32 Last = FMath::Clamp(FMath::CeilToInt(EndFraction * Segments), 0, Segments);
	for (int32 Index = First; Index < Last; ++Index)
	{
		const float A0 = -UE_HALF_PI + UE_TWO_PI * Index / Segments;
		const float A1 = -UE_HALF_PI + UE_TWO_PI * (Index + 1) / Segments;
		Line(Color, Center + FVector2D(FMath::Cos(A0), FMath::Sin(A0)) * Radius, Center + FVector2D(FMath::Cos(A1), FMath::Sin(A1)) * Radius, Thickness);
	}
}

void FOutlandsCanvasKit::Texture(UTexture* InTexture, float X, float Y, float Width, float Height, const FLinearColor& Color, const FVector2D& UV0, const FVector2D& UV1) const
{
	if (!Canvas || !InTexture || !InTexture->GetResource() || Color.A * Alpha <= 0.001f) return;
	FCanvasTileItem Item(ToScreen(X, Y), InTexture->GetResource(), FVector2D(Width * S, Height * S), UV0, UV1, Tint(Color));
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

FVector2D FOutlandsCanvasKit::Measure(const FString& InText, EOutlandsTextRole Role, float Size) const
{
	if (InText.IsEmpty()) return FVector2D::ZeroVector;
	const float Pixels = FMath::Max(4.0f, Size * S);
	if (OutlandsStyle::HasFonts() && FSlateApplication::IsInitialized())
	{
		return OutlandsStyle::MeasureText(InText, OutlandsStyle::MakeFont(Role, Pixels)) / S;
	}
	if (FallbackFont)
	{
		const float Scale = Pixels / 11.0f;
		return FVector2D(FallbackFont->GetStringSize(*InText) * Scale, FallbackFont->GetStringHeightSize(*InText) * Scale) / S;
	}
	return FVector2D(InText.Len() * Size * 0.6f, Size * 1.3f);
}

FVector2D FOutlandsCanvasKit::Text(const FString& InText, EOutlandsTextRole Role, float Size, const FLinearColor& Color, float X, float Y, EOutlandsTextAlign Align, bool bShadow) const
{
	if (!Canvas || InText.IsEmpty() || Color.A * Alpha <= 0.001f) return FVector2D::ZeroVector;
	const FVector2D Measured = Measure(InText, Role, Size);
	float X0 = X;
	if (Align == EOutlandsTextAlign::Center) X0 -= Measured.X * 0.5f;
	else if (Align == EOutlandsTextAlign::Right) X0 -= Measured.X;
	const float Pixels = FMath::Max(4.0f, Size * S);
	const FLinearColor DrawColor = Tint(Color);
	const FLinearColor Shadow = OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, 0.85f * Alpha * Color.A);
	if (OutlandsStyle::HasFonts() && FSlateApplication::IsInitialized())
	{
		FCanvasTextItem Item(ToScreen(X0, Y), FText::FromString(InText), OutlandsStyle::MakeFont(Role, Pixels), DrawColor);
		if (bShadow) Item.EnableShadow(Shadow, FVector2D(1.0f, 1.0f));
		Canvas->DrawItem(Item);
		return Measured;
	}
	if (FallbackFont)
	{
		FCanvasTextItem Item(ToScreen(X0, Y), FText::FromString(InText), FallbackFont, DrawColor);
		const float Scale = Pixels / 11.0f;
		Item.Scale = FVector2D(Scale, Scale);
		if (bShadow) Item.EnableShadow(Shadow, FVector2D(1.0f, 1.0f));
		Canvas->DrawItem(Item);
	}
	return Measured;
}

float FOutlandsCanvasKit::Wrapped(const FString& InText, EOutlandsTextRole Role, float Size, const FLinearColor& Color, float X, float Y, float Width, float LineHeight) const
{
	TArray<FString> Words;
	InText.ParseIntoArray(Words, TEXT(" "), true);
	FString Row;
	for (const FString& Word : Words)
	{
		const FString Candidate = Row.IsEmpty() ? Word : Row + TEXT(" ") + Word;
		if (!Row.IsEmpty() && Measure(Candidate, Role, Size).X > Width)
		{
			Text(Row, Role, Size, Color, X, Y);
			Y += LineHeight;
			Row = Word;
		}
		else Row = Candidate;
	}
	if (!Row.IsEmpty()) Text(Row, Role, Size, Color, X, Y);
	return Y + LineHeight;
}

void FOutlandsCanvasKit::Panel(float X, float Y, float Width, float Height, const FLinearColor& Accent, const FString& Title, const FLinearColor& Fill) const
{
	Rect(Fill, X, Y, Width, Height);
	Rect(OutlandsStyle::Line, X, Y, Width, 1);
	if (!Title.IsEmpty())
	{
		Rect(OutlandsStyle::Band, X, Y + 1, Width, 18);
		Text(Title, EOutlandsTextRole::Caption, 9.5f, OutlandsStyle::Muted, X + (Accent.A > 0.0f ? 14.0f : 10.0f), Y + 4.5f);
		Rect(OutlandsStyle::Line, X, Y + 19, Width, 1);
	}
	if (Accent.A > 0.0f) Rect(Accent, X, Y, 3, Height);

}

float FOutlandsCanvasKit::KeyCap(const FString& Key, float X, float Y, float Size, const FLinearColor& Fill) const
{
	const float Width = FMath::Max(Size, Measure(Key, EOutlandsTextRole::Header, Size * 0.5f).X + 10.0f);
	Rect(Fill, X, Y, Width, Size);
	Text(Key, EOutlandsTextRole::Header, Size * 0.5f, OutlandsStyle::InkSolid, X + Width * 0.5f, Y + Size * 0.22f, EOutlandsTextAlign::Center, false);
	return Width;
}

void FOutlandsCanvasKit::Bar(float X, float Y, float Width, float Height, float Fraction, const FLinearColor& Color, const FLinearColor& Track) const
{
	Rect(Track, X, Y, Width, Height);
	Rect(Color, X, Y, Width * FMath::Clamp(Fraction, 0.0f, 1.0f), Height);
}
