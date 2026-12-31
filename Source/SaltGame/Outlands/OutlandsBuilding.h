#pragma once

#include "GameFramework/Actor.h"
#include "Outlands/OutlandsSurvivalTypes.h"

#include "OutlandsBuilding.generated.h"

class UCameraShakeBase;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;
class UNiagaraSystem;
class USceneComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * One saved, grid-aligned building piece. The same actor also draws the unsaved placement preview.
 *
 * Construction feel (WS3): a placed piece settles into place (visual batches only, colliders never
 * move), the placement ghost breathes through M_BuildGhost when that recipe asset exists, doors
 * swing their visual hinge while their collision switches instantly, and dismantling throws
 * physics debris. Direct sound/VFX/shake fallbacks are gated by Outlands.Construction.LocalFeedback.
 */
UCLASS(Blueprintable)
class SALTGAME_API AOutlandsBuilding : public AActor
{
	GENERATED_BODY()

public:
	AOutlandsBuilding();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	void SetCondition(float Value) { Condition = FMath::Clamp(FMath::RoundToInt(Value), 0, 180); }
	float GetCondition() const { return Condition; }
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category = "Outlands|Building")
	void ConfigureFromRecord(const FOutlandsBuildingRecord& InRecord);

	UFUNCTION(BlueprintPure, Category = "Outlands|Building")
	FOutlandsBuildingRecord GetRecord() const { return Record; }

	UFUNCTION(BlueprintPure, Category = "Outlands|Building")
	bool IsDoorOpen() const { return Record.Piece == EOutlandsBuildPiece::Door && Record.bDoorOpen; }

	/** Flips the saved door state and collision instantly; the visible leaf swings over DoorSwingSeconds. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Building")
	bool ToggleDoor();
	void SetProtection(bool bPlated, bool bSecured);
	void SetWallDamage(float FractionLost, const FVector& Contact, bool bRepair);
	UFUNCTION(BlueprintPure) bool IsSecured() const { return bLocked; }
	UFUNCTION(BlueprintPure) bool IsReinforced() const { return bReinforced; }

	UFUNCTION(BlueprintPure, Category = "Outlands|Building")
	bool IsPreview() const { return bIsPreview; }

	/** Preview actors have no persistent ID and never block movement or placement traces. */
	void SetPreviewState(bool bPreview, bool bValid);

	// --- Placement settle (WS3) ---
	/** Drops the visual batches SettleDropCentimeters low at SettleStartScale and eases them to rest; colliders stay put. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Building|Feel")
	void PlayPlacementSettle();
	/** 0..1 progress of the settle, 1 when idle. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Building|Feel")
	float GetSettleAlpha() const;
	UFUNCTION(BlueprintPure, Category = "Outlands|Building|Feel")
	bool IsSettling() const { return SettleStartedAt >= 0.0; }
	/** World time of the last PlayPlacementSettle, -1 before. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Building|Feel")
	double GetSettleStartedAt() const { return LastSettleStartedAt; }

	// --- Ghost preview (WS3) ---
	/** Drives the M_BuildGhost 'Pulse' (0..1) and 'Invalid' (0/1) scalars; no-op on the opaque fallback. */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Building|Feel")
	void SetPreviewPulse(float Pulse, bool bValid);
	/** Forces the amber invalid look for Seconds (rejected placement). */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Building|Feel")
	void FlashInvalid(float Seconds);
	UFUNCTION(BlueprintPure, Category = "Outlands|Building|Feel")
	bool IsUsingGhostMaterial() const { return GhostMaterial != nullptr; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Building|Feel")
	float GetPreviewPulse() const { return PreviewPulse; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Building|Feel")
	bool IsInvalidFlashActive() const;

	// --- Door swing (WS3) ---
	/** 0..1 progress of the visible door swing, 1 when the leaf rests at its saved state. */
	UFUNCTION(BlueprintPure, Category = "Outlands|Building|Feel")
	float GetDoorAnimAlpha() const;
	/** Relative yaw of the visible door hinge (0 closed .. 100 open). */
	UFUNCTION(BlueprintPure, Category = "Outlands|Building|Feel")
	float GetDoorVisualYaw() const;

	// --- Dismantle (WS3) ---
	/** Throws timber/metal chunks, dust and a debris sound from this piece's bounds; call before Destroy(). */
	UFUNCTION(BlueprintCallable, Category = "Outlands|Building|Feel")
	void PlayDismantleDebris();

	/** Outlands.Construction.LocalFeedback != 0: direct sound/VFX/shake fallbacks are allowed (-1 auto, 0 never, 1 always). */
	static bool IsLocalFeedbackEnabled();
	/** True when this actor should play a beat itself: policy 1, or policy -1 (auto) while nothing listens on the matching bus delegate. */
	static bool ShouldPlayLocally(bool bEventHasListeners);
	/** Outlands.Construction.DebrisCount (0 disables the chunks). */
	static int32 GetDebrisCount();

	static constexpr float GridSize = 300.0f;
	static constexpr float SettleSeconds = 0.18f;
	static constexpr float SettleDropCentimeters = 22.0f;
	static constexpr float SettleStartScale = 0.94f;
	static constexpr float SettleOvershoot = 0.06f;
	static constexpr float DoorSwingSeconds = 0.4f;
	static constexpr float DoorOpenYaw = 100.0f;
	static float GetSurfaceOffset(EOutlandsBuildPiece Piece);

private:
	void ApplyVisuals();
	void SetCollider(int32 Index, const FVector& Location, const FVector& Size);
	void AddBox(bool bMetal, const FVector& Location, const FVector& Size, const FRotator& Rotation = FRotator::ZeroRotator, bool bDoorPart = false);
	void AddBeam(bool bMetal, const FVector& Start, const FVector& End, float Width, float Depth, bool bDoorPart = false);
	void MarkWorldDirty() const;
	UMaterialInterface* GetPreviewMaterial();
	bool IsEffectivePreviewValid() const;
	void UpdateGhostParameters();
	void ApplySettle(float Eased);
	void UpdateTickEnabled();
	void PlayPlacementFeedback() const;
	void PlayDoorSound(bool bLatch) const;
	void PlayLocalShake(float Scale) const;
	bool DoorSoundsAreLocal() const;
	double Now() const;

	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building")
	TObjectPtr<USceneComponent> Root;

	/** Carries the door colliders; switches instantly so traces see the saved state. */
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building")
	TObjectPtr<USceneComponent> DoorPivot;

	/** Carries the door art; swings over DoorSwingSeconds. */
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building")
	TObjectPtr<USceneComponent> DoorVisualPivot;

	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building")
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building|Art")
	TObjectPtr<UInstancedStaticMeshComponent> TimberVisual;
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building|Art")
	TObjectPtr<UInstancedStaticMeshComponent> AlternateTimber;
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building|Art")
	TObjectPtr<UInstancedStaticMeshComponent> MetalVisual;
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building|Art")
	TObjectPtr<UInstancedStaticMeshComponent> DoorTimberVisual;
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building|Art")
	TObjectPtr<UInstancedStaticMeshComponent> DoorMetalVisual;
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building|Art")
	TObjectPtr<UStaticMeshComponent> StorageCrateVisual;
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building|Art")
	TObjectPtr<UInstancedStaticMeshComponent> BenchArt;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> TimberMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> WeatheredTimberMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ScrapMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ValidPreviewMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> InvalidPreviewMaterial;

	/** /Game/Outlands/Art/Materials/M_BuildGhost when create_feedback_art.py has run; null keeps the opaque fallback. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GhostMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GhostInstance;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> DustEffect;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> ThunkSound;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> ThudSound;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> DebrisSound;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> CreakSound;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> LatchSound;

	UFUNCTION() void OnRep_Building();
	void PlayDoorSwing(float FromYaw);
	UPROPERTY(ReplicatedUsing=OnRep_Building, EditAnywhere, Category = "Outlands|Building")
	FOutlandsBuildingRecord Record;
	UPROPERTY(Replicated) uint8 Condition = 100;

	bool bIsPreview = false;
	UPROPERTY(ReplicatedUsing=OnRep_Building) bool bLocked = false;
	UPROPERTY(ReplicatedUsing=OnRep_Building) bool bReinforced = false;
	bool bPreviewValid = false;
	bool bVisualsInitialized = false;
	EOutlandsBuildPiece LastVisualPiece = EOutlandsBuildPiece::Foundation;
	bool bLastVisualDoorOpen = false;
	bool bLastVisualPreview = false;
	bool bLastVisualPreviewValid = false;

	float PreviewPulse = 0.5f;
	double InvalidFlashUntil = -1.0;
	double SettleStartedAt = -1.0;
	double LastSettleStartedAt = -1.0;
	FVector CrateBaseLocation = FVector::ZeroVector;
	FVector CrateBaseScale = FVector::OneVector;
	double DoorAnimStartedAt = -1.0;
	float DoorAnimFromYaw = 0.0f;
	float DoorAnimToYaw = 0.0f;
	bool bDoorSoundsLocal = false;
};

/** Transient timber/metal chunks thrown when a piece is dismantled; physics for DebrisSeconds, then they shrink away. */
UCLASS(NotPlaceable)
class SALTGAME_API AOutlandsBuildDebris : public AActor
{
	GENERATED_BODY()

public:
	AOutlandsBuildDebris();
	virtual void Tick(float DeltaSeconds) override;

	/** Activates Count chunks around Center scattered over Extent and kicks them away from the center. */
	void Launch(const FVector& Center, const FVector& Extent, bool bMetal, int32 Count,
		UStaticMesh* Mesh, UMaterialInterface* Timber, UMaterialInterface* Metal);

	UFUNCTION(BlueprintPure, Category = "Outlands|Building|Feel")
	int32 GetActiveChunkCount() const { return ActiveChunks; }
	UFUNCTION(BlueprintPure, Category = "Outlands|Building|Feel")
	float GetAge() const;

	static constexpr int32 MaxChunks = 10;
	static constexpr float DebrisSeconds = 3.0f;
	static constexpr float DebrisFadeSeconds = 0.45f;

private:
	UPROPERTY(VisibleAnywhere, Category = "Outlands|Building|Feel")
	TArray<TObjectPtr<UStaticMeshComponent>> Chunks;
	TArray<FVector> ChunkScales;
	int32 ActiveChunks = 0;
	double LaunchedAt = -1.0;
	bool bFrozen = false;
};
