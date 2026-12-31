#pragma once

// Owned by WS5 (HUD identity). Compass ticks and screen-space world markers for the
// dealers, extraction, stocked caches and the player's storage/workbench. The set is
// rebuilt at most once per second (or on demand after a loot/market event) and the
// floating world TextRender labels are retired in favour of these markers.

#include "CoreMinimal.h"
#include "Outlands/OutlandsStyle.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class AOutlandsTraderSite;
class UWorld;

enum class EOutlandsMarkerKind : uint8
{
	Dealer,
	Extraction,
	Cache,
	Storage,
	Workbench,
	/** Live raider pawn (WS6 director); drawn as a Warning tick on the compass only. */
	Raider
};

struct FOutlandsHudMarker
{
	TWeakObjectPtr<AActor> Actor;
	FVector Offset = FVector::ZeroVector;
	FLinearColor Color = FLinearColor::White;
	FString Glyph;
	FString Label;
	int32 Priority = 0;
	EOutlandsMarkerKind Kind = EOutlandsMarkerKind::Cache;
	int32 DealerIndex = INDEX_NONE;
	TWeakObjectPtr<AOutlandsTraderSite> Trader;
	/** Current bark line (dealers only), captured at refresh and re-read every frame. */
	FString Bark;
	double BarkShownAt = -100.0;
	float BarkDuration = 4.0f;
	/** True while the dealer's own world-space speech line (WS6, within 22 m) is showing; the HUD bark then yields to it. */
	bool bWorldBarkVisible = false;
	// Per-frame derived values (Update).
	FVector WorldLocation = FVector::ZeroVector;
	float DistanceCm = 0.0f;
	float BearingYaw = 0.0f;
};

/** The HUD's cached marker set plus its compass and world-space drawing. */
class SALTGAME_API FOutlandsHudMarkerSet
{
public:
	/** Rebuilds the set when a second has passed (or bForce); also hides world labels on every non-resource site. Returns true when it rebuilt. */
	bool Refresh(UWorld* World, double Now, bool bForce = false);
	/** Adds a raider pawn (compass tick only); call right after a Refresh that returned true. */
	void AddRaider(AActor* Pawn);
	/** Drops dead actors and recomputes distances/bearings from the viewer location. */
	void Update(const FVector& ViewerLocation, double Now);
	void Invalidate() { LastRefreshAt = -100.0; }

	const TArray<FOutlandsHudMarker>& Get() const { return Markers; }
	int32 Num() const { return Markers.Num(); }
	const FOutlandsHudMarker* Nearest(EOutlandsMarkerKind Kind) const;
	int32 CountOf(EOutlandsMarkerKind Kind) const;
	const FOutlandsHudMarker* FindDealer(int32 DealerIndex) const;
	bool HasRefreshed() const { return LastRefreshAt >= 0.0; }

	/** Marker ticks along the compass strip: X = CenterX + Delta * PixelsPerDegree for |Delta| <= HalfSpan degrees. */
	void DrawCompassTicks(const FOutlandsCanvasKit& Kit, float HeadingYaw, float CenterX, float TickY, float LabelY, float HalfSpanDegrees, float PixelsPerDegree) const;

	struct FWorldDrawParams
	{
		double Now = 0.0;
		/** Camera yaw, used to place markers that are behind the camera on the screen edge. */
		float ViewYaw = 0.0f;
		/** Dealer index pulsing Lantern after a market shift, with the shift time. */
		int32 EventDealerIndex = INDEX_NONE;
		double MarketShiftAt = -100.0;
		/** Markers closer than this fade out as the E prompt takes over (cm). */
		float NearFadeStartCm = 900.0f;
		float NearFadeEndCm = 600.0f;
		float EdgeInset = 48.0f;
		bool bDrawBarks = true;
	};
	/** Projected markers with label and distance, edge-clamped with an arrow when off-screen. */
	void DrawWorldMarkers(const FOutlandsCanvasKit& Kit, const FWorldDrawParams& Params) const;

private:
	void DrawGlyph(const FOutlandsCanvasKit& Kit, const FOutlandsHudMarker& Marker, const FVector2D& Center, float Scale, float Alpha, bool bWithInitial) const;

	TArray<FOutlandsHudMarker> Markers;
	double LastRefreshAt = -100.0;
};
