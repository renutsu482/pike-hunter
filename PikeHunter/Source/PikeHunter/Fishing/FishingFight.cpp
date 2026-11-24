// Pike Hunter - pure C++ fight simulation.

#include "Fishing/FishingFight.h"
#include "Fishing/FishData.h"

void FFishingFightSim::Init(float InDistanceCm, int32 Seed, const UFishData& Fish, const FFightTackle& Tackle, float InPullScale)
{
	Rng.Initialize(Seed);
	// Offset seed so bite-off never shares the main fight RNG stream.
	BiteOffRng.Initialize(Seed + 7919);
	BiteOffSecondAccum = 0.f;
	DistanceCm = FMath::Clamp(InDistanceCm, 0.f, Tackle.MaxLineLengthCm);
	Stamina = 1.f;
	Tension = 0.f;
	BreakTimer = 0.f;
	SlackTimer = 0.f;
	FightTimeSeconds = 0.f;
	PullScale = InPullScale;
	bFinished = false;
	ResultState = EFishingState::Fighting;
	bLostToSlack = false;
	LossReason = ELossReason::LineSnapped;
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

FFishingFightResult FFishingFightSim::Step(float Dt, const FFishingFightInput& Input, const FFightTackle& Tackle, const UFishData& Fish)
{
	FFishingFightResult Result;
	if (bFinished || Dt <= 0.f)
	{
		Result.bFinished = bFinished;
		Result.EndState = ResultState;
		Result.bLostToSlack = bLostToSlack;
		Result.LossReason = LossReason;
		return Result;
	}

	FightTimeSeconds += Dt;

	// Near-shore last dash: if close but not exhausted, force a run.
	if (DistanceCm <= Tackle.LandDistanceCm && Stamina > Fish.ExhaustedStamina && Phase != EFishPhase::Running)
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
	const float DragForce = Drag01 * Tackle.MaxDragKg;
	const float SafeDragForce = FMath::Max(DragForce, KINDA_SMALL_NUMBER);
	const float RawLoad = FishPull + (Input.bReeling ? Tackle.ReelPowerKg : 0.f);
	const float Load = FMath::Min(RawLoad, DragForce);
	const float SafeBreakKg = FMath::Max(Tackle.LineBreakKg, KINDA_SMALL_NUMBER);
	Tension = Load / SafeBreakKg;

	bool bPaidOutToMax = false;
	if (RawLoad > DragForce)
	{
		const float SlipAlpha = FMath::Clamp((RawLoad - DragForce) / SafeDragForce, 0.f, 1.f);
		const float SlipDelta = Tackle.SlipSpeedMaxCmPerSec * SlipAlpha * Dt;
		if (DistanceCm + SlipDelta >= Tackle.MaxLineLengthCm)
		{
			DistanceCm = Tackle.MaxLineLengthCm;
			bPaidOutToMax = true;
		}
		else
		{
			DistanceCm += SlipDelta;
		}
	}
	else if (Input.bReeling)
	{
		const float SafeReelPower = FMath::Max(Tackle.ReelPowerKg, KINDA_SMALL_NUMBER);
		const float Net = FMath::Clamp((Tackle.ReelPowerKg - FishPull) / SafeReelPower, -1.f, 1.f);
		DistanceCm -= Tackle.ReelSpeedCmPerSec * Net * Dt;
	}

	DistanceCm = FMath::Clamp(DistanceCm, 0.f, Tackle.MaxLineLengthCm);

	// Stamina
	float StaminaDelta = 0.f;
	if (Phase == EFishPhase::Running)
	{
		StaminaDelta -= Fish.StaminaDrainRunPerSec * Dt;
	}
	StaminaDelta -= Tension * Fish.StaminaDrainPerTensionPerSec * Dt;
	if (Tension < Tackle.SlackTensionThreshold)
	{
		StaminaDelta += Fish.StaminaRecoverPerSecWhenSlack * Dt;
	}
	Stamina = FMath::Clamp(Stamina + StaminaDelta, 0.f, 1.f);

	// Bite-off: once per full second of Running / HeadShake (own RNG; risk 0 = no rolls).
	const bool bSurgingForBiteOff = (Phase == EFishPhase::Running || Phase == EFishPhase::HeadShake);
	if (bSurgingForBiteOff && Tackle.BiteOffRiskPerSec > 0.f)
	{
		BiteOffSecondAccum += Dt;
		while (BiteOffSecondAccum >= 1.f)
		{
			BiteOffSecondAccum -= 1.f;
			float Chance = Tackle.BiteOffRiskPerSec * (1.f - FMath::Clamp(Tackle.ToothProof, 0.f, 1.f));
			if (Phase == EFishPhase::HeadShake)
			{
				Chance *= 2.f;
			}
			if (Chance > 0.f && BiteOffRng.FRand() < Chance)
			{
				bFinished = true;
				ResultState = EFishingState::LineBroken;
				LossReason = ELossReason::BiteOff;
				Result.bFinished = true;
				Result.EndState = ResultState;
				Result.LossReason = LossReason;
				return Result;
			}
		}
	}
	else if (!bSurgingForBiteOff)
	{
		// Do not bank partial seconds across rests.
		BiteOffSecondAccum = 0.f;
	}

	// Line break
	if (Tension > Tackle.BreakTensionThreshold)
	{
		BreakTimer += Dt;
		if (BreakTimer >= Tackle.BreakTimeSeconds)
		{
			bFinished = true;
			ResultState = EFishingState::LineBroken;
			LossReason = ELossReason::LineSnapped;
			Result.bFinished = true;
			Result.EndState = ResultState;
			Result.LossReason = LossReason;
			return Result;
		}
	}
	else
	{
		BreakTimer = 0.f;
	}

	// Slack throw during an active surge
	const bool bSurging = (Phase == EFishPhase::Running || Phase == EFishPhase::HeadShake);
	if (Tension < Tackle.SlackTensionThreshold && bSurging)
	{
		SlackTimer += Dt;
		if (SlackTimer >= Tackle.SlackTimeSeconds)
		{
			bFinished = true;
			bLostToSlack = true;
			ResultState = EFishingState::FishLost;
			LossReason = ELossReason::FishThrewHook;
			Result.bFinished = true;
			Result.EndState = ResultState;
			Result.bLostToSlack = true;
			Result.LossReason = LossReason;
			return Result;
		}
	}
	else
	{
		SlackTimer = 0.f;
	}

	// Line fully paid out (hit the spool while the fish was taking line)
	if (bPaidOutToMax || DistanceCm >= Tackle.MaxLineLengthCm)
	{
		bFinished = true;
		bLostToSlack = false;
		ResultState = EFishingState::FishLost;
		LossReason = ELossReason::LineSnapped;
		Result.bFinished = true;
		Result.EndState = ResultState;
		Result.bLostToSlack = false;
		Result.LossReason = LossReason;
		return Result;
	}

	// Land when close and exhausted
	if (DistanceCm <= Tackle.LandDistanceCm && Stamina <= Fish.ExhaustedStamina)
	{
		bFinished = true;
		ResultState = EFishingState::Landed;
		Result.bFinished = true;
		Result.EndState = ResultState;
		return Result;
	}

	return Result;
}
