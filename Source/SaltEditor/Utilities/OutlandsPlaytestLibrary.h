#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "OutlandsPlaytestLibrary.generated.h"

class APlayerController;
class ACameraActor;
class AActor;
class UButton;

/** Editor-only input seam for exercising the real controller route in PIE tests. */
UCLASS()
class SALTEDITOR_API UOutlandsPlaytestLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Outlands|Playtest")
	static bool SendKey(APlayerController* Player, FName KeyName, bool bPressed);
	/** Route a full key press through Common UI and the viewport, before the controller sees it. */
	UFUNCTION(BlueprintCallable, Category="Rylra|Playtest")
	static bool TapViewportKey(APlayerController* Player, FName KeyName);
	/** Send a pointer press at a normalized point within the PIE viewport. */
	UFUNCTION(BlueprintCallable, Category="Rylra|Playtest")
	static bool ClickGameView(APlayerController* Player, float X, float Y);
	/** Resolve a visible button in the live layout and route an actual viewport click. */
	UFUNCTION(BlueprintCallable, Category="Rylra|Playtest")
	static bool ClickGameButton(APlayerController* Player, UButton* Button);
	/** Fixed-size game viewport for repeatable visual inspection, without changing editor preferences. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Playtest")
	static bool BeginPlayWindow(int32 Width = 1600, int32 Height = 900);
	/** Capture only this PIE player's viewport, even when the level editor draws first. */
	UFUNCTION(BlueprintCallable, Category="Rylra|Playtest")
	static bool RecordGameView(APlayerController* Player, const FString& Take, int32 Frame);
	/** Spawn a camera in the player's PIE world; Python's editor spawn API targets the editor world. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Playtest")
	static ACameraActor* CreateReviewCamera(APlayerController* Player);
	/** Visibility trace in the PIE world; -1 means no blocking hit. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Playtest")
	static float TraceDistance(APlayerController* Player, FVector Start, FVector End, const TArray<AActor*>& ActorsToIgnore);
	/** Set a living PIE pawn's health to verify timed healing through the real ability system. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Playtest")
	static bool SetHealth(APlayerController* Player, float Health);
	/** Spawn deterministic collision geometry in the isolated PIE world, never the editor map. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Playtest")
	static AActor* SpawnCollisionBox(APlayerController* Player, FVector Center, FVector HalfExtent,
		bool bMovable = false, bool bPawnObstacle = false);
	/** Real Salt set-by-caller damage effect on a PIE actor (same route as USaltHealthComponent::DamageSelfDestruct), so the
	 * health-set delegate, OnPlayerDamaged and the kill flow all fire. Returns false outside PIE or without an ASC. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Playtest")
	static bool ApplyDamage(APlayerController* Player, AActor* Target, float Amount);
	/** Real Salt set-by-caller heal effect on a PIE actor (same route as the Ghostleaf heal). */
	UFUNCTION(BlueprintCallable, Category="Outlands|Playtest")
	static bool ApplyHeal(APlayerController* Player, AActor* Target, float Amount);
	/** The PIE world's global time dilation (the baller pass must never move it off 1.0). */
	UFUNCTION(BlueprintPure, Category="Outlands|Playtest")
	static float GetGlobalTimeDilation(APlayerController* Player);
	/** Apply a scalability level (0 low .. 3 epic, 4 cinematic) to every group for a repeatable rendered review. */
	UFUNCTION(BlueprintCallable, Category="Outlands|Playtest")
	static bool SetScalability(int32 Level);
};
