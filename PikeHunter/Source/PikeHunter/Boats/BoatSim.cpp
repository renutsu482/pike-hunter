// Pike Hunter - pure boat movement simulation.

#include "Boats/BoatSim.h"

namespace BoatSimPrivate
{
	float SignSpeed(float Speed)
	{
		return (Speed < 0.f) ? -1.f : 1.f;
	}
}

void FBoatSim::Step(
	FBoatSimState& State,
	float Throttle,
	float Steer,
	const FBoatDef& Def,
	float DeltaSeconds,
	TFunctionRef<bool(const FVector2D&)> IsWater)
{
	const float Dt = FMath::Max(DeltaSeconds, 0.f);
	if (Dt <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const float MaxSpeed = FMath::Max(UBoatCatalog::EffectiveMaxSpeed(Def), 0.f);
	Throttle = FMath::Clamp(Throttle, -1.f, 1.f);
	Steer = FMath::Clamp(Steer, -1.f, 1.f);

	float TargetSpeed = 0.f;
	if (Throttle > 0.f)
	{
		TargetSpeed = Throttle * MaxSpeed;
	}
	else if (Throttle < 0.f)
	{
		TargetSpeed = Throttle * MaxSpeed * 0.4f;
	}

	if (FMath::Abs(Throttle) > KINDA_SMALL_NUMBER)
	{
		const bool bSameDirection =
			(State.Speed >= 0.f && TargetSpeed >= 0.f) || (State.Speed <= 0.f && TargetSpeed <= 0.f);
		const float Rate = bSameDirection ? Def.AccelCmPerSec2 : Def.BrakeCmPerSec2;
		if (State.Speed < TargetSpeed)
		{
			State.Speed = FMath::Min(State.Speed + Rate * Dt, TargetSpeed);
		}
		else if (State.Speed > TargetSpeed)
		{
			State.Speed = FMath::Max(State.Speed - Rate * Dt, TargetSpeed);
		}
	}
	else
	{
		// Coast: exponential water drag toward zero.
		State.Speed -= State.Speed * Def.WaterDragPerSec * Dt;
		if (FMath::Abs(State.Speed) < 5.f)
		{
			State.Speed = 0.f;
		}
	}

	const float SpeedFrac = (MaxSpeed > KINDA_SMALL_NUMBER)
		? FMath::Clamp(FMath::Abs(State.Speed) / MaxSpeed, 0.f, 1.f)
		: 0.f;
	const float TurnScale = FMath::Lerp(Def.LowSpeedTurnScale, 1.f, SpeedFrac);
	const float YawDelta =
		Def.TurnRateDegPerSec * Steer * TurnScale * BoatSimPrivate::SignSpeed(State.Speed) * Dt;
	State.YawDeg = FMath::UnwindDegrees(State.YawDeg + YawDelta);

	const float YawRad = FMath::DegreesToRadians(State.YawDeg);
	const FVector2D Forward(FMath::Cos(YawRad), FMath::Sin(YawRad));
	const FVector2D Proposed = State.Pos + Forward * (State.Speed * Dt);

	if (IsWater(Proposed))
	{
		State.Pos = Proposed;
	}
	else
	{
		// Soft bounce off shore; keep the yaw change from this step.
		State.Speed *= -0.2f;
		if (FMath::Abs(State.Speed) < 5.f)
		{
			State.Speed = 0.f;
		}
	}
}
