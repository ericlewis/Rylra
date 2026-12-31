#include "Utilities/OutlandsWorldBuilder.h"

#include "AssetCompilingManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeDataAccess.h"
#include "LandscapeEdit.h"
#include "LandscapeInfo.h"
#include "Misc/FileHelper.h"
#include "Misc/App.h"
#include "Misc/ObjectThumbnail.h"
#include "ObjectTools.h"
#include "Misc/Paths.h"
#include "MeshDescription.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

#include "Outlands/OutlandsCoast.h"

bool UOutlandsWorldBuilder::RefreshMenuThumbnail(UObject* Asset)
{
	if (!IsValid(Asset) || !FApp::CanEverRender() ||
		!Asset->GetOutermost()->GetName().StartsWith(TEXT("/Game/UI/"))) return false;

	// Saving a widget can reuse its old thumbnail when only a referenced
	// texture changed. Render the current material before saving its users.
	FAssetCompilingManager::Get().FinishAllCompilation();
	const FObjectThumbnail* Thumbnail = ThumbnailTools::GenerateThumbnailForObjectToSaveToDisk(Asset);
	return Thumbnail && !Thumbnail->IsEmpty();
}

double UOutlandsWorldBuilder::CoastalHeight(double X, double Y)
{
	return OutlandsCoast::CoastalHeight(X,Y);
}

bool UOutlandsWorldBuilder::SurveyMeadow(ALandscape* Terrain)
{
	ULandscapeInfo* Info = Terrain ? Terrain->GetLandscapeInfo() : nullptr;
	FIntRect Bounds;
	if (!Info || !Info->GetLandscapeExtent(Bounds) || Bounds.Size() != FIntPoint(2016,2016)) return false;
	const int32 Samples = Bounds.Width()+1;
	TArray<uint16> Data;
	Data.SetNumZeroed(Samples*Samples);
	FLandscapeEditDataInterface Surface(Info,FGuid(),false);
	Surface.GetHeightDataFast(Bounds.Min.X,Bounds.Min.Y,Bounds.Max.X,Bounds.Max.Y,Data.GetData(),Samples);
	const FVector Offset = Terrain->GetActorLocation();
	const FVector Scale = Terrain->GetActorScale3D();
	UE_LOG(LogTemp,Display,TEXT("Meadow terrain %s, origin %s, scale %s, %d layers"),*Bounds.ToString(),*Offset.ToString(),*Scale.ToString(),Terrain->GetEditLayers().Num());
	TArray<int16> Elevation;
	Elevation.Reserve(Data.Num());
	for (const uint16 Sample : Data)
	{
		Elevation.Add(FMath::RoundToInt32(Offset.Z+Scale.Z*LandscapeDataAccess::GetLocalHeight(Sample)));
	}
	const FString Path = FPaths::ProjectSavedDir()/TEXT("Horizon/MeadowHeight.i16");
	return FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(Elevation.GetData()),Elevation.Num()*sizeof(int16)),*Path);
}

ALandscape* UOutlandsWorldBuilder::CreateCoastalLandscape(UMaterialInterface* Material)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World || !Material)
	{
		return nullptr;
	}
	if (TActorIterator<ALandscape> It(World); It)
	{
		UE_LOG(LogTemp, Error, TEXT("Coastal builder refuses to create a second landscape."));
		return nullptr;
	}
	constexpr int32 Resolution = 505;
	constexpr double Spacing = 125.0;
	constexpr double HalfSize = (Resolution - 1) * Spacing * 0.5;
	constexpr double ZScale = 64.0;
	TArray<uint16> Heights;
	Heights.SetNumUninitialized(Resolution * Resolution);
	for (int32 Y = 0; Y < Resolution; ++Y)
	{
		for (int32 X = 0; X < Resolution; ++X)
		{
			const double Height = CoastalHeight(X * Spacing - HalfSize, Y * Spacing - HalfSize);
			Heights[Y * Resolution + X] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0 + Height * 128.0 / ZScale), 0, 65535));
		}
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags |= RF_Transactional;
	ALandscape* Landscape = World->SpawnActor<ALandscape>(FVector(-HalfSize, -HalfSize, 0.0), FRotator::ZeroRotator, SpawnParameters);
	Landscape->SetActorLabel(TEXT("CoastalLandscape_630m"));
	Landscape->SetFolderPath(TEXT("Outlands/Landscape"));
	Landscape->LandscapeMaterial = Material;
	Landscape->SetActorScale3D(FVector(Spacing, Spacing, ZScale));
	Landscape->StaticLightingLOD = 0;
	TMap<FGuid, TArray<uint16>> HeightLayers;
	HeightLayers.Add(FGuid(), MoveTemp(Heights));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayers;
	MaterialLayers.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());
	Landscape->Import(FGuid::NewGuid(), 0, 0, Resolution - 1, Resolution - 1, 1, 63,
		HeightLayers, TEXT(""), MaterialLayers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	if (ULandscapeInfo* Info = Landscape->GetLandscapeInfo())
	{
		Info->UpdateLayerInfoMap(Landscape);
	}
	Landscape->MarkPackageDirty();
	return Landscape;
}

AActor* UOutlandsWorldBuilder::CreateVegetationInstances(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, const FString& Label, float CullDistance)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World || !Mesh || Transforms.IsEmpty())
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags |= RF_Transactional;
	AActor* Actor = World->SpawnActor<AActor>(SpawnParameters);
	Actor->SetActorLabel(Label);
	Actor->SetFolderPath(TEXT("Outlands/Vegetation"));
	USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"), RF_Transactional);
	Root->SetMobility(EComponentMobility::Static);
	Actor->SetRootComponent(Root);
	Actor->AddInstanceComponent(Root);
	Root->RegisterComponent();
	UHierarchicalInstancedStaticMeshComponent* Instances = NewObject<UHierarchicalInstancedStaticMeshComponent>(Actor, TEXT("Vegetation"), RF_Transactional);
	Instances->SetMobility(EComponentMobility::Static);
	Instances->SetupAttachment(Root);
	Instances->SetStaticMesh(Mesh);
	Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instances->SetCullDistances(FMath::RoundToInt(CullDistance * 0.8f), FMath::RoundToInt(CullDistance));
	Actor->AddInstanceComponent(Instances);
	Instances->RegisterComponent();
	Instances->AddInstances(Transforms, false, false);
	Actor->MarkPackageDirty();
	return Actor;
}

bool UOutlandsWorldBuilder::BakeGeneratedFoliageLodZero(UStaticMesh* Mesh, const TArray<float>& LodRatios)
{
	if (!Mesh || Mesh->GetNumSourceModels() == 0 || !Mesh->GetPathName().StartsWith(TEXT("/Game/Outlands/Nature/")) ||
		LodRatios.Num() != 4 || !FMath::IsNearlyEqual(LodRatios[0], 1.0f))
	{
		return false;
	}
	FMetaData& Metadata = Mesh->GetOutermost()->GetMetaData();
	if (Metadata.GetValue(Mesh, TEXT("OutlandsBakedLOD0")) == TEXT("1"))
	{
		return FMath::IsNearlyEqual(Mesh->GetSourceModel(0).ReductionSettings.PercentTriangles, 1.0f);
	}
	// A ratio-one source is already unmodified; never bake it a second time.
	if (Mesh->GetNumSourceModels() == 0 ||
		FMath::IsNearlyEqual(Mesh->GetSourceModel(0).ReductionSettings.PercentTriangles, 1.0f) ||
		Mesh->GetNaniteSettings().bEnabled)
	{
		return false;
	}
	// GetRenderData waits for the existing asynchronous reduction to complete.
	const FStaticMeshRenderData* RenderData = Mesh->GetRenderData();
	if (!RenderData || RenderData->LODResources.Num() == 0)
	{
		return false;
	}
	const FStaticMeshLODResources& RenderLod = RenderData->LODResources[0];
	const int32 TriangleCount = RenderLod.GetNumTriangles();
	const FMeshDescription* OriginalSource = Mesh->GetMeshDescription(0);
	if (!OriginalSource || OriginalSource->Triangles().Num() < 500000 ||
		TriangleCount < 10000 || TriangleCount > 250000)
	{
		UE_LOG(LogTemp, Error, TEXT("Refusing foliage bake: source/render triangle counts are outside expected dense-canopy bounds."));
		return false;
	}
	// Whole-mesh bounds union every LOD and may change when correcting the other
	// LODs. Compare the baked LOD0 itself to detect geometry/transform changes.
	const FBox BoundsBefore = RenderLod.SourceMeshBounds.GetBox();
	const FBox AllLodBoundsBefore = Mesh->GetBoundingBox();
	const int32 UVCountBefore = RenderLod.VertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords();
	const TArray<FStaticMaterial> MaterialsBefore = Mesh->GetStaticMaterials();
	TArray<FMeshSectionInfo> Sections;
	for (int32 Index = 0; Index < RenderLod.Sections.Num(); ++Index)
	{
		if (RenderLod.Sections[Index].NumTriangles > 0)
		{
			FMeshSectionInfo Info = Mesh->GetSectionInfoMap().Get(0, Index);
			Info.MaterialIndex = RenderLod.Sections[Index].MaterialIndex;
			Sections.Add(Info);
		}
	}
	FMeshDescription BakedSource;
	// Engine export preserves rendered positions, normals, tangents, UV channels,
	// vertex colors and imported material slot names in the polygon groups.
	Mesh->ExportStaticMeshLOD(RenderLod, BakedSource);
	if (BakedSource.Triangles().Num() != TriangleCount)
	{
		return false;
	}
	Mesh->Modify();
	Mesh->CreateMeshDescription(0, MoveTemp(BakedSource));
	Mesh->CommitMeshDescription(0);
	Mesh->SetNumSourceModels(4);
	Mesh->SetAutoComputeLODScreenSize(false);
	Mesh->GetSectionInfoMap().Clear();
	Mesh->GetOriginalSectionInfoMap().Clear();
	const float ScreenSizes[] = {1.0f, 0.30f, 0.10f, 0.035f};
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FStaticMeshSourceModel& Model = Mesh->GetSourceModel(Index);
		Model.ReductionSettings.PercentTriangles = LodRatios[Index];
		Model.ReductionSettings.BaseLODModel = 0;
		Model.ScreenSize = ScreenSizes[Index];
		Model.BuildSettings.BuildScale3D = FVector::OneVector;
		Model.BuildSettings.bRecomputeNormals = false;
		Model.BuildSettings.bRecomputeTangents = false;
		Model.BuildSettings.bGenerateLightmapUVs = false;
		for (int32 SectionIndex = 0; SectionIndex < Sections.Num(); ++SectionIndex)
		{
			Mesh->GetSectionInfoMap().Set(Index, SectionIndex, Sections[SectionIndex]);
			Mesh->GetOriginalSectionInfoMap().Set(Index, SectionIndex, Sections[SectionIndex]);
		}
	}
	Mesh->PostEditChange();
	const int32 AfterCount = Mesh->GetNumTriangles(0);
	const FBox BoundsAfter = Mesh->GetRenderData()->LODResources[0].SourceMeshBounds.GetBox();
	bool bMaterialsPreserved = Mesh->GetStaticMaterials().Num() == MaterialsBefore.Num();
	for (int32 Index = 0; bMaterialsPreserved && Index < MaterialsBefore.Num(); ++Index)
	{
		const FStaticMaterial& Before = MaterialsBefore[Index];
		const FStaticMaterial& After = Mesh->GetStaticMaterials()[Index];
		bMaterialsPreserved = Before.MaterialInterface == After.MaterialInterface &&
			Before.MaterialSlotName == After.MaterialSlotName && Before.ImportedMaterialSlotName == After.ImportedMaterialSlotName;
	}
	const auto& AfterSections = Mesh->GetRenderData()->LODResources[0].Sections;
	bool bSectionsPreserved = AfterSections.Num() == Sections.Num();
	for (int32 Index = 0; bSectionsPreserved && Index < Sections.Num(); ++Index)
	{
		bSectionsPreserved = AfterSections[Index].MaterialIndex == Sections[Index].MaterialIndex;
	}
	const int32 UVCountAfter = Mesh->GetNumTexCoords(0);
	const bool bBoundsPreserved = BoundsBefore.Min.Equals(BoundsAfter.Min, 1.0) && BoundsBefore.Max.Equals(BoundsAfter.Max, 1.0);
	const bool bValid = AfterCount == TriangleCount && bMaterialsPreserved && bSectionsPreserved &&
		bBoundsPreserved && UVCountAfter == UVCountBefore;
	UE_LOG(LogTemp, Display, TEXT("Outlands foliage bake checks: triangles %d -> %d, materials=%d, sections=%d (%d -> %d), UVs %d -> %d, LOD0 bounds=%d; LOD0 before=%s after=%s; whole mesh before=%s after=%s"),
		TriangleCount, AfterCount, bMaterialsPreserved, bSectionsPreserved, Sections.Num(), AfterSections.Num(),
		UVCountBefore, UVCountAfter, bBoundsPreserved, *BoundsBefore.ToString(), *BoundsAfter.ToString(),
		*AllLodBoundsBefore.ToString(), *Mesh->GetBoundingBox().ToString());
	if (!bValid)
	{
		UE_LOG(LogTemp, Error, TEXT("Foliage bake validation failed; do not save this asset. Triangles %d -> %d, materials %d"),
			TriangleCount, AfterCount, bMaterialsPreserved);
		return false;
	}
	Metadata.SetValue(Mesh, TEXT("OutlandsBakedLOD0"), TEXT("1"));
	Metadata.SetValue(Mesh, TEXT("OutlandsBakedLOD0Triangles"), *LexToString(TriangleCount));
	Mesh->MarkPackageDirty();
	UE_LOG(LogTemp, Display, TEXT("Outlands baked %s: LOD0 preserved at %d triangles, %d UV channels and %d material slots."),
		*Mesh->GetPathName(), TriangleCount, UVCountBefore, MaterialsBefore.Num());
	return true;
}

UStaticMesh* UOutlandsWorldBuilder::CreateOceanGrid(int32 QuadsX, int32 QuadsY, FVector2D Size, const FString& AssetPath)
{
	if (QuadsX < 1 || QuadsY < 1 || QuadsX > 2000 || QuadsY > 2000 || Size.X <= 0.0 || Size.Y <= 0.0 ||
		!AssetPath.StartsWith(TEXT("/Game/Outlands/")) || !FPackageName::IsValidLongPackageName(AssetPath))
	{
		UE_LOG(LogTemp, Error, TEXT("CreateOceanGrid refused: bad grid size or asset path %s"), *AssetPath);
		return nullptr;
	}
	const FString AssetName = FPackageName::GetLongPackageAssetName(AssetPath);
	UPackage* Package = CreatePackage(*AssetPath);
	if (!Package)
	{
		return nullptr;
	}
	Package->FullyLoad();
	if (UObject* Existing = StaticFindObject(UObject::StaticClass(), Package, *AssetName))
	{
		UStaticMesh* ExistingMesh = Cast<UStaticMesh>(Existing);
		if (!ExistingMesh || ExistingMesh->GetOutermost()->GetMetaData().GetValue(ExistingMesh, TEXT("OutlandsOceanGrid")) != TEXT("1"))
		{
			UE_LOG(LogTemp, Error, TEXT("CreateOceanGrid refuses to overwrite a foreign asset at %s"), *AssetPath);
			return nullptr;
		}
		return ExistingMesh;
	}
	UStaticMesh* Mesh = NewObject<UStaticMesh>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
	Mesh->InitResources();
	Mesh->SetLightingGuid();
	Mesh->SetNumSourceModels(1);
	FMeshDescription* Description = Mesh->CreateMeshDescription(0);
	if (!Description)
	{
		return nullptr;
	}
	// The static-mesh attribute set is registered by the Engine module (SaltEditor does not link StaticMeshDescription),
	// so the attributes are looked up by their engine names.
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	UStaticMesh::RegisterMeshAttributes(*Description); // still the Engine-module entry point in 5.8
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	TVertexAttributesRef<FVector3f> Positions = Description->GetVertexPositions();
	TVertexInstanceAttributesRef<FVector2f> UVs = Description->VertexInstanceAttributes().GetAttributesRef<FVector2f>(FName(TEXT("TextureCoordinate")));
	TVertexInstanceAttributesRef<FVector3f> Normals = Description->VertexInstanceAttributes().GetAttributesRef<FVector3f>(FName(TEXT("Normal")));
	TVertexInstanceAttributesRef<FVector3f> Tangents = Description->VertexInstanceAttributes().GetAttributesRef<FVector3f>(FName(TEXT("Tangent")));
	TVertexInstanceAttributesRef<float> BinormalSigns = Description->VertexInstanceAttributes().GetAttributesRef<float>(FName(TEXT("BinormalSign")));
	TPolygonGroupAttributesRef<FName> SlotNames = Description->PolygonGroupAttributes().GetAttributesRef<FName>(FName(TEXT("ImportedMaterialSlotName")));
	if (!Positions.IsValid() || !UVs.IsValid() || !Normals.IsValid() || !Tangents.IsValid() || !BinormalSigns.IsValid() || !SlotNames.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("CreateOceanGrid: static mesh attributes were not registered"));
		return nullptr;
	}
	const int32 VertsX = QuadsX + 1;
	const int32 VertsY = QuadsY + 1;
	Description->ReserveNewVertices(VertsX * VertsY);
	Description->ReserveNewVertexInstances(QuadsX * QuadsY * 6);
	Description->ReserveNewTriangles(QuadsX * QuadsY * 2);
	const FPolygonGroupID Group = Description->CreatePolygonGroup();
	SlotNames[Group] = TEXT("Sea");
	TArray<FVertexID> VertexIds;
	VertexIds.Reserve(VertsX * VertsY);
	for (int32 Y = 0; Y < VertsY; ++Y)
	{
		for (int32 X = 0; X < VertsX; ++X)
		{
			const FVertexID Vertex = Description->CreateVertex();
			Positions[Vertex] = FVector3f(static_cast<float>((X / static_cast<double>(QuadsX) - 0.5) * Size.X),
				static_cast<float>((Y / static_cast<double>(QuadsY) - 0.5) * Size.Y), 0.0f);
			VertexIds.Add(Vertex);
		}
	}
	const auto Instance = [&](int32 X, int32 Y)
	{
		const FVertexInstanceID Id = Description->CreateVertexInstance(VertexIds[Y * VertsX + X]);
		UVs.Set(Id, 0, FVector2f(X / static_cast<float>(QuadsX), Y / static_cast<float>(QuadsY)));
		Normals[Id] = FVector3f(0.0f, 0.0f, 1.0f);
		Tangents[Id] = FVector3f(1.0f, 0.0f, 0.0f);
		BinormalSigns[Id] = 1.0f;
		return Id;
	};
	for (int32 Y = 0; Y < QuadsY; ++Y)
	{
		for (int32 X = 0; X < QuadsX; ++X)
		{
			// Counter-clockwise seen from +Z so the face normal points up.
			Description->CreateTriangle(Group, { Instance(X, Y), Instance(X, Y + 1), Instance(X + 1, Y) });
			Description->CreateTriangle(Group, { Instance(X + 1, Y), Instance(X, Y + 1), Instance(X + 1, Y + 1) });
		}
	}
	FStaticMeshSourceModel& Model = Mesh->GetSourceModel(0);
	Model.BuildSettings.bRecomputeNormals = false;
	Model.BuildSettings.bRecomputeTangents = false;
	Model.BuildSettings.bGenerateLightmapUVs = false;
	Model.BuildSettings.bUseFullPrecisionUVs = true;
	Model.ReductionSettings.PercentTriangles = 1.0f;
	Mesh->CommitMeshDescription(0);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Sea"), TEXT("Sea")));
	Mesh->GetSectionInfoMap().Set(0, 0, FMeshSectionInfo(0));
	Mesh->GetOriginalSectionInfoMap().Set(0, 0, FMeshSectionInfo(0));
	FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
	Nanite.bEnabled = false;
	Mesh->SetNaniteSettings(Nanite);
	Mesh->CreateBodySetup();
	if (UBodySetup* Body = Mesh->GetBodySetup())
	{
		Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		Body->AggGeom.EmptyElements();
	}
	Mesh->Build(true);
	Mesh->PostEditChange();
	Mesh->GetOutermost()->GetMetaData().SetValue(Mesh, TEXT("OutlandsOceanGrid"), TEXT("1"));
	FAssetRegistryModule::AssetCreated(Mesh);
	Package->MarkPackageDirty();
	UE_LOG(LogTemp, Display, TEXT("Outlands ocean grid %s: %d x %d quads, %d triangles"), *AssetPath, QuadsX, QuadsY, Mesh->GetNumTriangles(0));
	return Mesh;
}
