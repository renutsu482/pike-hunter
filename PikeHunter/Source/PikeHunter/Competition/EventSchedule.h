// Pike Hunter - pure UTC week/season schedule (no UObject).

#pragma once

#include "CoreMinimal.h"

/**
 * Week/season math for weekly challenges.
 * Epoch: 2026-11-23 00:00 UTC (Monday). One week = 604800 s; season = 4 weeks.
 */
struct FEventSchedule
{
	static constexpr int64 SecondsPerWeek = 604800;
	static constexpr int32 WeeksPerSeason = 4;

	/** Unix seconds for 2026-11-23 00:00:00 UTC. */
	static int64 EpochUnix();

	/**
	 * Current UTC unix time.
	 * Non-shipping: CVar pike.event.utc_override (>0) replaces the clock; 0 = live.
	 */
	static int64 NowUnix();

	/** floor((t - epoch) / 604800), clamped to >= 0. */
	static int32 WeekIndex(int64 UnixSeconds);

	/** Week / 4. */
	static int32 SeasonIndex(int32 Week);

	/** Week % 4 (0..3). Display as WeekInSeason+1 of 4. */
	static int32 WeekInSeason(int32 Week);

	/** Seconds until the next week boundary (1..604800). */
	static int64 SecondsUntilWeekEnd(int64 UnixSeconds);

	/** Seconds until the next season boundary (1..2419200). */
	static int64 SecondsUntilSeasonEnd(int64 UnixSeconds);
};
