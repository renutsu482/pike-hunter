// Pike Hunter - local-only fish approach / inspect / strike / shake.

#include "Fishing/FishApproachVisual.h"
#include "Fishing/FishSwimWiggle.h"
#include "Fishing/FishVisual.h"
#include "Fishing/FishingTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AFishApproachVisual::AFishApproachVisual()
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

void AFishApproachVisual::BeginPlay()
{
	Super::BeginPlay();
}

void AFishApproachVisual::ApplyMeshAndScale()
{
	if (!FishMesh)
	{
		return;
	}
	const FString Path = AFishVisual::MakeFishMeshPath(SpeciesId);
	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path))
	{
		FishMesh->SetStaticMesh(Mesh);
	}
	else
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AFishApproachVisual: missing mesh '%s'"), *Path);
	}
	SetActorScale3D(FVector(LengthCm / 100.f));
}

void AFishApproachVisual::BeginApproach(FName InSpeciesId, float InLengthCm, const FVector& InLureLocation)
{
	SpeciesId = InSpeciesId.IsNone() ? FName(TEXT("perch")) : InSpeciesId;
	LengthCm = FMath::Max(1.f, InLengthCm);
	LureLocation = InLureLocation;
	ApplyMeshAndScale();

	const float Dist = FMath::FRandRange(250.f, 400.f);
	const float Angle = FMath::FRandRange(0.f, 2.f * PI);
	const FVector Offset(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, FMath::FRandRange(-40.f, -15.f));
	ApproachStart = LureLocation + Offset;
	ApproachControl = LureLocation + FVector(
		FMath::FRandRange(-80.f, 80.f),
		FMath::FRandRange(-80.f, 80.f),
		FMath::FRandRange(-50.f, -20.f));
	ApproachYaw = FMath::RadiansToDegrees(FMath::Atan2(
		LureLocation.Y - ApproachStart.Y,
		LureLocation.X - ApproachStart.X));

	SetActorLocation(ApproachStart);
	SetActorRotation(FRotator(0.f, ApproachYaw, 0.f));
	bFightHold = false;
	AdvancePhase(EFishApproachPhase::Approach);
	Speed01 = 0.4f;
}

void AFishApproachVisual::ApplySpecies(FName InSpeciesId, float InLengthCm)
{
	if (!InSpeciesId.IsNone())
	{
		SpeciesId = InSpeciesId;
	}
	LengthCm = FMath::Max(1.f, InLengthCm);
	ApplyMeshAndScale();
}

void AFishApproachVisual::NotifyBiteStart()
{
	if (Phase == EFishApproachPhase::Leave || Phase == EFishApproachPhase::Done)
	{
		return;
	}
	if (Phase == EFishApproachPhase::Approach || Phase == EFishApproachPhase::Inspect)
	{
		AdvancePhase(EFishApproachPhase::Strike);
	}
	else if (Phase == EFishApproachPhase::Strike || Phase == EFishApproachPhase::Shake)
	{
		AdvancePhase(EFishApproachPhase::Shake);
	}
	else
	{
		AdvancePhase(EFishApproachPhase::Shake);
	}
}

void AFishApproachVisual::NotifyBiteMissed()
{
	if (Phase == EFishApproachPhase::Done || Phase == EFishApproachPhase::Leave)
	{
		return;
	}
	bFightHold = false;
	AdvancePhase(EFishApproachPhase::Leave);
}

void AFishApproachVisual::BeginFightHold(const FVector& InLureLocation)
{
	LureLocation = InLureLocation;
	bFightHold = true;
	Phase = EFishApproachPhase::Shake;
	PhaseElapsed = 0.f;
	Speed01 = 0.7f;
	SetActorLocation(LureLocation + FVector(0.f, 0.f, -25.f));
}

void AFishApproachVisual::SetLureLocation(const FVector& InLureLocation)
{
	LureLocation = InLureLocation;
}

void AFishApproachVisual::SetFightMotion(float Tension01, float FishSide)
{
	FightTension = FMath::Clamp(Tension01, 0.f, 1.f);
	FightSide = FishSide >= 0.f ? 1.f : -1.f;
	Speed01 = FMath::Lerp(0.35f, 1.f, FightTension);
}

void AFishApproachVisual::ForcePhase(EFishApproachPhase InPhase, float ElapsedInPhase)
{
	Phase = InPhase;
	PhaseElapsed = FMath::Max(0.f, ElapsedInPhase);
	bFightHold = (InPhase == EFishApproachPhase::Shake);
}

void AFishApproachVisual::AdvancePhase(EFishApproachPhase Next)
{
	Phase = Next;
	PhaseElapsed = 0.f;
	HeadPitchExtra = 0.f;
}

FVector AFishApproachVisual::ComputeApproachLocation(float Alpha) const
{
	const float T = FMath::Clamp(Alpha, 0.f, 1.f);
	const FVector A = FMath::Lerp(ApproachStart, ApproachControl, T);
	const FVector B = FMath::Lerp(ApproachControl, LureLocation + FVector(0.f, 0.f, -30.f), T);
	return FMath::Lerp(A, B, T);
}

FVector AFishApproachVisual::ComputeInspectLocation(float Alpha) const
{
	const float Ang = PI * FMath::Clamp(Alpha, 0.f, 1.f);
	const float Radius = FMath::Lerp(55.f, 70.f, FMath::Sin(Ang));
	const FVector Flat = FRotator(0.f, ApproachYaw + FMath::RadiansToDegrees(Ang), 0.f).Vector();
	return LureLocation + Flat * Radius + FVector(0.f, 0.f, -28.f - 8.f * FMath::Sin(Ang));
}

void AFishApproachVisual::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	PhaseElapsed += DeltaSeconds;
	WiggleTime += DeltaSeconds;

	FRotator BaseRot = GetActorRotation();
	FVector Loc = GetActorLocation();
	float AmpScale = 1.f;

	if (bFightHold)
	{
		const float Orbit = 18.f + 22.f * FightTension;
		const float SideYaw = ApproachYaw + FightSide * 25.f * FightTension;
		const FVector Side = FRotator(0.f, SideYaw, 0.f).Vector();
		Loc = LureLocation + Side * (12.f + Orbit * 0.15f) + FVector(0.f, 0.f, -20.f - 10.f * FightTension);
		BaseRot = FRotator(-8.f * FightTension, SideYaw + 180.f, 0.f);
		AmpScale = FMath::Lerp(1.f, 2.2f, FightTension);
		Speed01 = FMath::Lerp(0.4f, 1.f, FightTension);
		SetActorLocation(Loc);
		SetActorRotation(BaseRot);
		if (FishMesh)
		{
			FishMesh->SetRelativeRotation(FishSwimWiggle::Compute(WiggleTime, Speed01, AmpScale));
		}
		return;
	}

	switch (Phase)
	{
	case EFishApproachPhase::Approach:
	{
		const float Alpha = FMath::Clamp(PhaseElapsed / ApproachDuration, 0.f, 1.f);
		Loc = ComputeApproachLocation(Alpha);
		const FVector Ahead = ComputeApproachLocation(FMath::Min(Alpha + 0.05f, 1.f));
		FVector Dir = Ahead - Loc;
		Dir.Z = 0.f;
		if (Dir.Normalize())
		{
			ApproachYaw = Dir.Rotation().Yaw;
		}
		BaseRot = FRotator(0.f, ApproachYaw, 0.f);
		Speed01 = 0.55f;
		if (Alpha >= 1.f)
		{
			AdvancePhase(EFishApproachPhase::Inspect);
		}
		break;
	}
	case EFishApproachPhase::Inspect:
	{
		const float Alpha = FMath::Clamp(PhaseElapsed / InspectDuration, 0.f, 1.f);
		Loc = ComputeInspectLocation(Alpha);
		FVector ToLure = LureLocation - Loc;
		ToLure.Z = 0.f;
		if (ToLure.Normalize())
		{
			ApproachYaw = ToLure.Rotation().Yaw;
		}
		HeadPitchExtra = 6.f * FMath::Sin(Alpha * PI);
		BaseRot = FRotator(HeadPitchExtra, ApproachYaw, 0.f);
		Speed01 = 0.25f;
		if (Alpha >= 1.f)
		{
			AdvancePhase(EFishApproachPhase::Strike);
		}
		break;
	}
	case EFishApproachPhase::Strike:
	{
		const float Alpha = FMath::Clamp(PhaseElapsed / StrikeDuration, 0.f, 1.f);
		const FVector Start = ComputeInspectLocation(1.f);
		const FVector End = LureLocation + FVector(0.f, 0.f, -18.f);
		Loc = FMath::Lerp(Start, End, FMath::InterpEaseIn(0.f, 1.f, Alpha, 2.f));
		HeadPitchExtra = FMath::Lerp(8.f, -12.f, Alpha);
		BaseRot = FRotator(HeadPitchExtra, ApproachYaw, 12.f * FMath::Sin(Alpha * PI));
		Speed01 = 1.f;
		AmpScale = 1.4f;
		if (Alpha >= 1.f)
		{
			AdvancePhase(EFishApproachPhase::Shake);
		}
		break;
	}
	case EFishApproachPhase::Shake:
	{
		const float Shake = 10.f * FMath::Sin(PhaseElapsed * 28.f);
		Loc = LureLocation + FVector(0.f, 0.f, -18.f);
		BaseRot = FRotator(-6.f + Shake * 0.3f, ApproachYaw + Shake, Shake * 0.4f);
		Speed01 = 0.9f;
		AmpScale = 1.8f;
		if (PhaseElapsed >= ShakeDuration)
		{
			// Stay near lure until fight / miss / destroy; keep subtle shake.
			PhaseElapsed = ShakeDuration;
		}
		break;
	}
	case EFishApproachPhase::Leave:
	{
		const float Alpha = FMath::Clamp(PhaseElapsed / LeaveDuration, 0.f, 1.f);
		const FVector Away = FRotator(0.f, ApproachYaw + 160.f, 0.f).Vector();
		Loc = LureLocation + Away * (80.f + 320.f * Alpha) + FVector(0.f, 0.f, -30.f - 40.f * Alpha);
		BaseRot = FRotator(0.f, ApproachYaw + 160.f, 0.f);
		Speed01 = 0.7f;
		if (Alpha >= 1.f)
		{
			Phase = EFishApproachPhase::Done;
			Destroy();
			return;
		}
		break;
	}
	case EFishApproachPhase::Done:
	default:
		return;
	}

	SetActorLocation(Loc);
	SetActorRotation(BaseRot);
	if (FishMesh)
	{
		FishMesh->SetRelativeRotation(FishSwimWiggle::Compute(WiggleTime, Speed01, AmpScale));
	}
}
