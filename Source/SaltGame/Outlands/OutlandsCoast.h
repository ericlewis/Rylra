#pragma once

// One terrain definition for the landscape builder, field chart and shoreline gameplay.

#include "CoreMinimal.h"

namespace OutlandsCoast
{
	// Gameplay queries use the loaded meadow bathymetry when present. The original
	// coastal map keeps its analytic shoreline and independent save.
	float WaterLevel(const UWorld* World);
	bool IsWater(const UWorld* World, const FVector& Point);
	FVector NearestBank(const UWorld* World, const FVector& Point);
	float DistanceToBank(const UWorld* World, const FVector& Point);

	/** Height (Z, cm) of the ocean plane. Landscape below this is under water. */
	constexpr float SeaLevelZ = -65.0f;

	/** Half-width of the authored coast along X (cm). */
	constexpr float HalfExtentX = 31500.0f;

	/** World Y of the shoreline at world X: land lies at Y < ShoreY(X), sea at Y > ShoreY(X). */
	inline float ShoreY(float X)
	{
		return 7200.0f + 1800.0f * FMath::Sin(X / 6200.0f) + 450.0f * FMath::Sin(X / 1800.0f);
	}

	/** True when the point is seaward of the shoreline. */
	inline bool IsSeaward(const FVector& Location)
	{
		return Location.Y > ShoreY(static_cast<float>(Location.X));
	}

	/** Nearest point on the shoreline (at sea level), sampled every 250 cm across the coast. */
	inline FVector NearestShorePoint(const FVector& From)
	{
		FVector Best(0.0f, ShoreY(0.0f), SeaLevelZ);
		float BestDistance = TNumericLimits<float>::Max();
		for (float X = -HalfExtentX; X <= HalfExtentX; X += 250.0f)
		{
			const FVector Candidate(X, ShoreY(X), SeaLevelZ);
			const float Distance = static_cast<float>(FVector::DistSquared(From, Candidate));
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Best = Candidate;
			}
		}
		return Best;
	}

	/** Signed 2D distance to the shoreline: positive inland, negative out to sea. */
	inline float DistanceToShore(const FVector& From)
	{
		const FVector Shore = NearestShorePoint(From);
		const float Distance = FVector::Dist2D(From, Shore);
		return IsSeaward(From) ? -Distance : Distance;
	}

	inline double CoastalHeight(double X, double Y)
	{
		const double Shore = 7200.0 + 1800.0 * FMath::Sin(X / 6200.0) + 450.0 * FMath::Sin(X / 1800.0);
		const double Inland = Shore - Y;
		if (Inland < 0.0)
		{
			return -100.0 - FMath::Min(2800.0, -Inland * 0.23);
		}
		const double Hills = 950.0 + 750.0 * FMath::Sin(X / 5400.0) * FMath::Cos(Y / 6700.0)
			+ 340.0 * FMath::Sin((X + Y) / 2500.0) + 150.0 * FMath::Sin(X / 900.0) * FMath::Cos(Y / 1100.0);
		const double BackCountry = FMath::SmoothStep(10500.0, 28000.0, FMath::Sqrt(X * X + Y * Y)) * 3400.0;
		double Height = -100.0 + FMath::SmoothStep(0.0, 4800.0, Inland) * (Hills + BackCountry);
		// A 100m buildable basin opens directly onto the trading yard and coast.
		const double BasinRadius = FMath::Sqrt(FMath::Square(X + 500.0) + FMath::Square(Y + 1100.0));
		Height *= FMath::SmoothStep(4800.0, 10000.0, BasinRadius);
		// A gentle north/south track connects the forest to the yard.
		const double TrackX = -1600.0 + 850.0 * FMath::Sin(Y / 4700.0);
		const double TrackBlend = 1.0 - FMath::SmoothStep(240.0, 950.0, FMath::Abs(X - TrackX));
		const double TrackHeight = FMath::Max(0.0, (-Y - 4500.0) * 0.075);
		if (Y < -3500.0)
		{
			Height = FMath::Lerp(Height, TrackHeight, TrackBlend * (1.0 - FMath::SmoothStep(22000.0, 29000.0, -Y)));
		}
		// Keep the dedicated southern construction meadow completely level.
		const double ClearingRadius = FMath::Sqrt(FMath::Square(X + 2800.0) + FMath::Square(Y + 4900.0));
		Height *= FMath::SmoothStep(1500.0, 2300.0, ClearingRadius);
		return Height;
	}
}
