#pragma once

#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "RylraLoadingScreen.generated.h"

/** CommonLoadingScreen owns the lifetime, including travel without a local pawn. */
UCLASS(meta=(DisableNativeTick))
class URylraLoadingScreen final : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	UPROPERTY(Transient) FSlateBrush Approach;
	FText Hint;
};
