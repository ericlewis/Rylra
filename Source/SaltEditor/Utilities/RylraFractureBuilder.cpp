#include "Utilities/OutlandsWorldBuilder.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "GeometryCollection/GeometryCollection.h"
#include "GeometryCollection/GeometryCollectionClusteringUtility.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionEngineConversion.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

UGeometryCollection* UOutlandsWorldBuilder::MakeFracture(FName AssetName, const TArray<UStaticMesh*>& Shards, const TArray<FTransform>& Transforms)
{
	const FString Name = AssetName.ToString();
	if (!Name.StartsWith(TEXT("GC_")) || !FName::IsValidXName(Name, INVALID_OBJECTNAME_CHARACTERS)
		|| Shards.Num()<2 || Shards.Num()!=Transforms.Num()) return nullptr;
	const FString Path = TEXT("/Game/Rylra/Works/Fractures/") + Name;
	for (int32 I=0; I<Shards.Num(); ++I)
		if (!IsValid(Shards[I]) || Transforms[I].ContainsNaN()) return nullptr;

	const bool bNew = !FPackageName::DoesPackageExist(Path);
	UGeometryCollection* Asset = nullptr;
	if (bNew)
	{
		if (FindPackage(nullptr,*Path)) return nullptr;
		Asset = NewObject<UGeometryCollection>(CreatePackage(*Path), AssetName, RF_Public|RF_Standalone|RF_Transactional);
		for (int32 I=0; I<Shards.Num(); ++I)
		{
			TArray<UMaterialInterface*> Materials;
			for (const FStaticMaterial& Slot : Shards[I]->GetStaticMaterials()) Materials.Add(Slot.MaterialInterface);
			if (!FGeometryCollectionEngineConversion::AppendStaticMesh(Shards[I], Materials, Transforms[I], Asset, false, false))
				return nullptr;
		}
		Asset->InitializeMaterials(false);
		Asset->ReindexMaterialSections();
		if (Asset->GetGeometryCollection()->Transform.Num()!=Shards.Num()) return nullptr;
		FGeometryCollectionClusteringUtility::ClusterAllBonesUnderNewRoot(Asset->GetGeometryCollection().Get());
	}
	else
	{
		// Rebuild derived data only. Never discard an existing authored hierarchy.
		Asset = LoadObject<UGeometryCollection>(nullptr, *(Path + TEXT(".") + Name));
		if (!Asset || Asset->GetGeometryCollection()->Transform.Num()!=Shards.Num()+1) return nullptr;
	}
	Asset->EnableClustering = true;
	Asset->UpdateGeometryDependentProperties();
	const int32 Hulls = Asset->NumElements(FGeometryCollection::ConvexGroup);
	if (Hulls<Shards.Num()) return nullptr;
	Asset->CreateSimulationData();
	Asset->RebuildRenderData();
	Asset->PostEditChange();
	if (bNew) FAssetRegistryModule::AssetCreated(Asset);
	Asset->MarkPackageDirty();
	UE_LOG(LogTemp, Display, TEXT("[Rylra] Authored %s with %d rigid bodies, %d collision hulls"), *Name, Shards.Num(), Hulls);
	return Asset;
}

TArray<FVector> UOutlandsWorldBuilder::ShardPositions(AActor* Actor)
{
	TArray<FVector> Result;
	auto* Body = IsValid(Actor) ? Actor->FindComponentByClass<UGeometryCollectionComponent>() : nullptr;
	if (Body)
	{
		for (const auto& T : Body->GetComponentSpaceTransforms3f())
			Result.Add(Body->GetComponentTransform().TransformPosition(FVector(T.GetLocation())));
	}
	return Result;
}
