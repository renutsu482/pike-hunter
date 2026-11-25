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
	Lure UMETA(DisplayName = "Lure"),
	Leader UMETA(DisplayName = "Leader"),
	Boat UMETA(DisplayName = "Boat")
};

/** Local Tab menu page (inventory / shop / map / quests / journal / trophies / online / boards / events). Not replicated. */
UENUM(BlueprintType)
enum class EMenuPage : uint8
{
	Inventory UMETA(DisplayName = "Inventory"),
	Shop UMETA(DisplayName = "Shop"),
	Map UMETA(DisplayName = "Map"),
	Quests UMETA(DisplayName = "Quests"),
	Journal UMETA(DisplayName = "Journal"),
	Trophies UMETA(DisplayName = "Trophies"),
	Online UMETA(DisplayName = "Online"),
	Boards UMETA(DisplayName = "Boards"),
	Events UMETA(DisplayName = "Events")
};

/** Number of Tab menu pages (matches EMenuPage order). */
static constexpr int32 MenuPageCount = 9;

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
static constexpr int32 EquipmentCategoryCount = 6;

/**
 * Per-item gameplay modifiers. Applied to cast / bite / fight via FEffectiveTackle.
 * Neutral defaults (1 / 0) leave gameplay unchanged when merged.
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

	/**
	 * Resistance to toothy bite-offs (0..1). Only the Leader category contributes when merged.
	 * 1 = steel leader (immune); 0 = mono (full species risk).
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats", meta=(ClampMin="0.0", ClampMax="1.0"))
	float ToothProof = 0.f;

	/**
	 * Per-species bite attraction (lure). Missing key = 1.0.
	 * Only the equipped lure's map is used when merging loadouts.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stats")
	TMap<FName, float> SpeciesAttraction;
};

/**
 * Merged loadout modifiers from tackle categories (Rod/Reel/Line/Lure/Leader).
 * Boat is equipped separately and does not contribute stats here.
 * Multipliers start at 1; bonuses / SizeBias at 0; line fields 0 = use rod defaults.
 * ToothProof comes only from the Leader slot.
 */
USTRUCT(BlueprintType)
struct FEffectiveTackle
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	float CastSpeedMultiplier = 1.f;

	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	float BiteWindowBonusSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	float MaxDragMultiplier = 1.f;

	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	float ReelPowerMultiplier = 1.f;

	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	float ReelSpeedMultiplier = 1.f;

	/** 0 = keep UFishingRodData::LineBreakKg. */
	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	float LineBreakKg = 0.f;

	/** 0 = keep UFishingRodData::MaxLineLengthCm. */
	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	float MaxLineLengthCm = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	float BiteWaitMultiplier = 1.f;

	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	float SizeBias = 0.f;

	/** From Leader only (0..1). */
	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	float ToothProof = 0.f;

	/** Copied from the equipped lure (missing key = 1.0 when queried). */
	UPROPERTY(BlueprintReadOnly, Category="Tackle")
	TMap<FName, float> SpeciesAttraction;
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
