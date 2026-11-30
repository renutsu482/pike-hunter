// Pike Hunter - pure C++ fight simulation.

#include "Fishing/FishingFight.h"
#include "Fishing/FishData.h"

namespace ModernFightPrivate
{
	// Tuned so SmartBot lands mid fish consistently; IdleBot / PanicBot stay in band.
	constexpr float AutoDragThreshold = 0.78f;
	constexpr float BreakTension = 0.95f;
	constexpr float BreakHoldSeconds = 1.6f;
	constexpr float SlackHoldSeconds = 4.0f;
	constexpr float SafeZoneMin = 0.30f;
	constexpr float SafeZoneMax = 0.75f;
	/** Pay-out is mainly for tension relief; keep distance gain modest so brief taps don't spool. */
	constexpr float LineOutSpeedCmPerSec = 90.f;
	constexpr float LineOutTensionDropPerSec = 1.15f;
	constexpr float ReelTensionRisePerSec = 0.55f;
	constexpr float BaseTensionFromPull = 0.70f;
	constexpr float SafeZoneStaminaPerSec = 0.085f;
	constexpr float OutsideZoneStaminaPerSec = 0.028f;
	constexpr float RunStaminaPerSec = 0.025f;
	/** Correct side: faster stamina drain (shorter fights); mild tension relief on runs. */
	constexpr float SideCorrectStaminaBonus = 1.55f;
	constexpr float SideCorrectTensionMul = 0.92f;
	constexpr float SideWrongTensionMul = 1.08f;
	constexpr float UnhookTensionMax = 0.08f;
	constexpr float UnhookStaminaMin = 0.6f;
	constexpr float UnhookChancePerSec = 0.01f;
	constexpr float AutoSlipTensionReliefPerSec = 1.4f;
}

float FFishingFightSim::ComputeAssistScale(int32 PlayerLevel)
{
	if (PlayerLevel <= 1)
	{
		return 0.78f;
	}
	if (PlayerLevel >= 10)
	{
		return 1.f;
	}
	return FMath::Lerp(0.78f, 1.f, static_cast<float>(PlayerLevel - 1) / 9.f);
}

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
	FishSide = 1.f;
	bLineOutHeld = false;
	bReelingHeld = false;
	bInSafeZone = false;
	bWarning = false;
	// AssistScale / bModern are set by the caller before or after Init.
	BeginPhase(EFishPhase::Resting, Fish);
}

FFishingFightResult FFishingFightSim::MakeFinishedResult() const
{
	FFishingFightResult Result;
	Result.bFinished = true;
	Result.EndState = ResultState;
	Result.bLostToSlack = bLostToSlack;
	Result.LossReason = LossReason;
	return Result;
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
		// Modern: pick a lateral run direction for side-pressure gameplay.
		if (bModern)
		{
			FishSide = (Rng.FRand() < 0.5f) ? -1.f : 1.f;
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
	if (bModern)
	{
		return StepModern(Dt, Input, Tackle, Fish);
	}
	return StepLegacy(Dt, Input, Tackle, Fish);
}

FFishingFightResult FFishingFightSim::StepLegacy(float Dt, const FFishingFightInput& Input, const FFightTackle& Tackle, const UFishData& Fish)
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
				return MakeFinishedResult();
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
			return MakeFinishedResult();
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
			return MakeFinishedResult();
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
		return MakeFinishedResult();
	}

	// Land when close and exhausted
	if (DistanceCm <= Tackle.LandDistanceCm && Stamina <= Fish.ExhaustedStamina)
	{
		bFinished = true;
		ResultState = EFishingState::Landed;
		return MakeFinishedResult();
	}

	return Result;
}

FFishingFightResult FFishingFightSim::StepModern(float Dt, const FFishingFightInput& Input, const FFightTackle& Tackle, const UFishData& Fish)
{
	using namespace ModernFightPrivate;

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
	bLineOutHeld = Input.bLineOut;
	bReelingHeld = Input.bReeling && !Input.bLineOut;

	if (DistanceCm <= Tackle.LandDistanceCm && Stamina > Fish.ExhaustedStamina && Phase != EFishPhase::Running)
	{
		BeginPhase(EFishPhase::Running, Fish);
	}

	PhaseTimeRemaining -= Dt;
	if (PhaseTimeRemaining <= 0.f)
	{
		AdvancePhase(Fish);
	}

	const float PhasePull = GetPhasePullKg(Fish) * Fish.ModernPullMultiplier;
	const float StaminaMul = Fish.PullStaminaFloor + (1.f - Fish.PullStaminaFloor) * Stamina;
	const float Assist = FMath::Clamp(AssistScale, 0.5f, 1.25f);
	float FishPull = PhasePull * StaminaMul * PullScale * Assist;

	const float Side = FMath::Clamp(Input.SidePressure, -1.f, 1.f);
	const bool bCorrectSide = (Phase == EFishPhase::Running) && (Side * -FishSide > 0.4f);
	const bool bWrongSide = (Phase == EFishPhase::Running) && (Side * FishSide > 0.4f);

	const float SafeBreakKg = FMath::Max(Tackle.LineBreakKg, KINDA_SMALL_NUMBER);
	float DesiredTension = (FishPull / SafeBreakKg) * BaseTensionFromPull;

	if (bReelingHeld)
	{
		DesiredTension += (Tackle.ReelPowerKg / SafeBreakKg) * 0.45f;
		DesiredTension += ReelTensionRisePerSec * Dt;
	}

	if (Input.bLineOut)
	{
		DesiredTension = FMath::Max(0.02f, Tension - LineOutTensionDropPerSec * Dt);
		DistanceCm += LineOutSpeedCmPerSec * Dt;
	}
	// Holding (no reel / no line-out): keep fish-pull baseline so brief pauses do not
	// immediately slack-out. IdleBot still loses via long slack / spool on runs.

	// Blend toward desired; reeling climbs, line-out drops hard; recover fast after pay-out.
	const float BlendRate = Input.bLineOut ? 8.f : (bReelingHeld ? 4.5f : 6.f);
	Tension = FMath::FInterpTo(Tension, DesiredTension, Dt, BlendRate);
	if (!Input.bLineOut && DesiredTension > 0.05f && Tension < 0.05f)
	{
		// Leave the slack band quickly once the player stops paying out.
		Tension = FMath::Min(DesiredTension, 0.12f);
	}

	if (bCorrectSide)
	{
		Tension *= SideCorrectTensionMul;
	}
	else if (bWrongSide)
	{
		Tension *= SideWrongTensionMul;
	}

	Tension = FMath::Clamp(Tension, 0.f, 1.35f);

	// Auto-drag: controlled slip above threshold (never instant snap).
	bool bPaidOutToMax = false;
	if (Tension > AutoDragThreshold)
	{
		const float Excess = Tension - AutoDragThreshold;
		const float SlipAlpha = FMath::Clamp(Excess / FMath::Max(1.f - AutoDragThreshold, 0.05f), 0.f, 1.f);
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
		Tension = FMath::Max(AutoDragThreshold * 0.92f, Tension - Excess * AutoSlipTensionReliefPerSec * Dt);
	}
	else if (bReelingHeld && !Input.bLineOut)
	{
		const float SafeReelPower = FMath::Max(Tackle.ReelPowerKg, KINDA_SMALL_NUMBER);
		// 0.65 fish factor: starter reel can still gain ground vs runs with level assist.
		const float Net = FMath::Clamp((Tackle.ReelPowerKg - FishPull * 0.65f) / SafeReelPower, -1.f, 1.f);
		DistanceCm -= Tackle.ReelSpeedCmPerSec * FMath::Max(Net, 0.15f) * Dt;
	}

	DistanceCm = FMath::Clamp(DistanceCm, 0.f, Tackle.MaxLineLengthCm);

	bInSafeZone = (Tension >= SafeZoneMin && Tension <= SafeZoneMax);
	bWarning = (Tension > AutoDragThreshold) || (BreakTimer > 0.4f);

	float StaminaDelta = 0.f;
	if (Phase == EFishPhase::Running)
	{
		StaminaDelta -= RunStaminaPerSec * Dt;
	}
	const float ZoneDrain = bInSafeZone ? SafeZoneStaminaPerSec : OutsideZoneStaminaPerSec;
	float ZoneMul = 1.f;
	if (bCorrectSide)
	{
		ZoneMul = SideCorrectStaminaBonus;
	}
	StaminaDelta -= ZoneDrain * ZoneMul * Dt;
	if (Tension < Tackle.SlackTensionThreshold)
	{
		StaminaDelta += Fish.StaminaRecoverPerSecWhenSlack * Dt;
	}
	Stamina = FMath::Clamp(Stamina + StaminaDelta, 0.f, 1.f);

	// Bite-off (same rules as legacy; usually 0 during autotest).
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
				return MakeFinishedResult();
			}
		}
	}
	else if (!bSurgingForBiteOff)
	{
		BiteOffSecondAccum = 0.f;
	}

	// Break only after sustained over-limit tension (longer than legacy).
	if (Tension > BreakTension)
	{
		BreakTimer += Dt;
		if (BreakTimer >= BreakHoldSeconds)
		{
			bFinished = true;
			ResultState = EFishingState::LineBroken;
			LossReason = ELossReason::LineSnapped;
			return MakeFinishedResult();
		}
	}
	else
	{
		BreakTimer = 0.f;
	}

	// Continuous slack escape: neglect only (no reel, no intentional pay-out).
	if (Tension < 0.05f && !Input.bLineOut && !bReelingHeld)
	{
		SlackTimer += Dt;
		if (SlackTimer >= SlackHoldSeconds)
		{
			bFinished = true;
			bLostToSlack = true;
			ResultState = EFishingState::FishLost;
			LossReason = ELossReason::FishThrewHook;
			return MakeFinishedResult();
		}
	}
	else
	{
		SlackTimer = 0.f;
	}

	// Rare unhook when very slack but fish still fresh (not while paying out).
	if (!Input.bLineOut && Tension < UnhookTensionMax && Stamina > UnhookStaminaMin)
	{
		const float Chance = 1.f - FMath::Pow(1.f - UnhookChancePerSec, Dt);
		if (BiteOffRng.FRand() < Chance)
		{
			bFinished = true;
			bLostToSlack = true;
			ResultState = EFishingState::FishLost;
			LossReason = ELossReason::FishThrewHook;
			return MakeFinishedResult();
		}
	}

	if (bPaidOutToMax || DistanceCm >= Tackle.MaxLineLengthCm)
	{
		bFinished = true;
		bLostToSlack = false;
		ResultState = EFishingState::FishLost;
		LossReason = ELossReason::LineSnapped;
		return MakeFinishedResult();
	}

	if (DistanceCm <= Tackle.LandDistanceCm && Stamina <= Fish.ExhaustedStamina)
	{
		bFinished = true;
		ResultState = EFishingState::Landed;
		return MakeFinishedResult();
	}

	return Result;
}
