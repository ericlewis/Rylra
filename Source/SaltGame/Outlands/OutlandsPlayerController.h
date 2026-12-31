#pragma once

#include "Player/SaltPlayerController.h"
#include "LoadingProcessInterface.h"
#include "Outlands/OutlandsRunTypes.h"
#include "Outlands/OutlandsSurvivalTypes.h"
#include "OutlandsPlayerController.generated.h"

class URylraFieldComponent;
class AOutlandsSite;
class AOutlandsBuilding;
class UOutlandsSurvivalComponent;
class UOutlandsConstructionComponent;
class UOutlandsWeaponComponent;
class UOutlandsHarvestComponent;
class UOutlandsDrugComponent;
class UOutlandsTraversalComponent;
class UOutlandsFeedbackComponent;
class UOutlandsSoundscapeComponent;

UENUM()
enum class ERylraStructureAction : uint8 { Door, Lock, Repair, Reinforce, Dismantle };

UENUM()
enum class ERylraPackAction : uint8 { Craft, Cancel, Consume, Shore };

UCLASS()
class SALTGAME_API AOutlandsPlayerController : public ASaltPlayerController, public ILoadingProcessInterface
{
	GENERATED_BODY()
public:
	AOutlandsPlayerController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	virtual void SetupInputComponent() override;
	virtual void UpdateHiddenComponents(const FVector& Location, TSet<FPrimitiveComponentId>& Hidden) override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void OnUnPossess() override;
	virtual void ServerCheat_Implementation(const FString& Msg) override;
	virtual void ServerCheatAll_Implementation(const FString& Msg) override;
	bool CanAct() const;
	virtual bool ShouldShowLoadingScreen(FString& OutReason) const override;
	UFUNCTION(Server, Reliable) void ServerBuild(EOutlandsBuildPiece Piece, FVector_NetQuantize10 Location, uint8 QuarterTurns);
	UFUNCTION(Server, Reliable) void ServerStructure(ERylraStructureAction Action, AOutlandsBuilding* Building);
	UFUNCTION(Server, Reliable) void ServerTransfer(FGuid Id, FName Item, bool bDeposit);
	UFUNCTION(Server, Reliable) void ServerUseDevice(FGuid Id, bool bSecondary);
	UFUNCTION(Server, Reliable) void ServerPlaceDevice(FName Kind, FVector_NetQuantize10 Point, float Yaw);
	UFUNCTION(Server, Reliable) void ServerPack(ERylraPackAction Action, FName Item);
	UFUNCTION(Server, Reliable) void ServerSite(FName SiteName);
	UFUNCTION(Server, Reliable) void ServerTrade(int32 GoodIndex, int32 Amount, bool bBuy);
	UFUNCTION(Server, Reliable) void ServerFitPart(AOutlandsBuilding* Workbench, int32 Slot);
	UFUNCTION(Server, Reliable) void ServerConsumeCargo(int32 GoodIndex);
	UFUNCTION(Client, Reliable) void ClientNotice(const FString& Text, EOutlandsNoticeKind Kind, float Duration);
	UFUNCTION(Client, Reliable) void ClientGain(FName Resource, int32 Amount);
	UFUNCTION(Client, Unreliable) void ClientHealthFeedback(float Before, float After);
	UFUNCTION(Client, Reliable) void ClientBuildResult(bool bPlaced, bool bRemoved, const FString& Message);
	UFUNCTION(Client, Reliable) void ClientPlacedDevice(FName Kind);
	UFUNCTION(Client, Reliable) void ClientCampClosed();
	UFUNCTION(BlueprintPure) bool IsFirstPerson() const { return bFirstPerson; }
	UFUNCTION(BlueprintPure) AOutlandsSite* GetNearbySite() const;
	UFUNCTION(BlueprintPure) AOutlandsBuilding* GetNearbyBuilding() const;
	UFUNCTION(BlueprintPure) bool IsMarketOpen() const { return bMarketOpen; }
	void SetMarketOpen(bool bOpen);
	UFUNCTION(BlueprintPure) bool IsWorkbenchOpen() const { return bWorkbenchOpen; }
	UFUNCTION(BlueprintPure) bool IsStorageOpen() const { return bStorageOpen; }
	UFUNCTION(BlueprintPure) bool IsInventoryOpen() const { return bInventoryOpen; }
	/** Market, workbench, storage or inventory panel open (build mode is not a panel). */
	UFUNCTION(BlueprintPure) bool IsAnyPanelOpen() const { return IsFieldOpen() || bMarketOpen || bWorkbenchOpen || bStorageOpen || bInventoryOpen; }
	UFUNCTION(BlueprintCallable) void ToggleInventory();
	bool IsFieldOpen() const;
	UFUNCTION(BlueprintCallable) void CycleTradeQuantity();
	UFUNCTION(BlueprintCallable) void OnBuy();
	UFUNCTION(BlueprintCallable) void OnSell();
	UFUNCTION(BlueprintCallable) void OnConsume();
	UFUNCTION(BlueprintPure) int32 GetTradeQuantity() const { return TradeQuantity; }
	UFUNCTION(BlueprintPure) AOutlandsBuilding* GetContextBuilding() const { return ContextBuilding.Get(); }
	UFUNCTION(BlueprintPure) int32 GetSelectedGoodIndex() const { return SelectedGoodIndex; }
	UFUNCTION(BlueprintPure) int32 GetSelectedPartIndex() const { return SelectedPartIndex; }

	// --- Notice queue (WS0). Max 3 live notices, oldest evicted; HUD (WS5) draws GetNotices(). ---
	/** Legacy toast: an Info notice for 5 s. */
	void ShowToast(const FString& Message);
	/** Queues a notice; Duration <= 0 uses the kind default (Info 5, Gain 3, Success 7, Market 7, Warning 5). Broadcasts OnNoticeShown. */
	UFUNCTION(BlueprintCallable) void ShowNotice(const FString& Text, EOutlandsNoticeKind Kind = EOutlandsNoticeKind::Info, float Duration = 5.0f);
	/** Test hook: ShowNotice with Kind as an int (0 Info, 1 Gain, 2 Success, 3 Market, 4 Warning). */
	UFUNCTION(BlueprintCallable) void ShowToastKind(const FString& Text, int32 Kind);
	/** "+N Resource" Gain notice; repeated gains of the same resource within 1.5 s merge into one running total. */
	UFUNCTION(BlueprintCallable) void AddResourceGain(FName Resource, int32 Amount);
	/** Newest live notice text, or empty. Kept for the HUD toast slot and review_trade_ui.py state.json. */
	UFUNCTION(BlueprintPure) FString GetVisibleToast() const;
	/** Live notices, oldest first (at most 3). */
	UFUNCTION(BlueprintPure) TArray<FOutlandsNotice> GetNotices() const;
	UFUNCTION(BlueprintPure) int32 GetNoticeCount() const;
	UFUNCTION(BlueprintCallable) void ClearNotices();
	/** World time (GetTimeSeconds) when Survival first reported IsWorldReady in this world; -1 before that. */
	UFUNCTION(BlueprintPure) double GetWorldReadyAt() const { return WorldReadyAt; }

	UFUNCTION(BlueprintCallable) void CloseContextPanels();
	/** Common UI gets Escape before InputKey. Close the innermost world interaction first. */
	bool DismissContext();
	UFUNCTION(BlueprintCallable) void Interact();
	UFUNCTION(BlueprintCallable) bool InstallSelectedPart();
	/** Selects a building piece, workbench module or market row in the active context. */
	UFUNCTION(BlueprintCallable) bool SelectContextIndex(int32 Index);
	UFUNCTION(BlueprintPure) bool IsControlsHelpVisible() const { return bControlsHelpVisible; }
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<URylraFieldComponent> Field;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UOutlandsSurvivalComponent> Survival;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UOutlandsConstructionComponent> Construction;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UOutlandsWeaponComponent> ModularWeapon;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UOutlandsHarvestComponent> Harvesting;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UOutlandsDrugComponent> DrugEffects;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UOutlandsTraversalComponent> Traversal;
	/** WS2 owns the class; the subobject is named "Feedback". */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UOutlandsFeedbackComponent> Feedback;
	/** WS4 owns the class; the subobject is named "Soundscape". */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UOutlandsSoundscapeComponent> Soundscape;
	UPROPERTY(EditDefaultsOnly, Category="Outlands|Input") float InteractionRange = 360.0f;
	static constexpr int32 MaxVisibleNotices = 3;
	static constexpr float ResourceGainMergeSeconds = 1.5f;
private:
	bool bFirstPerson = false;
	void UpdateMenuInput();
	void PruneNotices();
	bool IsNoticeLive(const FOutlandsNotice& Notice, double Now) const;
	void OnToggleBuild();
	void OnCycleBuild();
	void OnRotateBuild();
	void OnPlaceBuild();
	void OnDismantle();
	void OnPreviousPart();
	void OnNextPart();
	void OnInstallPart();
	void OnSave();
	void OnLoad();
	void OnToggleHelp();
	bool bVaultJumpHeld = false;
	bool bMenuInputActive = false;
	bool bControlsHelpVisible = false;
	bool bMarketOpen = false;
	bool bWorkbenchOpen = false;
	bool bStorageOpen = false;
	bool bInventoryOpen = false;
	int32 TradeQuantity = 1;
	int32 SelectedGoodIndex = 0;
	int32 SelectedPartIndex = 0;
	UPROPERTY(Transient) TWeakObjectPtr<AOutlandsBuilding> ContextBuilding;
	UPROPERTY(Transient) TArray<FOutlandsNotice> Notices;
	double WorldReadyAt = -1.0;
};
