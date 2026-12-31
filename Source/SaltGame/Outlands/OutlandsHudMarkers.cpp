#include "Outlands/OutlandsHudMarkers.h"

#include <concepts>

#include "Components/TextRenderComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsSurvivalTypes.h"

namespace OutlandsMarkers
{
	constexpr double RefreshSeconds = 1.0;
	constexpr float BarkFadeInSeconds = 0.2f;
	constexpr float BarkFadeOutSeconds = 0.5f;
	constexpr float MarketPulseSeconds = 8.0f;
	const FName PreviewTag(TEXT("OutlandsPreview"));

	// WS6 may expose the dealer's world-space speech line; probe it so this file survives header churn.
	template <typename T> constexpr bool HasBarkText = requires (const T* Site) { { Site->GetBarkText() } -> std::convertible_to<const USceneComponent*>; };
	template <typename T> bool WorldBarkVisible(const T* Site)
	{
		if constexpr (HasBarkText<T>)
		{
			if (Site) if (const USceneComponent* Text = Site->GetBarkText()) return Text->IsVisible();
		}
		return false;
	}
}

bool FOutlandsHudMarkerSet::Refresh(UWorld* World, double Now, bool bForce)
{
	if (!World) return false;
	if (!bForce && LastRefreshAt >= 0.0 && Now - LastRefreshAt < OutlandsMarkers::RefreshSeconds) return false;
	LastRefreshAt = Now;
	Markers.Reset();
	for (TActorIterator<AOutlandsSite> It(World); It; ++It)
	{
		AOutlandsSite* Site = *It;
		if (!IsValid(Site)) continue;
		// Only the sites this HUD marks lose their floating world text; resource nodes and
		// other workstreams' site subclasses (drop stashes) keep their own presentation.
		const bool bMarked = Site->IsA<AOutlandsTraderSite>() || Site->IsA<AOutlandsExtractionSite>() || Site->IsA<AOutlandsLootSite>();
		if (!bMarked) continue;
		if (!Site->IsMarkerHiddenInGame()) Site->SetMarkerHiddenInGame(true);
		FOutlandsHudMarker Marker;
		Marker.Actor = Site;
		if (AOutlandsTraderSite* Trader = Cast<AOutlandsTraderSite>(Site))
		{
			const int32 Index = FMath::Clamp(Trader->DealerIndex, 0, 2);
			Marker.Kind = EOutlandsMarkerKind::Dealer;
			Marker.DealerIndex = Index;
			Marker.Trader = Trader;
			Marker.Color = OutlandsStyle::DealerAccent[Index];
			const FString Person = Trader->GetDealerPersonName();
			Marker.Glyph = Person.IsEmpty() ? TEXT("?") : Person.Left(1).ToUpper();
			Marker.Label = Trader->GetDealerName().ToUpper();
			Marker.Priority = 3;
			if (AActor* Character = Trader->GetDealerCharacter(); IsValid(Character))
			{
				Marker.Actor = Character;
				Marker.Offset = FVector(0, 0, 210);
			}
			else Marker.Offset = FVector(0, 0, 150);
		}
		else if (Site->IsA<AOutlandsExtractionSite>())
		{
			Marker.Kind = EOutlandsMarkerKind::Extraction;
			Marker.Color = OutlandsStyle::Tide;
			Marker.Label = TEXT("EXTRACTION");
			Marker.Priority = 4;
			Marker.Offset = FVector(0, 0, 150);
		}
		else if (const AOutlandsLootSite* Cache = Cast<AOutlandsLootSite>(Site))
		{
			if (!Cache->IsStocked()) continue;
			Marker.Kind = EOutlandsMarkerKind::Cache;
			Marker.Color = OutlandsStyle::Warning;
			Marker.Label = TEXT("CACHE");
			Marker.Priority = 1;
			Marker.Offset = FVector(0, 0, 95);
		}
		else continue;
		Markers.Add(MoveTemp(Marker));
	}
	for (TActorIterator<AOutlandsBuilding> It(World); It; ++It)
	{
		AOutlandsBuilding* Building = *It;
		if (!IsValid(Building) || Building->IsPreview() || Building->ActorHasTag(OutlandsMarkers::PreviewTag)) continue;
		const EOutlandsBuildPiece Piece = Building->GetRecord().Piece;
		if (Piece != EOutlandsBuildPiece::Storage && Piece != EOutlandsBuildPiece::Workbench) continue;
		FOutlandsHudMarker Marker;
		Marker.Actor = Building;
		Marker.Kind = Piece == EOutlandsBuildPiece::Storage ? EOutlandsMarkerKind::Storage : EOutlandsMarkerKind::Workbench;
		Marker.Color = OutlandsStyle::Paper;
		Marker.Label = Piece == EOutlandsBuildPiece::Storage ? TEXT("STORAGE") : TEXT("WORKBENCH");
		Marker.Priority = 2;
		Marker.Offset = FVector(0, 0, 130);
		Markers.Add(MoveTemp(Marker));
	}
	return true;
}

void FOutlandsHudMarkerSet::AddRaider(AActor* Pawn)
{
	if (!IsValid(Pawn)) return;
	FOutlandsHudMarker Marker;
	Marker.Actor = Pawn;
	Marker.Kind = EOutlandsMarkerKind::Raider;
	Marker.Color = OutlandsStyle::Warning;
	Marker.Label = TEXT("RAIDER");
	Marker.Priority = 0;
	Marker.Offset = FVector(0, 0, 90);
	Markers.Add(MoveTemp(Marker));
}

void FOutlandsHudMarkerSet::Update(const FVector& ViewerLocation, double Now)
{
	for (int32 Index = Markers.Num() - 1; Index >= 0; --Index)
	{
		FOutlandsHudMarker& Marker = Markers[Index];
		AActor* Actor = Marker.Actor.Get();
		if (!IsValid(Actor))
		{
			Markers.RemoveAt(Index);
			continue;
		}
		Marker.WorldLocation = Actor->GetActorLocation() + Marker.Offset;
		const FVector Delta = Marker.WorldLocation - ViewerLocation;
		Marker.DistanceCm = Delta.Size2D();
		Marker.BearingYaw = Delta.Rotation().Yaw;
		if (const AOutlandsTraderSite* Trader = Marker.Trader.Get())
		{
			// WS6 clears GetCurrentBark() itself once GetBarkDuration() has elapsed.
			Marker.Bark = Trader->GetCurrentBark();
			Marker.BarkShownAt = Trader->GetBarkShownAt();
			Marker.BarkDuration = FMath::Max(0.5f, Trader->GetBarkDuration());
			Marker.bWorldBarkVisible = OutlandsMarkers::WorldBarkVisible(Trader);
		}
	}
}

const FOutlandsHudMarker* FOutlandsHudMarkerSet::Nearest(EOutlandsMarkerKind Kind) const
{
	const FOutlandsHudMarker* Best = nullptr;
	for (const FOutlandsHudMarker& Marker : Markers)
		if (Marker.Kind == Kind && (!Best || Marker.DistanceCm < Best->DistanceCm)) Best = &Marker;
	return Best;
}

int32 FOutlandsHudMarkerSet::CountOf(EOutlandsMarkerKind Kind) const
{
	int32 Count = 0;
	for (const FOutlandsHudMarker& Marker : Markers) if (Marker.Kind == Kind) ++Count;
	return Count;
}

const FOutlandsHudMarker* FOutlandsHudMarkerSet::FindDealer(int32 DealerIndex) const
{
	for (const FOutlandsHudMarker& Marker : Markers)
		if (Marker.Kind == EOutlandsMarkerKind::Dealer && Marker.DealerIndex == DealerIndex) return &Marker;
	return nullptr;
}

void FOutlandsHudMarkerSet::DrawGlyph(const FOutlandsCanvasKit& Kit, const FOutlandsHudMarker& Marker, const FVector2D& Center, float Scale, float Alpha, bool bWithInitial) const
{
	const FLinearColor Color = OutlandsStyle::WithAlpha(Marker.Color, Alpha);
	const FLinearColor Shadow = OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, 0.75f * Alpha);
	const FVector2D ShadowOffset(1.0f, 1.0f);
	switch (Marker.Kind)
	{
	case EOutlandsMarkerKind::Dealer:
	{
		const float Radius = 11.0f * Scale;
		Kit.Polygon(Shadow, Center + ShadowOffset, Radius, 20);
		Kit.Polygon(Color, Center, Radius, 20);
		if (bWithInitial)
			Kit.Text(Marker.Glyph, EOutlandsTextRole::Header, 11.0f * Scale, OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, Alpha),
				Center.X, Center.Y - 7.0f * Scale, EOutlandsTextAlign::Center, false);
		break;
	}
	case EOutlandsMarkerKind::Extraction:
	{
		const float Radius = 11.0f * Scale;
		Kit.Polygon(Shadow, Center + ShadowOffset, Radius, 4, 45.0f);
		Kit.Polygon(Color, Center, Radius, 4, 45.0f);
		Kit.Polygon(OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, 0.85f * Alpha), Center, Radius * 0.45f, 4, 45.0f);
		break;
	}
	case EOutlandsMarkerKind::Cache:
	{
		const float Radius = 6.0f * Scale;
		Kit.Polygon(Shadow, Center + ShadowOffset, Radius, 14);
		Kit.Polygon(Color, Center, Radius, 14);
		break;
	}
	case EOutlandsMarkerKind::Raider:
	{
		// Red tick: a tall triangle pointing up, so it reads as a threat and not a destination.
		const float HalfW = 5.0f * Scale, HalfH = 7.0f * Scale;
		Kit.Triangle(Shadow, Center + ShadowOffset + FVector2D(0, -HalfH), Center + ShadowOffset + FVector2D(HalfW, HalfH), Center + ShadowOffset + FVector2D(-HalfW, HalfH));
		Kit.Triangle(Color, Center + FVector2D(0, -HalfH), Center + FVector2D(HalfW, HalfH), Center + FVector2D(-HalfW, HalfH));
		break;
	}
	default:
	{
		const float Half = 6.5f * Scale;
		Kit.Rect(Shadow, Center.X - Half + 1, Center.Y - Half + 1, Half * 2, Half * 2);
		Kit.Rect(Color, Center.X - Half, Center.Y - Half, Half * 2, Half * 2);
		Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, 0.85f * Alpha), Center.X - Half * 0.45f, Center.Y - Half * 0.45f, Half * 0.9f, Half * 0.9f);
		break;
	}
	}
}

void FOutlandsHudMarkerSet::DrawCompassTicks(const FOutlandsCanvasKit& Kit, float HeadingYaw, float CenterX, float TickY, float LabelY, float HalfSpanDegrees, float PixelsPerDegree) const
{
	TArray<const FOutlandsHudMarker*> Sorted;
	for (const FOutlandsHudMarker& Marker : Markers) Sorted.Add(&Marker);
	// Far first so the nearest of any overlapping glyphs draws on top.
	Sorted.Sort([](const FOutlandsHudMarker& A, const FOutlandsHudMarker& B) { return A.DistanceCm > B.DistanceCm; });
	for (const FOutlandsHudMarker* Marker : Sorted)
	{
		const float Delta = FMath::FindDeltaAngleDegrees(HeadingYaw, Marker->BearingYaw);
		if (FMath::Abs(Delta) > HalfSpanDegrees) continue;
		const float X = CenterX + Delta * PixelsPerDegree;
		const float Alpha = 1.0f - FMath::Square(FMath::Abs(Delta) / HalfSpanDegrees);
		DrawGlyph(Kit, *Marker, FVector2D(X, TickY), 0.62f, Alpha, true);
		const bool bRaider = Marker->Kind == EOutlandsMarkerKind::Raider;
		Kit.Text(OutlandsStyle::FormatDistance(Marker->DistanceCm), EOutlandsTextRole::Numeral, 8.5f,
			OutlandsStyle::WithAlpha(bRaider ? OutlandsStyle::Warning : OutlandsStyle::Muted, Alpha), X, LabelY, EOutlandsTextAlign::Center);
	}
}

void FOutlandsHudMarkerSet::DrawWorldMarkers(const FOutlandsCanvasKit& Kit, const FWorldDrawParams& Params) const
{
	if (!Kit.Canvas) return;
	TArray<const FOutlandsHudMarker*> Sorted;
	for (const FOutlandsHudMarker& Marker : Markers) Sorted.Add(&Marker);
	Sorted.Sort([](const FOutlandsHudMarker& A, const FOutlandsHudMarker& B) { return A.DistanceCm > B.DistanceCm; });
	const FVector2D ScreenCenter(Kit.W * 0.5f, Kit.H * 0.5f);
	for (const FOutlandsHudMarker* Marker : Sorted)
	{
		if (Marker->Kind == EOutlandsMarkerKind::Raider) continue;	// compass only
		const FVector Projected = Kit.Canvas->Project(Marker->WorldLocation);
		const bool bBehind = Projected.Z <= 0.0f;
		FVector2D Pos(Projected.X / Kit.S, Projected.Y / Kit.S);
		if (bBehind)
		{
			// Place behind-camera markers on the edge in the direction of their bearing.
			const float Delta = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(Params.ViewYaw, Marker->BearingYaw));
			Pos = ScreenCenter + FVector2D(FMath::Sin(Delta), -FMath::Cos(Delta)) * (Kit.W + Kit.H);
		}
		const float Inset = Params.EdgeInset;
		const bool bOffScreen = bBehind || Pos.X < Inset || Pos.X > Kit.W - Inset || Pos.Y < Inset || Pos.Y > Kit.H - Inset;
		float Alpha = 1.0f;
		if (!bOffScreen && Marker->DistanceCm < Params.NearFadeStartCm)
			Alpha = FMath::Clamp((Marker->DistanceCm - Params.NearFadeEndCm) / FMath::Max(1.0f, Params.NearFadeStartCm - Params.NearFadeEndCm), 0.0f, 1.0f);
		// A dealer bark stays readable at the stall, where the glyph itself has faded for the E prompt.
		const float BarkAge = static_cast<float>(Params.Now - Marker->BarkShownAt);
		// Up close the dealer speaks in world space (WS6's line); at range the marker carries the words.
		const bool bBark = Params.bDrawBarks && !bOffScreen && Marker->Kind == EOutlandsMarkerKind::Dealer && !Marker->Bark.IsEmpty()
			&& !Marker->bWorldBarkVisible && BarkAge >= 0.0f && BarkAge < Marker->BarkDuration;
		if (Alpha <= 0.01f && !bBark) continue;
		const float Scale = FMath::Clamp(1.4f - Marker->DistanceCm / 12000.0f, 0.55f, 1.0f);
		const FString Distance = OutlandsStyle::FormatDistance(Marker->DistanceCm);
		if (bOffScreen)
		{
			// Clamp to the inset rectangle along the ray from the screen centre and point an arrow outward.
			FVector2D Dir = Pos - ScreenCenter;
			if (Dir.IsNearlyZero()) Dir = FVector2D(0, -1);
			Dir.Normalize();
			const float HalfW = Kit.W * 0.5f - Inset;
			const float HalfH = Kit.H * 0.5f - Inset;
			const float TX = FMath::Abs(Dir.X) > KINDA_SMALL_NUMBER ? HalfW / FMath::Abs(Dir.X) : BIG_NUMBER;
			const float TY = FMath::Abs(Dir.Y) > KINDA_SMALL_NUMBER ? HalfH / FMath::Abs(Dir.Y) : BIG_NUMBER;
			const FVector2D Edge = ScreenCenter + Dir * FMath::Min(TX, TY);
			const float EdgeAlpha = 0.85f;
			const FVector2D Tip = Edge + Dir * 16.0f;
			const FVector2D Side(-Dir.Y, Dir.X);
			Kit.Triangle(OutlandsStyle::WithAlpha(OutlandsStyle::InkSolid, 0.7f * EdgeAlpha), Tip + FVector2D(1, 1), Edge + Side * 6.0f + FVector2D(1, 1), Edge - Side * 6.0f + FVector2D(1, 1));
			Kit.Triangle(OutlandsStyle::WithAlpha(Marker->Color, EdgeAlpha), Tip, Edge + Side * 6.0f, Edge - Side * 6.0f);
			DrawGlyph(Kit, *Marker, Edge - Dir * 10.0f, 0.7f, EdgeAlpha, true);
			const FVector2D LabelPos = Edge - Dir * 26.0f;
			Kit.Text(Distance, EOutlandsTextRole::Numeral, 9.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Paper, EdgeAlpha),
				FMath::Clamp(LabelPos.X, Inset, Kit.W - Inset), FMath::Clamp(LabelPos.Y - 6.0f, Inset, Kit.H - Inset), EOutlandsTextAlign::Center);
			continue;
		}
		// Market-shift pulse around the event dealer.
		if (Marker->Kind == EOutlandsMarkerKind::Dealer && Marker->DealerIndex == Params.EventDealerIndex &&
			Params.Now - Params.MarketShiftAt < OutlandsMarkers::MarketPulseSeconds)
		{
			const float Age = static_cast<float>(Params.Now - Params.MarketShiftAt);
			const float Phase = FMath::Fmod(Age, 1.2f) / 1.2f;
			const float PulseAlpha = (1.0f - Phase) * (1.0f - Age / OutlandsMarkers::MarketPulseSeconds) * Alpha;
			Kit.Ring(OutlandsStyle::WithAlpha(OutlandsStyle::Lantern, PulseAlpha), Pos, (14.0f + Phase * 16.0f) * Scale, 24, 1.5f);
		}
		const float LabelSize = 9.5f * FMath::Max(Scale, 0.8f);
		float Y = Pos.Y + 14.0f * Scale;
		if (Alpha > 0.01f)
		{
			DrawGlyph(Kit, *Marker, Pos, Scale, Alpha, true);
			const FLinearColor LabelColor = OutlandsStyle::WithAlpha(OutlandsStyle::Paper, Alpha);
			Kit.Text(Marker->Label, EOutlandsTextRole::Caption, LabelSize, LabelColor, Pos.X, Y, EOutlandsTextAlign::Center);
			Y += LabelSize * 1.35f;
			Kit.Text(Distance, EOutlandsTextRole::Numeral, LabelSize, OutlandsStyle::WithAlpha(Marker->Color, Alpha), Pos.X, Y, EOutlandsTextAlign::Center);
			Y += LabelSize * 1.5f;
		}
		if (bBark)
		{
			// Fade on the bark's own clock (in 0.2 s, out over the last 0.5 s), independent of the glyph's near fade.
			const float BarkAlpha = FMath::Clamp((Marker->BarkDuration - BarkAge) / OutlandsMarkers::BarkFadeOutSeconds, 0.0f, 1.0f)
				* OutlandsStyle::EaseOutCubic(BarkAge / OutlandsMarkers::BarkFadeInSeconds);
			const FVector2D Size = Kit.Measure(Marker->Bark, EOutlandsTextRole::Body, 12.0f);
			const float Width = FMath::Min(Size.X + 20.0f, 360.0f);
			const float BarkX = FMath::Clamp(Pos.X, Inset + Width * 0.5f, Kit.W - Inset - Width * 0.5f);
			Kit.Rect(OutlandsStyle::WithAlpha(OutlandsStyle::Ink, BarkAlpha), BarkX - Width * 0.5f, Y, Width, 22);
			Kit.Rect(OutlandsStyle::WithAlpha(Marker->Color, BarkAlpha), BarkX - Width * 0.5f, Y, 2, 22);
			Kit.Text(Marker->Bark, EOutlandsTextRole::Body, 12.0f, OutlandsStyle::WithAlpha(OutlandsStyle::Paper, BarkAlpha), BarkX + 1.0f, Y + 3.5f, EOutlandsTextAlign::Center);
		}
	}
}
