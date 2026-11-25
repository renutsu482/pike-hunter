// Pike Hunter - versioned USaveGame for the player profile.
// Bump SaveVersion when the layout changes (v2 = inventory, v3 = species, v4 = lake, v5 = leader, v6 = quests, v7 = boat, v8 = events).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Fishing/FishingTypes.h"
#include "PikeSaveGame.generated.h"

/**
 * Persisted player profile (money, XP, catches, trophies, inventory, last lake, quests).
 * Level is not stored; it is recomputed from XP on load.
 */
UCLASS()
class UPikeSaveGame : public USaveGame
{
	GENERATED_BODY()

public:

	/** Bump when adding/removing fields so LoadProfile can adapt. */
	UPROPERTY(SaveGame)
	int32 SaveVersion = 8;

	UPROPERTY(SaveGame)
	int32 Money = 0;

	/** Lifetime total XP (not XP within the current level). */
	UPROPERTY(SaveGame)
	int32 Xp = 0;

	UPROPERTY(SaveGame)
	int32 TotalCatches = 0;

	UPROPERTY(SaveGame)
	float BestLengthCm = 0.f;

	UPROPERTY(SaveGame)
	TArray<FCaughtFish> Trophies;

	/** Per-species catch counts (empty on SaveVersion < 3). */
	UPROPERTY(SaveGame)
	TMap<FName, int32> CatchCountBySpecies;

	/** Per-species best length in cm (empty on SaveVersion < 3). */
	UPROPERTY(SaveGame)
	TMap<FName, float> BestLengthBySpecies;

	/** Owned equipment ids (empty on v1 saves → starters on load). */
	UPROPERTY(SaveGame)
	TArray<FName> OwnedItems;

	/** Equipped ids by category order (Rod, Reel, Line, Lure, Leader, Boat). */
	UPROPERTY(SaveGame)
	TArray<FName> EquippedItems;

	/** Last selected lake id (SaveVersion 4+; older saves → lake_01). */
	UPROPERTY(SaveGame)
	FName LastLakeId = FName(TEXT("lake_01"));

	/** Quest progress counters (SaveVersion 6+; older saves → empty). */
	UPROPERTY(SaveGame)
	TMap<FName, int32> QuestProgress;

	/** Permanently completed milestone quest ids (SaveVersion 6+). */
	UPROPERTY(SaveGame)
	TArray<FName> CompletedQuests;

	/** Calendar day the daily set was picked for (SaveVersion 6+). */
	UPROPERTY(SaveGame)
	int32 DailyDay = 0;

	/** Today's daily quest ids (SaveVersion 6+). */
	UPROPERTY(SaveGame)
	TArray<FName> DailyIds;

	/** Daily quests completed today (SaveVersion 6+). */
	UPROPERTY(SaveGame)
	TArray<FName> DailyCompleted;

	/** Current season index (SaveVersion 8+; older → now). */
	UPROPERTY(SaveGame)
	int32 SeasonIndex = 0;

	/** Season points this season (SaveVersion 8+). */
	UPROPERTY(SaveGame)
	int32 SeasonPoints = 0;

	/** Current week index (SaveVersion 8+; older → now). */
	UPROPERTY(SaveGame)
	int32 WeekIndex = 0;

	/** Weekly challenge progress units (SaveVersion 8+). */
	UPROPERTY(SaveGame)
	int32 WeeklyProgress = 0;

	/** Weekly challenge completed this week (SaveVersion 8+). */
	UPROPERTY(SaveGame)
	bool bWeeklyDone = false;

	/** Coins from the last season-end reward (SaveVersion 8+; display). */
	UPROPERTY(SaveGame)
	int32 LastSeasonRewardCoins = 0;

	/** Default slot for the real player profile (never used by headless autotests). */
	static const FString DefaultSlotName;

	static constexpr int32 UserIndex = 0;

	/** Highest SaveVersion this build understands. */
	static constexpr int32 CurrentSaveVersion = 8;

	/** Slot used by pike.fishing.autotest so tests never touch the real Profile. */
	static const FString AutoTestSlotName;

	/** Slot used by listen-server host during pike.net.autotest. */
	static const FString AutoTestNetHostSlotName;

	/** Slot used by the client process during pike.net.autotest (client index 1). */
	static const FString AutoTestNetClientSlotName;

	/**
	 * Per-client net autotest slot: index 1 → AutoTest_Net_Client,
	 * index N>1 → AutoTest_Net_Client_N (avoids 3 clients sharing one save).
	 */
	static FString MakeAutoTestNetClientSlotName(int32 ClientIndex);
};
