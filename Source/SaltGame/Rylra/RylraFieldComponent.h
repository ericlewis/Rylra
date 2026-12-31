#pragma once

#include "Components/ActorComponent.h"
#include "Rylra/RylraFieldState.h"
#include "RylraFieldComponent.generated.h"

class AOutlandsBuilding;
class AOutlandsPlayerController;
class AOutlandsResourceSite;
class UOutlandsSurvivalComponent;
class ARylraCampActor;
class ARylraBreakable;
struct FOutlandsCanvasKit;
enum class ERylraStrike : uint8 { Axe, Pick, Bullet, Blast };

struct FRylraRecipe
{
	FName Item;
	FString Label;
	int32 Yield;
	float Seconds;
	TMap<FName,int32> Cost;
	FName Station;
	int32 Tier;
	FString Use;
};

/** Survival state lives on the controller so an avatar death cannot erase the camp. */
UCLASS(BlueprintType)
class SALTGAME_API URylraFieldComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URylraFieldComponent();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	void ShareCamp(URylraFieldComponent* Host) { SharedCamp = Host; }
	void AdvanceHostedCamp(float Dt);
	void ApplySharedSites(const TArray<FRylraSite>& Sites, bool bRelay);
	void PlayBlast(FVector Origin);
	const FRylraFieldState& GetSettlement() const { return Shared().State; }
	void SetSprintHeld(bool bHeld);
	FGuid ClosestSiteId() const;
	void FinishPlacement(FName Kind) { if (Placement == Kind) Close(); }
	bool CanReachBuilding(const AOutlandsBuilding* Building, float Range) const;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

	UFUNCTION(BlueprintPure) FRylraFieldState GetFieldState() const { return State; }
	UFUNCTION(BlueprintPure) bool HasCover() const { return bCovered; }
	UFUNCTION(BlueprintPure) bool IsSprinting() const { return bRunning; }
	UFUNCTION(BlueprintPure) float GetStorm() const;
	UFUNCTION(BlueprintPure) float MovementScale() const;
	UFUNCTION(BlueprintPure) bool IsOpen() const { return Page >= 0; }
	bool HasEquipmentView() const { return Page >= 0 && Page < 3; }
	float PortraitYaw() const { return PreviewYaw; }
	bool DismissSearch();
	UFUNCTION(BlueprintPure) bool IsPlacing() const { return !Placement.IsNone(); }
	UFUNCTION(BlueprintPure) FString GetActionPrompt() const;
	UFUNCTION(BlueprintPure) FString GetObjective() const;
	/** Horizontal distance in metres to the player's chart pin. Negative when unmarked. */
	UFUNCTION(BlueprintPure) float GetWaypointDistance() const;
	UFUNCTION(BlueprintCallable) bool QueueRecipe(FName Item);
	UFUNCTION(BlueprintCallable) bool CancelLast();
	UFUNCTION(BlueprintCallable) bool UseItem(FName Item);
	UFUNCTION(BlueprintCallable) bool UseSite(bool bSecondary = false);
	UFUNCTION(BlueprintCallable) bool PlaceSite(FName Kind, FVector Point, float Yaw);
	UFUNCTION(BlueprintCallable) bool RepairStructure(AOutlandsBuilding* Building, bool bUpgrade);
	UFUNCTION(BlueprintCallable) bool GatherShore();
	UFUNCTION(BlueprintCallable) bool ToggleLock(AOutlandsBuilding* Building);
	void ForgetBuilding(FGuid Id);
	TArray<FName> StorageItems() const;
	int32 StorageCursor() const { return CrateCursor; }
	void OnImpact(bool bWood, FName Resource);
	static bool CanStrike(const AActor* Actor);
	static void CommittedHit(const FHitResult& Hit);
	bool Strike(const FHitResult& Hit, ERylraStrike Kind);
	bool CanHarvest() const;
	void Wound(float Amount);
	void Died();
	void Close();
	void TogglePage(int32 NewPage);
	bool HandleKey(const FKey& Key, EInputEvent Event);
	void DrawItem(const FOutlandsCanvasKit& Kit, FName Item, float X, float Y, float Size, float Alpha=1.f) const;
	void DrawStatus(const FOutlandsCanvasKit& Kit) const;
	void DrawBook(const FOutlandsCanvasKit& Kit);
	FRylraFieldState Capture() const;
	void Restore(const FRylraFieldState& Saved);
	FTransform SafeTransform(FTransform Fallback) const;
	static const TArray<FRylraRecipe>& Recipes();
	static FString Describe(FName Item);
	static const FRylraRecipe* FindRecipe(FName Item);
	static float Weather(float Hour, int32 Day);
private:
	// Remote server controllers keep their own body and orders. All camp writes
	// resolve to the listen host, including damage, crafting checks and salvage.
	UPROPERTY(Replicated) FRylraFieldState State;
	TWeakObjectPtr<URylraFieldComponent> SharedCamp;
	URylraFieldComponent& Shared() { return SharedCamp.IsValid() ? *SharedCamp.Get() : *this; }
	const URylraFieldComponent& Shared() const { return SharedCamp.IsValid() ? *SharedCamp.Get() : *this; }
	UFUNCTION(Server, Reliable) void ServerSprint(bool bHeld);
	UPROPERTY(Transient) TObjectPtr<AOutlandsPlayerController> Player;
	UPROPERTY(Transient) TObjectPtr<UOutlandsSurvivalComponent> Bag;
	UPROPERTY(Transient) TMap<FGuid,TObjectPtr<ARylraCampActor>> Camp;
	UPROPERTY(Transient) TObjectPtr<ARylraCampActor> Preview;
	TWeakObjectPtr<APawn> LastAvatar;
	FTransform Start;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> Survey;
	void CreateSurvey();
	void DrawInventory(const FOutlandsCanvasKit& Kit);
	void DrawBelt(const FOutlandsCanvasKit& Kit, float Left, float Top) const;
	void DrawVitals(const FOutlandsCanvasKit& Kit, float Left, float Top) const;
	bool ChooseAtPointer(bool bQuick);
	bool SearchKey(const FKey& Key, EInputEvent Event);
	TArray<FName> PackItems() const;
	TArray<FName> RecipeItems() const;
	static int32 RecipeGroup(FName Id);
	void ChooseBelt(int32 Slot);
	enum class EFieldAction : uint8 { Page, Category, Recipe, Item, Confirm, Cancel, Search, Clear, Gear, Belt, Turn, Close };
	struct FFieldHit
	{
		FBox2D Area;
		EFieldAction Action;
		int32 Index;
		FName Id;
	};
	TArray<FFieldHit> FieldHits;
	UPROPERTY() TArray<TObjectPtr<UTexture2D>> Sheets;
	FString Search;
	bool bSearching = false;
	bool bTurning = false;
	float DragX = 0;
	float PreviewYaw = 17.f;
	int32 Category = 0;
	int32 RecipeCursor = 0;
	float IntroTime = 0.f;
	FVector2D BookOrigin = FVector2D::ZeroVector;
	float BookScale = 0.f;
	bool bRegional = false;
	// Navigation belongs to this session. The world save contains the sites themselves.
	FString PinLabel;
	FVector PinLocation = FVector::ZeroVector;
	FVector ChartCenter = FVector::ZeroVector;
	float ChartSize = 0.f;
	float ChartWidth = 0.f;
	void PinNearest(FName Resource);
	bool PinChartPoint(FVector2D BookPoint);
	FString PinCaption() const;
	int32 Page = -1;
	int32 Cursor = 0;
	int32 CrateCursor = 0;
	float PressureClock = 0;
	float SinceTick = 0;
	float SinceDamage = 0;
	float LastFallSpeed = 0;
	float PlacementYaw = 0;
	float RecipeFlash = 0;
	FName Placement;
	FString LastAction;
	UPROPERTY(Replicated) bool bCovered = false;
	UPROPERTY(Replicated) bool bByFire = false;
	bool bSprinting = false;
	bool bRunning = false;
	UPROPERTY(Replicated) bool bExhausted = false;
	bool bEnvironmental = false;
	bool bInitialized = false;
	bool bRestoreHealth = false;
	bool bValidPreview = false;
	bool Ready() const;
	bool ChangeHealth(float Delta);
	void AdvanceBody(float Dt);
	void AdvanceCamp(float Dt);
	void AdvanceNature(float Dt);
	void RestoreEnvironment();
	void Collapse(AOutlandsBuilding* Building);
	void BreakProp(ARylraBreakable* Part, FVector Contact);
	void Shockwave(FVector Center);
	bool DamageTarget(AActor* Target, FVector Point, FVector From, ERylraStrike Kind, float Scale);
	void DropSalvage(FRylraSite&& Drop, FVector Position);
	void SettleCamp();
	void ApplyWear();
	void DiscardDebris();
	UPROPERTY(Transient) TObjectPtr<class UNiagaraSystem> BreakDust;
	UPROPERTY(Transient) TObjectPtr<class UNiagaraSystem> GlassDust;
	UPROPERTY(Transient) TObjectPtr<class USoundBase> BlastSound;
	UPROPERTY(Transient) TObjectPtr<class USoundBase> SplinterSound;
	UPROPERTY(Transient) TObjectPtr<class USoundBase> DentSound;
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> ShardMesh;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInterface> ShardSteel;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInterface> ShardWood;
	void Fragments(FVector Center, FVector Extent, bool bMetal, int32 Count);
	TArray<FVector> PendingBlasts;
	bool bResolvingImpacts = false;
	FString ImpactLabel;
	double ImpactUntil = 0;
	float ImpactLevel = 0;
	void AdvanceQueue(float Dt);
	void UpdatePreview();
	void SpawnSite(const FRylraSite& Site);
	void RemoveSite(int32 Index);
	void Message(const FString& Text, bool bSuccess = true);
	bool Reachable(const FVector& Target, float Range, const AActor* Ignore = nullptr) const;
	bool Near(FName Kind, float Radius = 400.f) const;
	int32 Closest() const;
	bool GroundPoint(FVector Desired, FVector& Result) const;
	bool CanPlace(FName Kind, FVector Point, FVector& Result) const;
	bool CanMake(const FRylraRecipe& Recipe, FString& Why) const;
	TArray<FName> PageItems() const;
	void ActivateSelection();
};
