#pragma once

#include "GameFramework/Info.h"

#include "RylraMeadow.generated.h"

class UInstancedStaticMeshComponent;

/** Native MAWI height samples in the same translated coordinate system as the station.
 * Kept with the level so chart, placement, sound and survival can share the waterline
 * without probing foliage collision or loading editor landscape data at runtime.
 */
UCLASS()
class SALTGAME_API ARylraMeadow : public AInfo
{
	GENERATED_BODY()
public:
	static constexpr int32 Side = 2017;
	static constexpr float Cell = 100.f;
	static constexpr float Width = (Side - 1) * Cell;
	static constexpr float Water = -190.f;
	static FVector Offset() { return FVector(800,-23600,-270); }
	static FVector2D Center() { return FVector2D(Offset()); }
	static const ARylraMeadow* Find(const UWorld* World);

	float Height(double X, double Y) const;
	FVector Bank(const FVector& From) const;
	UFUNCTION(BlueprintPure,Category="Rylra|Terrain") FVector NearestWater(const FVector& From) const { return Bank(From); }
	UFUNCTION(BlueprintPure,Category="Rylra|Terrain") float SurfaceAt(const FVector& Point) const { return Height(Point.X,Point.Y); }
	void PrepareHarvest(const FVector& Here);
	class AOutlandsResourceSite* ResolveFoliageHit(const FHitResult& Hit);
	void PrepareBlast(const FVector& At, float Radius);
	void RestoreHarvest(const TMap<FName,int32>& ResourceUnits);

#if WITH_EDITOR
	bool Bake(TArray<int16>&& Samples);
#endif
private:
	UPROPERTY() TArray<int16> Elevations;
	UPROPERTY() TArray<FVector2f> Edge;
	mutable FVector2D LastQuery = FVector2D(1.e8,1.e8);
	mutable FVector Nearest = FVector::ZeroVector;
	FVector LastSearch = FVector(1.e8,1.e8,0);
	TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Stands;
	void PromoteNearby(const FVector& At, FName Exact = NAME_None, float ExtraRange = 0.f);
};
