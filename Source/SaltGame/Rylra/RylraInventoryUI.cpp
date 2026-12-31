#include "Rylra/RylraFieldComponent.h"

#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rylra/RylraGameState.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsStyle.h"
#include "Outlands/OutlandsSurvivalComponent.h"
#include "Rylra/RylraCamera.h"
#include "Rylra/RylraCampActor.h"

namespace RylraInventoryUI
{
	const FLinearColor Paper(.94f,.92f,.86f), Muted(.66f,.637f,.582f), Faded(.41f,.405f,.38f);
	const FLinearColor Coal(.017f,.016f,.014f,.73f), Glass(.16f,.15f,.144f,.43f);
	const FLinearColor Hover(.29f,.28f,.255f,.59f), Active(.036f,.148f,.254f,.89f);
	const FLinearColor Light(.51f,.793f,.99f), ReadyInk(.55f,.79f,.248f), Rust(1.f,.415f,.21f);
	const FLinearColor Rule(.86f,.83f,.77f,.23f);
	FString GearTip(FName Id)
	{
		if (const auto* R = URylraFieldComponent::FindRecipe(Id)) return R->Use;
		if (Id=="Timber") return TEXT("Cut on the wooded slopes. Used in building, camp upkeep and fire.");
		if (Id=="Stone") return TEXT("Break from exposed rocks. Used in foundations, hearths and tool wraps.");
		if (Id=="Ore") return TEXT("Mine with a pickaxe. A lit barrel furnace turns ore into refined stock.");
		if (Id=="Components" || Id=="Scrap") return TEXT("Salvage from caches and the old works. Used for camp hardware and electrical parts.");
		if (Id=="Seed") return TEXT("Plant in a raised bed. Add water or leave the bed open to rain.");
		if (Id=="Fiber") return TEXT("Gather from trees and raised beds. Use to make dressings, tool wraps and clothing.");
		if (Id=="Brine") return TEXT("Shore water. Distil at a lit hearth before drinking.");
		if (Id=="Catch") return TEXT("Cook a catch by the fire to make two meals.");
		if (Id=="Ration" || Id=="Produce") return TEXT("Eat to restore 24 food.");
		if (Id=="Charcoal") return TEXT("Produced by burning wood. Used for filters and generator fuel.");
		return TEXT("Stow at a camp storage crate for safekeeping.");
	}
	bool Usable(FName Id)
	{
		return Id=="Ration" || Id=="Meal" || Id=="Produce" || Id=="Water" || Id=="Salts" ||
			Id=="Repair" || Id=="Dressing" || Id=="Mask" || Id=="Coat" || Id=="Plates" || ARylraCampActor::HasModel(Id);
	}

	FString CostLine(const FRylraRecipe& Recipe)
	{
		TArray<FString> Costs;
		for (const auto& Pair : Recipe.Cost)
		{
			const FString Label=Pair.Value==1 && Pair.Key=="Components" ? TEXT("Component") : URylraFieldComponent::Describe(Pair.Key);
			Costs.Add(FString::Printf(TEXT("%d %s"),Pair.Value,*Label));
		}
		return FString::Join(Costs,TEXT("   ·   "));
	}

	void FilterMark(const FOutlandsCanvasKit& K,int32 Index,float X,float Y,FLinearColor Ink)
	{
		const auto P=[&](int32 A,int32 B){return FVector2D(X+A,Y+B);};
		const auto Stroke=[&](int32 A,int32 B,int32 C,int32 D,float Weight=2.f)
			{K.Line(Ink,P(A,B),P(C,D),Weight);};
		switch (Index)
		{
		case 0:
			for (int I=0;I<3;++I)
			{
				K.Rect(Ink,X-10,Y-8+6*I,3,3);
				K.Rect(Ink,X-4,Y-8+6*I,14,3);
			}
			break;
		case 1:
			K.Rect(Ink,X-10,Y-6,20,14);
			Stroke(-4,-9,4,-9); Stroke(-4,-10,-4,-6); Stroke(4,-10,4,-6);
			K.Rect(Coal,X-4,Y-.5f,8,3); K.Rect(Coal,X-1.5f,Y-3,3,8);
			break;
		case 2:
			K.Triangle(Ink,P(-4,-9),P(-14,-3),P(-11,2));
			K.Triangle(Ink,P(4,-9),P(14,-3),P(11,2));
			K.Rect(Ink,X-7,Y-8,14,17);
			K.Polygon(Coal,P(0,-9),4,10);
			break;
		case 3:
			Stroke(-12,8,0,-10,3); Stroke(0,-10,12,8,3); Stroke(-13,8,13,8);
			Stroke(0,-8,0,7); Stroke(-3,7,0,0); Stroke(0,0,3,7);
			break;
		case 4:
			K.Triangle(Ink,P(5,-12),P(-9,2),P(2,2));
			K.Triangle(Ink,P(-5,12),P(9,-2),P(-2,-2));
			break;
		case 5:
			for (int S : {-1,1})
			{
				Stroke(S,-7,10*S,-9); Stroke(S,8,10*S,6);
				Stroke(S,-7,S,8); Stroke(10*S,-10,10*S,7);
				Stroke(3*S,-3,8*S,-4,1); Stroke(3*S,1,8*S,0,1);
			}
			break;
		}
	}
}

void URylraFieldComponent::DrawInventory(const FOutlandsCanvasKit& InKit)
{
	using namespace RylraInventoryUI;
	using Font=EOutlandsTextRole;
	using Align=EOutlandsTextAlign;

	const auto* Mode=GetWorld()->GetGameState<ARylraGameState>();
	if (!Mode || !InKit.Canvas) return;
	FOutlandsCanvasKit K=InKit;
	// Scale the whole composition uniformly, including all pointer targets.
	K.S=FMath::Min(InKit.Canvas->SizeX/1500.f,InKit.Canvas->SizeY/850.f);
	if (K.S<=0) return;
	K.W=InKit.Canvas->SizeX/K.S;
	K.H=InKit.Canvas->SizeY/K.S;
	BookOrigin=FVector2D::ZeroVector;
	BookScale=K.S;
	FieldHits.Reset();
	float MouseX=-100,MouseY=-100;
	if (Player->GetMousePosition(MouseX,MouseY))
	{
		if (bTurning)
		{
			PreviewYaw=FRotator::NormalizeAxis(PreviewYaw+(MouseX-DragX)*.56f/K.S);
			DragX=MouseX;
		}
	}
	const FVector2D Mouse(MouseX/K.S,MouseY/K.S);
	using Action=EFieldAction;
	auto Zone=[&](float X,float Y,float W,float H,Action Kind,int32 Row=0,FName Id=NAME_None)
	{
		const FBox2D Box(FVector2D(X,Y),FVector2D(X+W,Y+H));
		FieldHits.Add({Box,Kind,Row,Id});
		return Box.IsInside(Mouse);
	};
	const float L=(K.W-1396)*.5f, C=L+428, R=C+494, Top=(K.H-850)*.5f;
	constexpr float IW=464, RW=474;
	const float Belt=K.H-116;
	const auto Pack=PackItems(), Plans=RecipeItems();
	const auto& Items=Page==0 ? Pack : Plans;
	Cursor=FMath::Clamp(Cursor,0,FMath::Max(0,Items.Num()-1));
	RecipeCursor=FMath::Clamp(Page ? Cursor : RecipeCursor,0,FMath::Max(0,Plans.Num()-1));
	const FName ActiveId=Items.IsValidIndex(Cursor) ? Items[Cursor] : NAME_None;
	const FRylraRecipe* Recipe=Page==0 ? nullptr : FindRecipe(ActiveId);
	const int32 Qty=ActiveId.IsNone() ? 0 : Bag->GetItemCount(ActiveId);
	const bool Place=Qty>0 && ARylraCampActor::HasModel(ActiveId);
	FString Why;
	const bool CanAct=Page==0 ? Usable(ActiveId) : Place || (Recipe && CanMake(*Recipe,Why));
	K.Rect(FLinearColor(.012f,.011f,.009f,.14f),0,0,K.W,K.H);

	// The left column is the equipped player, not a generic body or a second pawn.
	K.Text(TEXT("OPERATOR"),Font::Field,24,Paper,L,Top+22);
	K.Text(FString::Printf(TEXT("DAY %02d"),Mode->GetDayNumber()),Font::Field,13,Muted,L+397,Top+32,Align::Right);
	K.Rect(Rule,L,Top+62,399,1);
	if (const auto* Camera=Cast<ARylraCamera>(Player->PlayerCameraManager))
	{
		if (auto* Portrait=Camera->GetPortrait())
			K.Canvas->K2_DrawMaterial(Portrait,K.ToScreen(L-55,Top+54),K.ToScreen(362,579),FVector2D::ZeroVector);
	}
	const bool Rotating=Zone(L-21,Top+68,294,526,Action::Turn);
	K.Text(TEXT("‹     DRAG TO ROTATE     ›"),Font::Field,10,Rotating? Paper : Muted,L+126,Top+591,Align::Center);
	const auto Stat=[&](const TCHAR* Name,float Value,int32 Row,FLinearColor Color)
	{
		const float X=L+268,Y=Top+161+Row*59;
		K.Rect(FLinearColor(.016f,.015f,.012f,.37f),X,Y,130,52);
		K.Text(Name,Font::Field,11,Muted,X+9,Y+14);
		K.Text(FString::FromInt(FMath::RoundToInt(Value)),Font::Field,18,Paper,X+120,Y+9,Align::Right);
		K.Bar(X+9,Y+39,111,2.5f,FMath::Clamp(Value/100.f,0.f,1.f),Color,Rule);
	};
	Stat(TEXT("ARMOUR"),State.Armor,0,Light);
	Stat(TEXT("WARMTH"),State.Warmth,1,FLinearColor(.9f,.44f,.15f));
	Stat(TEXT("STAMINA"),State.Stamina,2,ReadyInk);
	Stat(TEXT("WETNESS"),State.Wetness,3,Light);
	Stat(TEXT("EXPOSURE"),State.Exposure,4,Rust);

	K.Text(TEXT("EQUIPMENT"),Font::Field,17,Paper,L,Top+620);
	const FName Garments[]={"Helmet","Gloves","Boots","Coat","Mask","Plates"};
	const bool Worn[]={true,true,true,State.bCoat,State.bMask,State.Armor>0};
	FString HoverHint;
	for (int32 I=0;I<6;++I)
	{
		const float X=L+67*I,Y=Top+651;
		const bool bSelectable=!Worn[I] || (I==5 && State.Armor<55 && Bag->GetItemCount(Garments[I]));
		const bool bHot=bSelectable ? Zone(X,Y,63,63,Action::Gear,I,Garments[I])
			: FBox2D(FVector2D(X,Y),FVector2D(X+63,Y+63)).IsInside(Mouse);
		K.Rect(bHot?Hover:Glass,X,Y,63,63);
		DrawItem(K,Garments[I],X+6,Y+5,51,Worn[I] ? 1.f : bHot ? .57f : .185f);
		if (Worn[I]) K.Rect(ReadyInk,X,Y+60,63,3);
		if (bHot) HoverHint=Describe(Garments[I])+(!bSelectable ? TEXT("   /   Equipped") : Bag->GetItemCount(Garments[I]) ? TEXT("   /   Equip") : TEXT("   /   View recipe"));
	}
	K.Text(HoverHint.IsEmpty()? TEXT("Wearable kit") : HoverHint,Font::Field,11,Muted,L+399,Top+625,Align::Right);

	// Item inspection and the four existing keyboard pages.
	const TCHAR* Tabs[]={TEXT("INVENTORY"),TEXT("CRAFT"),TEXT("CAMP"),TEXT("MAP")};
	for (int I=0;I<4;++I)
	{
		const float X=C+I*117;
		const bool bHot=Zone(X,Top+25,113,38,Action::Page,I);
		K.Rect(I==Page ? FLinearColor(.37f,.34f,.285f,.48f) : bHot ? Hover : Coal,X,Top+25,113,38);
		K.Text(FString::FromInt(I+1),Font::Field,11,Muted,X+9,Top+36);
		K.Text(Tabs[I],Font::Field,13,I==Page ? Paper : Muted,X+64,Top+34,Align::Center);
		if (Page==I) K.Rect(Paper,X,Top+61,113,2);
	}
	K.Rect(Coal,C,Top+82,IW,262);
	if (!ActiveId.IsNone())
	{
		K.Rect(Glass,C+15,Top+98,102,102);
		DrawItem(K,ActiveId,C+22,Top+105,88);
		K.Text(Describe(ActiveId).ToUpper(),Font::Field,21,Paper,C+134,Top+98);
		K.Text(Recipe ? FString::Printf(TEXT("MAKES  %d      /      %.0f SEC      /      OWNED  %d"),Recipe->Yield,Recipe->Seconds,Qty)
			: FString::Printf(TEXT("IN PACK     ×%d"),Qty),Font::Field,11,Muted,C+135,Top+133);
		K.Wrapped(GearTip(ActiveId),Font::Body,12,Paper,C+135,Top+158,307,17);
		K.Rect(Rule,C+15,Top+214,IW-30,1);
		if (Recipe)
		{
			int32 CostIndex=0;
			for (const auto& Pair : Recipe->Cost)
			{
				const int32 Have=Bag->GetItemCount(Pair.Key);
				const float X=C+16+CostIndex++*144;
				DrawItem(K,Pair.Key,X,Top+230,32);
				K.Text(Describe(Pair.Key),Font::Field,12,Muted,X+39,Top+224);
				K.Text(FString::Printf(TEXT("%d / %d"),Have,Pair.Value),Font::Field,14,Have>=Pair.Value ? ReadyInk : Rust,X+39,Top+242);
			}
		}
		else
		{
			K.Text(Usable(ActiveId)? TEXT("Right-click to use this item.") : TEXT("Use this resource in a recipe or store it at camp."),
				Font::Body,13,Muted,C+16,Top+235);
		}
		if (CanAct)
		{
			const bool Hot=Zone(C+15,Top+278,IW-30,49,Action::Confirm,0,ActiveId);
			K.Rect(Hot ? FLinearColor(.67f,.207f,.068f) : FLinearColor(.43f,.116f,.053f),C+15,Top+278,IW-30,49);
			const TCHAR* Label=Place?TEXT("PLACE IN WORLD"):Recipe?TEXT("CRAFT"):ActiveId=="Mask" || ActiveId=="Coat" || ActiveId=="Plates"?TEXT("EQUIP"):TEXT("USE ITEM");
			K.Text(Label,Font::Field,17,Paper,C+31,Top+290);
			K.Text(TEXT("ENTER"),Font::Field,12,Paper,C+432,Top+295,Align::Right);
		}
		else
		{
			K.Rect(Glass,C+15,Top+278,IW-30,49);
			K.Text(Recipe ? Why : TEXT("CRAFTING MATERIAL"),Font::Field,14,Recipe?Rust:Muted,C+31,Top+292);
		}
	}
	else
	{
		K.Text(Page==0 ? TEXT("EMPTY PACK") : TEXT("NO MATCHES"),Font::Field,21,Paper,C+21,Top+105);
		K.Wrapped(Page==0 ? GetObjective() : TEXT("Clear the search or choose another category."),Font::Body,14,Muted,C+21,Top+162,405,22);
	}

	const int32 First=Page==0 ? FMath::Max(0,Cursor/6-3)*6 : 0;
	K.Text(TEXT("INVENTORY"),Font::Field,21,Paper,C,Top+365);
	K.Text(FString::Printf(TEXT("%d STACKS"),Pack.Num()),Font::Field,12,Muted,C+IW,Top+376,Align::Right);
	for (int32 I=0;I<24;++I)
	{
		const float X=C+78*(I%6), Y=Top+406+78*(I/6);
		const int32 Index=First+I;
		const bool Filled=Pack.IsValidIndex(Index);
		const bool Selected=Filled && Page==0 && Index==Cursor;
		const bool Hot=Filled && Zone(X,Y,74,74,Action::Item,Index,Pack[Index]);
		K.Rect(Selected? Active : Hot? Hover : Glass,X,Y,74,74);
		if (!Filled) continue;
		const FName Id=Pack[Index];
		DrawItem(K,Id,X+7,Y+4,59);
		K.Text(TEXT("×")+FString::FromInt(Bag->GetItemCount(Id)),Font::Field,14,Paper,X+69,Y+52,Align::Right);
		if (Selected) K.Rect(Light,X,Y+71,74,3);
		if (Hot) HoverHint=Describe(Id);
	}
	if (First>0 || First+24<Pack.Num()) K.Text(FString::Printf(TEXT("%d — %d"),First+1,FMath::Min(First+24,Pack.Num())),Font::Field,11,Muted,C+205,Top+377);
	for (int I=0;I<6;++I) Zone(C+78*I,Belt,74,74,Action::Belt,I);
	DrawBelt(K,C,Belt);

	// Recipe filters and search always remain alongside the pack.
	int32 Known=0;
	for (const auto& Entry : Recipes()) Known+=Entry.Tier<=State.Research;
	K.Text(TEXT("CRAFTING"),Font::Field,24,Paper,R,Top+22);
	K.Text(FString::Printf(TEXT("%d / %d LEARNED"),Known,Recipes().Num()),Font::Field,13,Muted,R+RW-48,Top+32,Align::Right);
	const bool ExitHot=Zone(R+RW-31,Top+24,31,33,Action::Close);
	K.Rect(ExitHot ? Hover : Coal,R+RW-31,Top+24,31,33);
	for (int S : {-1,1}) K.Line(Paper,FVector2D(R+RW-16+6*S,Top+34),FVector2D(R+RW-16-6*S,Top+46),2);
	const TCHAR* Filters[]={TEXT("ALL"),TEXT("SUPPLIES"),TEXT("GEAR"),TEXT("CAMP"),TEXT("POWER"),TEXT("PLANS")};
	for (int I=0;I<6;++I)
	{
		const float X=R+79.5f*I;
		const bool Hot=Zone(X,Top+72,76.5f,51,Action::Category,I);
		K.Rect(Category==I ? Active : Hot ? Hover : Glass,X,Top+72,76.5f,51);
		FilterMark(K,I,X+38,Top+89,Category==I?Paper:Muted);
		K.Text(Filters[I],Font::Field,9.5f,Category==I?Paper:Muted,X+38,Top+104,Align::Center);
	}
	const bool HasFilter=!Search.IsEmpty();
	const bool SearchHot=Zone(R,Top+131,RW-(HasFilter?40:0),35,Action::Search);
	K.Rect(SearchHot || bSearching? Hover : Coal,R,Top+131,RW,35);
	K.Ring(Muted,FVector2D(R+16,Top+146),5.7f,16,1.8f);
	K.Line(Muted,FVector2D(R+20,Top+150),FVector2D(R+26,Top+156),2.f);
	const bool Blink=bSearching && FMath::Fmod(GetWorld()->GetTimeSeconds(),1.)<.55;
	K.Text(HasFilter || bSearching ? Search+(Blink?TEXT("|"):TEXT("")) : TEXT("Search recipes"),Font::Body,12,
		HasFilter || bSearching ? Paper : Muted,R+37,Top+140);
	if (HasFilter) Zone(R+RW-40,Top+131,40,35,Action::Clear);
	K.Text(HasFilter?TEXT("×"):TEXT("/"),Font::Field,16,Muted,R+RW-20,Top+137,Align::Center);
	constexpr int32 Rows=8;
	const int32 Offset=FMath::Clamp(RecipeCursor-3,0,FMath::Max(0,Plans.Num()-Rows));
	if (!Plans.Num()) K.Text(TEXT("No recipes found"),Font::Field,16,Muted,R+17,Top+202);
	for (int I=Offset;I<FMath::Min(Offset+Rows,Plans.Num());++I)
	{
		const FName Item=Plans[I];
		const auto* Plan=FindRecipe(Item);
		if (!Plan) continue;
		const float Y=Top+175+(I-Offset)*57;
		const bool Selected=Page>0 && Cursor==I;
		const bool Hot=Zone(R,Y,RW-7,53,Action::Recipe,I,Item);
		const bool Locked=Plan->Tier>State.Research;
		const bool ReadyToPlace=ARylraCampActor::HasModel(Item) && Bag->GetItemCount(Item)>0;
		FString Block;
		const bool Available=ReadyToPlace || CanMake(*Plan,Block);
		K.Rect(Selected?Active:Hot?Hover:Glass,R,Y,RW-7,53);
		if (Selected || Available) K.Rect(Selected?Light:ReadyInk,R,Y,3,53);
		DrawItem(K,Item,R+8,Y+4,45,Locked?.46f:1.f);
		K.Text(Plan->Label,Font::Field,16,Locked ? Muted : Paper,R+64,Y+4);
		const FString Line=CostLine(*Plan);
		const float Detail=FMath::Min(12.f,12.f*328.f/FMath::Max(1.f,float(K.Measure(Line,Font::Field,12).X)));
		K.Text(Line,Font::Field,Detail,Muted,R+65,Y+27);
		if (Locked)
		{
			K.Ring(Faded,FVector2D(R+439,Y+23),5,14,2,.76f,1.24f);
			K.Rect(Faded,R+432,Y+23,14,11);
		}
		else K.Text(ReadyToPlace ? TEXT("PLACE") : FString::Printf(TEXT("%.0fs"),Plan->Seconds),Font::Field,12,
			Available ? ReadyInk : Muted,R+449,Y+17,Align::Right);
	}
	if (Plans.Num()>Rows)
	{
		K.Rect(Coal,R+RW-3,Top+175,3,452);
		K.Rect(Muted,R+RW-3,Top+175+452.f*Offset/Plans.Num(),3,452.f*Rows/Plans.Num());
	}
	K.Text(TEXT("QUEUE"),Font::Field,14,Paper,R,Top+641);
	for (int I=0;I<5;++I)
	{
		const float X=R+62+46*I;
		K.Rect(Glass,X,Top+637,43,43);
		if (State.Orders.IsValidIndex(I)) DrawItem(K,State.Orders[I].Recipe,X+3,Top+639,37);
	}
	if (State.Orders.Num())
	{
		const auto& Order=State.Orders[0];
		if (const auto* Task=FindRecipe(Order.Recipe))
		{
			K.Bar(R+62,Top+678,43,3,1.f-Order.Left/Task->Seconds,ReadyInk);
			K.Text(!Task->Station.IsNone() && !Near(Task->Station)? TEXT("Return to ")+Describe(Task->Station) :
				FString::Printf(TEXT("%s    %.1fs"),*Task->Label,Order.Left),Font::Field,13,ReadyInk,R,Top+694);
		}
		const bool CancelHot=Zone(R+306,Top+639,168,39,Action::Cancel);
		K.Rect(CancelHot ? Hover : Coal,R+306,Top+639,168,39);
		K.Text(TEXT("CANCEL LAST"),Font::Field,12,Paper,R+390,Top+650,Align::Center);
	}
	else if (RecipeFlash>0) K.Text(LastAction,Font::Field,13,Muted,R,Top+695);
	DrawVitals(K,R+RW-231,Belt-4);
	K.Text(TEXT("CAMP RESEARCH"),Font::Field,11,Muted,R,Belt+1);
	K.Text(FString::Printf(TEXT("Tier %d"),State.Research),Font::Field,20,Paper,R,Belt+19);
	for (int I=0;I<2;++I) K.Rect(I<State.Research ? ReadyInk : Glass,R+I*91,Belt+59,86,5);
	K.Wrapped(GetObjective(),Font::Field,13,Paper,L,Belt+8,378,21);
	K.Rect(FLinearColor(.009f,.009f,.008f,.81f),0,K.H-30,K.W,30);
	const int32 Minutes=FMath::FloorToInt(Mode->GetTimeOfDayHours()*60.f);
	const FVector Here=Player->GetPawn()->GetActorLocation();
	K.Text(FString::Printf(TEXT("%02d:%02d      /      %d CR      /      %.0f, %.0f m     %s"),Minutes/60,Minutes%60,Mode->GetCredits(),
		Here.X*.01f,Here.Y*.01f,OutlandsStyle::CompassName(Player->GetControlRotation().Yaw)),Font::Field,12,Paper,L,K.H-24);
	K.Text(TEXT("Q / E    Pages         ENTER    Confirm         TAB    Close"),Font::Field,12,Muted,R+RW,K.H-24,Align::Right);
	if (!HoverHint.IsEmpty()) K.Text(HoverHint,Font::Field,12,Light,K.W*.5f,K.H-24,Align::Center);
}
