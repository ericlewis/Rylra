#include "Outlands/OutlandsDrugComponent.h"

#include "AbilitySystem/SaltAbilitySystemComponent.h"
#include "AbilitySystemComponent.h"
#include "GameplayTagContainer.h"
#include "AbilitySystem/Attributes/SaltHealthSet.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/SaltHealthComponent.h"
#include "Character/SaltPawnExtensionComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "Kismet/GameplayStatics.h"
#include "Outlands/OutlandsEventBus.h"
#include "Outlands/OutlandsGameMode.h"
#include "Outlands/OutlandsPlayerController.h"
#include "Outlands/OutlandsSurvivalComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(OutlandsDrugComponent)

namespace
{
	struct FDrugEffect
	{
		const TCHAR* Name;
		float Duration;
		float RecoveryDuration;
		float Speed;
		float RecoverySpeed;
		float Saturation;
		float FovOffset;
	};
	constexpr FDrugEffect Effects[] =
	{
		{TEXT("Ember"), 30.0f, 20.0f, 1.25f, 0.8f, 1.1f, 3.0f},
		{TEXT("Ghostleaf"), 20.0f, 15.0f, 0.75f, 0.9f, 0.75f, -3.0f},
		{TEXT("Signal"), 25.0f, 25.0f, 1.15f, 0.85f, 1.6f, 8.0f}
	};
	bool IsDrugIndex(int32 Index) { return Index >= 0 && Index < UE_ARRAY_COUNT(Effects); }
	float ValidSeconds(float Value, float Maximum)
	{
		return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0f, Maximum) : 0.0f;
	}
}

UOutlandsDrugCameraModifier::UOutlandsDrugCameraModifier(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Priority = 200;
	AlphaInTime = 0.35f;
}

bool FOutlandsTripLook::IsNeutral() const
{
	return FMath::IsNearlyEqual(Saturation, 1.0f) && Vignette <= 0.0f && FMath::IsNearlyZero(FovOffset) && Fringe <= 0.0f &&
		Bloom < 0.0f && Grain <= 0.0f && RollSway <= 0.0f && FovBreath <= 0.0f && Gain.Equals(FLinearColor::White);
}

bool UOutlandsDrugCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(ViewedPawn.Get());
	if (!ViewedPawn.IsValid() || GetViewTarget() != ViewedPawn.Get() || !Health || Health->IsDeadOrDying()) return false;
	UpdateAlpha(DeltaTime);
	TripTime += FMath::Max(DeltaTime, 0.0f);
	const float Breath = Look.FovBreath > 0.0f && Look.BreathHz > 0.0f ? Look.FovBreath * FMath::Sin(TripTime * 2.0f * PI * Look.BreathHz) : 0.0f;
	InOutPOV.FOV = FMath::Clamp(InOutPOV.FOV + (Look.FovOffset + Breath) * Alpha, 5.0f, 170.0f);
	// Roll only: TraceTarget and the review aim helpers read the camera POV, so yaw/pitch must stay untouched.
	if (Look.RollSway > 0.0f) InOutPOV.Rotation.Roll += Look.RollSway * FMath::Sin(TripTime * 2.0f * PI * 0.35f) * Alpha;
	FPostProcessSettings Settings;
	Settings.bOverride_ColorSaturation = true;
	Settings.ColorSaturation = FVector4(Look.Saturation, Look.Saturation, Look.Saturation, 1.0f);
	Settings.bOverride_VignetteIntensity = true;
	Settings.VignetteIntensity = Look.Vignette;
	if (Look.Fringe > 0.0f)
	{
		Settings.bOverride_SceneFringeIntensity = true;
		Settings.SceneFringeIntensity = Look.Fringe;
	}
	if (Look.Bloom >= 0.0f)
	{
		Settings.bOverride_BloomIntensity = true;
		Settings.BloomIntensity = Look.Bloom;
	}
	if (Look.Grain > 0.0f)
	{
		Settings.bOverride_FilmGrainIntensity = true;
		Settings.FilmGrainIntensity = Look.Grain;
	}
	if (!Look.Gain.Equals(FLinearColor::White))
	{
		Settings.bOverride_ColorGain = true;
		Settings.ColorGain = FVector4(Look.Gain.R, Look.Gain.G, Look.Gain.B, 1.0f);
	}
	if (CameraOwner) CameraOwner->AddCachedPPBlend(Settings, Alpha);
	return false;
}

FOutlandsTripLook UOutlandsDrugComponent::GetLookForGood(int32 GoodIndex, bool bActive)
{
	FOutlandsTripLook Look;
	if (!bActive || !IsDrugIndex(GoodIndex))
	{
		// Comedown: dull, grainy and tunnelled so the recovery is felt, not read.
		Look.Saturation = 0.8f;
		Look.Vignette = 0.4f;
		Look.FovOffset = -2.0f;
		Look.Grain = 0.2f;
		Look.Bloom = 0.5f;
		return Look;
	}
	const FDrugEffect& Effect = Effects[GoodIndex];
	Look.Saturation = Effect.Saturation;
	Look.FovOffset = Effect.FovOffset;
	switch (GoodIndex)
	{
	case 0: // Ember: warm gain, bloom, quick shallow breathing.
		Look.Gain = FLinearColor(1.08f, 0.98f, 0.90f);
		Look.Bloom = 1.1f;
		Look.Fringe = 0.4f;
		Look.Grain = 0.04f;
		Look.FovBreath = 1.0f;
		Look.BreathHz = 1.2f;
		Look.Vignette = 0.25f;
		break;
	case 1: // Ghostleaf: soft green desaturated vignette, slow deep breathing, heavy bloom.
		Look.Gain = FLinearColor(0.92f, 1.02f, 0.96f);
		Look.Bloom = 1.5f;
		Look.Grain = 0.25f;
		Look.Vignette = 0.45f;
		Look.FovBreath = 1.5f;
		Look.BreathHz = 0.4f;
		break;
	case 2: // Signal: chromatic fringe, oversaturation, slow roll sway, grain.
		Look.Gain = FLinearColor(1.0f, 0.95f, 1.12f);
		Look.Fringe = 4.0f;
		Look.Bloom = 1.3f;
		Look.Grain = 0.12f;
		Look.RollSway = 1.5f;
		Look.FovBreath = 2.0f;
		Look.BreathHz = 0.6f;
		Look.Vignette = 0.25f;
		break;
	default:
		break;
	}
	return Look;
}

FOutlandsTripLook UOutlandsDrugComponent::GetTripLook() const
{
	return IsTripModifierActive() ? CameraModifier->Look : FOutlandsTripLook();
}

bool UOutlandsDrugComponent::IsTripModifierActive() const
{
	return CameraModifier && !CameraModifier->IsDisabled();
}

float UOutlandsDrugComponent::GetTripAlpha() const
{
	return IsTripModifierActive() ? CameraModifier->GetBlendAlpha() : 0.0f;
}

UOutlandsDrugComponent::UOutlandsDrugComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

ACharacter* UOutlandsDrugComponent::GetLivingCharacter() const
{
	const AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner());
	ACharacter* Character = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
	const USaltHealthComponent* Health = USaltHealthComponent::FindHealthComponent(Character);
	const USaltPawnExtensionComponent* Extension = USaltPawnExtensionComponent::FindPawnExtensionComponent(Character);
	return IsValid(Character) && Health && !Health->IsDeadOrDying() && Health->GetHealth() > 0.0f &&
		Extension && Extension->GetSaltAbilitySystemComponent() ? Character : nullptr;
}

void UOutlandsDrugComponent::ShowToast(const FString& Message) const
{
	if (AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner())) Player->ShowToast(Message);
}

void UOutlandsDrugComponent::MarkDirty()
{
	if (UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>()) Survival->MarkDirty();
}

bool UOutlandsDrugComponent::TryConsume(int32 GoodIndex)
{
	UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	AOutlandsGameMode* Mode = Cast<AOutlandsGameMode>(UGameplayStatics::GetGameMode(this));
	if (!GetOwner()->HasAuthority() || !IsDrugIndex(GoodIndex) || !Survival || !Survival->IsWorldReady() || !Mode || !GetLivingCharacter()) return false;
	if (State.GoodIndex != INDEX_NONE)
	{
		ShowToast(TEXT("Wait for your current effect and recovery to finish."));
		return false;
	}
	if (Mode->TakeCargo(GoodIndex, 1) != 1)
	{
		ShowToast(FString::Printf(TEXT("No %s in your carried inventory."), Effects[GoodIndex].Name));
		return false;
	}
	State.GoodIndex = GoodIndex;
	State.EffectSecondsRemaining = Effects[GoodIndex].Duration;
	State.RecoverySecondsRemaining = Effects[GoodIndex].RecoveryDuration;
	UpdatePresentation();
	if (GoodIndex == 1)
	{
		// One heal cue on the dose (NS_Heal + CS_Character_Heal + heal sound); the per-second healing GE stays silent.
		const USaltPawnExtensionComponent* Extension = USaltPawnExtensionComponent::FindPawnExtensionComponent(GetLivingCharacter());
		if (USaltAbilitySystemComponent* ASC = Extension ? Extension->GetSaltAbilitySystemComponent() : nullptr)
			ASC->ExecuteGameplayCue(FGameplayTag::RequestGameplayTag(FName(TEXT("GameplayCue.Character.Heal")), false));
	}
	MarkDirty();
	ShowToast(FString::Printf(TEXT("Used %s. %s"), Effects[GoodIndex].Name, *GetEffectDescription(GoodIndex)));
	if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnDrugConsumed.Broadcast(GoodIndex);
	return true;
}

float UOutlandsDrugComponent::GetMovementMultiplier() const
{
	if (!IsDrugIndex(State.GoodIndex)) return 1.0f;
	return State.EffectSecondsRemaining > 0.0f ? Effects[State.GoodIndex].Speed : Effects[State.GoodIndex].RecoverySpeed;
}

FString UOutlandsDrugComponent::GetStatusText() const
{
	if (!IsDrugIndex(State.GoodIndex)) return TEXT("Clear headed");
	const bool bActive = State.EffectSecondsRemaining > 0.0f;
	return FString::Printf(TEXT("%s %s  %ds"), Effects[State.GoodIndex].Name, bActive ? TEXT("effect") : TEXT("recovery"),
		FMath::CeilToInt(bActive ? State.EffectSecondsRemaining : State.RecoverySecondsRemaining));
}

FString UOutlandsDrugComponent::GetEffectDescription(int32 GoodIndex)
{
	switch (GoodIndex)
	{
	case 0: return TEXT("+25% speed for 30s; then -20% speed for 20s.");
	case 1: return TEXT("Recover up to 20 health over 20s, -25% speed; then -10% for 15s.");
	case 2: return TEXT("+15% speed, vivid colors and wider view for 25s; then -15% speed for 25s.");
	default: return FString();
	}
}

void UOutlandsDrugComponent::RestoreState(const FOutlandsDrugState& SavedState)
{
	RestorePresentation();
	State = {};
	if (IsDrugIndex(SavedState.GoodIndex))
	{
		const FDrugEffect& Effect = Effects[SavedState.GoodIndex];
		State.GoodIndex = SavedState.GoodIndex;
		State.EffectSecondsRemaining = ValidSeconds(SavedState.EffectSecondsRemaining, Effect.Duration);
		State.RecoverySecondsRemaining = ValidSeconds(SavedState.RecoverySecondsRemaining, Effect.RecoveryDuration);
		// A saved active effect must still lead to its full recovery period.
		if (State.EffectSecondsRemaining > 0.0f) State.RecoverySecondsRemaining = Effect.RecoveryDuration;
		if (State.EffectSecondsRemaining <= 0.0f && State.RecoverySecondsRemaining <= 0.0f) State = {};
	}
	UpdatePresentation();
}

void UOutlandsDrugComponent::ApplyHealing(float Amount)
{
	ACharacter* Character = GetLivingCharacter();
	const USaltPawnExtensionComponent* Extension = USaltPawnExtensionComponent::FindPawnExtensionComponent(Character);
	USaltAbilitySystemComponent* ASC = Extension ? Extension->GetSaltAbilitySystemComponent() : nullptr;
	if (!ASC || Amount <= 0.0f) return;
	// Use Salt's incoming-healing attribute so health clamping and HUD events run normally.
	UGameplayEffect* Heal = NewObject<UGameplayEffect>(this);
	Heal->DurationPolicy = EGameplayEffectDurationType::Instant;
	FGameplayModifierInfo& Modifier = Heal->Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = USaltHealthSet::GetHealingAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FScalableFloat(Amount);
	ASC->ApplyGameplayEffectToSelf(Heal, 1.0f, ASC->MakeEffectContext());
}

void UOutlandsDrugComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const UOutlandsSurvivalComponent* Survival = GetOwner()->FindComponentByClass<UOutlandsSurvivalComponent>();
	if (!GetOwner()->HasAuthority() || !Survival || !Survival->IsWorldReady()) return;
	if (!IsDrugIndex(State.GoodIndex))
	{
		RestorePresentation();
		return;
	}
	float RemainingDelta = FMath::Max(DeltaTime, 0.0f);
	if (State.EffectSecondsRemaining > 0.0f)
	{
		const float Before = State.EffectSecondsRemaining;
		const float Elapsed = FMath::Min(Before, RemainingDelta);
		State.EffectSecondsRemaining = FMath::Max(0.0f, Before - Elapsed);
		RemainingDelta -= Elapsed;
		if (State.GoodIndex == 1)
		{
			// Each whole second is paid once, including across saves and phase transitions.
			const int32 HealingTicks = FMath::CeilToInt(Before) - FMath::CeilToInt(State.EffectSecondsRemaining);
			if (HealingTicks > 0) ApplyHealing(static_cast<float>(HealingTicks));
		}
		if (State.EffectSecondsRemaining <= 0.0f)
		{
			MarkDirty();
			ShowToast(FString::Printf(TEXT("%s wore off. Recovery: reduced movement for %ds."), Effects[State.GoodIndex].Name,
				FMath::CeilToInt(State.RecoverySecondsRemaining)));
			if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnDrugWoreOff.Broadcast(State.GoodIndex);
		}
	}
	if (State.EffectSecondsRemaining <= 0.0f)
	{
		State.RecoverySecondsRemaining = FMath::Max(0.0f, State.RecoverySecondsRemaining - RemainingDelta);
		if (State.RecoverySecondsRemaining <= 0.0f)
		{
			State = {};
			MarkDirty();
			ShowToast(TEXT("Recovery finished. Movement restored."));
			if (UOutlandsEventBus* Bus = UOutlandsEventBus::Get(this)) Bus->OnRecoveryFinished.Broadcast();
		}
	}
	UpdatePresentation();
}

void UOutlandsDrugComponent::UpdatePresentation()
{
	ACharacter* Character = GetLivingCharacter();
	if (!IsDrugIndex(State.GoodIndex) || !Character)
	{
		RestorePresentation();
		return;
	}
	if (EffectPawn.Get() != Character)
	{
		RestorePresentation();
		EffectPawn = Character;
		EffectMovement = Character->GetCharacterMovement();
		if (UCharacterMovementComponent* Movement = EffectMovement.Get())
		{
			OriginalWalkSpeed = AppliedWalkSpeed = Movement->MaxWalkSpeed;
			OriginalCrouchSpeed = AppliedCrouchSpeed = Movement->MaxWalkSpeedCrouched;
		}
	}
	if (UCharacterMovementComponent* Movement = EffectMovement.Get())
	{
		// Respect a new movement baseline from another ability instead of compounding our multiplier.
		if (!FMath::IsNearlyEqual(Movement->MaxWalkSpeed, AppliedWalkSpeed)) OriginalWalkSpeed = Movement->MaxWalkSpeed;
		if (!FMath::IsNearlyEqual(Movement->MaxWalkSpeedCrouched, AppliedCrouchSpeed)) OriginalCrouchSpeed = Movement->MaxWalkSpeedCrouched;
		AppliedWalkSpeed = OriginalWalkSpeed * GetMovementMultiplier();
		AppliedCrouchSpeed = OriginalCrouchSpeed * GetMovementMultiplier();
		Movement->MaxWalkSpeed = AppliedWalkSpeed;
		Movement->MaxWalkSpeedCrouched = AppliedCrouchSpeed;
	}
	AOutlandsPlayerController* Player = Cast<AOutlandsPlayerController>(GetOwner());
	if (!CameraModifier && Player && Player->PlayerCameraManager)
	{
		EffectCameraManager = Player->PlayerCameraManager;
		CameraModifier = Cast<UOutlandsDrugCameraModifier>(Player->PlayerCameraManager->AddNewCameraModifier(UOutlandsDrugCameraModifier::StaticClass()));
		if (CameraModifier) CameraModifier->ViewedPawn = Character;
	}
	if (CameraModifier)
	{
		CameraModifier->Look = GetLookForGood(State.GoodIndex, State.EffectSecondsRemaining > 0.0f);
	}
}

void UOutlandsDrugComponent::RestorePresentation()
{
	if (UCharacterMovementComponent* Movement = EffectMovement.Get())
	{
		if (FMath::IsNearlyEqual(Movement->MaxWalkSpeed, AppliedWalkSpeed)) Movement->MaxWalkSpeed = OriginalWalkSpeed;
		if (FMath::IsNearlyEqual(Movement->MaxWalkSpeedCrouched, AppliedCrouchSpeed)) Movement->MaxWalkSpeedCrouched = OriginalCrouchSpeed;
	}
	if (CameraModifier)
	{
		CameraModifier->Look = FOutlandsTripLook();
		CameraModifier->TripTime = 0.0f;
		CameraModifier->DisableModifier(true);
		if (APlayerCameraManager* CameraManager = EffectCameraManager.Get()) CameraManager->RemoveCameraModifier(CameraModifier);
	}
	EffectPawn.Reset();
	EffectMovement.Reset();
	EffectCameraManager.Reset();
	CameraModifier = nullptr;
}

void UOutlandsDrugComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestorePresentation();
	Super::EndPlay(EndPlayReason);
}
