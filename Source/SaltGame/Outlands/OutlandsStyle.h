#pragma once

// Shared palette, type and layout for the Canvas HUD and Slate trading window.

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Outlands/OutlandsRunTypes.h"

class UCanvas;
class UFont;
class UTexture;

enum class EOutlandsTextRole : uint8
{
	Display,
	Header,
	Numeral,
	Body,		// Noto Sans regular
	Caption,	// Noto Sans bold
	Field		// Roboto Bold Condensed, shared with titles and numbers
};

enum class EOutlandsTextAlign : uint8 { Left, Center, Right };

namespace OutlandsStyle
{
	// Shared by the heading tape, chart pin and optional nearby-site markers.
	inline constexpr float CompassHalfAngle = 50.0f;
	inline constexpr float CompassUnitsPerDegree = 6.25f;

	// --- Palette ---
	extern const FLinearColor Ink;			// translucent panel fill
	extern const FLinearColor InkSolid;		// opaque ink for cards, shadows and key caps
	extern const FLinearColor Band;			// panel title band
	extern const FLinearColor Cell;			// unselected list cell
	extern const FLinearColor CellSelected;	// selected list cell
	extern const FLinearColor Line;			// hairline
	extern const FLinearColor Paper;		// primary text
	extern const FLinearColor Muted;		// secondary text
	extern const FLinearColor Lantern;		// accent: lantern amber
	extern const FLinearColor Tide;			// dealer 1 accent
	extern const FLinearColor Grove;		// dealer 2 accent
	extern const FLinearColor Yard;			// dealer 0 accent
	extern const FLinearColor Ready;		// affordable / gain
	extern const FLinearColor Warning;		// danger / shortage
	extern const FLinearColor DealerAccent[3];	// 0 Yard/Mara, 1 Tide/Rook, 2 Grove/Vale
	const FLinearColor& NoticeAccent(EOutlandsNoticeKind Kind);
	FLinearColor WithAlpha(const FLinearColor& Color, float Alpha);
	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float Alpha);

	// --- Fonts. The HUD owns the UFont references (UPROPERTY) and registers them here. ---
	UFont* CreateFieldFont(UObject* Owner);
	UFont* LoadNotoSans();
	void SetFonts(UFont* Condensed, UFont* NotoSans);
	bool HasFonts();
	/** Slate font for a role; falls back to the core style font when the project fonts are unavailable. */
	FSlateFontInfo MakeFont(EOutlandsTextRole Role, float Size, bool bInkOutline = false);
	/** Pixel size of Text at this font, via the Slate measure service, or an estimate without Slate. */
	FVector2D MeasureText(const FString& Text, const FSlateFontInfo& Font);

	// --- Easing and formatting ---
	float EaseOutCubic(float T);
	float EaseInCubic(float T);
	float EaseInOut(float T);
	FString FormatNumber(int32 Value);				// 1,240
	FString FormatCredits(int32 Value);				// 1,240 CR
	FString FormatClock(float Seconds);				// 12:34
	FString FormatDistance(float Centimetres);		// 138m
	const TCHAR* CompassName(float YawDegrees);		// N, NE, ...
}

/**
 * Canvas drawing kit. Coordinates are in a 1440x900 design space scaled by S; every
 * colour is multiplied by Alpha so whole surfaces can crossfade.
 */
struct SALTGAME_API FOutlandsCanvasKit
{
	UCanvas* Canvas = nullptr;
	float S = 1.0f;
	float W = 1440.0f;
	float H = 900.0f;
	float Alpha = 1.0f;
	UFont* FallbackFont = nullptr;

	FVector2D ToScreen(float X, float Y) const { return FVector2D(X * S, Y * S); }
	FLinearColor Tint(const FLinearColor& Color) const;

	void Rect(const FLinearColor& Color, float X, float Y, float Width, float Height) const;
	void Line(const FLinearColor& Color, const FVector2D& A, const FVector2D& B, float Thickness = 1.0f) const;
	void Triangle(const FLinearColor& Color, const FVector2D& A, const FVector2D& B, const FVector2D& C) const;
	/** Regular polygon (diamond = 4 sides rotated 45 degrees). Radius in design units. */
	void Polygon(const FLinearColor& Color, const FVector2D& Center, float Radius, int32 Sides, float RotationDegrees = 0.0f) const;
	void Ring(const FLinearColor& Color, const FVector2D& Center, float Radius, int32 Segments, float Thickness, float StartFraction = 0.0f, float EndFraction = 1.0f) const;
	void Texture(UTexture* InTexture, float X, float Y, float Width, float Height, const FLinearColor& Color,
		const FVector2D& UV0 = FVector2D::ZeroVector, const FVector2D& UV1 = FVector2D::UnitVector) const;

	/** Draws shadowed text; Size is the design-space font size. Returns the drawn size in design units. */
	FVector2D Text(const FString& Text, EOutlandsTextRole Role, float Size, const FLinearColor& Color, float X, float Y,
		EOutlandsTextAlign Align = EOutlandsTextAlign::Left, bool bShadow = true) const;
	FVector2D Measure(const FString& Text, EOutlandsTextRole Role, float Size) const;
	/** Word-wraps Text inside Width; returns the Y below the last line. */
	float Wrapped(const FString& Text, EOutlandsTextRole Role, float Size, const FLinearColor& Color, float X, float Y, float Width, float LineHeight) const;

	/** The panel treatment: ink fill, hairline, optional accent bar, optional title band with rivets. */
	void Panel(float X, float Y, float Width, float Height, const FLinearColor& Accent = FLinearColor::Transparent,
		const FString& Title = FString(), const FLinearColor& Fill = OutlandsStyle::Ink) const;
	/** Key cap for prompts: a lantern square with an ink glyph. Returns its width. */
	float KeyCap(const FString& Key, float X, float Y, float Size = 22.0f, const FLinearColor& Fill = OutlandsStyle::Lantern) const;
	/** Thin progress bar with a track. */
	void Bar(float X, float Y, float Width, float Height, float Fraction, const FLinearColor& Color, const FLinearColor& Track = OutlandsStyle::Line) const;
};
