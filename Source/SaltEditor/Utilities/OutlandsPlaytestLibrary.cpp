#include "Utilities/OutlandsPlaytestLibrary.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Components/Button.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "AbilitySystem/Attributes/SaltHealthSet.h"
#include "GameplayEffect.h"
#include "SaltGameplayTags.h"
#include "Scalability.h"
#include "System/SaltAssetManager.h"
#include "System/SaltGameData.h"
#include "GameFramework/Pawn.h"

#include "Camera/CameraActor.h"
#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SWindow.h"
#include "Widgets/SViewport.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UnrealEdGlobals.h"
#include "Editor/UnrealEdEngine.h"

bool UOutlandsPlaytestLibrary::SendKey(APlayerController* Player, FName KeyName, bool bPressed)
{
	const FKey Key(KeyName);
	if (!Player || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE || !Key.IsValid()) return false;
	const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetPrimaryInputDeviceForUser(Player->GetPlatformUserId());
	return Player->InputKey(FInputKeyEventArgs::CreateSimulated(Key, bPressed ? IE_Pressed : IE_Released, bPressed ? 1.0f : 0.0f, -1, Device));
}

bool UOutlandsPlaytestLibrary::TapViewportKey(APlayerController* Player, FName KeyName)
{
	const FKey Key(KeyName);
	if (!Player || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE || !Key.IsValid()) return false;
	UGameViewportClient* Client = Player->GetWorld()->GetGameViewport();
	if (!Client || !Client->Viewport) return false;
	const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetPrimaryInputDeviceForUser(Player->GetPlatformUserId());
	const bool bHandled = Client->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f, -1, Device, false, Client->Viewport));
	Client->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f, -1, Device, false, Client->Viewport));
	return bHandled;
}

bool UOutlandsPlaytestLibrary::ClickGameButton(APlayerController* Player, UButton* Button)
{
	if (!IsValid(Player) || !IsValid(Button) || !Player->GetWorld() ||
		Player->GetWorld()->WorldType != EWorldType::PIE || Button->GetWorld() != Player->GetWorld() ||
		!Button->GetIsEnabled() || !FSlateApplication::IsInitialized()) return false;
	const auto* Client = Player->GetWorld()->GetGameViewport();
	if (!Client || !Client->GetGameViewportWidget()) return false;
	const auto Target = Button->GetCachedWidget();
	FWidgetPath Path;
	if (!Target || !FSlateApplication::Get().GeneratePathToWidgetUnchecked(Target.ToSharedRef(), Path)) return false;
	// A paused menu can be painted without a tick. Resolve the button and
	// viewport in the same arranged hierarchy instead of using last tick's size.
	const auto View = Path.FindArrangedWidget(Client->GetGameViewportWidget().ToSharedRef());
	const auto Action = Path.FindArrangedWidget(Target.ToSharedRef());
	if (!View || !Action) return false;
	const FVector2f Size = View->Geometry.GetLocalSize();
	if (Size.X <= 0.f || Size.Y <= 0.f) return false;
	const FVector2f Center = Action->Geometry.GetAbsolutePositionAtCoordinates(FVector2f(.5f, .5f));
	const FVector2f Position = View->Geometry.AbsoluteToLocal(Center);
	// Slate otherwise drops SButton's capture request in a background PIE
	// window. Permit it only during this synchronous test click.
	FSlateApplication& Slate = FSlateApplication::Get();
	const bool bPrevious = Slate.GetHandleDeviceInputWhenApplicationNotActive();
	Slate.SetHandleDeviceInputWhenApplicationNotActive(true);
	const bool bHandled = ClickGameView(Player, Position.X / Size.X, Position.Y / Size.Y);
	Slate.SetHandleDeviceInputWhenApplicationNotActive(bPrevious);
	return bHandled;
}

bool UOutlandsPlaytestLibrary::ClickGameView(APlayerController* Player, float X, float Y)
{
	if (!Player || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE ||
		!FMath::IsWithinInclusive(X, 0.f, 1.f) || !FMath::IsWithinInclusive(Y, 0.f, 1.f)) return false;
	UGameViewportClient* Client = Player->GetWorld()->GetGameViewport();
	if (!Client || !Client->GetGameViewport() || !Client->GetGameViewportWidget()) return false;
	// Let Slate hit-test the actual widget hierarchy, including any UI that
	// would consume a click before it could reach the gameplay viewport.
	FSlateApplication& Slate = FSlateApplication::Get();
	const TSharedRef<SViewport> View = Client->GetGameViewportWidget().ToSharedRef();
	const TSharedPtr<SWindow> Window = Slate.FindWidgetWindow(View);
	if (!Window) return false;
	const FGeometry Geometry = View->GetCachedGeometry();
	const FVector2D Pixel = Geometry.LocalToAbsolute(Geometry.GetLocalSize() * FVector2f(X, Y));
	// We already have the player's PIE window. Consult its painted Slate grid
	// directly so a different macOS Space cannot redirect a synthetic press.
	auto Widgets = Window->GetHittestGrid().GetBubblePath(FVector2f(Pixel), Slate.GetCursorRadius(), false);
	const FWidgetPath Path(MoveTemp(Widgets));
	if (!Path.ContainsWidget(&View.Get()))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Rylra input] Missed play viewport at %.3f %.3f. Path %s"), X, Y, *Path.ToString());
		return false;
	}
	const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetPrimaryInputDeviceForUser(Player->GetPlatformUserId());
	const TSet<FKey> Down{EKeys::LeftMouseButton};
	const TSet<FKey> Up;
	// SButton tests hover on release. Going straight to a press skips the
	// pointer-enter transition and can report a handled click with no action.
	const uint32 Pointer = FSlateApplicationBase::CursorPointerIndex;
	Slate.RoutePointerMoveEvent(Path, FPointerEvent(Device,Pointer,Pixel,Pixel-FVector2D(1,0),Up,EKeys::Invalid,0,FModifierKeysState()),false);
	const bool bHandled = Slate.RoutePointerDownEvent(Path, FPointerEvent(Device, Pointer, Pixel, Pixel, Down, EKeys::LeftMouseButton, 0, FModifierKeysState())).IsEventHandled();
	Slate.RoutePointerUpEvent(Path, FPointerEvent(Device, Pointer, Pixel, Pixel, Up, EKeys::LeftMouseButton, 0, FModifierKeysState()));
	if (!bHandled)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Rylra input] Unhandled click %.3f %.3f, capture mode %d. Path %s"),
			X, Y, static_cast<int32>(Client->GetMouseCaptureMode()), *Path.ToString());
	}
	return bHandled;
}

bool UOutlandsPlaytestLibrary::SetHealth(APlayerController* Player, float Health)
{
	if (!Player || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE || !Player->GetPawn()) return false;
	UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player->GetPawn());
	if (!AbilitySystem || !FMath::IsFinite(Health)) return false;
	const float Maximum = AbilitySystem->GetNumericAttribute(USaltHealthSet::GetMaxHealthAttribute());
	AbilitySystem->SetNumericAttributeBase(USaltHealthSet::GetHealthAttribute(), FMath::Clamp(Health,1.0f,Maximum));
	return true;
}

bool UOutlandsPlaytestLibrary::BeginPlayWindow(int32 Width, int32 Height)
{
	if (!GUnrealEd || GUnrealEd->PlayWorld || Width < 640 || Height < 360) return false;
	ULevelEditorPlaySettings* Settings = DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
	Settings->NewWindowWidth = Width;
	Settings->NewWindowHeight = Height;
	Settings->CenterNewWindow = true;
	FRequestPlaySessionParams Params;
	Params.EditorPlaySettings = Settings;
	Params.bAllowOnlineSubsystem = false;
	GUnrealEd->RequestPlaySession(Params);
	return true;
}

ACameraActor* UOutlandsPlaytestLibrary::CreateReviewCamera(APlayerController* Player)
{
	if (!Player || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE) return nullptr;
	return Player->GetWorld()->SpawnActor<ACameraActor>();
}

float UOutlandsPlaytestLibrary::TraceDistance(APlayerController* Player, FVector Start, FVector End,
	const TArray<AActor*>& ActorsToIgnore)
{
	if (!Player || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE) return -1.0f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(OutlandsPlaytestTrace), false);
	Params.AddIgnoredActors(ActorsToIgnore);
	if (Player->GetPawn()) Params.AddIgnoredActor(Player->GetPawn());
	FHitResult Hit;
	return Player->GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params)
		? Hit.Distance : -1.0f;
}

AActor* UOutlandsPlaytestLibrary::SpawnCollisionBox(APlayerController* Player, FVector Center,
	FVector HalfExtent, bool bMovable, bool bPawnObstacle)
{
	if (!Player || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE ||
		Center.ContainsNaN() || HalfExtent.ContainsNaN() || HalfExtent.GetMin() <= 0.0f) return nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	AActor* Fixture = Player->GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Fixture) return nullptr;
	Fixture->Tags.Add(TEXT("OutlandsValidationFixture"));
	UBoxComponent* Box = NewObject<UBoxComponent>(Fixture, TEXT("ValidationCollision"));
	Fixture->AddInstanceComponent(Box);
	Fixture->SetRootComponent(Box);
	Box->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	Box->SetBoxExtent(HalfExtent, false);
	Box->SetCollisionObjectType(bPawnObstacle ? ECC_Pawn : ECC_WorldStatic);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Box->SetGenerateOverlapEvents(false);
	Box->SetWorldLocation(Center);
	Box->RegisterComponent();
	return Fixture;
}

bool UOutlandsPlaytestLibrary::ApplyDamage(APlayerController* Player, AActor* Target, float Amount)
{
	if (!Player || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE || !Target) return false;
	if (!FMath::IsFinite(Amount) || Amount <= 0.0f) return false;
	UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	if (!AbilitySystem) return false;
	const TSubclassOf<UGameplayEffect> DamageGE = USaltAssetManager::GetSubclass(USaltGameData::Get().DamageGameplayEffect_SetByCaller);
	if (!DamageGE) return false;
	FGameplayEffectContextHandle Context = AbilitySystem->MakeEffectContext();
	// Salt elimination messages use the ASC owner (player state), not the pawn, as instigator.
	FGameplayEffectSpecHandle SpecHandle = AbilitySystem->MakeOutgoingSpec(DamageGE, 1.0f, Context);
	FGameplayEffectSpec* Spec = SpecHandle.Data.Get();
	if (!Spec) return false;
	Spec->SetSetByCallerMagnitude(SaltGameplayTags::SetByCaller_Damage, Amount);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec);
	return true;
}

bool UOutlandsPlaytestLibrary::ApplyHeal(APlayerController* Player, AActor* Target, float Amount)
{
	if (!Player || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE || !Target) return false;
	if (!FMath::IsFinite(Amount) || Amount <= 0.0f) return false;
	UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	if (!AbilitySystem) return false;
	const TSubclassOf<UGameplayEffect> HealGE = USaltAssetManager::GetSubclass(USaltGameData::Get().HealGameplayEffect_SetByCaller);
	if (!HealGE) return false;
	FGameplayEffectSpecHandle SpecHandle = AbilitySystem->MakeOutgoingSpec(HealGE, 1.0f, AbilitySystem->MakeEffectContext());
	FGameplayEffectSpec* Spec = SpecHandle.Data.Get();
	if (!Spec) return false;
	Spec->SetSetByCallerMagnitude(SaltGameplayTags::SetByCaller_Heal, Amount);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec);
	return true;
}

float UOutlandsPlaytestLibrary::GetGlobalTimeDilation(APlayerController* Player)
{
	if (!Player || !Player->GetWorld()) return -1.0f;
	const AWorldSettings* Settings = Player->GetWorld()->GetWorldSettings();
	return Settings ? Settings->TimeDilation : -1.0f;
}

bool UOutlandsPlaytestLibrary::SetScalability(int32 Level)
{
	if (Level < 0 || Level > 4) return false;
	Scalability::FQualityLevels Levels;
	Levels.SetFromSingleQualityLevel(Level);
	Scalability::SetQualityLevels(Levels, false);
	return true;
}

bool UOutlandsPlaytestLibrary::RecordGameView(APlayerController* Player, const FString& Take, int32 Frame)
{
	if (!Player || !Player->GetWorld() || Player->GetWorld()->WorldType!=EWorldType::PIE ||
		Frame < 0 || !Take.StartsWith(TEXT("Rylra_Automation_")) || FPaths::MakeValidFileName(Take) != Take) return false;
	UGameViewportClient* Client = Player->GetWorld()->GetGameViewport();
	if (!Client || !FSlateApplication::IsInitialized()) return false;
	TSharedPtr<SViewport> View = Client->GetGameViewportWidget();
	if (!View) return false;
	const FString Filename = FPaths::ProjectSavedDir()/TEXT("Reels")/Take/FString::Printf(TEXT("%05d.png"), Frame);
	if (FPaths::FileExists(Filename)) return false;
	FIntVector Size;
	TArray<FColor> Pixels;
	if (!FSlateApplication::Get().TakeScreenshot(View.ToSharedRef(),Pixels,Size) || Pixels.Num()!=Size.X*Size.Y || Pixels.IsEmpty()) return false;
	for (FColor& Pixel : Pixels) Pixel.A = 255;
	TArray64<uint8> Image;
	FImageUtils::PNGCompressImageArray(Size.X,Size.Y,Pixels,Image);
	return FFileHelper::SaveArrayToFile(Image,*Filename);
}
