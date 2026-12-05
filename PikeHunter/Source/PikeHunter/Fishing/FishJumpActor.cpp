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
	PeakHeightCm = FMath::Clamp(InPeakHeightCm, 40.f, 160.f);
	Effects = InEffects;
	StartLoc = GetActorLocation();
	PrevLoc = StartLoc;

	// Physical hang time for a vertical jump: t = 2 * sqrt(2h/g), g≈980 cm/s².
	Duration = 2.f * FMath::Sqrt(2.f * PeakHeightCm / 980.f);
	Duration = FMath::Clamp(Duration, 0.45f, 1.4f);
	WiggleHz = FMath::FRandRange(14.f, 18.f);
	RollSign = (FMath::FRand() < 0.5f) ? -1.f : 1.f;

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

	const int32 Droplets = FMath::Clamp(FMath::RoundToInt(LengthCm / 6.f), 6, 16);
	const float SplashVol = FMath::Clamp(LengthCm / 70.f, 0.6f, 1.2f);
	if (UCatchEffectsComponent* Fx = Effects.Get())
	{
		Fx->SpawnSplashBurst(StartLoc, 2, Droplets);
	}
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Audio->PlayAt(EPikeSound::SplashBig, StartLoc, SplashVol, 1.f);
	}
}

void AFishJumpActor::BeginPlay()
{
	Super::BeginPlay();
	StartLoc = GetActorLocation();
	PrevLoc = StartLoc;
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
	const float T = FMath::Clamp(Elapsed / FMath::Max(Duration, 0.01f), 0.f, 1.f);

	// Parabolic arc: peak at T=0.5.
	const float Arc = 4.f * T * (1.f - T);
	const float Forward = FMath::Sin(T * PI) * 40.f;
	const FVector Fwd = FRotator(0.f, YawDeg, 0.f).Vector();
	const FVector Loc = StartLoc + Fwd * Forward + FVector(0.f, 0.f, PeakHeightCm * Arc);

	// Pitch tangent to trajectory from position delta (fallback analytic).
	FVector Vel = Loc - PrevLoc;
	if (Vel.SizeSquared() < KINDA_SMALL_NUMBER || DeltaSeconds <= KINDA_SMALL_NUMBER)
	{
		// dArc/dT = 4 - 8T; forward rate ~ PI*cos(T*PI)*40
		const float dZ = PeakHeightCm * (4.f - 8.f * T);
		const float dFwd = PI * FMath::Cos(T * PI) * 40.f;
		Vel = Fwd * dFwd + FVector(0.f, 0.f, dZ);
	}
	const float Horiz = FVector(Vel.X, Vel.Y, 0.f).Size();
	float NosePitch = FMath::RadiansToDegrees(FMath::Atan2(Vel.Z, FMath::Max(Horiz, 1.f)));
	NosePitch = FMath::Clamp(NosePitch, -45.f, 40.f);

	// Body curl: roll 0→±25→0; yaw wiggle amp shrinks at peak (less thrash in air).
	const float Roll = RollSign * 25.f * FMath::Sin(T * PI);
	const float PeakFade = 1.f - FMath::Sin(T * PI); // 1 at ends, 0 at peak
	const float WiggleAmp = FMath::Lerp(4.f, 14.f, PeakFade);
	const float Wiggle = WiggleAmp * FMath::Sin(Elapsed * WiggleHz * 2.f * PI);
	SwimWiggleTime += DeltaSeconds;

	PrevLoc = Loc;
	SetActorLocation(Loc);
	SetActorRotation(FRotator(NosePitch, YawDeg + Wiggle, Roll));
	if (FishMesh)
	{
		const float AmpScale = FMath::Lerp(1.2f, 2.0f, PeakFade);
		FishMesh->SetRelativeRotation(FishSwimWiggle::Compute(SwimWiggleTime, 1.f, AmpScale));
	}

	if (!bExitSplashDone && T >= 0.85f)
	{
		bExitSplashDone = true;
		const FVector SplashLoc(Loc.X, Loc.Y, StartLoc.Z);
		const int32 Droplets = FMath::Clamp(FMath::RoundToInt(LengthCm / 6.f), 6, 16);
		const float SplashVol = FMath::Clamp(LengthCm / 70.f, 0.6f, 1.2f);
		if (UCatchEffectsComponent* Fx = Effects.Get())
		{
			Fx->SpawnSplashBurst(SplashLoc, 2, Droplets);
		}
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->PlayAt(EPikeSound::SplashBig, SplashLoc, SplashVol, 0.9f);
		}
	}

	if (!bFrozenAtPeak && Elapsed >= Duration)
	{
		bFinished = true;
		Destroy();
	}
}
