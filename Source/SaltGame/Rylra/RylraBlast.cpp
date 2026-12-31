#include "Rylra/RylraBlast.h"

#include "Components/PointLightComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RylraBlast)

ARylraBlast::ARylraBlast()
{
	PrimaryActorTick.bCanEverTick = true;
	bNetLoadOnClient = false;
	InitialLifeSpan = 8.f;
	SetCanBeDamaged(false);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
	Burst=CreateDefaultSubobject<UNiagaraComponent>(TEXT("Flash"));
	Burn=CreateDefaultSubobject<UNiagaraComponent>(TEXT("GroundFire"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Shock(TEXT("/Game/M5VFXVOL2/Niagara/Explosion/NFire_Exp_01.NFire_Exp_01"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Flames(TEXT("/Game/M5VFXVOL2/Niagara/Fire/NFire_04.NFire_04"));
	for (auto* Layer : {Burst.Get(),Burn.Get()})
	{
		Layer->SetupAttachment(RootComponent);
		Layer->SetAutoActivate(false);
		Layer->SetCanEverAffectNavigation(false);
	}
	Burst->SetAsset(Shock.Object);
	Burn->SetAsset(Flames.Object);
	Burn->SetRelativeLocation(FVector(0,0,-39));
	Burn->SetRelativeScale3D(FVector(1.12f));
	Glow=CreateDefaultSubobject<UPointLightComponent>(TEXT("Firelight"));
	Glow->SetupAttachment(RootComponent);
	Glow->SetRelativeLocation(FVector(0,0,64));
	Glow->SetCastShadows(false);
	Glow->SetLightColor(FLinearColor(1.f,.33f,.062f));
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetAttenuationRadius(930.f);
	Glow->SetIntensity(210.f);
}

void ARylraBlast::PrecacheEffects()
{
	const ARylraBlast* Defaults = GetDefault<ARylraBlast>();
	for (UNiagaraComponent* Layer : {Defaults->Burst.Get(), Defaults->Burn.Get()})
	{
		if (UNiagaraSystem* System = Layer->GetAsset()) System->PrecacheAssetPSOs();
	}
}

void ARylraBlast::BeginPlay()
{
	Super::BeginPlay();
	Burst->Activate(true);
	Burn->Activate(true);
}

void ARylraBlast::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Age = GetGameTimeSinceCreation();
	const float Flash = 210.f*FMath::Exp(-Age*10.4f);
	const float Light = 1.f-FMath::SmoothStep(2.4f,4.9f,Age);
	Glow->SetIntensity(Flash+Light*(18.f+3.f*FMath::Sin(Age*18.f)+2.f*FMath::Cos(Age*31.f)));
	if (Age>=4.9f)
	{
		Burn->Deactivate();
		Burst->Deactivate();
		Glow->SetVisibility(false);
		SetActorTickEnabled(false);
	}
}
