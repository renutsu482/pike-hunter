// Pike Hunter - pure boat movement simulation (no UObject).

#pragma once

#include "CoreMinimal.h"
#include "Boats/BoatCatalog.h"

/** Server-side boat kinematics (XY plane). Speed is signed cm/s (negative = reverse). */
struct FBoatSimState
{
	FVector2D Pos = FVector2D::ZeroVector;
	float YawDeg = 0.f;
	float Speed = 0.f;
};

/**
 * Stateless boat integrator. IsWater returns true when the XY sample is over deep enough water.
 * When the next position leaves water, the boat stays put, Speed *= -0.2, and yaw from this step is kept.
 */
struct FBoatSim
{
	static void Step(
		FBoatSimState& State,
		float Throttle,
		float Steer,
		const FBoatDef& Def,
		float DeltaSeconds,
		TFunctionRef<bool(const FVector2D&)> IsWater);
};
