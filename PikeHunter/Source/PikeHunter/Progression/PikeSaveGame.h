// Pike Hunter - versioned USaveGame for the player profile.
// Inventory and equipment will be added here later; bump SaveVersion when the layout changes.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Fishing/FishingTypes.h"
#include "PikeSaveGame.generated.h"

/**
 * Persisted player profile (money, XP, catches, trophies).
 * Level is not stored; it is recomputed from XP on load.
 */
UCLASS()
class UPikeSaveGame : public USaveGame
{
	GENERATED_BODY()

public:

	/** Bump when adding/removing fields so LoadProfile can adapt. */
	UPROPERTY(SaveGame)
	int32 SaveVersion = 1;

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

	/** Default slot for the real player profile (never used by headless autotests). */
	static const FString DefaultSlotName;

	static constexpr int32 UserIndex = 0;

	/** Highest SaveVersion this build understands. */
	static constexpr int32 CurrentSaveVersion = 1;

	/** Slot used by pike.fishing.autotest so tests never touch the real Profile. */
	static const FString AutoTestSlotName;
};
