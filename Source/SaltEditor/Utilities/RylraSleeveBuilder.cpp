#include "Utilities/OutlandsWorldBuilder.h"

#include "Engine/SkeletalMesh.h"
#include "MeshDescription.h"

bool UOutlandsWorldBuilder::BakeFirstPersonSleeves(USkeletalMesh* Stock, USkeletalMesh* View)
{
	if (!Stock || !View || Stock == View || View->GetPathName()!=TEXT("/Game/Rylra/Operator/SK_FieldSleeves.SK_FieldSleeves")
		|| Stock->GetFName()!=TEXT("SK_ShirtSleevesB") || Stock->GetSkeleton()!=View->GetSkeleton()) return false;

	// This artist's bind pose has elbows 35 cm to either side of the sternum.
	// Cut inside the upper arm at every authored LOD. Preserve normals, skin
	// weights and UVs so Salt can drive the cuffs directly from the pawn.
	TArray<FMeshDescription> Processed;
	Processed.SetNum(Stock->GetNumSourceModels());
	for (int32 LOD=0;LOD<Processed.Num();++LOD)
	{
		if (!Stock->HasMeshDescription(LOD)) continue;
		FMeshDescription& Mesh=Processed[LOD];
		if (!Stock->CloneMeshDescription(LOD,Mesh)) return false;
		TArray<FTriangleID> Cull;
		int32 Left=0, Right=0;
		for (const FTriangleID T : Mesh.Triangles().GetElementIDs())
		{
			const auto Corners=Mesh.GetTriangleVertices(T);
			const float X=(Mesh.GetVertexPosition(Corners[0]).X+Mesh.GetVertexPosition(Corners[1]).X+
				Mesh.GetVertexPosition(Corners[2]).X)/3.f;
			if (X < -26.f) ++Right;
			else if (X > 26.f) ++Left;
			else Cull.Add(T);
		}
		if (Left<20 || Right<20 || Cull.IsEmpty()) return false;
		Mesh.DeleteTriangles(Cull);
		FElementIDRemappings Compact;
		Mesh.Compact(Compact);
		UE_LOG(LogTemp,Display,TEXT("[Rylra] Sleeves LOD%d left %d right %d removed %d"),LOD,Left,Right,Cull.Num());
	}
	if (Processed.IsEmpty() || !Processed[0].Triangles().Num()) return false;
	View->Modify();
	for (int32 LOD=0;LOD<Processed.Num();++LOD)
	{
		if (!Processed[LOD].Triangles().Num()) continue;
		View->CreateMeshDescription(LOD,MoveTemp(Processed[LOD]));
		if (!View->CommitMeshDescription(LOD)) return false;
	}
	View->PostEditChange();
	View->MarkPackageDirty();
	return true;
}
