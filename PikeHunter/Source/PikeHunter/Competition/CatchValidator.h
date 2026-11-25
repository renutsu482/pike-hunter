// Pike Hunter - pure server-side catch validation (no UObject).

#pragma once

#include "CoreMinimal.h"

class UFishData;
struct FLakeDef;

/** Result of validating a catch record (priority order as listed). */
enum class ECatchValidation : uint8
{
	Ok,
	UnknownSpecies,
	SpeciesNotInLake,
	LengthOutOfRange,
	WeightMismatch,
	FightTooShort,
	CatchTooSoon,
	RateLimited
};

/** Session catch snapshot used for validation and the in-memory catch log. */
struct FCatchRecord
{
	FString PlayerKey;
	FName SpeciesId = NAME_None;
	float LengthCm = 0.f;
	float WeightKg = 0.f;
	float FightSeconds = 0.f;
	double ServerTime = 0.0;
	FName LakeId = NAME_None;
	FName LureId = NAME_None;
	bool bFromBoat = false;
	FName ZoneId = NAME_None;
};

/** Tunable thresholds for FCatchValidator (defaults match GDD step 6.1). */
struct FCatchValidatorRules
{
	float MinFightSeconds = 4.f;
	float MinSecondsBetweenCatches = 6.f;
	int32 MaxCatchesPerMinute = 8;

	/**
	 * When false, FightTooShort / CatchTooSoon / RateLimited are skipped
	 * (autotest and net autotest accelerated catches).
	 */
	bool bEnforceTimingAndRate = true;

	static FCatchValidatorRules Defaults()
	{
		return FCatchValidatorRules();
	}
};

/** Stateless catch checks for host authority / unit tests. */
struct FCatchValidator
{
	static ECatchValidation Validate(
		const FCatchRecord& Rec,
		const FCatchRecord* Previous,
		int32 CatchesInLastMinute,
		const UFishData* Species,
		const FLakeDef* Lake,
		const FCatchValidatorRules& Rules);

	static FString ToString(ECatchValidation Result);
};
