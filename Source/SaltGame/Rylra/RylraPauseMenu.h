#pragma once

#include "UI/SaltActivatableWidget.h"

#include "RylraPauseMenu.generated.h"

class UButton;
class UTextBlock;
class UEditableTextBox;
class UVerticalBox;

/** Local world controls. The Common UI stack owns navigation, focus and back. */
UCLASS()
class URylraPauseMenu final : public USaltActivatableWidget
{
	GENERATED_BODY()

public:
	explicit URylraPauseMenu(const FObjectInitializer& Initializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual bool NativeOnHandleBackAction() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

private:
	UFUNCTION() void ContinuePlay();
	UFUNCTION() void WriteSave();
	UFUNCTION() void OpenSettings();
	UFUNCTION() void Friends();
	UFUNCTION() void Back();
	UFUNCTION() void HostCamp();
	UFUNCTION() void JoinCamp();
	UFUNCTION() void PasteInvite();
	UFUNCTION() void LeaveCamp();
	UFUNCTION() void CopyInvite();
	UFUNCTION() void NextAddress();
	void SetStatus(const FString& Message);
	void RefreshHeading();
	UFUNCTION() void SaveAndQuit();
	bool SaveSession();

	UPROPERTY(Transient) TObjectPtr<UVerticalBox> Main;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> SoloActions;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> Network;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> Hosting;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> Visiting;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> InviteDisplay;
	UPROPERTY(Transient) TObjectPtr<UEditableTextBox> Invitation;
	UPROPERTY(Transient) TObjectPtr<UButton> ResumeButton;
	UPROPERTY(Transient) TObjectPtr<UButton> HostButton;
	UPROPERTY(Transient) TObjectPtr<UButton> JoinButton;
	UPROPERTY(Transient) TObjectPtr<UButton> AddressButton;
	UPROPERTY(Transient) TObjectPtr<UButton> CopyButton;
	TArray<FString> Addresses;
	int32 Address = 0;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Status;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Heading;
	bool bOwnsPause = false;
};
