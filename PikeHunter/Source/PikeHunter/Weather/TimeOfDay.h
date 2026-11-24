// Pike Hunter - pure time-of-day math (headless-testable, no UObject).

#pragma once

#include "CoreMinimal.h"

/** Static helpers for game-clock and sun curves. Hours are in [0, 24). */
struct FTimeOfDay
{
	/**
	 * Advance game hours by real DeltaSeconds given a full day length in real minutes.
	 * Result wraps into [0, 24).
	 */
	static float AdvanceHours(float Hours, float DeltaSeconds, float DayLengthRealMinutes);

	/**
	 * Directional light pitch (degrees). Sunrise 06:00 → 0, noon → -60, sunset 18:00 → 0.
	 * Night: sun below horizon (positive pitch). Fixed yaw is applied by the actor (320°).
	 */
	static float SunPitchDegrees(float Hours);

	/** Sun intensity scale 0..1 (night ≈ 0.02, day = 1, soft ±45 min around rise/set). */
	static float SunIntensity(float Hours);

	/** Daylight factor 0..1 for activity system (3.3). */
	static float DaylightFactor(float Hours);

	/** Twilight bell 0..1, peaks at 06:00 and 18:00 (±1.5 h). */
	static float TwilightFactor(float Hours);

	/**
	 * Client soft-correct toward authority hours.
	 * If shortest absolute difference > MaxAbsError, pull toward Authority (Alpha in 0..1).
	 * Handles wrap near 23.9 ↔ 0.1.
	 */
	static float SoftCorrectGameHours(float Local, float Authority, float MaxAbsError = 0.05f, float Alpha = 1.f);

	/** Shortest signed hours delta from A to B in (-12, 12]. */
	static float ShortestHoursDelta(float From, float To);

	/** Wrap into [0, 24). */
	static float WrapHours(float Hours);
};
