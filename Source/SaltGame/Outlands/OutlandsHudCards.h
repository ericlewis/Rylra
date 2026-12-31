#pragma once

// Owned by WS5 (HUD identity). The two moments players screenshot (run-start title
// card and the counting-up result card over the key art), the extraction hold ring
// with its letterbox, and the damage edge vignette. Pure drawing: no state, no UObjects.

#include "CoreMinimal.h"
#include "Outlands/OutlandsRunTypes.h"
#include "Outlands/OutlandsStyle.h"

class UTexture;

namespace OutlandsHudCards
{
	constexpr float IntroSeconds = 3.5f;
	constexpr float SummarySeconds = 6.0f;
	constexpr float CrossfadeSeconds = 0.6f;

	struct FIntroInfo
	{
		int32 RunNumber = 1;
		int32 DayNumber = 1;
		float RunDurationSeconds = 900.0f;
		int32 GoalCredits = 1200;
		FString Location = TEXT("MEADOW REACH");
	};

	/** Gameplay HUD alpha for a card that holds for Duration seconds and crossfades out over the last CrossfadeSeconds. */
	float HudAlphaForCard(float T, float Duration);
	/** Card alpha: fades in over 0.3 s and out over the final CrossfadeSeconds. */
	float CardAlpha(float T, float Duration);

	/** Cover-fits the key art to the screen with a slow push-in; Zoom 1 = exact cover. */
	void DrawKeyArt(const FOutlandsCanvasKit& Kit, UTexture* KeyArt, const FLinearColor& Tint, float Zoom);
	void DrawIntroCard(const FOutlandsCanvasKit& Kit, UTexture* KeyArt, float T, float Duration, const FIntroInfo& Info);
	void DrawRunSummary(const FOutlandsCanvasKit& Kit, UTexture* KeyArt, const FOutlandsRunSummary& Summary, float T, float Duration, int32 NextDayNumber);
	/** Ring around the crosshair plus countdown digits; Progress 0..1, SecondsHeld drives the letterbox slide. */
	void DrawExtractionHold(const FOutlandsCanvasKit& Kit, float Progress, float HoldSeconds, float SecondsHeld);
	void DrawLetterbox(const FOutlandsCanvasKit& Kit, float Amount);
	/** Four edge bands that fade toward the centre. */
	void DrawEdgeVignette(const FOutlandsCanvasKit& Kit, const FLinearColor& Color, float Strength);
}
