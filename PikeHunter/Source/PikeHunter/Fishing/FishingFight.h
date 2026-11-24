// Pike Hunter - pure C++ fight simulation (no UObject).

#pragma once

#include "CoreMinimal.h"
#include "Fishing/FishingTypes.h"

class UFishData;

/** Player inputs sampled each fight tick. */
struct FFishingFightInput
{
	bool bReeling = false;
	float Drag01 = 0.4f;
};

/** Outcome of one Step call. */
struct FFishingFightResult
{
	bool bFinished = false;
	EFishingState EndState = EFishingState::Fighting;
	/** When EndState is FishLost: true = slack throw, false = line ran out. */
	bool bLostToSlack = false;
	/** Why LineBroken / FishLost ended (HUD). */
	ELossReason LossReason = ELossReason::LineSnapped;
};

/**
 * Effective fight parameters for one cast (snapshot).
 * Built from UFishingRodData + equipped gear; sim stays free of UObject deps.
 */
struct FFightTackle
{
	float MaxDragKg = 12.f;
	float ReelPowerKg = 6.f;
	float ReelSpeedCmPerSec = 180.f;
	float LineBreakKg = 10.f;
	float MaxLineLengthCm = 5500.f;
	float SlipSpeedMaxCmPerSec = 700.f;
	float LandDistanceCm = 350.f;
	float BreakTensionThreshold = 0.9f;
	float BreakTimeSeconds = 0.6f;
	float SlackTensionThreshold = 0.05f;
	float SlackTimeSeconds = 2.5f;
	/** From leader (0..1). */
	float ToothProof = 0.f;
	/** From species; 0 disables bite-off (autotest modes 1–30). */
	float BiteOffRiskPerSec = 0.f;
};

/**
 * Server-side fight physics. Stateless regarding UE objects; fish/tackle are passed in.
 * Seed the RNG externally so tests can reproduce outcomes.
 * Bite-off uses a separate FRandomStream so it never perturbs existing fight RNG.
 */
struct FFishingFightSim
{
	float DistanceCm = 0.f;
	float Stamina = 1.f;
	float Tension = 0.f;
	EFishPhase Phase = EFishPhase::Resting;
	float PhaseTimeRemaining = 0.f;
	float BreakTimer = 0.f;
	float SlackTimer = 0.f;
	float FightTimeSeconds = 0.f;
	float PullScale = 1.f;
	FRandomStream Rng;
	/** Separate from Rng so bite-off rolls never change existing fight outcomes. */
	FRandomStream BiteOffRng;
	float BiteOffSecondAccum = 0.f;
	bool bFinished = false;
	EFishingState ResultState = EFishingState::Fighting;
	bool bLostToSlack = false;
	ELossReason LossReason = ELossReason::LineSnapped;

	/** Begin a fight. Distance is clamped to MaxLineLengthCm. PullScale multiplies fish pull. */
	void Init(float InDistanceCm, int32 Seed, const UFishData& Fish, const FFightTackle& Tackle, float InPullScale = 1.f);

	/** Advance the sim by Dt seconds. Returns a finished result when the fight ends. */
	FFishingFightResult Step(float Dt, const FFishingFightInput& Input, const FFightTackle& Tackle, const UFishData& Fish);

private:

	float GetPhasePullKg(const UFishData& Fish) const;
	void BeginPhase(EFishPhase NewPhase, const UFishData& Fish);
	void AdvancePhase(const UFishData& Fish);
};
