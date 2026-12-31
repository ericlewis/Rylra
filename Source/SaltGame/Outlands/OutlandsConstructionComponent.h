#pragma once

#include "Components/ActorComponent.h"
#include "Outlands/OutlandsSurvivalTypes.h"

#include "OutlandsConstructionComponent.generated.h"

class AOutlandsBuilding;
class URylraSupportProfile;
class UOutlandsSurvivalComponent;

/** Controller-owned construction tool with local previews and authoritative placement. */
UCLASS(BlueprintType, meta = (BlueprintSpawnableComponent))
class SALTGAME_API UOutlandsConstructionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOutlandsConstructionComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "Outlands|Construction") void ToggleBuildMode();
	UFUNCTION(BlueprintCallable, Category = "Outlands|Construction") void CyclePiece();
	UFUNCTION(BlueprintCallable, Category = "Outlands|Construction") void SelectPiece(EOutlandsBuildPiece Piece);
	UFUNCTION(BlueprintCallable, Category = "Outlands|Construction") void RotatePreview();
	UFUNCTION(BlueprintCallable, Category = "Outlands|Construction") bool ConfirmPlacement();
	UFUNCTION(BlueprintCallable, Category = "Outlands|Construction") bool DemolishTarget();
	UFUNCTION(BlueprintCallable, Category = "Outlands|Construction") bool DemolishBuilding(AOutlandsBuilding* Building);
	void ReceiveBuildResult(bool bPlaced, bool bRemoved, const FString& Message);
	/** Determine which pieces would lose their last connection to ground. */
	void FindDependents(const AOutlandsBuilding* Lost, TArray<AOutlandsBuilding*>& Falling) const;

	/** Uses the exact validation and resource transaction used by ConfirmPlacement. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Construction")
	bool PlacePieceAtTransform(const FTransform& Transform, EOutlandsBuildPiece Piece);

	UFUNCTION(BlueprintPure, Category = "Outlands|Construction")
	bool ValidatePlacement(const FTransform& Transform, EOutlandsBuildPiece Piece) const;

	UFUNCTION(BlueprintPure, Category = "Outlands|Construction") bool GetIsBuildMode() const { return bIsBuildMode; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction") FString GetStatusText() const { return StatusText; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction") EOutlandsBuildPiece GetSelectedPiece() const { return SelectedPiece; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction") AOutlandsBuilding* GetTargetBuilding() const { return TargetBuilding; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction") FTransform GetPreviewTransform() const { return PreviewTransform; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction") bool IsPreviewPlaceable() const { return bIsBuildMode && bPreviewPlaceable; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction") int32 GetSupportStrength(const FTransform& Transform, EOutlandsBuildPiece Piece) const;
	int32 GetPreviewStrength() const { return bHasPreview ? PreviewStrength : 0; }
	int32 GetBaseStrength() const;
	FLinearColor GetSupportColor() const;

	UFUNCTION(BlueprintPure, Category = "Outlands|Construction")
	static FString GetPieceDisplayName(EOutlandsBuildPiece Piece);

	// --- Construction feel (WS3) ---
	/** World time the ghost snapped to a different cell, quarter turn or piece (-1 before). WS4 plays the snap tick; WS5 may pulse. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction|Feel") double GetLastSnapChangedAt() const { return LastSnapChangedAt; }
	/** 0..1 breathing value driven into the ghost material at PreviewPulseHertz. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction|Feel") float GetPreviewPulse() const { return PreviewPulse; }
	/** World time of the last successful placement / rejected placement / dismantle (-1 before). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction|Feel") double GetLastPlacedAt() const { return LastPlacedAt; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction|Feel") double GetLastRejectedAt() const { return LastRejectedAt; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction|Feel") double GetLastDismantledAt() const { return LastDismantledAt; }
	/** The transient ghost actor (null until build mode has been entered once). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Construction|Feel") AOutlandsBuilding* GetPreviewBuilding() const { return PreviewBuilding; }

	static constexpr float PreviewPulseHertz = 0.6f;
	static constexpr float InvalidFlashSeconds = 0.15f;

	UFUNCTION(BlueprintPure, Category = "Outlands|Construction")
	static TMap<FName, int32> GetPieceCost(EOutlandsBuildPiece Piece);

	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Construction", meta = (ClampMin = "300"))
	float PlacementRange = 1100.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Outlands|Construction", meta = (ClampMin = "100"))
	float InteractionRange = 450.0f;

private:
	bool TraceView(FHitResult& OutHit) const;
	bool TraceGround(const FVector& Location, FHitResult& OutHit) const;
	FTransform SnapFromHit(const FHitResult& Hit, EOutlandsBuildPiece Piece) const;
	bool ValidatePlacementInternal(const FTransform& Transform, EOutlandsBuildPiece Piece, FString* OutReason, int32* OutStrength = nullptr) const;
	int32 FindSupport(const FTransform& Transform, EOutlandsBuildPiece Piece, const AOutlandsBuilding* Ignore,
		TMap<const AOutlandsBuilding*,int32>& Strengths) const;
	bool IsOccupied(const FTransform& Transform, EOutlandsBuildPiece Piece) const;
	bool HasWorldObstacle(const FTransform& Transform, EOutlandsBuildPiece Piece) const;
	void UpdatePreview();
	UOutlandsSurvivalComponent* FindSurvival() const;
	void NotifyPlacementRejected();
	double WorldTime() const;

	UPROPERTY(Transient) TObjectPtr<AOutlandsBuilding> PreviewBuilding;
	UPROPERTY(Transient) TObjectPtr<URylraSupportProfile> SupportProfile;
	int32 PreviewStrength = 0;
	UPROPERTY(Transient) TObjectPtr<AOutlandsBuilding> TargetBuilding;
	UPROPERTY(Transient) FTransform PreviewTransform;
	UPROPERTY(Transient) FString StatusText;
	UPROPERTY(Transient) EOutlandsBuildPiece SelectedPiece = EOutlandsBuildPiece::Foundation;
	bool bIsBuildMode = false;
	bool bHasPreview = false;
	bool bPreviewPlaceable = false;
	int32 RotationQuarterTurns = 0;

	double LastSnapChangedAt = -1.0;
	double LastPlacedAt = -1.0;
	double LastRejectedAt = -1.0;
	double LastDismantledAt = -1.0;
	float PreviewPulse = 0.5f;
	FIntVector LastSnapCell = FIntVector(MAX_int32, MAX_int32, MAX_int32);
	int32 LastSnapQuarterTurns = -1;
	EOutlandsBuildPiece LastSnapPiece = EOutlandsBuildPiece::Foundation;
};
