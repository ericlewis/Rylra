#include "Rylra/RylraFieldComponent.h"
#include "Rylra/RylraMeadow.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Outlands/OutlandsCoast.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsStyle.h"

float URylraFieldComponent::GetWaypointDistance() const
{
	return PinLabel.IsEmpty() || !Ready() ? -1.f : FVector::Dist2D(PinLocation, Player->GetPawn()->GetActorLocation()) * .01f;
}

FString URylraFieldComponent::PinCaption() const
{
	const FVector Offset = PinLocation - Player->GetPawn()->GetActorLocation();
	return FString::Printf(TEXT("%s     %.0f m   %s"), *PinLabel, GetWaypointDistance(), OutlandsStyle::CompassName(Offset.Rotation().Yaw));
}

void URylraFieldComponent::PinNearest(FName Resource)
{
	if (!Ready()) return;
	const FVector Here = Player->GetPawn()->GetActorLocation();
	double Best = TNumericLimits<double>::Max();
	PinLabel.Reset();
	for (TActorIterator<AOutlandsResourceSite> Site(GetWorld()); Site; ++Site)
	{
		if (Site->RemainingUnits <= 0 || Site->ResourceType != Resource) continue;
		const double Distance = FVector::DistSquared2D(Here, Site->GetActorLocation());
		if (Distance < Best)
		{
			Best = Distance;
			PinLocation = Site->GetActorLocation();
		}
	}
	if (Best < TNumericLimits<double>::Max()) PinLabel = Describe(Resource);
}

bool URylraFieldComponent::PinChartPoint(FVector2D BookPoint)
{
	// Invert the last painted chart, including the local view's edge clamping.
	if (ChartSize <= 0) return false;
	const FVector2D UV = (BookPoint - FVector2D(290, 132 + .5f * ChartSize)) / ChartSize;
	if (FMath::Abs(UV.X) > .5 || FMath::Abs(UV.Y) > .5) return false;
	PinLocation = ChartCenter + FVector(-UV.Y, UV.X, 0) * ChartWidth;
	PinLabel = TEXT("Waypoint");
	for (TActorIterator<AOutlandsLootSite> It(GetWorld()); It; ++It)
	{
		if (It->Outpost.IsNone() || FVector::Dist2D(PinLocation,It->GetActorLocation())>8.f*ChartWidth/ChartSize) continue;
		PinLocation=It->GetActorLocation();
		PinLabel=It->Outpost.ToString();
		break;
	}
	return true;
}

void URylraFieldComponent::CreateSurvey()
{
	// North (+X) points up. Sample the same height function as the native
	// landscape once, then reuse the chart at both scales.
	const ARylraMeadow* Land = ARylraMeadow::Find(GetWorld());
	const FVector2D Center = Land ? ARylraMeadow::Center() : FVector2D::ZeroVector;
	const int32 N = Land ? 1536 : 768;
	const float Step = (Land ? ARylraMeadow::Width : 2.f * OutlandsCoast::HalfExtentX) / N;
	const float Interval = Land ? 70.f : 250.f;
	TArray<float> Heights;
	Heights.SetNumUninitialized(N*N);
	TArray<FColor> Paper;
	Paper.SetNumUninitialized(N*N);
	FRandomStream Grain(913);
	for (int32 j=0; j<N; ++j)
	{
		const float X = Center.X + (N*.5f-j-.5f)*Step;
		const float Shore = OutlandsCoast::ShoreY(X);
		for (int32 i=0; i<N; ++i)
		{
			const float Y = Center.Y + (i+.5f-N*.5f)*Step;
			const int32 Index = i+j*N;
			const float Z = Land ? Land->Height(X,Y) : OutlandsCoast::CoastalHeight(X,Y);
			Heights[Index] = Z;
			const float West = i>0 ? Heights[Index-1] : Z;
			const float North = j>0 ? Heights[Index-N] : Z;
			const float Inland = Land ? Z-ARylraMeadow::Water : Shore-Y;
			const float Edge = 1.f-FMath::Clamp(FMath::Abs(Inland)/(Land ? 18.f : 345.f),0.f,1.f);
			const float GrainValue = Grain.FRandRange(-3.f,3.f);
			const int32 Contour = FMath::FloorToInt(Z / Interval);
			const bool bLine = Contour != FMath::FloorToInt(West/Interval) || Contour != FMath::FloorToInt(North/Interval);
			FVector3f Color;
			if (Inland < 0.f)
			{
				const float Depth = FMath::SmoothStep(0.f,Land ? 250.f : 7200.f,-Inland);
				const float Tint = Edge*53.f + GrainValue + (bLine && Depth < 1.f ? 12.f : 0.f);
				Color = FMath::Lerp(FVector3f(39,129,153),FVector3f(11,46,68),Depth) + FVector3f(Tint);
			}
			else
			{
				const float Slope = FMath::Clamp((2.f*Z-West-North) * (Land ? 1.2f : .39f),-36.f,33.f);
				const float Line = bLine ? (Contour%4==0 ? 31.f : 14.f) : 0.f;
				const float Tone = Slope + Edge*57.f + GrainValue - Line;
				Color = FMath::Lerp(FVector3f(57,83,73),FVector3f(159,161,128),
					Land ? FMath::SmoothStep(-165.f,315.f,Z) : FMath::SmoothStep(150.f,4820.f,Z)) + FVector3f(Tone);
				if (FMath::Abs(Y+2110.f)<185 && X>-4070 && X<3780) Color=FVector3f(158,144,116);
				if (Land ? (X < -4150 && X > -8930 && FMath::Abs(Y+4900-.0753f*(X+4150))<115) :
					(Y < -2550 && Y>-21300 && FMath::Abs(X+1600-850*FMath::Sin(Y/4700.f))<95)) Color=FVector3f(185,174,135);
			}
			if (Y>4900 && Y<8900 && FMath::Abs(X-1800)<220) Color=FVector3f(185,174,135);
			const auto Byte=[](float V){ return static_cast<uint8>(FMath::Clamp(V,0.f,255.f)); };
			Paper[Index] = FColor(Byte(Color.X), Byte(Color.Y), Byte(Color.Z));
		}
	}
	Survey = UTexture2D::CreateTransient(N,N,PF_B8G8R8A8,NAME_None,
		TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Paper.GetData()),N*N*sizeof(FColor)));
	if (Survey)
	{
		Survey->SRGB = true;
		Survey->UpdateResource();
	}
}
