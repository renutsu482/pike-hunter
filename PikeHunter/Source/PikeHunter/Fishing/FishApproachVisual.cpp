// Pike Hunter - local-only fish approach / inspect / strike / shake.

#include "Fishing/FishApproachVisual.h"
#include "Fishing/CatchEffects.h"
#include "Fishing/FishSwimWiggle.h"
#include "Fishing/FishVisual.h"
#include "Fishing/FishingTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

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

void AFishApproachVisual::SetEffects(UCatchEffectsComponent* InEffects)
{
	Effects = InEffects;
}

UCatchEffectsComponent* AFishApproachVisual::ResolveEffects() const
{
	if (UCatchEffectsComponent* Fx = Effects.Get())
	{
		return Fx;
	}
	if (AActor* Own = GetOwner())
	{
		return Own->FindComponentByClass<UCatchEffectsComponent>();
	}
	return nullptr;
}

void AFishApproachVisual::ScheduleApproachPauses()
{
	ApproachPauseCount = 0;
	ApproachMotionBudget = ApproachDuration;

	const int32 Want = (FMath::FRand() < 0.55f) ? 2 : 1;
	float Cursor = 0.7f;
	for (int32 i = 0; i < Want && i < 2; ++i)
	{
		const float Dur = FMath::FRandRange(0.3f, 0.55f);
		const float Gap = FMath::FRandRange(0.55f, 0.95f);
		const float Start = Cursor + Gap * 0.15f;
		const float End = Start + Dur;
		if (End > ApproachDuration - 0.35f)
		{
			break;
		}
		ApproachPauseStart[ApproachPauseCount] = Start;
		ApproachPauseEnd[ApproachPauseCount] = End;
		ApproachMotionBudget -= Dur;
		++ApproachPauseCount;
		Cursor = End;
	}
	ApproachMotionBudget = FMath::Max(1.2f, ApproachMotionBudget);
}

void AFishApproachVisual::ScheduleInspectFeints()
{
	InspectFeintCount = (FMath::FRand() < 0.4f) ? 2 : 1;
	InspectFeintIndex = 0;
	InspectFeintTimer = -1.f;
	InspectFeintAt[0] = FMath::FRandRange(0.18f, 0.32f);
	InspectFeintAt[1] = FMath::FRandRange(0.58f, 0.72f);
	InspectOrbitYaw = ApproachYaw;
	InspectHoldLoc = GetActorLocation();
}

void AFishApproachVisual::PickFightDartTarget()
{
	const float Dist = FMath::Lerp(40.f, 120.f, FightTension) * FMath::FRandRange(0.85f, 1.0f);
	const float YawOff = FightSide * FMath::FRandRange(35.f, 95.f)
		+ FMath::FRandRange(-25.f, 25.f);
	const FVector Flat = FRotator(0.f, ApproachYaw + YawOff, 0.f).Vector();
	const float Depth = FMath::FRandRange(-60.f, -20.f);
	FightDartTarget = LureLocation + Flat * Dist + FVector(0.f, 0.f, Depth);

	const FVector Delta = FightDartTarget - LureLocation;
	const float FlatDist = FVector(Delta.X, Delta.Y, 0.f).Size();
	if (FlatDist > FightMaxDistCm * 0.92f)
	{
		const FVector FlatN = FVector(Delta.X, Delta.Y, 0.f).GetSafeNormal();
		FightDartTarget = LureLocation + FlatN * (FightMaxDistCm * 0.9f) + FVector(0.f, 0.f, Depth);
	}
	FightDartTimer = FMath::FRandRange(0.8f, 2.0f);
	FightBreathTimer = FMath::FRandRange(0.12f, 0.28f);
}

void AFishApproachVisual::SoftFaceDirection(const FVector& WorldDir, float DeltaSeconds, float PitchDeg)
{
	FVector Flat = WorldDir;
	Flat.Z = 0.f;
	if (Flat.SizeSquared() > KINDA_SMALL_NUMBER)
	{
		const float TargetYaw = Flat.Rotation().Yaw;
		SoftYaw = FMath::FInterpTo(SoftYaw, TargetYaw, DeltaSeconds, 7.f);
		ApproachYaw = SoftYaw;
	}
	SoftPitch = FMath::FInterpTo(SoftPitch, PitchDeg, DeltaSeconds, 6.f);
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
	SoftYaw = ApproachYaw;
	SoftPitch = 0.f;
	SwayPhase = FMath::FRandRange(0.f, 2.f * PI);
	ScheduleApproachPauses();

	SetActorLocation(ApproachStart);
	SetActorRotation(FRotator(0.f, ApproachYaw, 0.f));
	PrevLocation = ApproachStart;
	bHasPrevLocation = true;
	bFightHold = false;
	BodyCurl = 0.f;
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
	LeaveStartLoc = GetActorLocation();
	const float Bias = FMath::FRandRange(-40.f, 40.f);
	LeaveYaw = ApproachYaw + Bias;
	AdvancePhase(EFishApproachPhase::Leave);
}

void AFishApproachVisual::BeginFightHold(const FVector& InLureLocation)
{
	LureLocation = InLureLocation;
	bFightHold = true;
	Phase = EFishApproachPhase::Shake;
	PhaseElapsed = 0.f;
	Speed01 = 0.7f;
	FightThrashTimer = 0.f;
	FightThrashCooldown = FMath::FRandRange(0.4f, 1.0f);
	FightHeadShakeTimer = 0.f;
	FightHeadShakeCooldown = FMath::FRandRange(0.5f, 1.2f);
	SetActorLocation(LureLocation + FVector(0.f, 0.f, -25.f));
	PrevLocation = GetActorLocation();
	bHasPrevLocation = true;
	PickFightDartTarget();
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
	bFightHold = false;
	if (InPhase == EFishApproachPhase::Approach)
	{
		ScheduleApproachPauses();
	}
	else if (InPhase == EFishApproachPhase::Inspect)
	{
		ScheduleInspectFeints();
	}
	else if (InPhase == EFishApproachPhase::Leave)
	{
		LeaveStartLoc = GetActorLocation();
		LeaveYaw = ApproachYaw + FMath::FRandRange(-40.f, 40.f);
	}
}

void AFishApproachVisual::AdvancePhase(EFishApproachPhase Next)
{
	Phase = Next;
	PhaseElapsed = 0.f;
	HeadPitchExtra = 0.f;
	if (Next == EFishApproachPhase::Inspect)
	{
		ScheduleInspectFeints();
	}
	else if (Next == EFishApproachPhase::Leave)
	{
		LeaveStartLoc = GetActorLocation();
	}
}

FVector AFishApproachVisual::ComputeApproachLocation(float Alpha) const
{
	const float T = FMath::Clamp(Alpha, 0.f, 1.f);
	const FVector End = LureLocation + FVector(0.f, 0.f, -30.f);
	const FVector A = FMath::Lerp(ApproachStart, ApproachControl, T);
	const FVector B = FMath::Lerp(ApproachControl, End, T);
	FVector Loc = FMath::Lerp(A, B, T);

	// Depth rises toward the lure as we close in.
	const float StartZ = ApproachStart.Z;
	const float EndZ = End.Z;
	Loc.Z = FMath::Lerp(StartZ, EndZ, FMath::InterpEaseOut(0.f, 1.f, T, 1.6f));

	// Lateral S-sway ±15 cm.
	const FVector ToEnd = End - ApproachStart;
	FVector Side(-ToEnd.Y, ToEnd.X, 0.f);
	if (Side.Normalize())
	{
		const float Sway = 15.f * FMath::Sin(T * PI * 2.f + SwayPhase);
		Loc += Side * Sway;
	}
	return Loc;
}

FVector AFishApproachVisual::ComputeInspectOrbitLocation(float OrbitAlpha) const
{
	const float Ang = PI * FMath::Clamp(OrbitAlpha, 0.f, 1.f);
	const float Radius = FMath::Lerp(55.f, 70.f, FMath::Sin(Ang));
	const FVector Flat = FRotator(0.f, ApproachYaw + FMath::RadiansToDegrees(Ang * 0.85f), 0.f).Vector();
	return LureLocation + Flat * Radius + FVector(0.f, 0.f, -28.f - 8.f * FMath::Sin(Ang));
}

void AFishApproachVisual::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (DeltaSeconds <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	PhaseElapsed += DeltaSeconds;
	WiggleTime += DeltaSeconds;

	FRotator BaseRot = GetActorRotation();
	FVector Loc = GetActorLocation();
	float AmpScale = 1.f;
	BodyCurl = FMath::FInterpTo(BodyCurl, 0.f, DeltaSeconds, 4.f);

	if (bFightHold)
	{
		FightDartTimer -= DeltaSeconds;
		if (FightBreathTimer > 0.f)
		{
			FightBreathTimer -= DeltaSeconds;
		}

		if (FightDartTimer <= 0.f && FightBreathTimer <= 0.f)
		{
			PickFightDartTarget();
		}

		const FVector ToTarget = FightDartTarget - Loc;
		const float DistToTarget = ToTarget.Size();
		if (FightBreathTimer > 0.f || DistToTarget < 8.f)
		{
			// Short breath: nearly still near dart target.
			Loc = FMath::VInterpTo(Loc, FightDartTarget, DeltaSeconds, 2.5f);
			Speed01 = FMath::Lerp(Speed01, 0.08f, FMath::Clamp(DeltaSeconds * 8.f, 0.f, 1.f));
		}
		else
		{
			const float Ease = FMath::Clamp(DistToTarget / 80.f, 0.25f, 1.f);
			const float Step = FMath::Min(DistToTarget, (220.f + 180.f * FightTension) * Ease * DeltaSeconds);
			Loc += ToTarget.GetSafeNormal() * Step;
		}

		// Keep within 150 cm of lure.
		{
			FVector FromLure = Loc - LureLocation;
			const float FlatDist = FVector(FromLure.X, FromLure.Y, 0.f).Size();
			if (FlatDist > FightMaxDistCm)
			{
				const FVector FlatN = FVector(FromLure.X, FromLure.Y, 0.f).GetSafeNormal();
				Loc = LureLocation + FlatN * FightMaxDistCm + FVector(0.f, 0.f, FromLure.Z);
				PickFightDartTarget();
			}
		}

		FVector Face = Loc - LureLocation;
		SoftFaceDirection(Face.IsNearlyZero() ? FRotator(0.f, ApproachYaw, 0.f).Vector() : Face, DeltaSeconds, -6.f * FightTension);

		float HeadYawExtra = 0.f;
		FightThrashCooldown -= DeltaSeconds;
		FightHeadShakeCooldown -= DeltaSeconds;
		if (FightThrashTimer > 0.f)
		{
			FightThrashTimer -= DeltaSeconds;
			AmpScale = 2.5f;
		}
		else
		{
			AmpScale = FMath::Lerp(1.f, 2.0f, FightTension);
		}
		if (FightTension > 0.6f && FightThrashCooldown <= 0.f && FightThrashTimer <= 0.f)
		{
			FightThrashTimer = 0.3f;
			FightThrashCooldown = FMath::FRandRange(1.5f, 3.0f);
			AmpScale = 2.5f;
			if (UCatchEffectsComponent* Fx = ResolveEffects())
			{
				const FVector Surf(Loc.X, Loc.Y, LureLocation.Z);
				if (FMath::Abs(Loc.Z - LureLocation.Z) < 45.f)
				{
					Fx->SpawnSplashBurst(Surf, 1, 3);
				}
			}
		}
		if (FightHeadShakeTimer > 0.f)
		{
			FightHeadShakeTimer -= DeltaSeconds;
			HeadYawExtra = 30.f * FMath::Sin(PhaseElapsed * 12.f * 2.f * PI);
		}
		else if (FightTension > 0.5f && FightHeadShakeCooldown <= 0.f)
		{
			FightHeadShakeTimer = 0.35f;
			FightHeadShakeCooldown = FMath::FRandRange(1.0f, 2.2f);
		}

		BodyCurl = FightSide * FMath::Lerp(0.2f, 0.7f, FightTension);
		BaseRot = FRotator(SoftPitch, SoftYaw + HeadYawExtra, 0.f);

		if (bHasPrevLocation && DeltaSeconds > KINDA_SMALL_NUMBER)
		{
			const float SpeedCms = (Loc - PrevLocation).Size() / DeltaSeconds;
			Speed01 = FMath::Clamp(SpeedCms / 180.f, 0.f, 1.f);
		}
		PrevLocation = Loc;
		bHasPrevLocation = true;

		SetActorLocation(Loc);
		SetActorRotation(BaseRot);
		if (FishMesh)
		{
			FishMesh->SetRelativeRotation(FishSwimWiggle::Compute(WiggleTime, Speed01, AmpScale, BodyCurl));
		}
		return;
	}

	switch (Phase)
	{
	case EFishApproachPhase::Approach:
	{
		bool bPaused = false;
		for (int32 i = 0; i < ApproachPauseCount; ++i)
		{
			if (PhaseElapsed >= ApproachPauseStart[i] && PhaseElapsed < ApproachPauseEnd[i])
			{
				bPaused = true;
				break;
			}
		}

		float MotionTime = PhaseElapsed;
		for (int32 i = 0; i < ApproachPauseCount; ++i)
		{
			if (PhaseElapsed >= ApproachPauseEnd[i])
			{
				MotionTime -= (ApproachPauseEnd[i] - ApproachPauseStart[i]);
			}
			else if (PhaseElapsed > ApproachPauseStart[i])
			{
				MotionTime -= (PhaseElapsed - ApproachPauseStart[i]);
			}
		}
		MotionTime = FMath::Max(0.f, MotionTime);
		const float Linear = FMath::Clamp(MotionTime / ApproachMotionBudget, 0.f, 1.f);
		const float Alpha = FMath::InterpEaseOut(0.f, 1.f, Linear, 2.f);

		if (bPaused)
		{
			// Hold almost still; only fin wiggle (Speed01 near 0).
			Speed01 = FMath::Lerp(Speed01, 0.05f, FMath::Clamp(DeltaSeconds * 10.f, 0.f, 1.f));
			SoftFaceDirection(LureLocation - Loc, DeltaSeconds, SoftPitch);
			BaseRot = FRotator(SoftPitch, SoftYaw, 0.f);
		}
		else
		{
			Loc = ComputeApproachLocation(Alpha);
			const FVector Ahead = ComputeApproachLocation(FMath::Min(Alpha + 0.04f, 1.f));
			FVector Dir = Ahead - Loc;
			const float PitchFromDir = FMath::RadiansToDegrees(FMath::Atan2(Dir.Z, FVector(Dir.X, Dir.Y, 0.f).Size()));
			SoftFaceDirection(Dir, DeltaSeconds, FMath::Clamp(PitchFromDir, -18.f, 12.f));
			BaseRot = FRotator(SoftPitch, SoftYaw, 0.f);
			BodyCurl = 0.35f * FMath::Sin(Alpha * PI * 2.f + SwayPhase);
		}

		if (PhaseElapsed >= ApproachDuration || Linear >= 1.f)
		{
			AdvancePhase(EFishApproachPhase::Inspect);
		}
		break;
	}
	case EFishApproachPhase::Inspect:
	{
		const float Alpha = FMath::Clamp(PhaseElapsed / InspectDuration, 0.f, 1.f);

		// Start next feint when wall time hits schedule.
		if (InspectFeintTimer < 0.f && InspectFeintIndex < InspectFeintCount
			&& PhaseElapsed >= InspectFeintAt[InspectFeintIndex])
		{
			InspectFeintTimer = 0.f;
			InspectHoldLoc = Loc;
			InspectFeintDist = FMath::FRandRange(15.f, 20.f);
			if (UCatchEffectsComponent* Fx = ResolveEffects())
			{
				Fx->SpawnSurfaceRipple(LureLocation, 15.f, 1.2f);
			}
		}

		if (InspectFeintTimer >= 0.f)
		{
			InspectFeintTimer += DeltaSeconds;
			const FVector Toward = (LureLocation - InspectHoldLoc).GetSafeNormal();
			if (InspectFeintTimer <= 0.25f)
			{
				const float T = InspectFeintTimer / 0.25f;
				Loc = InspectHoldLoc + Toward * (InspectFeintDist * T);
				Speed01 = FMath::Lerp(0.2f, 0.85f, T);
			}
			else if (InspectFeintTimer <= 0.65f)
			{
				const float T = (InspectFeintTimer - 0.25f) / 0.4f;
				Loc = InspectHoldLoc + Toward * (InspectFeintDist * (1.f - T));
				Speed01 = FMath::Lerp(0.85f, 0.15f, T);
			}
			else
			{
				Loc = InspectHoldLoc;
				InspectFeintTimer = -1.f;
				++InspectFeintIndex;
			}
			SoftFaceDirection(LureLocation - Loc, DeltaSeconds, 8.f);
			HeadPitchExtra = 8.f;
		}
		else
		{
			Loc = ComputeInspectOrbitLocation(Alpha);
			SoftFaceDirection(LureLocation - Loc, DeltaSeconds, 6.f * FMath::Sin(Alpha * PI));
			HeadPitchExtra = SoftPitch;
			Speed01 = 0.22f;
		}
		BaseRot = FRotator(HeadPitchExtra, SoftYaw, 0.f);

		if (Alpha >= 1.f)
		{
			AdvancePhase(EFishApproachPhase::Strike);
		}
		break;
	}
	case EFishApproachPhase::Strike:
	{
		const float Alpha = FMath::Clamp(PhaseElapsed / StrikeDuration, 0.f, 1.f);
		const FVector Start = ComputeInspectOrbitLocation(1.f);
		const FVector End = LureLocation + FVector(0.f, 0.f, -18.f);

		if (PhaseElapsed < 0.08f)
		{
			// Windup: slight head lift, barely move.
			Loc = FMath::Lerp(Start, End, 0.02f);
			HeadPitchExtra = 6.f;
			SoftFaceDirection(End - Start, DeltaSeconds, HeadPitchExtra);
			Speed01 = 0.15f;
			AmpScale = 0.8f;
		}
		else
		{
			const float StrikeT = FMath::Clamp((PhaseElapsed - 0.08f) / FMath::Max(0.01f, StrikeDuration - 0.08f), 0.f, 1.f);
			Loc = FMath::Lerp(Start, End, FMath::InterpEaseIn(0.f, 1.f, StrikeT, 2.f));
			HeadPitchExtra = FMath::Lerp(6.f, -12.f, StrikeT);
			SoftFaceDirection(End - Start, DeltaSeconds, HeadPitchExtra);
			Speed01 = 1.f;
			AmpScale = 1.6f;
		}
		BaseRot = FRotator(HeadPitchExtra, SoftYaw, 12.f * FMath::Sin(Alpha * PI));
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
		BaseRot = FRotator(-6.f + Shake * 0.3f, SoftYaw + Shake, Shake * 0.4f);
		Speed01 = 0.9f;
		AmpScale = 1.8f;
		if (PhaseElapsed >= ShakeDuration)
		{
			PhaseElapsed = ShakeDuration;
		}
		break;
	}
	case EFishApproachPhase::Leave:
	{
		const float Alpha = FMath::Clamp(PhaseElapsed / LeaveDuration, 0.f, 1.f);
		const FVector Away = FRotator(0.f, LeaveYaw, 0.f).Vector();

		// Burst 0.25s (~350 cm/s), then ease into depths.
		float Dist = 0.f;
		if (PhaseElapsed <= 0.25f)
		{
			Dist = 350.f * PhaseElapsed;
			Speed01 = 1.f;
		}
		else
		{
			const float BurstDist = 350.f * 0.25f;
			const float RestT = (PhaseElapsed - 0.25f) / FMath::Max(0.01f, LeaveDuration - 0.25f);
			Dist = BurstDist + FMath::InterpEaseOut(0.f, 280.f, RestT, 2.f);
			Speed01 = FMath::Lerp(0.9f, 0.35f, RestT);
		}
		Loc = LeaveStartLoc + Away * Dist + FVector(0.f, 0.f, -30.f - 55.f * Alpha);
		SoftFaceDirection(Away, DeltaSeconds, -12.f * Alpha);
		BaseRot = FRotator(SoftPitch, SoftYaw, 0.f);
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

	// Measure real speed for wiggle; strike burst keeps Speed01 = 1.
	if (bHasPrevLocation)
	{
		if (Phase == EFishApproachPhase::Strike && PhaseElapsed >= 0.08f)
		{
			Speed01 = 1.f;
		}
		else if (Phase != EFishApproachPhase::Strike)
		{
			const float SpeedCms = (Loc - PrevLocation).Size() / DeltaSeconds;
			Speed01 = FMath::Clamp(SpeedCms / 180.f, 0.f, 1.f);
		}
	}
	PrevLocation = Loc;
	bHasPrevLocation = true;

	SetActorLocation(Loc);
	SetActorRotation(BaseRot);
	if (FishMesh)
	{
		FishMesh->SetRelativeRotation(FishSwimWiggle::Compute(WiggleTime, Speed01, AmpScale, BodyCurl));
	}
}
