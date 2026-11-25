// Pike Hunter - built-in lake list (CDO defaults; no asset required).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "LakeCatalog.generated.h"

/** One species entry in a lake's spawn table. Missing from the table = never spawns. */
USTRUCT(BlueprintType)
struct FLakeSpeciesEntry
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	FName SpeciesId = NAME_None;

	/** Multiplier on BaseSpawnWeight * lure attraction. 0 = absent from this lake. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake", meta=(ClampMin="0"))
	float WeightMultiplier = 1.f;
};

/**
 * Boat-only offshore fishing zone. Shore casts ignore these.
 * Missing SpeciesMultipliers keys count as 1.0; lake weight 0 stays 0 (zones do not add species).
 */
USTRUCT(BlueprintType)
struct FOffshoreZone
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	FName ZoneId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	FText DisplayName;

	/** World XY center in cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	FVector2D Center = FVector2D::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake", meta=(ClampMin="0"))
	float RadiusCm = 0.f;

	/**
	 * Boat EffectiveMaxSpeed must be >= this to unlock the zone.
	 * 0 = any boat; higher values lock out slow boats (e.g. rowboat).
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake", meta=(ClampMin="0"))
	float MinBoatMaxSpeedCmPerSec = 0.f;

	/** Per-species weight multipliers. Missing = 1.0. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	TMap<FName, float> SpeciesMultipliers;

	/** Added to Eff.SizeBias when fighting from this zone (result clamped 0..0.9). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	float SizeBiasBonus = 0.f;
};

USTRUCT(BlueprintType)
struct FLakeDef
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	FName LakeId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	FText Description;

	/** Soft path to the level package, e.g. /Game/Lake/Lvl_Lake01 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	FString MapPath;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake", meta=(ClampMin="1"))
	int32 MinLevel = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	TArray<FLakeSpeciesEntry> Species;

	/**
	 * Multipliers on weather catalog weights when picking next weather.
	 * Missing entries count as 1.0 (no change).
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	TMap<FName, float> WeatherWeightMultipliers;

	/** Boat-reachable offshore zones (empty = none). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	TArray<FOffshoreZone> OffshoreZones;
};

/** Server-validated travel result (Busy is set by the caller while fishing). */
UENUM(BlueprintType)
enum class ELakeTravelResult : uint8
{
	Ok UMETA(DisplayName = "Ok"),
	UnknownLake UMETA(DisplayName = "Unknown Lake"),
	LevelTooLow UMETA(DisplayName = "Level Too Low"),
	MapMissing UMETA(DisplayName = "Map Missing"),
	SameLake UMETA(DisplayName = "Same Lake"),
	Busy UMETA(DisplayName = "Busy")
};

/**
 * Catalog of lakes. Leave empty references to use GetDefault<ULakeCatalog>().
 */
UCLASS(BlueprintType)
class ULakeCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	ULakeCatalog();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lake")
	TArray<FLakeDef> Lakes;

	/** CDO catalog used when no asset is assigned. */
	static const ULakeCatalog* Get();

	/** Find by LakeId, or nullptr if unknown. */
	const FLakeDef* Find(FName InLakeId) const;

	/**
	 * Match by short map name (strips UEDPIE_N_ prefixes).
	 * Compares against the short name of each lake's MapPath.
	 */
	const FLakeDef* FindByMapName(const FString& MapName) const;

	/** Current lake for World, or nullptr if no match (species filter off). */
	static const FLakeDef* GetCurrent(const UWorld* World);

	/**
	 * Pure validation. Priority: UnknownLake → SameLake → LevelTooLow → MapMissing → Ok.
	 * Does not produce Busy (caller sets that while fishing).
	 */
	static ELakeTravelResult ValidateTravel(
		const ULakeCatalog* Catalog,
		FName TargetLakeId,
		int32 PlayerLevel,
		FName CurrentLakeId,
		bool bMapExists);

	/** Weight multiplier for SpeciesId in this lake; 0 if not listed. */
	static float GetSpeciesWeight(const FLakeDef& Lake, FName SpeciesId);

	/**
	 * Pure: zone containing XY whose MinBoatMaxSpeed <= BoatMaxSpeed.
	 * If several match, returns the one with the nearest center; else nullptr.
	 */
	static const FOffshoreZone* FindOffshoreZone(
		const FLakeDef& Lake,
		const FVector2D& XY,
		float BoatMaxSpeedCmPerSec);

	/** Species multiplier from zone; missing key = 1.0. */
	static float GetZoneSpeciesMultiplier(const FOffshoreZone& Zone, FName SpeciesId);

	/** Find zone by id inside a lake def, or nullptr. */
	static const FOffshoreZone* FindZoneById(const FLakeDef& Lake, FName ZoneId);

	/** Short package name without PIE prefix (e.g. Lvl_Lake01). */
	static FString StripMapName(const FString& MapName);
};
