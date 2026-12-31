#pragma once

// Owned by WS2 (Feedback). A second camera layer, applied after the drug
// modifier (priority 210 > 200), that carries the feedback grade: extraction
// desaturation/vignette, damage colour gain, run-end saturation dips and the
// FOV kick. It never touches yaw/pitch (TraceTarget uses the camera POV) and
// never dilates time.

#include "Camera/CameraModifier.h"
#include "OutlandsFeedbackCameraModifier.generated.h"

class APawn;

UCLASS()
class SALTGAME_API UOutlandsFeedbackCameraModifier : public UCameraModifier
{
	GENERATED_BODY()
public:
	UOutlandsFeedbackCameraModifier(const FObjectInitializer& ObjectInitializer);
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

	/** The pawn whose camera this grade belongs to; nothing is applied while another view target is active. */
	UPROPERTY(Transient) TWeakObjectPtr<APawn> ViewedPawn;

	/** 1 = untouched. Extraction and run-loss pull this down. */
	float Saturation = 1.0f;
	/** Applied only when > 0 (the project vignette stays otherwise). */
	float Vignette = 0.0f;
	/** Multiplied onto the scene (1,1,1 = untouched); damage pushes red. */
	FLinearColor ColorGain = FLinearColor::White;
	/** Degrees added to the FOV this frame (decays in the feedback component). */
	float FovOffset = 0.0f;
	/** Extra fringe (chromatic) for the white extraction flash; 0 = none. */
	float Fringe = 0.0f;

	/** True when any field differs from neutral. */
	bool HasEffect() const;
	void ResetToNeutral();
};
