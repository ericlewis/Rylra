#include "Outlands/OutlandsCueTable.h"

#include "Sound/SoundBase.h"
#include "UObject/UObjectIterator.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsCueTable)

namespace OutlandsCueAssets
{
	// Folder roots of Salt's shipped kit (verified on disk).
	constexpr const TCHAR* SfxDir = TEXT("/Game/Audio/Sounds/SFX/");
	constexpr const TCHAR* ImpactsDir = TEXT("/Game/Audio/Sounds/Impacts/");
	constexpr const TCHAR* FoleyDir = TEXT("/Game/Audio/Sounds/Foley_Misc/");
	constexpr const TCHAR* UIDir = TEXT("/Game/Audio/Sounds/UI/");
	constexpr const TCHAR* MetaDir = TEXT("/Game/Audio/MetaSounds/");
	constexpr const TCHAR* WavesDir = TEXT("/Game/Audio/SoundWaves/SFX/");
}

UOutlandsCueTable::UOutlandsCueTable()
{
}

FSoftObjectPath UOutlandsCueTable::ObjectPath(const TCHAR* AssetPath)
{
	// "/Game/Audio/Sounds/SFX/Salt_MeleeWhoosh_01" -> ".../Salt_MeleeWhoosh_01.Salt_MeleeWhoosh_01"
	FString Path(AssetPath);
	if (Path.Contains(TEXT(".")))
	{
		return FSoftObjectPath(Path);
	}
	int32 Slash = INDEX_NONE;
	Path.FindLastChar(TEXT('/'), Slash);
	const FString Name = Slash == INDEX_NONE ? Path : Path.Mid(Slash + 1);
	return FSoftObjectPath(Path + TEXT(".") + Name);
}

void UOutlandsCueTable::Add(EOutlandsCue Cue, std::initializer_list<const TCHAR*> Paths, float Volume, FVector2D Pitch, bool b2D, EOutlandsCueCategory Category, float Cooldown)
{
	FOutlandsCueSet& Set = Sets.FindOrAdd(Cue);
	Set.Variants.Reset();
	for (const TCHAR* Path : Paths)
	{
		Set.Variants.Add(TSoftObjectPtr<USoundBase>(ObjectPath(Path)));
	}
	Set.Volume = Volume;
	Set.PitchRange = Pitch;
	Set.b2D = b2D;
	Set.Category = Category;
	Set.Cooldown = Cooldown;
	Set.bResolved = false;
}

void UOutlandsCueTable::AddLayer(EOutlandsCue Cue, const TCHAR* Path, float Volume, float Pitch)
{
	if (FOutlandsCueSet* Set = Sets.Find(Cue))
	{
		Set->Layer = TSoftObjectPtr<USoundBase>(ObjectPath(Path));
		Set->LayerVolume = Volume;
		Set->LayerPitch = Pitch;
	}
}

void UOutlandsCueTable::Build()
{
	if (bBuilt) return;
	bBuilt = true;
	const FVector2D Flat(1.0f, 1.0f);
	const FVector2D Narrow(0.95f, 1.05f);
	const FVector2D Wide(0.85f, 1.15f);
	const FVector2D Impact(0.9f, 1.1f);
	auto P = [](const TCHAR* Root, const TCHAR* Name) { return FString(Root) + Name; };
	// std::initializer_list needs stable storage; FStrings are built into locals first.

	// --- Harvesting. The harvest component plays no samples of its own (WS4 ledger applied); the
	// soundscape owns the swing/impact variants while CVar Outlands.Audio.HarvestCues is 1 (default).
	// At 0 the feedback component's pitch-varied local layer takes over (never both).
	{
		const FString W1 = P(OutlandsCueAssets::SfxDir, TEXT("Salt_MeleeWhoosh_01")), W2 = P(OutlandsCueAssets::SfxDir, TEXT("Salt_MeleeWhoosh_02")), W3 = P(OutlandsCueAssets::SfxDir, TEXT("Salt_MeleeWhoosh_03")), W4 = P(OutlandsCueAssets::SfxDir, TEXT("Salt_MeleeWhoosh_04"));
		Add(EOutlandsCue::SwingWhoosh, { *W1, *W2, *W3, *W4 }, 0.8f, Wide, false, EOutlandsCueCategory::World);
		const FString M1 = P(OutlandsCueAssets::SfxDir, TEXT("Salt_MeleeImpact_01")), M2 = P(OutlandsCueAssets::SfxDir, TEXT("Salt_MeleeImpact_02")), M3 = P(OutlandsCueAssets::SfxDir, TEXT("Salt_MeleeImpact_03"));
		Add(EOutlandsCue::HarvestImpactTimber, { *M1, *M2, *M3 }, 1.0f, Impact, false, EOutlandsCueCategory::Impact);
		FString Plaster[10];
		for (int32 Index = 0; Index < 10; ++Index) Plaster[Index] = P(OutlandsCueAssets::ImpactsDir, *FString::Printf(TEXT("Salt_ImpactPlaster_%02d"), Index + 1));
		Add(EOutlandsCue::HarvestImpactStone, { *Plaster[0], *Plaster[1], *Plaster[2], *Plaster[3], *Plaster[4], *Plaster[5], *Plaster[6], *Plaster[7], *Plaster[8], *Plaster[9] }, 1.0f, Impact, false, EOutlandsCueCategory::Impact);
		FString Debris[7];
		for (int32 Index = 0; Index < 7; ++Index) Debris[Index] = P(OutlandsCueAssets::ImpactsDir, *FString::Printf(TEXT("Salt_ImpactPlasterDebris_%02d"), Index + 1));
		Add(EOutlandsCue::NodeDepleted, { *Debris[0], *Debris[1], *Debris[2], *Debris[3], *Debris[4], *Debris[5], *Debris[6] }, 0.9f, FVector2D(0.55f, 0.7f), false, EOutlandsCueCategory::Impact, 0.2f);
		AddLayer(EOutlandsCue::NodeDepleted, *P(OutlandsCueAssets::ImpactsDir, TEXT("Salt_EnemyDestroyed_03")), 0.5f, 0.6f);
		const FString Back = TEXT("/Game/Rylra/Audio/SW_Latch");
		Add(EOutlandsCue::WrongTool, { *Back }, 0.6f, FVector2D(0.85f, 0.85f), true, EOutlandsCueCategory::UI, 0.4f);
		const FString S1 = P(OutlandsCueAssets::FoleyDir, TEXT("Salt_WeaponSwap_01")), S2 = P(OutlandsCueAssets::FoleyDir, TEXT("Salt_WeaponSwap_02")), S3 = P(OutlandsCueAssets::FoleyDir, TEXT("Salt_WeaponSwap_03"));
		Add(EOutlandsCue::ToolSwap, { *S1, *S2, *S3 }, 0.7f, Narrow, true, EOutlandsCueCategory::World, 0.15f);

		// --- Construction
		Add(EOutlandsCue::BuildPlace, { *Plaster[0], *Plaster[2], *Plaster[4], *Plaster[6], *Plaster[8] }, 0.9f, Impact, false, EOutlandsCueCategory::Impact);
		AddLayer(EOutlandsCue::BuildPlace, *M2, 0.5f, 0.8f);
		Add(EOutlandsCue::BuildInvalid, { *Back }, 0.8f, FVector2D(0.8f, 0.85f), true, EOutlandsCueCategory::UI, 0.2f);
		Add(EOutlandsCue::Dismantle, { *Debris[0], *Debris[2], *Debris[4], *Debris[6] }, 1.0f, Impact, false, EOutlandsCueCategory::Impact);
		Add(EOutlandsCue::DismantleMetal, { *Debris[1], *Debris[3], *Debris[5] }, 1.0f, Impact, false, EOutlandsCueCategory::Impact);
		AddLayer(EOutlandsCue::DismantleMetal, *P(OutlandsCueAssets::ImpactsDir, TEXT("Salt_EnemyDestroyed_05")), 0.5f, 0.7f);
		// No creak asset ships with Salt: a weapon-swap latch and a foley step stand in for the hinge.
		Add(EOutlandsCue::DoorStart, { *S2 }, 0.7f, FVector2D(0.72f, 0.78f), false, EOutlandsCueCategory::World);
		Add(EOutlandsCue::DoorEnd, { *P(OutlandsCueAssets::FoleyDir, TEXT("Salt_FoleyStep_05")), *P(OutlandsCueAssets::FoleyDir, TEXT("Salt_FoleyStep_07")) }, 0.7f, FVector2D(0.55f, 0.65f), false, EOutlandsCueCategory::World);

		// --- Trade and caches
		const FString B1 = P(OutlandsCueAssets::SfxDir, TEXT("Salt_BasePickup_01")), B2 = P(OutlandsCueAssets::SfxDir, TEXT("Salt_BasePickup_02")), B3 = P(OutlandsCueAssets::SfxDir, TEXT("Salt_BasePickup_03"));
		Add(EOutlandsCue::TradeBuy, { *B1, *B2, *B3 }, 0.8f, Narrow, true, EOutlandsCueCategory::UI);
		AddLayer(EOutlandsCue::TradeBuy, *P(OutlandsCueAssets::WavesDir, TEXT("Text_Pop")), 0.5f);
		Add(EOutlandsCue::TradeSell, { *P(OutlandsCueAssets::SfxDir, TEXT("SFX_Chime_03A")) }, 0.7f, Narrow, true, EOutlandsCueCategory::UI);
		AddLayer(EOutlandsCue::TradeSell, *P(OutlandsCueAssets::UIDir, TEXT("Salt_UI_Lobby_Select")), 0.5f);
		Add(EOutlandsCue::TradeFail, { *Back }, 0.7f, FVector2D(0.85f, 0.85f), true, EOutlandsCueCategory::UI, 0.2f);
		Add(EOutlandsCue::CacheLoot, { *P(OutlandsCueAssets::SfxDir, TEXT("Salt_ItemReplenish_01")), *P(OutlandsCueAssets::SfxDir, TEXT("Salt_ItemReplenish_02")) }, 0.8f, Narrow, false, EOutlandsCueCategory::World);
		Add(EOutlandsCue::CacheEmptied, { *P(OutlandsCueAssets::SfxDir, TEXT("Salt_PickUpWeapon_01")) }, 0.8f, Flat, true, EOutlandsCueCategory::UI);
		AddLayer(EOutlandsCue::CacheEmptied, *P(OutlandsCueAssets::SfxDir, TEXT("Salt_ControlPoint_CapturedByFriendly_01")), 0.6f);
		Add(EOutlandsCue::MarketShift, { *P(OutlandsCueAssets::SfxDir, TEXT("Salt_ControlPoint_CapturedByEnemy_01")) }, 0.5f, FVector2D(0.9f, 0.9f), true, EOutlandsCueCategory::UI, 1.0f);

		// --- Drugs (no dash/portal/jump-pad cues: tonal rule)
		const FString Z1 = P(OutlandsCueAssets::FoleyDir, TEXT("Salt_ZoomIn_01")), Z2 = P(OutlandsCueAssets::FoleyDir, TEXT("Salt_ZoomIn_02")), Z3 = P(OutlandsCueAssets::FoleyDir, TEXT("Salt_ZoomIn_03"));
		Add(EOutlandsCue::ConsumeEmber, { *Z1, *Z2, *Z3 }, 0.8f, FVector2D(1.05f, 1.15f), true, EOutlandsCueCategory::UI);
		AddLayer(EOutlandsCue::ConsumeEmber, *B2, 0.5f, 1.1f);
		Add(EOutlandsCue::ConsumeGhostleaf, { *P(OutlandsCueAssets::MetaDir, TEXT("sfx_Heal_nl_metaPreset")) }, 0.8f, Flat, true, EOutlandsCueCategory::UI);
		Add(EOutlandsCue::ConsumeSignal, { *P(OutlandsCueAssets::UIDir, TEXT("Salt_UI_Lobby_Highlight_01")) }, 0.8f, FVector2D(0.6f, 0.6f), true, EOutlandsCueCategory::UI);
		AddLayer(EOutlandsCue::ConsumeSignal, *Z2, 0.5f, 0.8f);
		Add(EOutlandsCue::WoreOff, { *P(OutlandsCueAssets::FoleyDir, TEXT("Salt_ZoomOut_01")), *P(OutlandsCueAssets::FoleyDir, TEXT("Salt_ZoomOut_02")), *P(OutlandsCueAssets::FoleyDir, TEXT("Salt_ZoomOut_03")) }, 0.6f, Narrow, true, EOutlandsCueCategory::UI);
		Add(EOutlandsCue::RecoveryDone, { *P(OutlandsCueAssets::UIDir, TEXT("Salt_UI_Lobby_Highlight_02")) }, 0.45f, Flat, true, EOutlandsCueCategory::UI);

		// --- Panels and notices
		const FString H1 = P(OutlandsCueAssets::UIDir, TEXT("Salt_UI_SubMenu_Highlight_01")), H2 = P(OutlandsCueAssets::UIDir, TEXT("Salt_UI_SubMenu_Highlight_02"));
		Add(EOutlandsCue::MenuOpen, { TEXT("/Game/Rylra/Audio/SW_Fieldbook") }, 0.5f, Flat, true, EOutlandsCueCategory::UI, 0.1f);
		Add(EOutlandsCue::MenuClose, { *Back }, 0.45f, Flat, true, EOutlandsCueCategory::UI, 0.1f);
		Add(EOutlandsCue::NoticeInfo, { *P(OutlandsCueAssets::WavesDir, TEXT("Text_Pop")) }, 0.25f, Narrow, true, EOutlandsCueCategory::UI, 0.4f);
		Add(EOutlandsCue::NoticeSuccess, { *P(OutlandsCueAssets::UIDir, TEXT("Salt_UI_MainMenu_Select")) }, 0.55f, Flat, true, EOutlandsCueCategory::UI, 0.5f);
		Add(EOutlandsCue::NoticeWarning, { *Back }, 0.5f, Flat, true, EOutlandsCueCategory::UI, 0.5f);
		Add(EOutlandsCue::ResourceGain, { *H1 }, 0.3f, FVector2D(1.0f, 1.08f), true, EOutlandsCueCategory::UI, 0.25f);
		Add(EOutlandsCue::ResourceSpend, { *H2 }, 0.3f, FVector2D(0.78f, 0.82f), true, EOutlandsCueCategory::UI, 0.25f);
		Add(EOutlandsCue::Save, { *P(OutlandsCueAssets::WavesDir, TEXT("Text_Pop")) }, 0.35f, FVector2D(0.9f, 0.9f), true, EOutlandsCueCategory::UI, 2.0f);

		// --- Run loop
		const FString Tick = P(OutlandsCueAssets::SfxDir, TEXT("Salt_EndOfRound-Tick-01"));
		Add(EOutlandsCue::RunTick, { *Tick }, 0.7f, Flat, true, EOutlandsCueCategory::UI);
		Add(EOutlandsCue::RunTickFast, { *Tick }, 0.75f, FVector2D(1.15f, 1.15f), true, EOutlandsCueCategory::UI);
		Add(EOutlandsCue::ExtractStart, { *H1 }, 0.5f, FVector2D(0.9f, 0.9f), true, EOutlandsCueCategory::UI);
		Add(EOutlandsCue::ExtractCancel, { *Back }, 0.6f, FVector2D(0.8f, 0.8f), true, EOutlandsCueCategory::UI);
		Add(EOutlandsCue::ExtractVictory, { *P(OutlandsCueAssets::SfxDir, TEXT("Salt_EndOfRound-Victory_01")) }, 0.9f, Flat, true, EOutlandsCueCategory::UI);
		Add(EOutlandsCue::ExtractCapture, { *P(OutlandsCueAssets::SfxDir, TEXT("Salt_ControlPoint_CapturedByFriendly_01")) }, 0.6f, Flat, true, EOutlandsCueCategory::UI);
		Add(EOutlandsCue::ContractComplete, { *P(OutlandsCueAssets::SfxDir, TEXT("Salt_KillingSpree_03")) }, 0.7f, Flat, true, EOutlandsCueCategory::UI);
		Add(EOutlandsCue::RunLost, { *P(OutlandsCueAssets::SfxDir, TEXT("Salt_EndOfRound-Defeat_01")) }, 0.8f, Flat, true, EOutlandsCueCategory::UI);

		// --- Body and threat
		FString Destroyed[7];
		for (int32 Index = 0; Index < 7; ++Index) Destroyed[Index] = P(OutlandsCueAssets::ImpactsDir, *FString::Printf(TEXT("Salt_EnemyDestroyed_%02d"), Index + 1));
		Add(EOutlandsCue::RaiderKilled, { *Destroyed[0], *Destroyed[1], *Destroyed[2], *Destroyed[3], *Destroyed[4], *Destroyed[5], *Destroyed[6] }, 0.6f, Narrow, false, EOutlandsCueCategory::Impact);
		Add(EOutlandsCue::PlayerHit, { *P(OutlandsCueAssets::FoleyDir, TEXT("Salt_FoleyStep_02")), *P(OutlandsCueAssets::FoleyDir, TEXT("Salt_FoleyStep_04")), *P(OutlandsCueAssets::FoleyDir, TEXT("Salt_FoleyStep_08")) }, 0.4f, FVector2D(0.65f, 0.75f), true, EOutlandsCueCategory::World, 0.25f);
		Add(EOutlandsCue::PlayerHealed, { *P(OutlandsCueAssets::MetaDir, TEXT("sfx_Heal_nl_metaPreset")) }, 0.35f, Flat, true, EOutlandsCueCategory::UI, 2.0f);
		Add(EOutlandsCue::DealerGreeting, { *P(OutlandsCueAssets::UIDir, TEXT("Salt_UI_Lobby_Highlight_01")) }, 0.5f, Narrow, false, EOutlandsCueCategory::World, 1.0f);

		// --- Workbench: a rifle module fitted/removed (weapon-swap latch + a plaster clank layer; the weapon component's local 2D clank yields to this).
		const FString Clank = P(OutlandsCueAssets::ImpactsDir, TEXT("Salt_ImpactPlaster_03"));
		Add(EOutlandsCue::PartFitted, { *S1, *S2, *S3 }, 0.9f, FVector2D(0.98f, 1.04f), true, EOutlandsCueCategory::World, 0.1f);
		AddLayer(EOutlandsCue::PartFitted, *Clank, 0.35f, 1.3f);
		Add(EOutlandsCue::PartRemoved, { *S1, *S2, *S3 }, 0.9f, FVector2D(0.84f, 0.9f), true, EOutlandsCueCategory::World, 0.1f);
		AddLayer(EOutlandsCue::PartRemoved, *Clank, 0.35f, 1.1f);
	}
}

const FOutlandsCueSet* UOutlandsCueTable::Find(EOutlandsCue Cue) const
{
	return Sets.Find(Cue);
}

FOutlandsCueSet* UOutlandsCueTable::Find(EOutlandsCue Cue)
{
	return Sets.Find(Cue);
}

void UOutlandsCueTable::Resolve(FOutlandsCueSet& Set)
{
	if (Set.bResolved) return;
	Set.bResolved = true;
	Set.Loaded.SetNum(Set.Variants.Num());
	for (int32 Index = 0; Index < Set.Variants.Num(); ++Index)
	{
		Set.Loaded[Index] = Set.Variants[Index].LoadSynchronous();
		if (!Set.Loaded[Index])
		{
			UE_LOG(LogTemp, Warning, TEXT("[Outlands audio] Missing cue asset %s"), *Set.Variants[Index].ToString());
		}
	}
	Set.LoadedLayer = Set.Layer.IsNull() ? nullptr : Set.Layer.LoadSynchronous();
	if (!Set.Layer.IsNull() && !Set.LoadedLayer)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Outlands audio] Missing cue layer %s"), *Set.Layer.ToString());
	}
}

USoundBase* UOutlandsCueTable::PickVariant(EOutlandsCue Cue, float& OutPitch)
{
	OutPitch = 1.0f;
	FOutlandsCueSet* Set = Sets.Find(Cue);
	if (!Set) return nullptr;
	Resolve(*Set);
	TArray<int32> Candidates;
	for (int32 Index = 0; Index < Set->Loaded.Num(); ++Index)
	{
		if (Set->Loaded[Index] && (Index != Set->LastVariant || Set->Loaded.Num() == 1)) Candidates.Add(Index);
	}
	if (Candidates.IsEmpty())
	{
		for (int32 Index = 0; Index < Set->Loaded.Num(); ++Index)
			if (Set->Loaded[Index]) Candidates.Add(Index);
	}
	if (Candidates.IsEmpty()) return nullptr;
	const int32 Chosen = Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
	Set->LastVariant = Chosen;
	OutPitch = FMath::FRandRange(static_cast<float>(Set->PitchRange.X), static_cast<float>(Set->PitchRange.Y));
	return Set->Loaded[Chosen];
}

USoundBase* UOutlandsCueTable::GetLayer(EOutlandsCue Cue)
{
	FOutlandsCueSet* Set = Sets.Find(Cue);
	if (!Set) return nullptr;
	Resolve(*Set);
	return Set->LoadedLayer;
}

float UOutlandsCueTable::GetCategoryMaster(EOutlandsCueCategory Category) const
{
	switch (Category)
	{
	case EOutlandsCueCategory::UI: return MasterUI;
	case EOutlandsCueCategory::Impact: return MasterImpact;
	default: return MasterWorld;
	}
}

FName UOutlandsCueTable::CueName(EOutlandsCue Cue)
{
	const UEnum* Enum = StaticEnum<EOutlandsCue>();
	return Enum ? FName(*Enum->GetNameStringByValue(static_cast<int64>(Cue))) : NAME_None;
}

EOutlandsCue UOutlandsCueTable::CueFromName(FName Name)
{
	const UEnum* Enum = StaticEnum<EOutlandsCue>();
	if (!Enum || Name.IsNone()) return EOutlandsCue::None;
	const int64 Value = Enum->GetValueByNameString(Name.ToString());
	return Value == INDEX_NONE ? EOutlandsCue::None : static_cast<EOutlandsCue>(Value);
}

int32 UOutlandsCueTable::GetVariantCount(EOutlandsCue Cue) const
{
	const FOutlandsCueSet* Set = Sets.Find(Cue);
	return Set ? Set->Variants.Num() : 0;
}

int32 UOutlandsCueTable::CountMissingAssets()
{
	Build();
	int32 Missing = 0;
	for (TPair<EOutlandsCue, FOutlandsCueSet>& Pair : Sets)
	{
		Resolve(Pair.Value);
		for (const TObjectPtr<USoundBase>& Sound : Pair.Value.Loaded) if (!Sound) ++Missing;
		if (!Pair.Value.Layer.IsNull() && !Pair.Value.LoadedLayer) ++Missing;
	}
	return Missing;
}

TArray<FName> UOutlandsCueTable::GetCueNames() const
{
	TArray<FName> Names;
	for (const TPair<EOutlandsCue, FOutlandsCueSet>& Pair : Sets) Names.Add(CueName(Pair.Key));
	return Names;
}
