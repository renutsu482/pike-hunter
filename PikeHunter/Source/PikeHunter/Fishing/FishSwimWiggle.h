// Pike Hunter - shared body wiggle for single-mesh fish visuals (local cosmetic).

#pragma once

#include "CoreMinimal.h"

/**
 * One SetRelativeRotation per actor per frame. Yaw sway ±6–10° at 2–4 Hz by speed,
 * small roll/bob for a soft tail feel. Jump passes a higher AmpScale for thrash.
 * Curl (−1..1) adds body bend on turns (yaw/roll offset).
 */
namespace FishSwimWiggle
{
	inline FRotator Compute(float TimeSeconds, float Speed01, float AmpScale = 1.f, float Curl = 0.f)
	{
		const float ClampedSpeed = FMath::Clamp(Speed01, 0.f, 1.f);
		const float ClampedCurl = FMath::Clamp(Curl, -1.f, 1.f);
		const float Hz = FMath::Lerp(2.f, 4.f, ClampedSpeed);
		const float Amp = FMath::Lerp(6.f, 10.f, ClampedSpeed) * AmpScale;
		const float Phase = 2.f * PI * Hz * TimeSeconds;
		const float Yaw = Amp * FMath::Sin(Phase) + ClampedCurl * 8.f;
		const float Roll = Amp * 0.35f * FMath::Sin(Phase + 0.55f) + ClampedCurl * 5.f;
		const float PitchBob = 1.5f * AmpScale * FMath::Sin(Phase * 0.5f);
		return FRotator(PitchBob, Yaw, Roll);
	}
}
