#include "Outlands/OutlandsDealerBarks.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsDealerBarks)

namespace OutlandsBarkTables
{
	constexpr int32 KindCount = static_cast<int32>(EOutlandsBarkKind::Raiders) + 1;
	constexpr int32 MaxVariants = 4;

	// Short, salty, one breath each. {good} is the market good name.
	static const TCHAR* Mara[KindCount][MaxVariants] = {
		{ TEXT("Back again. Wipe your boots."), TEXT("Mara. You know the rules."), TEXT("Keep walking if you're broke."), TEXT("Coast's quiet. Don't trust it.") },
		{ TEXT("Keep your voice down."), TEXT("Cash talks. Quietly."), TEXT("Quick, before the tide turns."), nullptr },
		{ TEXT("Mind the planks on your way out."), TEXT("Go on. Earn."), TEXT("Don't bring heat back here."), nullptr },
		{ TEXT("Careful with that."), TEXT("Don't get caught holding it."), TEXT("Yours now. Not my problem."), nullptr },
		{ TEXT("Fair weight. Fair coin."), TEXT("That'll do."), TEXT("Not bad for a beachcomber."), nullptr },
		{ TEXT("Now that's a haul."), TEXT("You just paid my rent."), TEXT("Where did you find all that?"), nullptr },
		{ TEXT("Short on {good}. I'll pay over."), TEXT("Need {good}. Bring it, I'll be generous."), nullptr, nullptr },
		{ TEXT("Drowning in {good}. Prices down."), TEXT("Too much {good} on the yard. Cheap today."), nullptr, nullptr },
		{ TEXT("Boat's gone. See you at dawn."), TEXT("Day's done. Count your fingers."), nullptr, nullptr },
		{ TEXT("You're hot. The boat's been sweeping."), TEXT("That much cargo draws eyes."), nullptr, nullptr },
		{ TEXT("Not now. Deal with them first."), TEXT("Raiders close. Don't bring them to me."), nullptr, nullptr },
	};

	static const TCHAR* Rook[KindCount][MaxVariants] = {
		{ TEXT("HA! Look who washed up."), TEXT("Rook's open! Mostly legal!"), TEXT("Tide's in, friend. So am I."), TEXT("Don't just stand there, trade!") },
		{ TEXT("Let's see some coin!"), TEXT("Everything's for sale. Almost."), TEXT("Speak up, the surf's loud!"), nullptr },
		{ TEXT("Come back richer!"), TEXT("Mind the crabs!"), TEXT("Tell your friends. Not the patrols."), nullptr },
		{ TEXT("Sold! No refunds!"), TEXT("Pleasure doing crimes with you!"), TEXT("Hide it well!"), nullptr },
		{ TEXT("Lovely stuff!"), TEXT("Top shelf, that!"), TEXT("Crew'll want more of it!"), nullptr },
		{ TEXT("Now THAT'S a deal!"), TEXT("You beautiful scavenger!"), TEXT("Drinks on me! Someday!"), nullptr },
		{ TEXT("I need {good}! Paying stupid money!"), TEXT("Who's got {good}? Not me! Fix that!"), nullptr, nullptr },
		{ TEXT("Swimming in {good}! Take it off me!"), TEXT("{good}'s cheap, cheap, cheap!"), nullptr, nullptr },
		{ TEXT("Boat's away! Good haul!"), TEXT("Day's done. Sleep with one eye open."), nullptr, nullptr },
		{ TEXT("Whoa, you're loaded. Watch the water."), TEXT("That bag's a target, friend."), nullptr, nullptr },
		{ TEXT("Not now! Deal with that lot first!"), TEXT("Raiders! Keep 'em off my pier!"), nullptr, nullptr },
	};

	static const TCHAR* Vale[KindCount][MaxVariants] = {
		{ TEXT("The grove remembers who pays."), TEXT("You came the long way. Good."), TEXT("The trees say you've been busy."), TEXT("Vale. Speak softly.") },
		{ TEXT("Ask. Softly."), TEXT("The roots are listening."), TEXT("Trade like the tide: quiet."), nullptr },
		{ TEXT("Go. Leave no footprints."), TEXT("The grove keeps your secret."), TEXT("Return when the shadows are long."), nullptr },
		{ TEXT("Carry it like a prayer."), TEXT("It wants to be found. Don't let it."), TEXT("Yours. For now."), nullptr },
		{ TEXT("Good roots."), TEXT("The grove approves."), TEXT("A fair offering."), nullptr },
		{ TEXT("The trees take notice."), TEXT("A rich tide. Spend it quietly."), TEXT("Such weight you carried."), nullptr },
		{ TEXT("The grove thirsts for {good}."), TEXT("{good} is scarce here. I will pay."), nullptr, nullptr },
		{ TEXT("Too much {good}. It rots in the shade."), TEXT("The grove is heavy with {good}."), nullptr, nullptr },
		{ TEXT("Night comes. The boat is gone."), TEXT("Rest. The coast will not."), nullptr, nullptr },
		{ TEXT("You glow with cargo. So do targets."), TEXT("The water watches heavy hands."), nullptr, nullptr },
		{ TEXT("Not now. They are near."), TEXT("Wolves on the sand. Deal with them first."), nullptr, nullptr },
	};

	static const TCHAR* const* Row(int32 DealerIndex, EOutlandsBarkKind Kind)
	{
		const int32 KindIndex = FMath::Clamp(static_cast<int32>(Kind), 0, KindCount - 1);
		switch (FMath::Clamp(DealerIndex, 0, 2))
		{
		case 1: return Rook[KindIndex];
		case 2: return Vale[KindIndex];
		default: return Mara[KindIndex];
		}
	}
}

int32 UOutlandsDealerBarks::GetBarkLineCount(int32 DealerIndex, EOutlandsBarkKind Kind)
{
	const TCHAR* const* Lines = OutlandsBarkTables::Row(DealerIndex, Kind);
	int32 Count = 0;
	while (Count < OutlandsBarkTables::MaxVariants && Lines[Count]) ++Count;
	return Count;
}

FString UOutlandsDealerBarks::GetBarkLine(int32 DealerIndex, EOutlandsBarkKind Kind, int32 Variant, const FString& GoodName)
{
	const int32 Count = GetBarkLineCount(DealerIndex, Kind);
	if (Count <= 0) return FString();
	const TCHAR* const* Lines = OutlandsBarkTables::Row(DealerIndex, Kind);
	FString Line = Lines[((Variant % Count) + Count) % Count];
	if (Line.Contains(TEXT("{good}")))
	{
		Line = Line.Replace(TEXT("{good}"), GoodName.IsEmpty() ? TEXT("cargo") : *GoodName);
		// Sentence-start capitalisation when the good name opens the line.
		if (Line.Len() > 0) Line[0] = FChar::ToUpper(Line[0]);
	}
	return Line;
}

FString UOutlandsDealerBarks::PickBarkLine(int32 DealerIndex, EOutlandsBarkKind Kind, int32& InOutLastVariant, const FString& GoodName)
{
	const int32 Count = GetBarkLineCount(DealerIndex, Kind);
	if (Count <= 0) return FString();
	int32 Variant = FMath::RandRange(0, Count - 1);
	if (Count > 1 && Variant == InOutLastVariant) Variant = (Variant + 1) % Count;
	InOutLastVariant = Variant;
	return GetBarkLine(DealerIndex, Kind, Variant, GoodName);
}

EOutlandsDealerGesture UOutlandsDealerBarks::DefaultGestureForKind(EOutlandsBarkKind Kind)
{
	switch (Kind)
	{
	case EOutlandsBarkKind::TradeBuy:
	case EOutlandsBarkKind::TradeSell:
	case EOutlandsBarkKind::Shortage:
		return EOutlandsDealerGesture::ThumbsUp;
	case EOutlandsBarkKind::TradeBig:
		return EOutlandsDealerGesture::TaDa;
	default:
		return EOutlandsDealerGesture::None;
	}
}

FString UOutlandsDealerBarks::GestureAnimationPath(EOutlandsDealerGesture Gesture)
{
	switch (Gesture)
	{
	case EOutlandsDealerGesture::ThumbsUp: return TEXT("/MetaHumanCrowdContent/Animations/AS_Thumbs_Up.AS_Thumbs_Up");
	case EOutlandsDealerGesture::TaDa: return TEXT("/MetaHumanCrowdContent/Animations/AS_Ta_Da.AS_Ta_Da");
	default: return FString();
	}
}
