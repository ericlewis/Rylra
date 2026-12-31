#pragma once

#include "Curves/CurveLinearColor.h"
#include "Engine/DataAsset.h"
#include "Outlands/OutlandsSurvivalTypes.h"
#include "RylraSupportProfile.generated.h"

/** The structural limits extracted from the owner's STABUILD set. Its sample
 * game mode, input, snap grid and save manager are independent of the station. */
UCLASS(BlueprintType)
class SALTGAME_API URylraSupportProfile : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere,Category="Support") int32 BaseStrength = 0;
	UPROPERTY(EditAnywhere,Category="Support") int32 JointLoss = 0;
	UPROPERTY(EditAnywhere,Category="Support") TMap<EOutlandsBuildPiece,int32> Limits;
	UPROPERTY(EditAnywhere,Category="Support") TObjectPtr<UCurveLinearColor> Colors;
};
