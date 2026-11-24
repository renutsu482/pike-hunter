// Pike Hunter - pure time-of-day math.

#include "Weather/TimeOfDay.h"

float FTimeOfDay::WrapHours(float Hours)
{
	Hours = FMath::Fmod(Hours, 24.f);
	if (Hours < 0.f)
	{
		Hours += 24.f;
	}
	return Hours;
}

float FTimeOfDay::AdvanceHours(float Hours, float DeltaSeconds, float DayLengthRealMinutes)
{
	if (DayLengthRealMinutes <= KINDA_SMALL_NUMBER || DeltaSeconds == 0.f)
	{
		return WrapHours(Hours);
	}

	const float HoursPerSecond = 24.f / (DayLengthRealMinutes * 60.f);
	return WrapHours(Hours + DeltaSeconds * HoursPerSecond);
}

float FTimeOfDay::SunPitchDegrees(float Hours)
{
	Hours = WrapHours(Hours);

	// Elevation: +60° at noon, 0 at 06/18, -60° at midnight. Pitch = -elevation.
	float ElevationDeg = 0.f;
	if (Hours >= 6.f && Hours <= 18.f)
	{
		const float T = (Hours - 6.f) / 12.f; // 0..1 across daytime
		ElevationDeg = 60.f * FMath::Sin(T * PI);
	}
	else
	{
		// Night: 18 → 24/0 → 6
		const float NightHours = (Hours >= 18.f) ? (Hours - 18.f) : (Hours + 6.f); // 0..12
		const float T = NightHours / 12.f;
		ElevationDeg = -60.f * FMath::Sin(T * PI);
	}

	return -ElevationDeg;
}

float FTimeOfDay::SunIntensity(float Hours)
{
	Hours = WrapHours(Hours);

	const float Rise = 6.f;
	const float Set = 18.f;
	const float Soft = 0.75f; // ±45 minutes

	float Day01 = 0.f;
	if (Hours >= Rise + Soft && Hours <= Set - Soft)
	{
		Day01 = 1.f;
	}
	else if (Hours > Rise - Soft && Hours < Rise + Soft)
	{
		Day01 = FMath::SmoothStep(0.f, 1.f, (Hours - (Rise - Soft)) / (2.f * Soft));
	}
	else if (Hours > Set - Soft && Hours < Set + Soft)
	{
		Day01 = FMath::SmoothStep(0.f, 1.f, ((Set + Soft) - Hours) / (2.f * Soft));
	}

	return FMath::Lerp(0.02f, 1.f, Day01);
}

float FTimeOfDay::DaylightFactor(float Hours)
{
	Hours = WrapHours(Hours);

	const float Rise = 6.f;
	const float Set = 18.f;
	const float Soft = 0.75f;

	if (Hours >= Rise + Soft && Hours <= Set - Soft)
	{
		return 1.f;
	}
	if (Hours > Rise - Soft && Hours < Rise + Soft)
	{
		return FMath::SmoothStep(0.f, 1.f, (Hours - (Rise - Soft)) / (2.f * Soft));
	}
	if (Hours > Set - Soft && Hours < Set + Soft)
	{
		return FMath::SmoothStep(0.f, 1.f, ((Set + Soft) - Hours) / (2.f * Soft));
	}
	return 0.f;
}

float FTimeOfDay::TwilightFactor(float Hours)
{
	Hours = WrapHours(Hours);

	auto Bell = [](float H, float Center, float Width) -> float
	{
		float D = FMath::Abs(H - Center);
		// Wrap-aware distance (e.g. hour 0 vs center 23) — not needed for 6/18 with Width 1.5
		if (D > 12.f)
		{
			D = 24.f - D;
		}
		if (D >= Width)
		{
			return 0.f;
		}
		return 0.5f * (1.f + FMath::Cos(PI * D / Width));
	};

	return FMath::Max(Bell(Hours, 6.f, 1.5f), Bell(Hours, 18.f, 1.5f));
}

float FTimeOfDay::ShortestHoursDelta(float From, float To)
{
	float D = WrapHours(To) - WrapHours(From);
	if (D > 12.f)
	{
		D -= 24.f;
	}
	else if (D <= -12.f)
	{
		D += 24.f;
	}
	return D;
}

float FTimeOfDay::SoftCorrectGameHours(float Local, float Authority, float MaxAbsError, float Alpha)
{
	const float Delta = ShortestHoursDelta(Local, Authority);
	if (FMath::Abs(Delta) <= MaxAbsError)
	{
		return WrapHours(Local);
	}

	Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
	return WrapHours(Local + Delta * Alpha);
}
