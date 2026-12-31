#include "Rylra/RylraPauseMenu.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "CommonUIExtensions.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/ScaleBox.h"
#include "HAL/PlatformApplicationMisc.h"
#include "InputCoreTypes.h"
#include "Rylra/RylraCoopSession.h"
#include "Rylra/RylraGameState.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsHarvestComponent.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSurvivalComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraPauseMenu)

URylraPauseMenu::URylraPauseMenu(const FObjectInitializer& Initializer) : Super(Initializer)
{
	InputConfig = ESaltWidgetInputMode::Menu;
	bIsModal = true;
	bIsBackHandler = true;
}

void URylraPauseMenu::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	const FLinearColor Accent(.95f,.63f,.31f);
	const FLinearColor Paper(.93f,.97f,.98f);
	const FLinearColor Light(.54f,.69f,.73f);
	const auto Label = [this](const TCHAR* Value, int32 Size, const FLinearColor& Color)
	{
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Font.TypefaceFontName = Size >= 18 ? TEXT("Bold") : TEXT("Regular");
		Text->SetFont(Font);
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetText(FText::FromString(Value));
		return Text;
	};

	auto* Backdrop = WidgetTree->ConstructWidget<UBorder>();
	WidgetTree->RootWidget = Backdrop;
	Backdrop->SetBrush(FSlateColorBrush(FLinearColor(.004f, .009f, .008f, .58f)));
	Backdrop->SetHorizontalAlignment(HAlign_Center);
	Backdrop->SetVerticalAlignment(VAlign_Center);
	auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
	Backdrop->SetContent(Scale);
	Scale->SetStretch(EStretch::ScaleToFit);
	Scale->SetStretchDirection(EStretchDirection::DownOnly);
	auto* Width = WidgetTree->ConstructWidget<USizeBox>();
	Scale->SetContent(Width);
	Width->SetWidthOverride(558.f);
	auto* Panel = WidgetTree->ConstructWidget<UBorder>();
	Width->SetContent(Panel);
	Panel->SetBrush(FSlateColorBrush(FLinearColor(.017f,.017f,.016f,.91f)));
	Panel->SetPadding(FMargin(36.f, 32.f));
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->SetContent(Column);
	Heading = Label(TEXT(""), 16, Accent);
	Column->AddChildToVerticalBox(Heading);
	Column->AddChildToVerticalBox(Label(TEXT("SALT REACH"), 38, Paper))->SetPadding(FMargin(0, 6, 0, 24));

	const auto Action = [this, Label, Paper](UVerticalBox* Group, const TCHAR* Caption, bool bPrimary=false)
	{
		auto* Button = WidgetTree->ConstructWidget<UButton>();
		FButtonStyle Style;
		Style.SetNormal(FSlateColorBrush(bPrimary ? FLinearColor(.072f,.201f,.177f) : FLinearColor(.076f,.076f,.069f)));
		Style.SetHovered(FSlateColorBrush(FLinearColor(.036f,.148f,.254f)));
		Style.SetPressed(FSlateColorBrush(FLinearColor(.009f,.09f,.125f)));
		Style.SetNormalPadding(FMargin(16, 13)).SetPressedPadding(FMargin(16, 14, 16, 12));
		Button->SetStyle(Style);
		Button->SetContent(Label(Caption, 19, Paper));
		Group->AddChildToVerticalBox(Button)->SetPadding(FMargin(0, 0, 0, 7));
		return Button;
	};
	// Common UI pools menu instances across map changes. All controls are
	// constructed once, then selected for the new world on each activation.
	const auto Section = [this,Column]()
	{
		auto* Group = WidgetTree->ConstructWidget<UVerticalBox>();
		Column->AddChildToVerticalBox(Group);
		Group->SetVisibility(ESlateVisibility::Collapsed);
		return Group;
	};
	Main = Section();
	ResumeButton = Action(Main,TEXT("Resume"),true);
	ResumeButton->OnClicked.AddDynamic(this, &ThisClass::ContinuePlay);
	Action(Main,TEXT("Settings"))->OnClicked.AddDynamic(this, &ThisClass::OpenSettings);
	SoloActions = Section();
	Action(SoloActions,TEXT("Play with friends    [F]"))->OnClicked.AddDynamic(this,&ThisClass::Friends);
	Action(SoloActions,TEXT("Save world"))->OnClicked.AddDynamic(this,&ThisClass::WriteSave);
	Action(SoloActions,TEXT("Save and quit"))->OnClicked.AddDynamic(this,&ThisClass::SaveAndQuit);

	Network = Section();
	HostButton = Action(Network,TEXT("Host shared camp    [H]    /    LAN"));
	HostButton->OnClicked.AddDynamic(this,&ThisClass::HostCamp);
	auto* Caption = Label(TEXT("JOIN ONLINE OR LAN     /     [J]  TYPE INVITATION"),14,Accent);
	Network->AddChildToVerticalBox(Caption)->SetPadding(FMargin(0,17,0,8));
	Invitation = WidgetTree->ConstructWidget<UEditableTextBox>();
	FEditableTextBoxStyle Entry = Invitation->GetWidgetStyle();
	FSlateFontInfo EntryFont = Caption->GetFont();
	EntryFont.Size = 16;
	EntryFont.TypefaceFontName = TEXT("Regular");
	const FSlateColorBrush Dark(FLinearColor(.008f,.014f,.016f));
	Entry.SetFont(EntryFont).SetPadding(FMargin(13,12)).SetForegroundColor(Paper).SetFocusedForegroundColor(Paper);
	Entry.SetBackgroundImageNormal(Dark).SetBackgroundImageHovered(Dark).SetBackgroundImageFocused(
		FSlateColorBrush(FLinearColor(.026f,.085f,.127f)));
	Invitation->SetWidgetStyle(Entry);
	Invitation->SetSelectAllTextWhenFocused(true);
	Invitation->SetIsPassword(true);
	Invitation->SetHintText(FText::FromString(TEXT("Paste a private invitation")));
	Network->AddChildToVerticalBox(Invitation)->SetPadding(FMargin(0,0,0,8));
	Action(Network,TEXT("Paste invitation    [V]"))->OnClicked.AddDynamic(this,&ThisClass::PasteInvite);
	JoinButton = Action(Network,TEXT("Join camp    [Enter]"),true);
	JoinButton->OnClicked.AddDynamic(this,&ThisClass::JoinCamp);
	Action(Network,TEXT("Back"))->OnClicked.AddDynamic(this,&ThisClass::Back);

	Hosting = Section();
	Hosting->AddChildToVerticalBox(Label(TEXT("YOUR INVITATION"),14,Accent))->SetPadding(FMargin(0,14,0,6));
	InviteDisplay = Label(TEXT(""),16,Paper);
	Hosting->AddChildToVerticalBox(InviteDisplay)->SetPadding(FMargin(0,0,0,12));
	CopyButton = Action(Hosting,TEXT("Copy invitation    [C]"),true);
	CopyButton->OnClicked.AddDynamic(this,&ThisClass::CopyInvite);
	AddressButton = Action(Hosting,TEXT("Next network address    [N]"));
	AddressButton->OnClicked.AddDynamic(this,&ThisClass::NextAddress);
	Action(Hosting,TEXT("Save shared camp"))->OnClicked.AddDynamic(this,&ThisClass::WriteSave);
	Action(Hosting,TEXT("Save and close camp for everyone"))->OnClicked.AddDynamic(this,&ThisClass::LeaveCamp);
	Action(Hosting,TEXT("Save and quit"))->OnClicked.AddDynamic(this,&ThisClass::SaveAndQuit);
	Visiting = Section();
	Action(Visiting,TEXT("Return to solo    [L]"))->OnClicked.AddDynamic(this,&ThisClass::LeaveCamp);
	Action(Visiting,TEXT("Leave and quit"))->OnClicked.AddDynamic(this,&ThisClass::SaveAndQuit);
	Status = Label(TEXT(""), 16, Light);
	Status->SetAutoWrapText(true);
	Column->AddChildToVerticalBox(Status)->SetPadding(FMargin(0, 16, 0, 0));
}

void URylraPauseMenu::NativeOnActivated()
{
	Super::NativeOnActivated();
	if (auto* Player = GetOwningPlayer<AOutlandsPlayerController>())
	{
		Player->Harvesting->SetSwingHeld(false);
		Player->Harvesting->CancelSwing();
	}
	const auto Mode = GetWorld()->GetNetMode();
	Main->SetVisibility(ESlateVisibility::Visible);
	Network->SetVisibility(ESlateVisibility::Collapsed);
	SoloActions->SetVisibility(Mode==NM_Standalone ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	Hosting->SetVisibility(Mode==NM_ListenServer ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	Visiting->SetVisibility(Mode==NM_Client ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	bOwnsPause = Mode==NM_Standalone && !UGameplayStatics::IsGamePaused(this) && UGameplayStatics::SetGamePaused(this, true);
	if (GetWorld()->GetNetMode()==NM_ListenServer)
	{
		Addresses = GetGameInstance()->GetSubsystem<URylraCoopSession>()->Invitations();
		Address = 0;
		InviteDisplay->SetText(FText::FromString(Addresses.IsEmpty() ? TEXT("No private network address found") : Addresses[0]));
		AddressButton->SetVisibility(Addresses.Num()>1 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		CopyButton->SetIsEnabled(!Addresses.IsEmpty());
	}
	RefreshHeading();
}

void URylraPauseMenu::SetStatus(const FString& Message)
{
	Status->SetText(FText::FromString(Message));
}

void URylraPauseMenu::RefreshHeading()
{
	const auto Mode = GetWorld()->GetNetMode();
	if (Mode==NM_Standalone)
	{
		Heading->SetText(FText::FromString(TEXT("SOLO     /     PAUSED")));
		if (const auto* State = GetWorld()->GetGameState<ARylraGameState>())
		{
			const int32 Minutes = FMath::FloorToInt(State->GetTimeOfDayHours() * 60);
			SetStatus(FString::Printf(TEXT("DAY %02d     %02d:%02d      /      ESC   Resume"),State->GetDayNumber(),Minutes/60,Minutes%60));
		}
		return;
	}
	if (Mode==NM_Client && GetGameInstance()->GetSubsystem<URylraCoopSession>()->IsOnlineGuest())
	{
		Heading->SetText(FText::FromString(TEXT("ONLINE CAMP     /     CONNECTED")));
		SetStatus(TEXT("The server saves your camp and kit. Your friends can keep playing after you leave."));
		return;
	}
	Heading->SetText(FText::FromString(Mode==NM_Client ? TEXT("SHARED CAMP     /     GUEST") :
		FString::Printf(TEXT("HOSTING     /     %d OF %d PLAYERS"),GetWorld()->GetNumPlayerControllers(),AOutlandsGameMode::MaxCrew)));
	if (const auto* PC=GetOwningPlayer<AOutlandsPlayerController>(); PC && PC->Survival->HasSaveError())
		SetStatus(TEXT("Unable to read this camp. Saving is disabled to protect your files. Return to solo and check the save folder."));
	else if (Mode==NM_Client)
		SetStatus(TEXT("The world keeps running. Your host saves the camp and your kit."));
	else if (Addresses.IsEmpty())
		SetStatus(TEXT("Connect to a LAN or private VPN and reopen this menu. The world keeps running."));
	else
		SetStatus(TEXT("The world keeps running. Share this invitation with trusted friends on your LAN or private VPN. Closing camp disconnects everyone."));
}

void URylraPauseMenu::Friends()
{
	Main->SetVisibility(ESlateVisibility::Collapsed);
	SoloActions->SetVisibility(ESlateVisibility::Collapsed);
	Network->SetVisibility(ESlateVisibility::Visible);
	Heading->SetText(FText::FromString(TEXT("PLAY WITH FRIENDS     /     1–4 PLAYERS")));
	SetStatus(TEXT("Paste a server invite to join online. Host shared camp opens a separate world on your LAN. Your solo progress saves before you leave."));
	HostButton->SetFocus();
}

void URylraPauseMenu::Back()
{
	Invitation->SetText(FText::GetEmpty());
	Network->SetVisibility(ESlateVisibility::Collapsed);
	Main->SetVisibility(ESlateVisibility::Visible);
	SoloActions->SetVisibility(ESlateVisibility::Visible);
	RefreshHeading();
	ResumeButton->SetFocus();
}

FReply URylraPauseMenu::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (!IsActivated() || Event.IsRepeat() || Event.IsAltDown())
		return Super::NativeOnPreviewKeyDown(Geometry,Event);
	const FKey Key = Event.GetKey();
	const bool bFriends = Network->GetVisibility()==ESlateVisibility::Visible;
	// V is outside the invite alphabet. Handle the advertised paste action
	// even when the platform omits the command modifier for a background game.
	if (Key==EKeys::V && bFriends)
	{
		PasteInvite();
		return FReply::Handled();
	}
	if (Event.IsCommandDown() || Event.IsControlDown()) return Super::NativeOnPreviewKeyDown(Geometry,Event);
	const bool bEditing = bFriends && (Invitation->HasKeyboardFocus() || Invitation->HasFocusedDescendants());
	if (Key==EKeys::F && SoloActions->GetVisibility()==ESlateVisibility::Visible) Friends();
	else if (Key==EKeys::H && bFriends && !bEditing) HostCamp();
	else if (Key==EKeys::J && bFriends && !bEditing) return FReply::Handled();
	else if (Key==EKeys::Enter && bFriends && (bEditing || !Invitation->GetText().IsEmpty())) JoinCamp();
	else if (Key==EKeys::C && Hosting->GetVisibility()==ESlateVisibility::Visible) CopyInvite();
	else if (Key==EKeys::N && Hosting->GetVisibility()==ESlateVisibility::Visible) NextAddress();
	else if (Key==EKeys::L && Visiting->GetVisibility()==ESlateVisibility::Visible) LeaveCamp();
	else return Super::NativeOnPreviewKeyDown(Geometry,Event);
	return FReply::Handled();
}

FReply URylraPauseMenu::NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// macOS sends the character after key-down. Move focus on release so the
	// shortcut itself cannot be inserted ahead of an otherwise valid invite.
	if (IsActivated() && Event.GetKey()==EKeys::J && Network->GetVisibility()==ESlateVisibility::Visible &&
		!Event.IsCommandDown() && !Event.IsControlDown() && !Event.IsAltDown() &&
		!Invitation->HasKeyboardFocus() && !Invitation->HasFocusedDescendants())
	{
		Invitation->SetKeyboardFocus();
		return FReply::Handled();
	}
	return Super::NativeOnKeyUp(Geometry,Event);
}

bool URylraPauseMenu::NativeOnHandleBackAction()
{
	if (Main && Main->GetVisibility()==ESlateVisibility::Collapsed) { Back(); return true; }
	return Super::NativeOnHandleBackAction();
}

void URylraPauseMenu::HostCamp()
{
	FString Error;
	if (GetGameInstance()->GetSubsystem<URylraCoopSession>()->Host(GetOwningPlayer<AOutlandsPlayerController>(),Error)) ContinuePlay();
	else SetStatus(Error);
}

void URylraPauseMenu::PasteInvite()
{
	// Only read the pasteboard on explicit input. Never echo arbitrary clipboard
	// contents, write them to a log, or start a connection on paste.
	JoinButton->SetFocus();
	FString Value, URL;
	FPlatformApplicationMisc::ClipboardPaste(Value);
	if (!URylraCoopSession::ParseInvite(Value,URL))
	{
		Invitation->SetText(FText::GetEmpty());
		SetStatus(TEXT("No valid invitation found. Copy one from your host or use J to type it."));
		return;
	}
	Invitation->SetText(FText::FromString(Value.TrimStartAndEnd()));
	SetStatus(Value.TrimStart().StartsWith(TEXT("RY1-")) ?
		TEXT("Online invitation ready. Press Return to connect securely.") : TEXT("LAN invitation ready. Press Return to join."));
}

void URylraPauseMenu::JoinCamp()
{
	FString Error;
	if (GetGameInstance()->GetSubsystem<URylraCoopSession>()->Join(GetOwningPlayer<AOutlandsPlayerController>(),Invitation->GetText().ToString(),Error))
		ContinuePlay();
	else SetStatus(Error);
}

void URylraPauseMenu::LeaveCamp()
{
	FString Error;
	if (GetGameInstance()->GetSubsystem<URylraCoopSession>()->Leave(GetOwningPlayer<AOutlandsPlayerController>(),Error)) ContinuePlay();
	else SetStatus(Error);
}

void URylraPauseMenu::CopyInvite()
{
	if (!Addresses.IsValidIndex(Address)) return;
	FPlatformApplicationMisc::ClipboardCopy(*Addresses[Address]);
	SetStatus(TEXT("Invitation copied. Friends can paste it under Play with friends. Reopening a camp generates a new invitation."));
}

void URylraPauseMenu::NextAddress()
{
	if (Addresses.IsEmpty()) return;
	Address = (Address+1)%Addresses.Num();
	InviteDisplay->SetText(FText::FromString(Addresses[Address]));
	SetStatus(TEXT("Choose the address on the network you share with your friends."));
}

void URylraPauseMenu::NativeOnDeactivated()
{
	Invitation->SetText(FText::GetEmpty());
	if (bOwnsPause)
	{
		UGameplayStatics::SetGamePaused(this, false);
		bOwnsPause = false;
	}
	Super::NativeOnDeactivated();
}

UWidget* URylraPauseMenu::NativeGetDesiredFocusTarget() const
{
	return ResumeButton;
}

void URylraPauseMenu::ContinuePlay()
{
	DeactivateWidget();
}

bool URylraPauseMenu::SaveSession()
{
	auto* Player = GetOwningPlayer<AOutlandsPlayerController>();
	const bool bSaved = Player && Player->Survival->SaveWorld();
	Status->SetText(FText::FromString(bSaved ? TEXT("World saved on this Mac.") : TEXT("Save failed. Resume play and try again.")));
	return bSaved;
}

void URylraPauseMenu::WriteSave()
{
	SaveSession();
}

void URylraPauseMenu::SaveAndQuit()
{
	if (GetWorld()->GetNetMode()==NM_Standalone)
	{
		if (SaveSession()) UKismetSystemLibrary::QuitGame(this,GetOwningPlayer(),EQuitPreference::Quit,false);
		return;
	}
	FString Error;
	if (GetGameInstance()->GetSubsystem<URylraCoopSession>()->Leave(GetOwningPlayer<AOutlandsPlayerController>(),Error,true)) ContinuePlay();
	else SetStatus(Error);
}

void URylraPauseMenu::OpenSettings()
{
	// Keep the pause screen active while Salt's video, audio and input panels are on top.
	UClass* Settings = LoadClass<UCommonActivatableWidget>(nullptr, TEXT("/Game/UI/Settings/W_SaltSettingScreen.W_SaltSettingScreen_C"));
	if (!Settings || !UCommonUIExtensions::PushContentToLayer_ForPlayer(GetOwningLocalPlayer(), FGameplayTag::RequestGameplayTag(TEXT("UI.Layer.Modal")), Settings))
		Status->SetText(FText::FromString(TEXT("Unable to open settings.")));
}
