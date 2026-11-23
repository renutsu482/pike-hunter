// Pike Hunter - equipment categories, stats and definition structs.

#pragma once

#include "CoreMinimal.h"
#include "EquipmentTypes.generated.h"

UENUM(BlueprintType)
enum class EEquipmentCategory : uint8
{
	Rod UMETA(DisplayName = "Rod"),
	Reel UMETA(DisplayName = "Reel"),
	Line UMETA(DisplayName = "Line"),
	Lure UMETA(DisplayName = "Lure")
};

/** Local Tab menu page (inventory vs shop). Not replicated. */
UENUM(BlueprintType)
enum class EMenuPage : uint8
{
	Inventory UMETA(DisplayName = "Inventory"),
	Shop UMETA(DisplayName = "Shop")
};

/** Server → client result of a shop purchase attempt. */
UENUM(BlueprintType)
enum class EShopResult : uint8
{
	Bought UMETA(DisplayName = "Bought"),
	UnknownItem UMETA(DisplayName = "Unknown Item"),
	AlreadyOwned UMETA(DisplayName = "Already Owned"),
	LevelTooLow UMETA(DisplayName = "Level Too Low"),
	NotEnoughCoins UMETA(DisplayName = "Not Enough Coins"),
	Busy UMETA(DisplayName = "Busy")
};

/** Number of equipment categories (matches EEquipmentCategory order). */
static constexpr int32 EquipmentCategoryCount = 4;

/**
 * Per-item gameplay modifiers. Defined and shown in the inventory UI;
 * NOT applied to cast/fight physics until step 2.5.
 * Neutral defaults leave gameplay unchanged when read.
 */
USTRUCT(BlueprintType)
struct FEquipmentStats
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats")
	float CastSpeedMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats")
	float BiteWindowBonusSeconds = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats")
	float MaxDragMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats")
	float ReelPowerMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats")
	float ReelSpeedMultiplier = 1.f;

	/** 0 = do not change the rod/fight line break weight. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats")
	float LineBreakKg = 0.f;

	/** 0 = do not change max line length. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats")
	float MaxLineLengthCm = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats")
	float BiteWaitMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats")
	float SizeBias = 0.f;
};

/** One catalog entry: identity, economy gate, and (unused-for-now) stats. */
USTRUCT(BlueprintType)
struct FEquipmentDef
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment")
	FName Id = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment")
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment")
	EEquipmentCategory Category = EEquipmentCategory::Rod;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment", meta=(ClampMin="0"))
	int32 Price = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment", meta=(ClampMin="1"))
	int32 RequiredLevel = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment")
	FEquipmentStats Stats;
};
