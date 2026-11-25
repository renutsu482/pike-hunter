// Pike Hunter - pure server-side catch validation.

#include "Competition/CatchValidator.h"
#include "Fishing/FishData.h"
#include "Lake/LakeCatalog.h"

ECatchValidation FCatchValidator::Validate(
	const FCatchRecord& Rec,
	const FCatchRecord* Previous,
	int32 CatchesInLastMinute,
	const UFishData* Species,
	const FLakeDef* Lake,
	const FCatchValidatorRules& Rules)
{
	if (!Species || Species->SpeciesId != Rec.SpeciesId)
	{
		return ECatchValidation::UnknownSpecies;
	}

	if (Lake && ULakeCatalog::GetSpeciesWeight(*Lake, Rec.SpeciesId) <= 0.f)
	{
		return ECatchValidation::SpeciesNotInLake;
	}

	const float MinLen = Species->MinLengthCm - 0.5f;
	const float MaxLen = Species->MaxLengthCm + 0.5f;
	if (Rec.LengthCm < MinLen || Rec.LengthCm > MaxLen)
	{
		return ECatchValidation::LengthOutOfRange;
	}

	const float ExpectedWeight = Species->WeightCoefficient * FMath::Pow(Rec.LengthCm, 3.f);
	const float WeightSlack = 0.15f * ExpectedWeight + 0.05f;
	if (FMath::Abs(Rec.WeightKg - ExpectedWeight) > WeightSlack)
	{
		return ECatchValidation::WeightMismatch;
	}

	if (Rules.bEnforceTimingAndRate)
	{
		if (Rec.FightSeconds < Rules.MinFightSeconds)
		{
			return ECatchValidation::FightTooShort;
		}

		if (Previous && (Rec.ServerTime - Previous->ServerTime) < Rules.MinSecondsBetweenCatches)
		{
			return ECatchValidation::CatchTooSoon;
		}

		if (CatchesInLastMinute >= Rules.MaxCatchesPerMinute)
		{
			return ECatchValidation::RateLimited;
		}
	}

	return ECatchValidation::Ok;
}

FString FCatchValidator::ToString(ECatchValidation Result)
{
	switch (Result)
	{
	case ECatchValidation::Ok:
		return TEXT("Ok");
	case ECatchValidation::UnknownSpecies:
		return TEXT("UnknownSpecies");
	case ECatchValidation::SpeciesNotInLake:
		return TEXT("SpeciesNotInLake");
	case ECatchValidation::LengthOutOfRange:
		return TEXT("LengthOutOfRange");
	case ECatchValidation::WeightMismatch:
		return TEXT("WeightMismatch");
	case ECatchValidation::FightTooShort:
		return TEXT("FightTooShort");
	case ECatchValidation::CatchTooSoon:
		return TEXT("CatchTooSoon");
	case ECatchValidation::RateLimited:
		return TEXT("RateLimited");
	default:
		return TEXT("Unknown");
	}
}
