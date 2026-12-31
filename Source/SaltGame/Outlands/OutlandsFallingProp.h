#pragma once

// Owned by WS2 (Feedback). A transient show actor spawned when a resource node
// depletes: a felled trunk that tips away from the player, or a burst of rock
// chunks that settle and fade. The real node still hides instantly (the saved
// depletion contract is untouched); this is a copy that destroys itself.

#include "GameFramework/Actor.h"
#include "OutlandsFallingProp.generated.h"

class AOutlandsResourceSite;
class UMaterialInterface;
class UOutlandsFeedbackComponent;
class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EOutlandsFallingPropMode : uint8
{
	Timber,
	Chunks
};

UCLASS(NotPlaceable, Transient)
class SALTGAME_API AOutlandsFallingProp : public AActor
{
	GENERATED_BODY()
public:
	AOutlandsFallingProp();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Spawns the show for a depleting node (Timber tips over; Stone/Scrap bursts). FromLocation is where the last hit came from.
	 *  ChunkMesh is the already-resolved rock for the burst (the feedback component streams it in at BeginPlay); null falls back to the node's own mesh. */
	static AOutlandsFallingProp* SpawnForNode(AOutlandsResourceSite* Node, FVector FromLocation, UOutlandsFeedbackComponent* Feedback, UStaticMesh* ChunkMesh = nullptr);
	/** Generic debris burst (used for dismantled building pieces). */
	static AOutlandsFallingProp* SpawnChunks(UWorld* World, UOutlandsFeedbackComponent* Feedback, FVector Center, FVector FromLocation,
		UStaticMesh* ChunkMesh, const TArray<UMaterialInterface*>& Materials, float ChunkRadius, int32 Count, float LifeSeconds);

	/** Live falling props in the given world (test accessor). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback", meta=(WorldContext="WorldContextObject"))
	static int32 GetLiveCount(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") EOutlandsFallingPropMode GetMode() const { return Mode; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetAgeSeconds() const;
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") bool HasCrashed() const { return bCrashed; }
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") int32 GetChunkCount() const { return Chunks.Num(); }
	/** Static mesh name used by the chunks (empty in Timber mode). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") FString GetChunkMeshName() const;
	/** Current tip angle in degrees (Timber mode). */
	UFUNCTION(BlueprintPure, Category="Outlands|Feedback") float GetTipAngle() const { return TipAngle; }

	static constexpr float FallSeconds = 1.6f;
	static constexpr float HoldSeconds = 1.6f;
	static constexpr float SinkSeconds = 0.8f;
	static constexpr float ChunkLifeSeconds = 4.6f;
	static constexpr float ShakeFalloffDistance = 1500.0f;

private:
	void SetupTimber(AOutlandsResourceSite* Node, FVector FromLocation);
	void SetupChunks(FVector Center, FVector FromLocation, UStaticMesh* ChunkMesh, const TArray<UMaterialInterface*>& Materials,
		float ChunkRadius, int32 Count, float LifeSeconds);
	void Crash();
	float ShakeScaleAtDistance(float Base) const;

	UPROPERTY(VisibleAnywhere, Category="Outlands|Feedback") TObjectPtr<UStaticMeshComponent> Prop;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Chunks;
	TArray<FVector> ChunkScales;
	UPROPERTY(Transient) TWeakObjectPtr<UOutlandsFeedbackComponent> Feedback;
	EOutlandsFallingPropMode Mode = EOutlandsFallingPropMode::Timber;
	FTransform BaseTransform;
	FVector HingeWorld = FVector::ZeroVector;
	FVector CrownLocal = FVector::ZeroVector;
	FVector FallAxis = FVector::RightVector;
	FVector CrashPoint = FVector::ZeroVector;
	double SpawnedAt = 0.0;
	double CrashedAt = -1.0;
	float TipAngle = 0.0f;
	float LifeSeconds = ChunkLifeSeconds;
	bool bCrashed = false;
};
