#pragma once

// Owned by WS4 (Soundscape). The one-shot cue table: every gameplay beat maps
// to a set of Salt wave variants with a volume, a pitch range, a category
// master and an optional second layer. Only the physical subset of Salt's kit
// is used (impacts, plaster, debris, melee whoosh, foley, UI, end-of-round,
// pickups, chime, control-point); no portal/jump-pad/dash/teleport cues.

#include <initializer_list>

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "UObject/SoftObjectPtr.h"
#include "OutlandsCueTable.generated.h"

class USoundBase;

UENUM(BlueprintType)
enum class EOutlandsCue : uint8
{
	None = 0,
	// Harvesting
	SwingWhoosh,
	HarvestImpactTimber,
	HarvestImpactStone,
	NodeDepleted,
	WrongTool,
	ToolSwap,
	// Construction
	BuildPlace,
	BuildInvalid,
	Dismantle,
	DismantleMetal,
	DoorStart,
	DoorEnd,
	// Trade and caches
	TradeBuy,
	TradeSell,
	TradeFail,
	CacheLoot,
	CacheEmptied,
	MarketShift,
	// Drugs
	ConsumeEmber,
	ConsumeGhostleaf,
	ConsumeSignal,
	WoreOff,
	RecoveryDone,
	// Panels, notices, inventory
	MenuOpen,
	MenuClose,
	NoticeInfo,
	NoticeSuccess,
	NoticeWarning,
	ResourceGain,
	ResourceSpend,
	Save,
	// Run loop
	RunTick,
	RunTickFast,
	ExtractStart,
	ExtractCancel,
	ExtractVictory,
	ExtractCapture,
	ContractComplete,
	RunLost,
	// Body and threat
	RaiderKilled,
	PlayerHit,
	PlayerHealed,
	DealerGreeting,
	// Workbench (WS7 ledger: OnWeaponPartChanged)
	PartFitted,
	PartRemoved,
	Count UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EOutlandsCueCategory : uint8
{
	UI,
	World,
	Impact
};

USTRUCT(BlueprintType)
struct FOutlandsCueSet
{
	GENERATED_BODY()

	/** Random-variant pool (object paths under /Game/Audio). */
	UPROPERTY(BlueprintReadOnly) TArray<TSoftObjectPtr<USoundBase>> Variants;
	UPROPERTY(BlueprintReadOnly) float Volume = 1.0f;
	UPROPERTY(BlueprintReadOnly) FVector2D PitchRange = FVector2D(0.95f, 1.05f);
	/** 2D cues ignore the location; positional cues fall back to 2D for a zero location. */
	UPROPERTY(BlueprintReadOnly) bool b2D = true;
	UPROPERTY(BlueprintReadOnly) EOutlandsCueCategory Category = EOutlandsCueCategory::World;
	/** Minimum seconds between two plays of this cue (0 = none). */
	UPROPERTY(BlueprintReadOnly) float Cooldown = 0.0f;
	/** Optional second layer played with the variant (same location). */
	UPROPERTY(BlueprintReadOnly) TSoftObjectPtr<USoundBase> Layer;
	UPROPERTY(BlueprintReadOnly) float LayerVolume = 0.5f;
	UPROPERTY(BlueprintReadOnly) float LayerPitch = 1.0f;

	/** Resolved on first use, parallel to Variants (null = missing asset). */
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> Loaded;
	UPROPERTY(Transient) TObjectPtr<USoundBase> LoadedLayer = nullptr;
	int32 LastVariant = INDEX_NONE;
	double LastPlayedAt = -1000.0;
	bool bResolved = false;
};

/** Static cue mapping shared by the soundscape; built lazily, no assets loaded at CDO time. */
UCLASS(BlueprintType)
class SALTGAME_API UOutlandsCueTable : public UObject
{
	GENERATED_BODY()
public:
	UOutlandsCueTable();

	/** Fills the table (idempotent). */
	void Build();
	const FOutlandsCueSet* Find(EOutlandsCue Cue) const;
	FOutlandsCueSet* Find(EOutlandsCue Cue);
	/** Picks a variant (never the same one twice in a row when the pool allows), resolving assets on demand. */
	USoundBase* PickVariant(EOutlandsCue Cue, float& OutPitch);
	/** The resolved layer sound for the cue, or null. */
	USoundBase* GetLayer(EOutlandsCue Cue);
	float GetCategoryMaster(EOutlandsCueCategory Category) const;

	UFUNCTION(BlueprintPure) static FName CueName(EOutlandsCue Cue);
	UFUNCTION(BlueprintPure) static EOutlandsCue CueFromName(FName Name);
	UFUNCTION(BlueprintPure) int32 GetCueSetCount() const { return Sets.Num(); }
	UFUNCTION(BlueprintPure) int32 GetVariantCount(EOutlandsCue Cue) const;
	UFUNCTION(BlueprintPure) bool HasCue(EOutlandsCue Cue) const { return Sets.Contains(Cue); }
	/** Resolves every variant and layer; returns the number of paths that do not exist on disk. */
	UFUNCTION(BlueprintCallable) int32 CountMissingAssets();
	UFUNCTION(BlueprintPure) TArray<FName> GetCueNames() const;

	/** Category masters so the whole mix can be rebalanced in one edit. */
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float MasterUI = 0.6f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float MasterWorld = 0.8f;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Audio") float MasterImpact = 1.0f;

private:
	void Add(EOutlandsCue Cue, std::initializer_list<const TCHAR*> Paths, float Volume, FVector2D Pitch, bool b2D, EOutlandsCueCategory Category, float Cooldown = 0.0f);
	void AddLayer(EOutlandsCue Cue, const TCHAR* Path, float Volume, float Pitch = 1.0f);
	void Resolve(FOutlandsCueSet& Set);
	static FSoftObjectPath ObjectPath(const TCHAR* AssetPath);

	UPROPERTY(Transient) TMap<EOutlandsCue, FOutlandsCueSet> Sets;
	bool bBuilt = false;
};
