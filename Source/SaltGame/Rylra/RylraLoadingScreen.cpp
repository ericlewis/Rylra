#include "Rylra/RylraLoadingScreen.h"

#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElementTypes.h"
#include "Rylra/RylraCoopSession.h"
#include "Styling/CoreStyle.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraLoadingScreen)

void URylraLoadingScreen::NativeConstruct()
{
	Super::NativeConstruct();
	// A loading screen can appear before a player controller or level exists.
	if (const UGameInstance* Game = GetTypedOuter<UGameInstance>())
	{
		if (const auto* Session = Game->GetSubsystem<URylraCoopSession>())
			Hint = Session->LoadingHint();
	}
	if (UTexture2D* Image = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Rylra/FieldUI/T_MeadowApproach.T_MeadowApproach")))
	{
		Approach.SetResourceObject(Image);
		Approach.SetImageSize(FVector2f(Image->GetSizeX(), Image->GetSizeY()));
	}
	ForceVolatile(true);
}

int32 URylraLoadingScreen::NativePaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const
{
	const FVector2f Size(Geometry.GetLocalSize());
	if (Size.X <= 0 || Size.Y <= 0) return Layer;

	const auto Box = [&](FVector2f At, FVector2f Extent, const FLinearColor& Tint)
	{
		FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At)),
			FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Tint);
	};
	const FLinearColor Ink(.006f, .012f, .014f);
	const FLinearColor Sand(1.f, .61f, .21f);
	const FLinearColor Paper(.96f, .95f, .87f);
	Box(FVector2f::ZeroVector, Size, Ink);
	if (Approach.GetResourceObject())
	{
		const FVector2f Source(Approach.GetImageSize());
		const FVector2f Cover = Source * FMath::Max(Size.X/Source.X, Size.Y/Source.Y);
		FSlateDrawElement::MakeBox(Elements, ++Layer,
			Geometry.ToPaintGeometry(Cover, FSlateLayoutTransform((Size-Cover)*.5f)), &Approach);
	}
	FSlateDrawElement::MakeGradient(Elements, ++Layer, Geometry.ToPaintGeometry(), {
		FSlateGradientStop(FVector2f(0, Size.Y*.32f), Ink.CopyWithNewOpacity(0.f)),
		FSlateGradientStop(FVector2f(0, Size.Y*.75f), Ink.CopyWithNewOpacity(.63f)),
		FSlateGradientStop(FVector2f(0, Size.Y), Ink.CopyWithNewOpacity(.98f))
	}, Orient_Horizontal);

	// Scale the typography independently of the full-bleed landscape.
	const float S = FMath::Min(Size.X/1600.f, Size.Y/900.f);
	const auto Label = [&](FVector2f At, const FText& Text, const FName Face, float Points, int32 Spacing, FLinearColor Color)
	{
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Face, Points*S);
		Font.LetterSpacing = Spacing;
		FSlateDrawElement::MakeText(Elements, Layer, Geometry.ToPaintGeometry(Size-At, FSlateLayoutTransform(At)),
			Text, Font, ESlateDrawEffect::None, Color);
	};
	++Layer;
	const FVector2f Title = Size - FVector2f(754, 326)*S;
	Box(Title + FVector2f(5, 13)*S, FVector2f(54, 4)*S, Sand);
	Label(Title + FVector2f(78, 0)*S, INVTEXT("RYLRA"), TEXT("Bold"), 18, 380, Sand);
	Label(Title + FVector2f(0, 32)*S, INVTEXT("SALT REACH"), TEXT("Black"), 79, 14, Paper);

	const float Foot = Size.Y - 105*S;
	Box({80*S, Foot}, {Size.X-160*S, FMath::Max(1.f,S)}, Paper.CopyWithNewOpacity(.36f));
	Label({80*S, Foot + 28*S}, Hint, TEXT("Regular"), 18, 0, Paper);
	Label({Size.X-275*S, Foot+31*S}, NSLOCTEXT("Rylra","Loading","LOADING"), TEXT("Bold"), 15, 140, Paper);
	// Indicate activity without claiming a percentage during synchronous map loads.
	const int32 Active = FMath::FloorToInt(FMath::Fmod(FPlatformTime::Seconds(), .9) / .3);
	for (int32 i = 0; i < 3; ++i)
		Box({Size.X-(124-i*17)*S, Foot+36*S}, FVector2f(10, 14)*S, Sand.CopyWithNewOpacity(i==Active ? 1.f : .34f));
	return Layer;
}
