// Pike Hunter - lightweight UI animation helpers (lerp, pulse, count-up).

#pragma once

#include "CoreMinimal.h"

/** Smooth value chase toward a target (exponential ease). */
struct FPikeUISmoothFloat
{
	float Value = 0.f;
	float Target = 0.f;
	float Speed = 10.f; // higher = snappier

	void SetImmediate(float V)
	{
		Value = Target = V;
	}

	void SetTarget(float V)
	{
		Target = V;
	}

	float Tick(float DeltaTime)
	{
		Value = FMath::FInterpTo(Value, Target, DeltaTime, Speed);
		return Value;
	}
};

/** 0..1 pulse oscillator (sine). */
struct FPikeUIPulse
{
	float Time = 0.f;
	float FrequencyHz = 2.f;

	float Tick(float DeltaTime)
	{
		Time += DeltaTime;
		return 0.5f + 0.5f * FMath::Sin(Time * FrequencyHz * 2.f * PI);
	}

	float Peek() const
	{
		return 0.5f + 0.5f * FMath::Sin(Time * FrequencyHz * 2.f * PI);
	}
};

/** Counts displayed integer from Current toward Target over DurationSec. */
struct FPikeUICountUp
{
	float Display = 0.f;
	int32 Target = 0;
	float DurationSec = 0.6f;
	float Elapsed = 0.f;
	float StartValue = 0.f;
	bool bActive = false;

	void Kick(int32 From, int32 To, float InDuration = 0.6f)
	{
		StartValue = static_cast<float>(From);
		Display = StartValue;
		Target = To;
		DurationSec = FMath::Max(0.05f, InDuration);
		Elapsed = 0.f;
		bActive = true;
	}

	int32 Tick(float DeltaTime)
	{
		if (!bActive)
		{
			return Target;
		}
		Elapsed += DeltaTime;
		const float Alpha = FMath::Clamp(Elapsed / DurationSec, 0.f, 1.f);
		Display = FMath::Lerp(StartValue, static_cast<float>(Target), Alpha);
		if (Alpha >= 1.f)
		{
			bActive = false;
			Display = static_cast<float>(Target);
		}
		return FMath::RoundToInt(Display);
	}
};

/** Fade + scale intro (0 = hidden, 1 = settled). */
struct FPikeUIAppear
{
	float Alpha = 0.f;
	float Target = 0.f;
	float Speed = 8.f;

	void Show() { Target = 1.f; }
	void Hide() { Target = 0.f; }
	void ShowImmediate() { Alpha = Target = 1.f; }
	void HideImmediate() { Alpha = Target = 0.f; }

	float Tick(float DeltaTime)
	{
		Alpha = FMath::FInterpTo(Alpha, Target, DeltaTime, Speed);
		return Alpha;
	}

	float Scale() const
	{
		// 0.85 → 1.0 as alpha rises
		return FMath::Lerp(0.85f, 1.f, Alpha);
	}

	bool IsVisible() const { return Alpha > 0.01f; }
};
