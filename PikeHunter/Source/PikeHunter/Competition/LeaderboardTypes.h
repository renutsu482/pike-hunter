// Pike Hunter - shared leaderboard entry type (replicated via RPC).

#pragma once

#include "CoreMinimal.h"
#include "LeaderboardTypes.generated.h"

/** One row on a per-species best-length board. */
USTRUCT(BlueprintType)
struct FLeaderboardEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Leaderboard")
	FString PlayerName;

	UPROPERTY(BlueprintReadOnly, Category = "Leaderboard")
	float Value = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Leaderboard")
	FName SpeciesId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "Leaderboard")
	FName LakeId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "Leaderboard")
	int64 UnixTime = 0;

	/** True when PlayerName matches the querying machine's local player. */
	UPROPERTY(BlueprintReadOnly, Category = "Leaderboard")
	bool bIsLocalPlayer = false;
};
