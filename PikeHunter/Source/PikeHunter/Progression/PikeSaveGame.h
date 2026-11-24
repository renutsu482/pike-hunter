// Pike Hunter - versioned USaveGame for the player profile.
// Bump SaveVersion when the layout changes (v2 = inventory, v3 = species, v4 = lake, v5 = leader).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Fishing/FishingTypes.h"
#include "PikeSaveGame.generated.h"

/**
 * Persisted player profile (money, XP, catches, trophies, inventory, last lake).
 * Level is not stored; it is recomputed from XP on load.
 */
UCLASS()
class UPikeSaveGame : public USaveGame
{
	GENERATED_BODY()

public:

	/** Bump when adding/removing fields so LoadProfile can adapt. */
	UPROPERTY(SaveGame)
	int32 SaveVersion = 5;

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

	/** Equipped ids by category order (Rod, Reel, Line, Lure, Leader). */
	UPROPERTY(SaveGame)
	TArray<FName> EquippedItems;

	/** Last selected lake id (SaveVersion 4+; older saves → lake_01). */
	UPROPERTY(SaveGame)
	FName LastLakeId = FName(TEXT("lake_01"));

	/** Default slot for the real player profile (never used by headless autotests). */
	static const FString DefaultSlotName;

	static constexpr int32 UserIndex = 0;

	/** Highest SaveVersion this build understands. */
	static constexpr int32 CurrentSaveVersion = 5;

	/** Slot used by pike.fishing.autotest so tests never touch the real Profile. */
	static const FString AutoTestSlotName;
};
