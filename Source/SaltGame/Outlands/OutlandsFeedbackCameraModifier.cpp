#include "Outlands/OutlandsFeedbackCameraModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Scene.h"
#include "GameFramework/Pawn.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsFeedbackCameraModifier)

UOutlandsFeedbackCameraModifier::UOutlandsFeedbackCameraModifier(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Applied after UOutlandsDrugCameraModifier (200) so the feedback grade sits on top of a trip.
	Priority = 210;
	AlphaInTime = 0.0f;
	AlphaOutTime = 0.0f;
}

bool UOutlandsFeedbackCameraModifier::HasEffect() const
{
	return !FMath::IsNearlyEqual(Saturation, 1.0f, 0.001f) || Vignette > 0.001f || Fringe > 0.001f ||
		!FMath::IsNearlyZero(FovOffset, 0.001f) ||
		!FMath::IsNearlyEqual(ColorGain.R, 1.0f, 0.001f) || !FMath::IsNearlyEqual(ColorGain.G, 1.0f, 0.001f) ||
		!FMath::IsNearlyEqual(ColorGain.B, 1.0f, 0.001f);
}

void UOutlandsFeedbackCameraModifier::ResetToNeutral()
{
	Saturation = 1.0f;
	Vignette = 0.0f;
	ColorGain = FLinearColor::White;
	FovOffset = 0.0f;
	Fringe = 0.0f;
}

bool UOutlandsFeedbackCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	if (!ViewedPawn.IsValid() || GetViewTarget() != ViewedPawn.Get()) return false;
	UpdateAlpha(DeltaTime);
	if (!HasEffect()) return false;
	if (!FMath::IsNearlyZero(FovOffset))
		InOutPOV.FOV = FMath::Clamp(InOutPOV.FOV + FovOffset * Alpha, 5.0f, 170.0f);
	FPostProcessSettings Settings;
	bool bAny = false;
	if (!FMath::IsNearlyEqual(Saturation, 1.0f, 0.001f))
	{
		Settings.bOverride_ColorSaturation = true;
		Settings.ColorSaturation = FVector4(Saturation, Saturation, Saturation, 1.0f);
		bAny = true;
	}
	if (Vignette > 0.001f)
	{
		Settings.bOverride_VignetteIntensity = true;
		Settings.VignetteIntensity = Vignette;
		bAny = true;
	}
	if (!FMath::IsNearlyEqual(ColorGain.R, 1.0f, 0.001f) || !FMath::IsNearlyEqual(ColorGain.G, 1.0f, 0.001f) ||
		!FMath::IsNearlyEqual(ColorGain.B, 1.0f, 0.001f))
	{
		Settings.bOverride_ColorGain = true;
		Settings.ColorGain = FVector4(ColorGain.R, ColorGain.G, ColorGain.B, 1.0f);
		bAny = true;
	}
	if (Fringe > 0.001f)
	{
		Settings.bOverride_SceneFringeIntensity = true;
		Settings.SceneFringeIntensity = Fringe;
		bAny = true;
	}
	if (bAny && CameraOwner) CameraOwner->AddCachedPPBlend(Settings, Alpha);
	return false;
}
