#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "OutlandsWorldBuilder.generated.h"

class ALandscape;
class UMaterialInterface;
class UStaticMesh;
class UGeometryCollection;
class USkeletalMesh;

/** Editor-only construction helpers for the reproducible coastal survival map. */
UCLASS()
class SALTEDITOR_API UOutlandsWorldBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Refresh cached UI previews after replacing a shared menu texture. */
	UFUNCTION(BlueprintCallable, Category = "Rylra|Menu")
	static bool RefreshMenuThumbnail(UObject* Asset);

	/** Height in centimeters; shared by terrain generation and scenery placement. */
	UFUNCTION(BlueprintPure, Category = "Outlands|World")
	static double CoastalHeight(double X, double Y);

	/** Inspect the native Meadow Forest heightfield in centimetres before siting the works. */
	UFUNCTION(BlueprintCallable, Category = "Rylra|World")
	static bool SurveyMeadow(ALandscape* Terrain);

	/** Grade the industrial pad in Rylra's private copy of MAWI's map. */
	UFUNCTION(BlueprintCallable, Category = "Rylra|World")
	static bool GradeMeadow(ALandscape* Terrain);

	/** Mask landscape grass and remove undergrowth only beneath the field depot pads. */
	UFUNCTION(BlueprintCallable, Category = "Rylra|World")
	static bool ClearMeadowAprons(ALandscape* Terrain, const TArray<FVector>& Centers);

	/** Bake the field chart and water query data and stream the actual forest as a sublevel. */
	UFUNCTION(BlueprintCallable, Category = "Rylra|World")
	static bool LinkMeadow();

	/** Assemble a collection of separately modelled shards. Coordinates are local to the intact piece. */
	UFUNCTION(BlueprintCallable, Category = "Rylra|World")
	static UGeometryCollection* MakeFracture(FName AssetName, const TArray<UStaticMesh*>& Shards, const TArray<FTransform>& Transforms);

	/** Read back the simulated particle positions for the destruction playtest. */
	UFUNCTION(BlueprintCallable, Category = "Rylra|World")
	static TArray<FVector> ShardPositions(AActor* Actor);

	/** Keep just the skinned forearms from a local copy of the modular shirt. */
	UFUNCTION(BlueprintCallable, Category = "Rylra|World")
	static bool BakeFirstPersonSleeves(USkeletalMesh* Stock, USkeletalMesh* View);

	/** Create a 630m native landscape. Refuses worlds that already contain one. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|World")
	static ALandscape* CreateCoastalLandscape(UMaterialInterface* Material);

	/** Save instanced vegetation as native scene components in the current map. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|World")
	static AActor* CreateVegetationInstances(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, const FString& Label, float CullDistance);

	/** Bake a completed reduced render LOD0 into an Outlands nature asset's source. Original glTF stays untouched. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|World")
	static bool BakeGeneratedFoliageLodZero(UStaticMesh* Mesh, const TArray<float>& LodRatios);

	/**
	 * WS1 atmosphere: a flat, Z-up tessellated grid (QuadsX x QuadsY quads, Size cm, centred on the origin, UV0 0..1)
	 * for the near-shore swell material's world position offset. No collision, Nanite off, one LOD. Refuses paths outside
	 * /Game/Outlands/ and an existing asset at AssetPath that is not an unmarked grid of this builder. Returns the unsaved mesh.
	 */
	UFUNCTION(BlueprintCallable, Category = "Outlands|World")
	static UStaticMesh* CreateOceanGrid(int32 QuadsX, int32 QuadsY, FVector2D Size, const FString& AssetPath);
};
