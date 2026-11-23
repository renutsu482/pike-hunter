// Pike Hunter - pure C++ fight simulation.

#include "Fishing/FishingFight.h"
#include "Fishing/FishData.h"
#include "Fishing/FishingRodData.h"

void FFishingFightSim::Init(float InDistanceCm, int32 Seed, const UFishData& Fish, const UFishingRodData& Rod, float InPullScale)
{
	Rng.Initialize(Seed);
	DistanceCm = FMath::Clamp(InDistanceCm, 0.f, Rod.MaxLineLengthCm);
	Stamina = 1.f;
	Tension = 0.f;
	BreakTimer = 0.f;
	SlackTimer = 0.f;
	FightTimeSeconds = 0.f;
	PullScale = InPullScale;
	bFinished = false;
	ResultState = EFishingState::Fighting;
	bLostToSlack = false;
	BeginPhase(EFishPhase::Resting, Fish);
}

float FFishingFightSim::GetPhasePullKg(const UFishData& Fish) const
{
	switch (Phase)
	{
	case EFishPhase::Running:
		return Fish.RunPullKg;
	case EFishPhase::HeadShake:
		return Fish.HeadShakePullKg;
	case EFishPhase::Resting:
	default:
		return Fish.RestPullKg;
	}
}

void FFishingFightSim::BeginPhase(EFishPhase NewPhase, const UFishData& Fish)
{
	Phase = NewPhase;

	float Duration = 0.f;
	switch (NewPhase)
	{
	case EFishPhase::Resting:
	{
		const float MinD = Fish.RestDurationMin;
		const float MaxD = FMath::Max(MinD, Fish.RestDurationMax);
		Duration = Rng.FRandRange(MinD, MaxD);
		break;
	}
	case EFishPhase::Running:
	{
		const float MinD = Fish.RunDurationMin;
		const float MaxD = FMath::Max(MinD, Fish.RunDurationMax);
		Duration = Rng.FRandRange(MinD, MaxD);
		if (Stamina <= Fish.ExhaustedStamina)
		{
			Duration *= 0.5f;
		}
		break;
	}
	case EFishPhase::HeadShake:
		Duration = Fish.HeadShakeDuration;
		break;
	}

	PhaseTimeRemaining = FMath::Max(Duration, KINDA_SMALL_NUMBER);
}

void FFishingFightSim::AdvancePhase(const UFishData& Fish)
{
	switch (Phase)
	{
	case EFishPhase::Resting:
		BeginPhase(EFishPhase::Running, Fish);
		break;

	case EFishPhase::Running:
	{
		const bool bCanHeadShake = Stamina > Fish.ExhaustedStamina
			&& Rng.FRand() < Fish.HeadShakeChancePerRun;
		if (bCanHeadShake)
		{
			BeginPhase(EFishPhase::HeadShake, Fish);
		}
		else
		{
			BeginPhase(EFishPhase::Resting, Fish);
		}
		break;
	}

	case EFishPhase::HeadShake:
	default:
		BeginPhase(EFishPhase::Resting, Fish);
		break;
	}
}

FFishingFightResult FFishingFightSim::Step(float Dt, const FFishingFightInput& Input, const UFishingRodData& Rod, const UFishData& Fish)
{
	FFishingFightResult Result;
	if (bFinished || Dt <= 0.f)
	{
		Result.bFinished = bFinished;
		Result.EndState = ResultState;
		Result.bLostToSlack = bLostToSlack;
		return Result;
	}

	FightTimeSeconds += Dt;

	// Near-shore last dash: if close but not exhausted, force a run.
	if (DistanceCm <= Rod.LandDistanceCm && Stamina > Fish.ExhaustedStamina && Phase != EFishPhase::Running)
	{
		BeginPhase(EFishPhase::Running, Fish);
	}

	PhaseTimeRemaining -= Dt;
	if (PhaseTimeRemaining <= 0.f)
	{
		AdvancePhase(Fish);
	}

	const float PhasePull = GetPhasePullKg(Fish);
	const float StaminaMul = Fish.PullStaminaFloor + (1.f - Fish.PullStaminaFloor) * Stamina;
	const float FishPull = PhasePull * StaminaMul * PullScale;

	const float Drag01 = FMath::Clamp(Input.Drag01, 0.f, 1.f);
	const float DragForce = Drag01 * Rod.MaxDragKg;
	const float SafeDragForce = FMath::Max(DragForce, KINDA_SMALL_NUMBER);
	const float RawLoad = FishPull + (Input.bReeling ? Rod.ReelPowerKg : 0.f);
	const float Load = FMath::Min(RawLoad, DragForce);
	const float SafeBreakKg = FMath::Max(Rod.LineBreakKg, KINDA_SMALL_NUMBER);
	Tension = Load / SafeBreakKg;

	bool bPaidOutToMax = false;
	if (RawLoad > DragForce)
	{
		const float SlipAlpha = FMath::Clamp((RawLoad - DragForce) / SafeDragForce, 0.f, 1.f);
		const float SlipDelta = Rod.SlipSpeedMaxCmPerSec * SlipAlpha * Dt;
		if (DistanceCm + SlipDelta >= Rod.MaxLineLengthCm)
		{
			DistanceCm = Rod.MaxLineLengthCm;
			bPaidOutToMax = true;
		}
		else
		{
			DistanceCm += SlipDelta;
		}
	}
	else if (Input.bReeling)
	{
		const float SafeReelPower = FMath::Max(Rod.ReelPowerKg, KINDA_SMALL_NUMBER);
		const float Net = FMath::Clamp((Rod.ReelPowerKg - FishPull) / SafeReelPower, -1.f, 1.f);
		DistanceCm -= Rod.ReelSpeedCmPerSec * Net * Dt;
	}

	DistanceCm = FMath::Clamp(DistanceCm, 0.f, Rod.MaxLineLengthCm);

	// Stamina
	float StaminaDelta = 0.f;
	if (Phase == EFishPhase::Running)
	{
		StaminaDelta -= Fish.StaminaDrainRunPerSec * Dt;
	}
	StaminaDelta -= Tension * Fish.StaminaDrainPerTensionPerSec * Dt;
	if (Tension < Rod.SlackTensionThreshold)
	{
		StaminaDelta += Fish.StaminaRecoverPerSecWhenSlack * Dt;
	}
	Stamina = FMath::Clamp(Stamina + StaminaDelta, 0.f, 1.f);

	// Line break
	if (Tension > Rod.BreakTensionThreshold)
	{
		BreakTimer += Dt;
		if (BreakTimer >= Rod.BreakTimeSeconds)
		{
			bFinished = true;
			ResultState = EFishingState::LineBroken;
			Result.bFinished = true;
			Result.EndState = ResultState;
			return Result;
		}
	}
	else
	{
		BreakTimer = 0.f;
	}

	// Slack throw during an active surge
	const bool bSurging = (Phase == EFishPhase::Running || Phase == EFishPhase::HeadShake);
	if (Tension < Rod.SlackTensionThreshold && bSurging)
	{
		SlackTimer += Dt;
		if (SlackTimer >= Rod.SlackTimeSeconds)
		{
			bFinished = true;
			bLostToSlack = true;
			ResultState = EFishingState::FishLost;
			Result.bFinished = true;
			Result.EndState = ResultState;
			Result.bLostToSlack = true;
			return Result;
		}
	}
	else
	{
		SlackTimer = 0.f;
	}

	// Line fully paid out (hit the spool while the fish was taking line)
	if (bPaidOutToMax || DistanceCm >= Rod.MaxLineLengthCm)
	{
		bFinished = true;
		bLostToSlack = false;
		ResultState = EFishingState::FishLost;
		Result.bFinished = true;
		Result.EndState = ResultState;
		Result.bLostToSlack = false;
		return Result;
	}

	// Land when close and exhausted
	if (DistanceCm <= Rod.LandDistanceCm && Stamina <= Fish.ExhaustedStamina)
	{
		bFinished = true;
		ResultState = EFishingState::Landed;
		Result.bFinished = true;
		Result.EndState = ResultState;
		return Result;
	}

	return Result;
}
