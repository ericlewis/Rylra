#pragma once

#include "GauntletTestController.h"
#include "RylraCoopTestController.generated.h"

class AOutlandsPlayerController;

/** Loopback-only multi-process fixture. The driver launches actual listen and guest games. */
UCLASS()
class URylraCoopTestController final : public UGauntletTestController
{
	GENERATED_BODY()
public:
	virtual void OnTick(float DeltaSeconds) override;
private:
#if !UE_BUILD_SHIPPING
	void CheckHost(AOutlandsPlayerController* Player);
	void CheckGuest(AOutlandsPlayerController* Player);
	void CheckOnline(AOutlandsPlayerController* Player);
	FString TestInvitation() const;
	void CheckCrew(AOutlandsPlayerController* PC);
	bool EnterThroughMenu(AOutlandsPlayerController* PC, bool bHost);
	bool Capture(AOutlandsPlayerController* PC, const TCHAR* Name) const;
	int32 MenuStep = 0;
	int32 AimSamples = 0;
	double NextSwing = 0;
	bool bRender = false;
	double MenuTime = 0;
	void Next(const TCHAR* Check);
	void Finish(bool bPassed, const FString& Message);
	FString Scenario;
	FString TestSlot;
	int32 Step = 0;
	double Since = 0;
	bool bEnded = false;
#endif
};
