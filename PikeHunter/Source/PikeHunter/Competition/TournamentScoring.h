// Pike Hunter - pure tournament scoring (no UObject).

#pragma once

#include "CoreMinimal.h"

/** One player's running tournament score (best 3 lengths). */
struct FTournamentEntry
{
	FString PlayerKey;
	FString PlayerName;
	/** Up to 3 lengths, descending. */
	TArray<float> BestLengths;
	int32 CatchCount = 0;
	/** Server time when the entry last reached a new high score. */
	double FirstReachedTime = 0.0;
};

/** Coin / XP granted for one entry after a finished tournament. */
struct FTournamentReward
{
	FString PlayerKey;
	int32 Coins = 0;
	int32 Xp = 0;
	bool bIsWinner = false;
};

/** Stateless best-of-3 length scoring and ranking. */
struct FTournamentScoring
{
	/** Add a catch; LengthCm <= 0 is ignored. Keeps top 3 lengths descending. */
	static void AddCatch(
		TArray<FTournamentEntry>& Entries,
		const FString& Key,
		const FString& Name,
		float LengthCm,
		double ServerTime);

	/** Sum of BestLengths (0 when empty). */
	static float Score(const FTournamentEntry& Entry);

	/**
	 * Indices into Entries sorted by score descending.
	 * Ties: earlier FirstReachedTime wins, then PlayerName ascending.
	 */
	static TArray<int32> Rank(const TArray<FTournamentEntry>& Entries);

	/**
	 * Winner (first ranked with CatchCount >= 1) gets 500 coins + 300 XP;
	 * other participants with >= 1 catch get 50 coins; zero-catch get nothing.
	 * No winner when nobody has a catch.
	 */
	static TArray<FTournamentReward> ComputeRewards(const TArray<FTournamentEntry>& Entries);
};
