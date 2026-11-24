// Pike Hunter - pure fish activity math (time + weather → bite wait / species weight).

#pragma once

#include "CoreMinimal.h"
#include "FishActivity.generated.h"

class UFishData;
class UFishSpeciesCatalog;
struct FLakeDef;

/** Lake-wide bite activity band for HUD. */
UENUM(BlueprintType)
enum class EActivityRating : uint8
{
	Poor UMETA(DisplayName = "Poor"),
	Normal UMETA(DisplayName = "Normal"),
	Good UMETA(DisplayName = "Good"),
	Excellent UMETA(DisplayName = "Excellent")
};

/** Static helpers: species / lake activity from clock + weather (no UObject state). */
struct FFishActivity
{
	/** Time-of-day blend * weather multiplier for one species. */
	static float ComputeSpeciesActivity(const UFishData& Fish, float Hours, FName WeatherId);

	/**
	 * Weighted average of species activities using the same spawn weights as bite selection
	 * (base * lure attraction * lake weight). Species with weight 0 are skipped.
	 * If no positive weights remain, returns 1.0.
	 */
	static float ComputeLakeActivity(
		const UFishSpeciesCatalog& Catalog,
		const FLakeDef* Lake,
		const TMap<FName, float>& LureAttraction,
		float Hours,
		FName WeatherId);

	/** High activity → shorter wait. Clamped lake activity 0.5..1.6 → multiplier 2.0..0.625. */
	static float BiteWaitMultiplierFromActivity(float LakeActivity);

	/** Map lake activity to a HUD rating band. */
	static EActivityRating RateActivity(float LakeActivity);

	/**
	 * Unique max among ActivityDay / Twilight / Night → "Best: day|dusk/dawn|night".
	 * Empty text when tied or Fish has equal values.
	 */
	static FText BestPeriodLabel(const UFishData& Fish);

	/** Attraction for SpeciesId; missing key = 1.0. */
	static float GetLureAttraction(const TMap<FName, float>& Attraction, FName SpeciesId);

	/**
	 * Weighted time blend. If DayW+TwilightW+NightW ≈ 0, returns 1.0.
	 * Exposed for headless tests of the zero-weight guard.
	 */
	static float BlendTimeActivity(
		float ActivityDay,
		float ActivityTwilight,
		float ActivityNight,
		float DayWeight,
		float TwilightWeight,
		float NightWeight);
};
