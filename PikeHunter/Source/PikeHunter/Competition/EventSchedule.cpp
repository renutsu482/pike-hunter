// Pike Hunter - UTC week/season schedule.

#include "Competition/EventSchedule.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DateTime.h"

#if !UE_BUILD_SHIPPING
// int32 covers 2026–2037 test overrides (Unix seconds fit until 2038).
static TAutoConsoleVariable<int32> CVarEventUtcOverride(
	TEXT("pike.event.utc_override"),
	0,
	TEXT("Override FEventSchedule::NowUnix when > 0 (autotest). 0 = FDateTime::UtcNow."),
	ECVF_Default);
#endif

int64 FEventSchedule::EpochUnix()
{
	// Monday 2026-11-23 00:00:00 UTC.
	static const int64 Cached = FDateTime(2026, 11, 23, 0, 0, 0).ToUnixTimestamp();
	return Cached;
}

int64 FEventSchedule::NowUnix()
{
#if !UE_BUILD_SHIPPING
	const int32 Override = CVarEventUtcOverride.GetValueOnGameThread();
	if (Override > 0)
	{
		return static_cast<int64>(Override);
	}
#endif
	return FDateTime::UtcNow().ToUnixTimestamp();
}

int32 FEventSchedule::WeekIndex(int64 UnixSeconds)
{
	const int64 Delta = UnixSeconds - EpochUnix();
	if (Delta <= 0)
	{
		return 0;
	}
	return static_cast<int32>(Delta / SecondsPerWeek);
}

int32 FEventSchedule::SeasonIndex(int32 Week)
{
	if (Week < 0)
	{
		return 0;
	}
	return Week / WeeksPerSeason;
}

int32 FEventSchedule::WeekInSeason(int32 Week)
{
	if (Week < 0)
	{
		return 0;
	}
	return Week % WeeksPerSeason;
}

int64 FEventSchedule::SecondsUntilWeekEnd(int64 UnixSeconds)
{
	const int64 Epoch = EpochUnix();
	if (UnixSeconds < Epoch)
	{
		return Epoch - UnixSeconds;
	}
	const int64 Elapsed = UnixSeconds - Epoch;
	const int64 IntoWeek = Elapsed % SecondsPerWeek;
	const int64 Remaining = SecondsPerWeek - IntoWeek;
	return Remaining > 0 ? Remaining : SecondsPerWeek;
}

int64 FEventSchedule::SecondsUntilSeasonEnd(int64 UnixSeconds)
{
	const int64 Epoch = EpochUnix();
	constexpr int64 SecondsPerSeason = SecondsPerWeek * WeeksPerSeason;
	if (UnixSeconds < Epoch)
	{
		return Epoch - UnixSeconds;
	}
	const int64 Elapsed = UnixSeconds - Epoch;
	const int64 IntoSeason = Elapsed % SecondsPerSeason;
	const int64 Remaining = SecondsPerSeason - IntoSeason;
	return Remaining > 0 ? Remaining : SecondsPerSeason;
}
