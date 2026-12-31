#pragma once

#include "GameFramework/Actor.h"
#include "RylraBreakable.generated.h"

class UStaticMeshComponent;
class UGeometryCollection;

/** One independently removable part of the level. Anchors are other parts in
 * the same level. Losing a redundant anchor leaves the part supported. */
UENUM(BlueprintType)
enum class ERylraSurface : uint8
{
	Timber,
	Sheet,
	Masonry,
	Fuel,
	Glass,
	Brush
};

UCLASS()
class SALTGAME_API ARylraBreakable : public AActor
{
	GENERATED_BODY()

public:
	ARylraBreakable();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Field") TObjectPtr<UStaticMeshComponent> Mesh;
	/** Author-assigned key. The actor's transient runtime name is never a save key. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Field") FName PieceId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Field") ERylraSurface Surface = ERylraSurface::Timber;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Field", meta=(ClampMin="1")) float Strength = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Field") TArray<TObjectPtr<ARylraBreakable>> Supports;
	/** Cooked shards are instantiated only at the instant the intact section fails. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Field") TObjectPtr<UGeometryCollection> Fracture;
	UFUNCTION(BlueprintPure, Category="Field") bool IsBroken() const { return IsHidden(); }
	bool HasSupport() const;
	static void PrecacheFractures(UWorld* World);
	void SetBroken(bool bBroken);
	bool ReleaseFracture(const FVector& Contact);
};
