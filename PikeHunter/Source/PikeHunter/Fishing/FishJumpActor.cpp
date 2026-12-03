// Pike Hunter - local cosmetic fish jump during fight.

#include "Fishing/FishJumpActor.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Fishing/CatchEffects.h"
#include "Fishing/FishSwimWiggle.h"
#include "Fishing/FishVisual.h"
#include "Fishing/FishingTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AFishJumpActor::AFishJumpActor()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;

	FishMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FishMesh"));
	SetRootComponent(FishMesh);
	FishMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FishMesh->SetGenerateOverlapEvents(false);
	FishMesh->SetCastShadow(false);
	FishMesh->SetCanEverAffectNavigation(false);
}

void AFishJumpActor::Configure(FName InSpeciesId, float InLengthCm, float InYawDeg, float InPeakHeightCm,
	UCatchEffectsComponent* InEffects)
{
	SpeciesId = InSpeciesId;
	LengthCm = FMath::Max(1.f, InLengthCm);
	YawDeg = InYawDeg;
	PeakHeightCm = FMath::Clamp(InPeakHeightCm, 40.f, 140.f);
	Effects = InEffects;
	StartLoc = GetActorLocation();

	const FString Path = AFishVisual::MakeFishMeshPath(SpeciesId);
	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path))
	{
		FishMesh->SetStaticMesh(Mesh);
	}
	else
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AFishJumpActor: missing mesh '%s'"), *Path);
	}

	SetActorScale3D(FVector(LengthCm / 100.f));
	SetActorRotation(FRotator(0.f, YawDeg, 0.f));

	if (UCatchEffectsComponent* Fx = Effects.Get())
	{
		Fx->SpawnSplashBurst(StartLoc, 2, 8);
	}
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Audio->PlayAt(EPikeSound::SplashBig, StartLoc, 0.8f, 1.f);
	}
}

void AFishJumpActor::BeginPlay()
{
	Super::BeginPlay();
	StartLoc = GetActorLocation();
}

void AFishJumpActor::FreezeAtPeak(bool bFreeze)
{
	bFrozenAtPeak = bFreeze;
	if (bFreeze)
	{
		Elapsed = Duration * 0.5f;
	}
}

void AFishJumpActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bFrozenAtPeak)
	{
		Elapsed = Duration * 0.5f;
	}
	else
	{
		Elapsed += DeltaSeconds;
	}
	const float T = FMath::Clamp(Elapsed / Duration, 0.f, 1.f);

	// Parabolic arc: peak at T=0.5.
	const float Arc = 4.f * T * (1.f - T);
	const float Forward = FMath::Sin(T * PI) * 40.f;
	const FVector Fwd = FRotator(0.f, YawDeg, 0.f).Vector();
	const FVector Loc = StartLoc + Fwd * Forward + FVector(0.f, 0.f, PeakHeightCm * Arc);

	const float NosePitch = FMath::Lerp(35.f, -35.f, T);
	const float Wiggle = 15.f * FMath::Sin(Elapsed * 22.f);
	SwimWiggleTime += DeltaSeconds;
	SetActorLocation(Loc);
	SetActorRotation(FRotator(NosePitch, YawDeg + Wiggle, Wiggle * 0.4f));
	if (FishMesh)
	{
		// Thrash wiggle layered on the arc rotation (one relative rotation / frame).
		FishMesh->SetRelativeRotation(FishSwimWiggle::Compute(SwimWiggleTime, 1.f, 2.0f));
	}

	if (!bExitSplashDone && T >= 0.85f)
	{
		bExitSplashDone = true;
		const FVector SplashLoc(Loc.X, Loc.Y, StartLoc.Z);
		if (UCatchEffectsComponent* Fx = Effects.Get())
		{
			Fx->SpawnSplashBurst(SplashLoc, 2, 8);
		}
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->PlayAt(EPikeSound::SplashBig, SplashLoc, 1.0f, 0.9f);
		}
	}

	if (!bFrozenAtPeak && (Elapsed >= Duration || Elapsed >= 1.5f))
	{
		bFinished = true;
		Destroy();
	}
}
