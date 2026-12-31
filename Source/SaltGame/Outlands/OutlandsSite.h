#pragma once

#include "Engine/EngineTypes.h"
#include "GameFramework/Actor.h"
#include "Outlands/OutlandsDealerBarks.h"
#include "UObject/SoftObjectPtr.h"

#include "OutlandsSite.generated.h"

class AOutlandsPlayerController;
class UAnimSequence;
class UMaterialInterface;
class UMetaHumanInstance;
class UCapsuleComponent;
class UPointLightComponent;
class UPrimitiveComponent;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;
struct FOutlandsRunSummary;
struct FStreamableHandle;

/** A visible, map-placeable interaction point. The game mode also spawns these when a map has none. */
UCLASS(Abstract, Blueprintable)
class SALTGAME_API AOutlandsSite : public AActor
{
	GENERATED_BODY()

public:
	AOutlandsSite();

	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Outlands|Visuals")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Outlands|Visuals")
	TObjectPtr<UTextRenderComponent> MarkerText;

	/** Optional art overrides; the built-in cube stays usable until a map supplies assets. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outlands|Visuals")
	TObjectPtr<UStaticMesh> VisualMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outlands|Visuals")
	TObjectPtr<UMaterialInterface> VisualMaterial;

	virtual FString GetInteractLabel() const;

	/** Hides the floating world label (the HUD draws screen markers instead). Sticky across ConfigureDealer refreshes. */
	UFUNCTION(BlueprintCallable) void SetMarkerHiddenInGame(bool bHideMarker);
	UFUNCTION(BlueprintPure) bool IsMarkerHiddenInGame() const { return bMarkerHiddenInGame; }

	/** Subclasses that handle E themselves (e.g. WS6 drop stashes) return true; the game mode then calls SelfInteract. */
	virtual bool CanSelfInteract() const { return false; }
	virtual void SelfInteract(AOutlandsPlayerController* Player) {}

protected:
	void SetMarker(const FString& Text);
	bool bMarkerHiddenInGame = false;
};

UCLASS(Blueprintable)
class SALTGAME_API AOutlandsLootSite : public AOutlandsSite
{
	GENERATED_BODY()

public:
	AOutlandsLootSite();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Outlands|Cache") FName Outpost;
	void Restock(int32 InGoodIndex, int32 InUnits, const FText& GoodName);
	int32 TakeUnits(int32 MaxUnits);
	bool IsStocked() const { return Units > 0; }
	UFUNCTION(BlueprintPure) int32 GetGoodIndex() const { return GoodIndex; }
	UFUNCTION(BlueprintPure) int32 GetUnits() const { return Units; }
	virtual FString GetInteractLabel() const override;

private:
	int32 GoodIndex = INDEX_NONE;
	int32 Units = 0;
	FText StockName;
};

UCLASS(Blueprintable)
class SALTGAME_API AOutlandsTraderSite : public AOutlandsSite
{
	GENERATED_BODY()

public:
	AOutlandsTraderSite();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual FString GetInteractLabel() const override;

	// --- Dealer life (WS6): barks, gestures, stall event light ---
	/** Shows a bark line for Seconds (HUD draws GetCurrentBark) and optionally plays a MetaHuman gesture on the Body mesh. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Dealer") void Bark(const FString& Line, float Seconds = 4.0f, EOutlandsDealerGesture Gesture = EOutlandsDealerGesture::None);
	/** Picks a random line of Kind from this dealer's table (no immediate repeats) with the kind's default gesture. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Dealer") void BarkKind(EOutlandsBarkKind Kind, const FString& GoodName);
	/** Test/review hook: 0 greeting + thumbs up, 1 big-trade line + ta-da, 2 shortage line (no gesture), other = greeting only. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Dealer") void BarkForTest(int32 LineIndex);
	/** Plays AS_Thumbs_Up / AS_Ta_Da once on the Body mesh, then the dealer's idle resumes with its phase and rate. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Dealer") bool PlayGesture(EOutlandsDealerGesture Gesture);
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") bool IsGesturing() const;
	/** Asset name of the clip currently playing on the Body mesh (e.g. AS_Thumbs_Up, AS_MH_Neutral_Stand_Idle_Loop), empty without a dealer. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") FString GetDealerBodyAnimationName() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") bool IsDealerBodyPlaying() const;
	/** True once AS_Thumbs_Up and AS_Ta_Da finished their async preload (requested at BeginPlay; gestures are skipped, never sync-loaded, before then). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") bool AreGestureClipsLoaded() const { return ThumbsUpClip != nullptr && TaDaClip != nullptr; }
	/** World-space speech line above the dealer's head; visible only while GetCurrentBark() is non-empty. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") UTextRenderComponent* GetBarkText() const { return BarkText; }
	/** Amber stall light, lit (and pulsing) only while this dealer owns the market event. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") bool IsEventLightActive() const { return bEventLightActive; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") UPointLightComponent* GetEventLight() const { return EventLight; }
	/** Number of barks shown since BeginPlay (harness). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") int32 GetBarkCount() const { return BarkCount; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") float GetBarkDuration() const { return BarkDuration; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") EOutlandsBarkKind GetLastBarkKind() const { return LastBarkKind; }
	/** Dealer-coloured bark/label tint (Mara gold, Rook teal, Vale green). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Dealer") FLinearColor GetDealerColor() const;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Outlands|Market", meta=(ClampMin="0", ClampMax="2")) int32 DealerIndex = 0;
	UFUNCTION(BlueprintPure) FString GetDealerName() const;
	UFUNCTION(BlueprintPure) FString GetDealerPersonName() const;
	/** Stable dealer table: 0 Yard/Mara, 1 Tide/Rook, 2 Grove/Vale. */
	UFUNCTION(BlueprintPure) static FString DealerNameForIndex(int32 Index);
	UFUNCTION(BlueprintPure) static FString DealerPersonNameForIndex(int32 Index);
	/** Dealer bark line (WS6 fills); empty when silent. GetBarkShownAt is world time, -100 when never shown. */
	UFUNCTION(BlueprintPure) FString GetCurrentBark() const { return CurrentBark; }
	UFUNCTION(BlueprintPure) double GetBarkShownAt() const { return BarkShownAt; }
	UFUNCTION(BlueprintPure) AActor* GetDealerCharacter() const { return DealerCharacter; }
	UFUNCTION(BlueprintPure) UCapsuleComponent* GetDealerCollision() const { return DealerCollision; }
	UFUNCTION(BlueprintPure) bool IsDealerReacting() const;
	/** A prebuilt MetaHuman appearance; clothing and hair stay owned by its collection. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Outlands|Market") TSoftObjectPtr<UMetaHumanInstance> DealerAppearance;
	void ConfigureDealer(int32 Index, bool bBuildStall = false);

protected:
	FString CurrentBark;
	double BarkShownAt = -100.0;

private:
	void SpawnDealerCharacter();
	UFUNCTION() void OnDealerBumped(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		FVector NormalImpulse, const FHitResult& Hit);
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> StallParts;
	UPROPERTY(Transient) TObjectPtr<AActor> DealerCharacter;
	UPROPERTY(Transient) TObjectPtr<UCapsuleComponent> DealerCollision;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> DealerVisualRoot;
	float DealerHomeYaw = 0.0f;
	float DealerBumpStartTime = -100.0f;
	float DealerBumpAngle = 0.0f;
	FVector DealerBumpDirection = FVector::ZeroVector;
	bool bDealerBumpArmed = true;

	// --- Dealer life (WS6) ---
	void TickDealerLife(float DeltaSeconds, const APawn* PlayerPawn, const APlayerController* Player);
	void ResumeIdle();
	void PreloadGestureClips();
	void HandleGestureClipsLoaded();
	void EnsureBarkText();
	void UpdateBarkText(const APlayerController* Player);
	void EnsureEventLight();
	void SetEventLightActive(bool bActive);
	void HandleTradeCommitted(bool bBuy, int32 Units, int32 TotalPrice, int32 GoodIndex, AOutlandsTraderSite* Trader);
	void HandleMarketShift(int32 EventDealerIndex, int32 EventGoodIndex, bool bShortage);
	void HandleRunEnded(const FOutlandsRunSummary& Summary);
	FString GoodNameForIndex(int32 GoodIndex) const;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> EventLight;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> DealerIdle;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> ActiveGesture;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> ThumbsUpClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> TaDaClip;
	UPROPERTY(Transient) TObjectPtr<UTextRenderComponent> BarkText;
	TSharedPtr<FStreamableHandle> GestureLoadHandle;
	FTimerHandle GestureTimer;
	FDelegateHandle TradeHandle;
	FDelegateHandle MarketHandle;
	FDelegateHandle RunEndHandle;
	float BarkDuration = 4.0f;
	int32 BarkCount = 0;
	int32 LastVariant = -1;
	EOutlandsBarkKind LastBarkKind = EOutlandsBarkKind::Greeting;
	bool bGreeted = false;
	bool bHotWarned = false;
	bool bMarketWasOpenHere = false;
	bool bEventLightActive = false;
	double GestureStartedAt = -100.0;
	float IdlePositionAtGesture = 0.0f;
	double RaiderBarkAt = -100.0;
	double NextRaiderScanAt = 0.0;
	double NextIdleNudgeAt = 0.0;
};

UCLASS(Blueprintable)
class SALTGAME_API AOutlandsExtractionSite : public AOutlandsSite
{
	GENERATED_BODY()

public:
	AOutlandsExtractionSite();
	virtual FString GetInteractLabel() const override;
};

/** A finite material deposit that is included in the world save. */
UCLASS(Blueprintable)
class SALTGAME_API AOutlandsResourceSite : public AOutlandsSite
{
	GENERATED_BODY()
public:
	AOutlandsResourceSite();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual FString GetInteractLabel() const override;
	UFUNCTION(BlueprintCallable) int32 Harvest();
	/** An authoritative axe/pickaxe impact. Zero means wrong tool or depleted. */
	UFUNCTION(BlueprintCallable) int32 HitWithTool(FName ToolType);
	UFUNCTION(BlueprintCallable) void RestoreUnits(int32 Units);
	UFUNCTION(BlueprintPure) FName GetRequiredTool() const { return RequiredTool; }
	UFUNCTION(BlueprintPure) int32 GetHitsRemaining() const;
	/** Where the last tool hit came from (set by the harvest component before HitWithTool); OnNodeDepleting reports it. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="Outlands|Resource") FVector LastHitFrom = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Outlands|Resource") FName ResourceType = TEXT("Timber");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Outlands|Resource", meta=(ClampMin="0")) int32 RemainingUnits = 120;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Outlands|Resource", meta=(ClampMin="1")) int32 UnitsPerHarvest = 30;
	/** None keeps the existing E-to-gather salvage behavior. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Outlands|Resource") FName RequiredTool;
	/** Capsule coordinates and dimensions are local to the Mesh root. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Outlands|Resource|Collision") FVector HarvestCollisionOffset = FVector(0, 0, 150);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Outlands|Resource|Collision", meta=(ClampMin="1")) float HarvestCollisionRadius = 60.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Outlands|Resource|Collision", meta=(ClampMin="1")) float HarvestCollisionHalfHeight = 150.0f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Outlands|Resource|Collision") TObjectPtr<UCapsuleComponent> HarvestCollider;

private:
	void ApplyResourceState();
	int32 ConsumeUnits();
	ECollisionEnabled::Type StockedMeshCollision = ECollisionEnabled::QueryAndPhysics;
	bool bStockedMeshVisible = true;
	bool bStockedStateCaptured = false;
};
