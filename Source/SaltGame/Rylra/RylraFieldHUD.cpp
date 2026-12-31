#include "Rylra/RylraFieldComponent.h"
#include "Character/SaltHealthComponent.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Misc/NetworkVersion.h"
#include "Outlands/OutlandsBuilding.h"
#include "Outlands/OutlandsCoast.h"
#include "Outlands/OutlandsConstructionComponent.h"
#include "Rylra/RylraGameState.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSite.h"
#include "Outlands/OutlandsStyle.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Outlands/OutlandsWeaponComponent.h"
#include "Rylra/RylraCampActor.h"
#include "Rylra/RylraMeadow.h"

namespace RylraFieldHUD
{
	using Role = EOutlandsTextRole;
	const FLinearColor Amber(1.f,.52f,.14f,1);
	const FLinearColor Dawn(.93f,.97f,.98f,1);
	const FLinearColor Chalk(.54f,.69f,.73f,1);
	const FLinearColor Shade(.004f,.013f,.022f,.81f);
	const FLinearColor Ocean(.12f,.85f,.96f);
	const FLinearColor Danger(1,.23f,.11f);
	const FLinearColor Moss(.41f,.89f,.53f);
	void Insignia(const FOutlandsCanvasKit& K, FVector2D At, float Radius)
	{
		for (int I=0; I<3; ++I)
			K.Ring(I==0 ? Amber : Ocean,At,Radius,42,Radius*.19f,I/3.f+.02f,(I+1)/3.f-.02f);
		K.Ring(Dawn,At,Radius*.57f,24,1.3f,.04f,.83f);
		K.Polygon(Ocean,At,Radius*.24f,4);
	}
	FString TimeMark(const ARylraGameState& Mode)
	{
		const int32 Minutes = FMath::FloorToInt(Mode.GetTimeOfDayHours()*60.f);
		return FString::Printf(TEXT("DAY %02d     %02d:%02d"), Mode.GetDayNumber(), Minutes/60, Minutes%60);
	}

}

void URylraFieldComponent::DrawItem(const FOutlandsCanvasKit& K, FName Id, float X, float Y, float Size, float Alpha) const
{
	// The four sheets share a four-column UV grid. Icons follow item IDs,
	// independent of pack sorting, equipped slot and recipe order.
	static const FName Cells[]={
		"Timber","Stone","Scrap","Components", "Water","Ration","Dressing","Fiber",
		"Ore","Ingot","Charcoal","Fuel", "Catch","Meal","Seed","Produce",
		"Fire","Basket","Catchment","Locker", "Planter","Still","Generator","Lamp",
		"Repeater","Receiver","Study","GridStudy", "Lock","Salts","Brine","Repair",
		"ElectricAxe","Borer","Rifle","Helmet", "Boots","Gloves","Pack","Plates",
		"Coat","Mask","Workbench","Storage", "OpticModule","MuzzleModule","MagazineModule","StockModule",
		"Foundation","Wall","Doorway","Door", "Floor","Stairs","Crate","Bench",
		"Breaker","Salvage","Recovery","Hammer", "Axe","Pickaxe","Drum","MultiTool"
	};
	static const auto Lookup=[]()
	{
		TMap<FName,int32> Index;
		for (int32 I=0;I<UE_ARRAY_COUNT(Cells);++I) Index.Add(Cells[I],I);
		Index.Add(TEXT("BarrelModule"),45);
		return Index;
	}();
	const int32* Found=Lookup.Find(Id);
	const int32 Index=Found ? *Found : 43;
	if (!Sheets.IsValidIndex(Index/16)) return;
	const FVector2D UV((Index%4)*.25,((Index/4)%4)*.25);
	const FVector2D UVStart=UV+FVector2D(.001,.001), End=UV+FVector2D(.249,.249);
	const auto Icon=Sheets[Index/16].Get();
	K.Texture(Icon,X+1.5f,Y+Size*.045f,Size,Size,FLinearColor(0,0,0,.46f*Alpha),UVStart,End);
	K.Texture(Icon,X,Y,Size,Size,FLinearColor(1,1,1,Alpha),UVStart,End);
}

void URylraFieldComponent::DrawBelt(const FOutlandsCanvasKit& K,float Left,float Top) const
{
	using namespace RylraFieldHUD;
	using Align = EOutlandsTextAlign;
	const bool bInspect=HasEquipmentView() || Player->IsControlsHelpVisible();
	const auto Tool=Player->Harvesting->GetSelectedTool();
	const int32 Selected=Tool==EOutlandsHeldTool::Axe ? 0 : Tool==EOutlandsHeldTool::Pickaxe ? 1 : 2;
	const FName Food=Bag->GetItemCount("Meal") ? "Meal" : Bag->GetItemCount("Produce") ? "Produce" : "Ration";
	const FName Ids[]={"Axe","Pickaxe","Rifle",Food,"Water","Dressing"};
	for (int32 I=0;I<6;++I)
	{
		const float X=Left+78*I;
		const int32 Qty=I==2 ? Player->ModularWeapon->GetLoadedAmmo() : I<2 ? 1 : Bag->GetItemCount(Ids[I]);
		const bool bSelected=I==Selected;
		const bool bEmpty=I>=3 && Qty==0;
		const FLinearColor Tile(.096f,.087f,.079f,bInspect ? .69f : bEmpty ? .25f : .43f);
		K.Rect(bSelected ? FLinearColor(.036f,.169f,.356f,bInspect ? .93f : .80f) : Tile,X,Top,74,74);
		if (bSelected) K.Rect(FLinearColor(.42f,.71f,.93f,.64f),X,Top,74,1.5f);
		if (I<2)
		{
			K.Rect(FLinearColor(.008f,.008f,.005f,.66f),X+2,Top+3,3,68);
			const float Amount=68.f*(1.f-State.ToolWear/100.f);
			K.Rect(Amount<12 ? Danger : FLinearColor(.42f,.68f,.16f,.86f),X+2,Top+71-Amount,3,Amount);
		}
		if (!bEmpty || bInspect) DrawItem(K,Ids[I],X+8,Top+6,58,bEmpty ? .20f : bInspect || bSelected ? 1.f : .90f);
		if (bInspect) K.Text(FString::FromInt(I+1),Role::Field,10,Dawn,X+8,Top+2);
		if (I>=2 && (Qty || I==2))
			K.Text(I==2 ? FString::FromInt(Qty) : FString::Printf(TEXT("×%d"),Qty),Role::Field,13,OutlandsStyle::Paper,X+69,Top+52,Align::Right);
	}
}

void URylraFieldComponent::DrawVitals(const FOutlandsCanvasKit& K,float Left,float Top) const
{
	using namespace RylraFieldHUD;
	const auto* HP=USaltHealthComponent::FindHealthComponent(Player->GetPawn());
	const float Values[]={HP ? HP->GetHealthNormalized()*100.f : 0.f,State.Water,State.Food};
	const FLinearColor Paints[]={FLinearColor(.242f,.485f,.082f,.96f),FLinearColor(.037f,.266f,.51f,.96f),FLinearColor(.84f,.29f,.048f,.96f)};
	for (int32 I=0;I<3;++I)
	{
		const float Y=Top+28*I;
		const float Value=FMath::Clamp(Values[I],0.f,100.f);
		const bool bInspect=HasEquipmentView();
		K.Rect(FLinearColor(.023f,.023f,.022f,bInspect ? .78f : .50f),Left,Y,231,25);
		K.Rect(FLinearColor(.235f,.224f,.204f,bInspect ? .38f : .16f),Left+31,Y+2,198,21);
		K.Rect(OutlandsStyle::WithAlpha(Value<15 ? Danger : Paints[I],bInspect ? 1.f : .90f),Left+31,Y+2,198*Value*.01f,21);
		const FVector2D P(Left+15.5f,Y+12.5f);
		if (I==0)
		{
			K.Rect(Dawn,P.X-7,P.Y-2.5,14,5);
			K.Rect(Dawn,P.X-2.5,P.Y-7,5,14);
		}
		else if (I==1)
		{
			K.Triangle(Dawn,P+FVector2D(0,-8),P+FVector2D(-5,1),P+FVector2D(5,1));
			K.Polygon(Dawn,P+FVector2D(0,2),5.2f,16);
		}
		else
		{
			K.Line(Dawn,P+FVector2D(6,-6),P+FVector2D(-5,6),2);
			K.Line(Dawn,P+FVector2D(-5,-6),P+FVector2D(5,6),2);
			K.Polygon(Dawn,P+FVector2D(5,-5),3,10);
			for (int J=-1;J<=1;++J)
				K.Line(Dawn,P+FVector2D(-5+J*2,-5-J*2),P+FVector2D(-2+J*2,-2-J*2),1.4f);
		}
		K.Text(FString::FromInt(FMath::RoundToInt(Value)),Role::Field,13,FLinearColor::White,Left+39,Y+2);
	}
}

void URylraFieldComponent::DrawStatus(const FOutlandsCanvasKit& K) const
{
	using namespace RylraFieldHUD;
	using Align = EOutlandsTextAlign;
	if (!Ready()) return;
	const auto* Mode=GetWorld()->GetGameState<ARylraGameState>();
	if (!Mode) return;
	const float W=K.W,H=K.H,CX=W*.5f;
	const float Top=H-96;
	const float Edge=W-252;
	DrawBelt(K,CX-232,Top);
	DrawVitals(K,Edge,Top-4);
	if (State.Stamina<99.f) K.Bar(CX-232,Top-8,464,3,State.Stamina*.01f,bExhausted ? Danger : Chalk);
	if (State.Warmth<45 || State.Wetness>20 || State.Exposure>10 || State.Bleeding>0 || bByFire || State.Wading>0 || bCovered)
	{
		float Y=Top-34;
		const auto Signal=[&](const FString& Name,FLinearColor Color)
		{
			K.Rect(FLinearColor(.013f,.012f,.01f,.76f),Edge,Y,231,25);
			K.Rect(Color,Edge,Y,3,25);
			K.Text(Name,Role::Field,12,Dawn,Edge+11,Y+3);
			Y-=28;
		};
		if (State.Warmth<45) Signal(FString::Printf(TEXT("COLD     %d%% WARMTH"),FMath::RoundToInt(State.Warmth)),Ocean);
		if (State.Wading>0) Signal(TEXT("DEEP WATER"),Danger);
		else if (State.Wetness>20) Signal(FString::Printf(TEXT("WET     %d%%"),FMath::RoundToInt(State.Wetness)),Ocean);
		if (State.Exposure>10) Signal(FString::Printf(TEXT("DUST     %d%%"),FMath::RoundToInt(State.Exposure)),Danger);
		if (State.Bleeding>0) Signal(TEXT("BLEEDING      [6]  DRESSING"),Danger);
		if (bByFire) Signal(TEXT("NEAR FIRE"),Amber);
		else if (bCovered) Signal(TEXT("SHELTERED"),Moss);
	}
	if (Player->IsAnyPanelOpen()) return;
	if (ImpactUntil>GetWorld()->GetTimeSeconds() && !ImpactLabel.IsEmpty())
	{
		FOutlandsCanvasKit Marker=K;
		Marker.Alpha*=FMath::Clamp(float(ImpactUntil-GetWorld()->GetTimeSeconds())*4.f,0.f,1.f);
		Marker.Text(ImpactLabel,Role::Field,11,Dawn,CX,H*.5f+19,Align::Center);
		Marker.Bar(CX-48,H*.5f+37,96,3,ImpactLevel,ImpactLevel<.28f ? Danger : OutlandsStyle::Paper);
	}
	for (const auto& Device : State.Sites)
	{
		if (Device.Kind!="Breaker" || !Device.bActive ||
			FVector::DistSquared(Device.Pose.GetLocation(),Player->GetPawn()->GetActorLocation())>FMath::Square(1250.f)) continue;
		K.Text(FString::Printf(TEXT("BREAKER    %.1f s"),Device.Fuel),Role::Field,15,Danger,CX,Top-40,Align::Center);
		break;
	}
	const bool bBuild=Player->Construction->GetIsBuildMode();
	if (IsPlacing())
	{
		K.Rect(Shade,CX-241,Top-63,482,39);
		K.Text(Describe(Placement)+TEXT("     LMB   Place      R   Turn      RMB   Cancel"),Role::Field,15,
			bValidPreview ? Moss : Danger,CX,Top-55,Align::Center);
	}
	else if (bBuild)
	{
		if (const auto* B=Player->Construction->GetTargetBuilding())
		{
			const FGuid Id=B->GetRecord().Id;
			const float Maximum=B->IsReinforced() ? 180.f : 100.f;
			const float Left=State.Integrity.Contains(Id) ? State.Integrity.FindRef(Id) : B->GetCondition();
			const auto Name=UOutlandsConstructionComponent::GetPieceDisplayName(B->GetRecord().Piece).ToUpper();
			K.Text(FString::Printf(TEXT("%s     %.0f / %.0f"),*Name,Left,Maximum),
				Role::Field,13,Dawn,CX,H*.5f+22,Align::Center);
			K.Bar(CX-81,H*.5f+45,162,4,Left/Maximum,Left<30 ? Danger : OutlandsStyle::Ready);
		}
	}
	else if (Player->Harvesting->GetSelectedTool()==EOutlandsHeldTool::Rifle && !Player->IsControlsHelpVisible())
	{
		const int32 Loaded=Player->ModularWeapon->GetLoadedAmmo();
		const int32 Spare=Player->ModularWeapon->GetSpareAmmo();
		const int32 Capacity=FMath::Max(1,Player->ModularWeapon->GetMagazineCapacity());
		const float X=W-21, Y=H*.5f;
		const bool bLow=Loaded<=Capacity/5;
		K.Text(FString::FromInt(Spare),Role::Field,19,OutlandsStyle::WithAlpha(Dawn,.73f),X,Y-41,Align::Right);
		K.Text(FString::FromInt(Loaded),Role::Field,32,Loaded ? Dawn : Danger,X-36,Y-13,Align::Right);
		for (int32 I=0;I<4;++I)
		{
			const float LineY=Y+22-8*I;
			const bool bFilled=Loaded*4>Capacity*I;
			const auto Ink=OutlandsStyle::WithAlpha(bLow ? Danger : OutlandsStyle::Lantern,bFilled ? .85f : .23f);
			K.Rect(Ink,X-20,LineY,15,5);
			K.Rect(Ink,X-4,LineY,3,5);
			K.Triangle(Ink,FVector2D(X-30,LineY+2.5),FVector2D(X-21,LineY),FVector2D(X-21,LineY+5));
		}
		if (bLow) K.Text(Spare ? TEXT("R   RELOAD") : TEXT("NO RESERVE"),Role::Field,12,OutlandsStyle::Paper,X,Y+39,Align::Right);
	}
	if (!State.Orders.IsEmpty())
	{
		const auto& Order=State.Orders[0];
		if (const auto* R=FindRecipe(Order.Recipe))
		{
			const bool bPaused=!R->Station.IsNone() && !Near(R->Station);
			K.Rect(Shade,26,Top+15,275,55);
			DrawItem(K,R->Item,34,Top+20,41);
			K.Text((bPaused ? TEXT("PAUSED   ") : TEXT("CRAFTING   "))+R->Label,Role::Field,12,
				bPaused ? Amber : Dawn,83,Top+23);
			K.Bar(83,Top+50,200,4,1-Order.Left/R->Seconds,Amber);
		}
	}
	else if (IntroTime<7.f || Player->IsControlsHelpVisible())
	{
		FOutlandsCanvasKit Guide=K;
		Guide.Alpha*=Player->IsControlsHelpVisible() ? 1 : 1-FMath::SmoothStep(4.f,7.f,IntroTime);
		Guide.Text(TEXT("TAB   Inventory       M   Map       H   Help"),Role::Field,13,Dawn,29,H-56);
	}
	if (!PinLabel.IsEmpty())
	{
		const FVector Offset=PinLocation-Player->GetPawn()->GetActorLocation();
		const float Delta=FRotator::NormalizeAxis(Offset.Rotation().Yaw-Player->GetControlRotation().Yaw);
		constexpr float Range=OutlandsStyle::CompassHalfAngle;
		const float PX=CX+OutlandsStyle::CompassUnitsPerDegree*FMath::Clamp(Delta,-Range,Range);
		K.Text(PinCaption(),Role::Field,12,Amber,CX,Player->IsControlsHelpVisible() ? 72.f : 51.f,Align::Center);
		if (FMath::Abs(Delta)<=Range) K.Polygon(Amber,FVector2D(PX,42),5,4);
		else
		{
			const float Sign=FMath::Sign(Delta);
			K.Triangle(Amber,FVector2D(PX+6*Sign,41),FVector2D(PX-3*Sign,35),FVector2D(PX-3*Sign,47));
		}
	}
}

void URylraFieldComponent::DrawBook(const FOutlandsCanvasKit& K)
{
	using namespace RylraFieldHUD;
	using Align = EOutlandsTextAlign;
	if (!Ready()) return;
	if (Page!=3)
	{
		DrawInventory(K);
		return;
	}
	const auto* Mode = GetWorld()->GetGameState<ARylraGameState>();
	if (!Mode) return;
	const float W=1130, H=FMath::Min(692.f,K.H-38.f), X=(K.W-W)*.5f, Y=(K.H-H)*.5f;
	const float Divider=X+578;
	BookOrigin=K.ToScreen(X,Y);
	BookScale=K.S;
	const FLinearColor Sheet(.023f,.025f,.024f,.76f);
	const FLinearColor Line(.34f,.61f,.68f,.28f);
	K.Rect(FLinearColor(.003f,.005f,.006f,.45f),0,0,K.W,K.H);
	K.Rect(Sheet,X,Y,W,H);
	K.Rect(Ocean,X,Y,88,3);
	Insignia(K,FVector2D(X+46,Y+37),14);
	K.Text(TEXT("FIELD MAP"),Role::Field,23,Dawn,X+75,Y+22);
	K.Text(TimeMark(*Mode),Role::Caption,13,Chalk,X+W-30,Y+31,Align::Right);
	const TCHAR* Tabs[] = { TEXT("01    INVENTORY"),TEXT("02    CRAFT"),TEXT("03    CAMP"),TEXT("04    CHART") };
	for (int32 i=0;i<4;++i)
	{
		const float TX=X+32+i*139;
		K.Text(Tabs[i],Role::Field,14,i==Page ? Ocean : Chalk,TX,Y+74);
		if (i==Page) K.Rect(Ocean,TX,Y+104,107,3);
	}
	K.Rect(Line,X+30,Y+107,W-60,1);
	K.Rect(Line,Divider,Y+128,1,H-198);
	K.Text(FString::Printf(TEXT("%d CR     /     %d PARTS     /     TIER %d"),Mode->GetCredits(),Bag->GetItemCount("Components"),State.Research),Role::Caption,12,Dawn,X+W-30,Y+75,Align::Right);
	const float R=Divider+32;
	if (Page==3)
	{
		const float Size=FMath::Min(466.f,H-209.f), Left=X+290-Size/2, Top=Y+132;
		K.Rect(FLinearColor(.116f,.155f,.106f),Left,Top,Size,Size);
		const bool bMeadow = Mode->GetMeadow()!=nullptr;
		const float Region = bMeadow ? ARylraMeadow::Width : 2.f*OutlandsCoast::HalfExtentX;
		const FVector2D Origin = bMeadow ? ARylraMeadow::Center() : FVector2D::ZeroVector;
		const float Width=bRegional ? Region : 29000.f;
		const float Limit = (Region-Width)*.5f;
		const FVector Here=Player->GetPawn()->GetActorLocation();
		const FVector Center(FMath::Clamp(Here.X,Origin.X-Limit,Origin.X+Limit),FMath::Clamp(Here.Y,Origin.Y-Limit,Origin.Y+Limit),0);
		ChartSize=Size;
		ChartCenter=Center;
		ChartWidth=Width;
		const auto XY = [&](FVector V){return FVector2D(Left+Size*(.5+(V.Y-Center.Y)/Width),Top+Size*(.5-(V.X-Center.X)/Width));};
		const auto Inside = [&](const FVector2D& A){return A.X>=Left+5 && A.X<=Left+Size-5 && A.Y>=Top+5 && A.Y<=Top+Size-5;};
		const FVector2D UV0((Limit+Center.Y-Origin.Y)/Region,(Limit-Center.X+Origin.X)/Region);
		K.Texture(Survey,Left,Top,Size,Size,FLinearColor::White,UV0,UV0+FVector2D(Width/Region,Width/Region));
		for (int32 i=1;i<8;++i)
		{
			K.Rect(Line,Left+i*Size/8,Top,1,Size);
			K.Rect(Line,Left,Top+i*Size/8,Size,1);
		}
		const bool bOverview=bMeadow && bRegional;
		if (!bOverview)
		{
			for (TActorIterator<AOutlandsResourceSite> It(GetWorld());It;++It)
			{
				const FVector2D A=XY(It->GetActorLocation());
				if (It->RemainingUnits>0 && Inside(A))
					K.Polygon(It->ResourceType=="Timber" ? Moss : Dawn,A,2.6f,3);
			}
			for (TActorIterator<AOutlandsTraderSite> It(GetWorld());It;++It)
				if (Inside(XY(It->GetActorLocation()))) K.Ring(Dawn,XY(It->GetActorLocation()),7,20,2);
			const auto Yard=XY(FVector(3540,-2100,0));
			if (Inside(Yard)) K.Ring(Danger,Yard,Size*1150/Width,36,2);
		}
		else
		{
			const auto A=XY(FVector(0,-2000,0));
			K.Ring(Dawn,A,7,22,2);
			K.Text(TEXT("INTAKE"),Role::Caption,10,Dawn,A.X+10,A.Y-7);
		}
		for (TActorIterator<AOutlandsLootSite> It(GetWorld());It;++It)
		{
			if (bOverview && It->Outpost.IsNone()) continue;
			const FVector2D A=XY(It->GetActorLocation());
			if (!Inside(A)) continue;
			if (It->IsStocked()) K.Polygon(Amber,A,5,4);
			else if (!It->Outpost.IsNone()) K.Ring(Chalk,A,4,4,1.5f);
			if (bOverview)
			{
				const bool bLeft=A.X>Left+Size-86;
				K.Text(It->Outpost.ToString().ToUpper(),Role::Caption,10,It->IsStocked()? Dawn : Chalk,
					A.X+(bLeft ? -10 : 10),A.Y-7,bLeft? Align::Right : Align::Left);
			}
		}
		for (TActorIterator<AOutlandsBuilding> It(GetWorld());It;++It)
		{
			const auto Position=XY(It->GetActorLocation());
			if (!It->IsPreview() && Inside(Position)) K.Rect(Ocean,Position.X-2,Position.Y-2,4,4);
		}
		for (const auto& S : State.Sites)
		{
			const auto A=XY(S.Pose.GetLocation());
			if (!Inside(A)) continue;
			if (S.Kind=="Recovery") K.Ring(Danger,A,10,12,3);
			else if (S.Kind=="Salvage") K.Ring(Amber,A,5,4,2);
			else K.Polygon(S.Id==State.Home ? Amber : Ocean,A,5,4);
		}
		for (const auto& Peer : Mode->GetCrew())
		{
			if (!Peer.Member || Peer.Member==Player->PlayerState) continue;
			const auto Dot=XY(Peer.Location);
			if (!Inside(Dot)) continue;
			K.Polygon(Shade,Dot,7,16);
			K.Ring(Moss,Dot,6,16,2);
			K.Polygon(Moss,Dot,2,8);
		}
		const auto P=XY(Player->GetPawn()->GetActorLocation());
		const auto Direction=Player->GetControlRotation().Vector().GetSafeNormal2D();
		const FVector2D F(Direction.Y,-Direction.X), Side(-F.Y,F.X);
		if (P.X>=Left && P.X<=Left+Size && P.Y>=Top && P.Y<=Top+Size)
			K.Triangle(Dawn,P+F*13,P-F*8+Side*7,P-F*8-Side*7);
		if (!PinLabel.IsEmpty())
		{
			const FVector2D Target=XY(PinLocation);
			const FVector2D To=Target-P;
			const float Extent=FMath::Max(FMath::Abs(To.X),FMath::Abs(To.Y));
			if (Extent > 1.f)
			{
				const FVector2D Dir=To.GetSafeNormal();
				for (float T=15; T<To.Size()-8; T+=10)
				{
					const FVector2D Dot=P+Dir*T;
					if (!Inside(Dot)) break;
					K.Line(Ocean,Dot,Dot+Dir*5,1.8f);
				}
			}
			if (Inside(Target)) K.Ring(Ocean,Target,9,24,2.5f);
		}
		K.Text(FString::Printf(TEXT("N  /  %.0f M      SPACE   %s VIEW"),Width*.01f,bRegional ? TEXT("LOCAL") : TEXT("REGIONAL")),Role::Caption,11,Chalk,Left,Top+Size+7);
		K.Text(bMeadow ? TEXT("Meadow Reach") : TEXT("The breakwater"),Role::Caption,26,Dawn,R,Y+136);
		K.Wrapped(GetObjective(),Role::Body,15,Amber,R,Y+188,450,24);
		K.Text(bOverview ? TEXT("Gold diamonds    Supplies      Hollow    Empty") : TEXT("White rings    Traders       Gold diamonds    Caches"),Role::Body,14,Dawn,R,Y+263);
		K.Text(bOverview ? TEXT("Zoom in for deposits, traders and the dust zone.") : TEXT("Green    Timber      White    Minerals      Blue    Camp"),Role::Body,14,Dawn,R,Y+296);
		K.Text(bOverview ? TEXT("Red    Lost kit") : TEXT("Red    Dust zone or lost kit"),Role::Body,14,Danger,R,Y+329);
		K.Text(PinLabel.IsEmpty() ? TEXT("Click a point to mark it on your compass") : PinCaption(),Role::Caption,14,Ocean,R,Y+373);
		K.Text(TEXT("Surveyed    T  Timber    S  Stone    X  Scrap    C  Parts"),Role::Body,13,Chalk,R,Y+403);
		int32 Row=0;
		for (const auto& Peer : Mode->GetCrew())
		{
			if (!Peer.Member || Peer.Member==Player->PlayerState || Row>=3) continue;
			const FVector D=Peer.Location-Here;
			K.Text(FString::Printf(TEXT("CREW    %.0f m    %s"),D.Size2D()/100.,OutlandsStyle::CompassName(D.Rotation().Yaw)),Role::Caption,13,Moss,R,Y+437+Row++*25);
		}
		for (const auto& S : State.Sites)
		{
			if ((S.Kind!="Recovery" && S.Id!=State.Home) || Row>=3) continue;
			const FVector D=S.Pose.GetLocation()-Player->GetPawn()->GetActorLocation();
			K.Text(FString::Printf(TEXT("%s    %.0f m    %s"),*Describe(S.Kind), D.Size2D()/100.,OutlandsStyle::CompassName(D.Rotation().Yaw)),Role::Caption,13,Amber,R,Y+437+Row++*25);
		}
		if (H > 602+Row*25)
			K.Wrapped(TEXT("Gather water and food along the banks. Use a lit hearth to distil water and cook your catch. Wear a dust hood in the red yard."),Role::Body,13,Chalk,R,Y+H-158,457,20);
	}
	K.Rect(Line,X+30,Y+H-53,W-60,1);
	K.Text(TEXT("Q / E    Pages       SPACE    Zoom       RMB    Clear pin       TAB    Close"),Role::Caption,12,Chalk,X+32,Y+H-37);
	K.Text(TEXT("RYLRA       ") + FNetworkVersion::GetProjectVersion(),Role::Caption,12,Amber,X+W-32,Y+H-37,Align::Right);
}
