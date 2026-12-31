#include "Utilities/OutlandsWorldBuilder.h"

#include "Editor.h"
#include "EditorLevelUtils.h"
#include "Engine/LevelStreamingAlwaysLoaded.h"
#include "EngineUtils.h"
#include "InstancedFoliageActor.h"
#include "Landscape.h"
#include "LandscapeDataAccess.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rylra/RylraMeadow.h"

namespace
{
	const TCHAR* const ForestPath = TEXT("/Game/Rylra/Maps/L_MeadowTerrain");
	const TCHAR* const StationPath = TEXT("/Game/Rylra/Maps/L_MeadowReach");

	// Distances in cm in station coordinates. Negative = inside the pad.
	double PadDistance(double X, double Y)
	{
		const double Road = FMath::Max(FMath::Abs(X)-4600, FMath::Abs(Y+1180)-2460);
		const double PumpHouse = FMath::Max(FMath::Abs(X-1280)-1350, FMath::Abs(Y+3600)-860);
		const double Meadow = FMath::Max(FMath::Abs(X+2970)-1690, FMath::Abs(Y+5000)-1590);
		const double Side = FMath::Max(FMath::Abs(X-990)-2500, FMath::Abs(Y-1300)-1040);
		return FMath::Min(FMath::Min(Road,Meadow),FMath::Min(PumpHouse,Side));
	}
	double TrailDistance(double X,double Y)
	{
		const FVector2D Point(X,Y);
		const FVector2D Start(-4150,-4900), End(-8930,-5260);
		const FVector2D Delta=End-Start;
		const double Along=FMath::Clamp(FVector2D::DotProduct(Point-Start,Delta)/Delta.SizeSquared(),0.,1.);
		return FVector2D::Distance(Point,Start+Along*Delta)-330.;
	}
}

bool UOutlandsWorldBuilder::GradeMeadow(ALandscape* Terrain)
{
	if (!Terrain || Terrain->GetWorld()->GetOutermost()->GetName()!=ForestPath) return false;
	ULandscapeInfo* Info = Terrain->GetLandscapeInfo();
	FIntRect Bounds;
	if (!Info || !Info->GetLandscapeExtent(Bounds) || Bounds.Size()!=FIntPoint(2016,2016) ||
		Terrain->GetEditLayers().Num()!=1 || !Terrain->GetActorScale3D().Equals(FVector(100,100,2))) return false;
	ULandscapeLayerInfoObject* Clear = Info->GetLayerInfoByName(TEXT("RemoveFoliage"));
	ULandscapeLayerInfoObject* Dirt = Info->GetLayerInfoByName(TEXT("Dirt"));
	if (!Dirt || !Clear) return false;
	const FGuid Layer = Terrain->GetEditLayer(0)->GetGuid();
	const FVector Origin = Terrain->GetActorLocation()+ARylraMeadow::Offset();
	const FIntPoint Center(FMath::RoundToInt32(-Origin.X/100),FMath::RoundToInt32(-Origin.Y/100));
	constexpr int32 Radius = 105;
	const int32 X0=Center.X-Radius, X1=Center.X+Radius, Y0=Center.Y-Radius, Y1=Center.Y+Radius;
	constexpr int32 Stride=2*Radius+1;
	TArray<uint16> Heights;
	TArray<uint8> GrassMask,DirtMask;
	Heights.SetNumZeroed(Stride*Stride);
	GrassMask.SetNumZeroed(Stride*Stride);
	DirtMask.SetNumZeroed(Stride*Stride);
	{
		FLandscapeEditDataInterface Edit(Info,Layer);
		Edit.GetHeightDataFast(X0,Y0,X1,Y1,Heights.GetData(),Stride);
		Edit.GetWeightDataFast(Clear,X0,Y0,X1,Y1,GrassMask.GetData(),Stride);
		Edit.GetWeightDataFast(Dirt,X0,Y0,X1,Y1,DirtMask.GetData(),Stride);
		for (int32 V=0; V<Stride; ++V)
		{
			for (int32 U=0; U<Stride; ++U)
			{
				const int32 I=V*Stride+U;
				const double X=(U-Radius)*100.,Y=(V-Radius)*100.;
				const double D=PadDistance(X,Y);
				const double Trail=TrailDistance(X,Y);
				const double Grade=FMath::Max(1.-FMath::SmoothStep(0.,970.,D),1.-FMath::SmoothStep(0.,480.,Trail));
				if (Grade<=0.) continue;
				const double Z=Origin.Z + 2.*LandscapeDataAccess::GetLocalHeight(Heights[I]);
				Heights[I]=LandscapeDataAccess::GetTexHeight((Z*(1.-Grade)-Origin.Z)*.5);
				// Preserve meadow grass in open buildable plots. Suppress it only at
				// hardscape, not across the forest floor.
				const double Verge=FMath::Min(FMath::Max(FMath::Abs(X)-4340,FMath::Abs(Y+2020)-477),
					FMath::Max(FMath::Abs(X-1280)-1160,FMath::Abs(Y+3530)-695));
				const float Road=1.f-FMath::SmoothStep(0.f,180.f,float(Verge));
				const float Path=(1.f-FMath::SmoothStep(0.f,240.f,float(Trail+211)))*.73f;
				const float Cleared=FMath::Max(Road,Path);
				GrassMask[I]=FMath::Max(GrassMask[I],uint8(Cleared*255));
				DirtMask[I]=FMath::Max(DirtMask[I],uint8(Cleared*255));
			}
		}
		Edit.SetHeightData(X0,Y0,X1,Y1,Heights.GetData(),Stride,false);
		Edit.SetAlphaData(Clear,X0,Y0,X1,Y1,GrassMask.GetData(),Stride);
		Edit.SetAlphaData(Dirt,X0,Y0,X1,Y1,DirtMask.GetData(),Stride);
		Edit.Flush();
	}
	Terrain->RequestLayersContentUpdateForceAll();
	Terrain->ForceUpdateLayersContent();
	Terrain->MarkPackageDirty();
	int32 Removed=0,Count=0;
	for (TActorIterator<AInstancedFoliageActor> It(Terrain->GetWorld());It;++It)
	{
		It->Modify();
		It->ForEachFoliageInfo([&](UFoliageType*, FFoliageInfo& Set)
		{
			Count+=Set.Instances.Num();
			TArray<int32> Cut;
			for (int32 I=0;I<Set.Instances.Num();++I)
			{
				const FVector P=Set.Instances[I].Location+ARylraMeadow::Offset();
				if (PadDistance(P.X,P.Y)<575 || TrailDistance(P.X,P.Y)<350 ||
					(FMath::Abs(P.X-1800)<405 && P.Y>4900 && P.Y<9200))
					Cut.Add(I);
			}
			Removed+=Cut.Num();
			if (Cut.Num()) Set.RemoveInstances(Cut,true);
			return true;
		});
		It->MarkPackageDirty();
	}
	UE_LOG(LogTemp,Display,TEXT("[Meadow] Cleared %d of %d foliage instances for intake, pier and paths"), Removed, Count);
	return Count>100000 && Removed>0 && Removed<Count/20;
}

bool UOutlandsWorldBuilder::ClearMeadowAprons(ALandscape* Terrain,const TArray<FVector>& Centers)
{
	if (!Terrain || Terrain->GetWorld()->GetOutermost()->GetName()!=ForestPath || Centers.Num()!=9) return false;
	auto* Info=Terrain->GetLandscapeInfo();
	if (!Info || Terrain->GetEditLayers().Num()!=1) return false;
	auto* Clear=Info->GetLayerInfoByName(TEXT("RemoveFoliage"));
	auto* Soil=Info->GetLayerInfoByName(TEXT("Dirt"));
	if (!Clear || !Soil) return false;
	const FVector Origin=Terrain->GetActorLocation()+ARylraMeadow::Offset();
	{
		FLandscapeEditDataInterface Edit(Info,Terrain->GetEditLayer(0)->GetGuid());
		for (const FVector& Center : Centers)
		{
			constexpr int32 Radius=8, Stride=Radius*2+1;
			const int32 X0=FMath::RoundToInt32((Center.X-Origin.X)/100.)-Radius;
			const int32 Y0=FMath::RoundToInt32((Center.Y-Origin.Y)/100.)-Radius;
			const int32 X1=X0+Stride-1, Y1=Y0+Stride-1;
			if (FMath::Min(X0,Y0)<0 || FMath::Max(X1,Y1)>=ARylraMeadow::Side) return false;
			for (auto* Layer : {Clear,Soil})
			{
				uint8 Values[Stride*Stride]={};
				Edit.GetWeightDataFast(Layer,X0,Y0,X1,Y1,Values,Stride);
				for (int32 Y=Y0;Y<=Y1;++Y)
					for (int32 X=X0;X<=X1;++X)
					{
						const double D=FVector::Dist2D(Center,Origin+FVector(X*100,Y*100,0));
						const double Mask=1.-FMath::SmoothStep(510.,745.,D);
						uint8& Value=Values[(Y-Y0)*Stride+X-X0];
						Value=FMath::Max(Value,uint8(Mask*(Layer==Clear ? 255. : 175.)));
					}
				Edit.SetAlphaData(Layer,X0,Y0,X1,Y1,Values,Stride);
			}
		}
		Edit.Flush();
	}
	Terrain->RequestLayersContentUpdateForceAll();
	Terrain->ForceUpdateLayersContent();
	Terrain->MarkPackageDirty();
	int32 Removed=0;
	for (TActorIterator<AInstancedFoliageActor> It(Terrain->GetWorld());It;++It)
	{
		It->Modify();
		It->ForEachFoliageInfo([&](UFoliageType*,FFoliageInfo& Set)
		{
			TArray<int32> Cut;
			for (int32 I=0; I<Set.Instances.Num(); ++I)
			{
				const auto P=Set.Instances[I].Location+ARylraMeadow::Offset();
				if (Centers.ContainsByPredicate([&](const FVector& C){return FVector::DistSquared2D(P,C)<540.*540.;})) Cut.Add(I);
			}
			Removed+=Cut.Num();
			if (Cut.Num()) Set.RemoveInstances(Cut,true);
			return true;
		});
		if (Removed) It->MarkPackageDirty();
	}
	UE_LOG(LogTemp,Display,TEXT("[Meadow] Masked depot footprints, removed %d understory instances"),Removed);
	return true;
}

bool UOutlandsWorldBuilder::LinkMeadow()
{
	UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World || World->GetOutermost()->GetName()!=StationPath || !World->GetStreamingLevels().IsEmpty()) return false;
	if (TActorIterator<ALandscape> It(World);It) return false;
	TArray<uint8> Raw;
	if (!FFileHelper::LoadFileToArray(Raw,*(FPaths::ProjectSavedDir()/TEXT("Horizon/MeadowHeight.i16"))) ||
		Raw.Num()!=ARylraMeadow::Side*ARylraMeadow::Side*sizeof(int16)) return false;
	TArray<int16> Elevations;
	Elevations.Append(reinterpret_cast<int16*>(Raw.GetData()),Raw.Num()/sizeof(int16));
	ARylraMeadow* Survey=World->SpawnActor<ARylraMeadow>();
	if (!Survey || !Survey->Bake(MoveTemp(Elevations))) return false;
	Survey->SetActorLabel(TEXT("Meadow bathymetry"));
	auto* Streaming = UEditorLevelUtils::AddLevelToWorld(World,ForestPath,ULevelStreamingAlwaysLoaded::StaticClass(),
		FTransform(ARylraMeadow::Offset()));
	World->SetCurrentLevel(World->PersistentLevel);
	return Streaming != nullptr;
}
