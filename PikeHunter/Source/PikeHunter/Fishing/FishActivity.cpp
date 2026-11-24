// Pike Hunter - pure fish activity math.

#include "Fishing/FishActivity.h"
#include "Fishing/FishData.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Lake/LakeCatalog.h"
#include "Weather/TimeOfDay.h"

float FFishActivity::GetLureAttraction(const TMap<FName, float>& Attraction, FName SpeciesId)
{
	if (const float* Found = Attraction.Find(SpeciesId))
	{
		return *Found;
	}
	return 1.f;
}

float FFishActivity::BlendTimeActivity(
	float ActivityDay,
	float ActivityTwilight,
	float ActivityNight,
	float DayWeight,
	float TwilightWeight,
	float NightWeight)
{
	const float WeightSum = DayWeight + TwilightWeight + NightWeight;
	if (WeightSum <= KINDA_SMALL_NUMBER)
	{
		return 1.f;
	}

	return ActivityDay * DayWeight
		+ ActivityTwilight * TwilightWeight
		+ ActivityNight * NightWeight;
}

float FFishActivity::ComputeSpeciesActivity(const UFishData& Fish, float Hours, FName WeatherId)
{
	const float Twilight = FTimeOfDay::TwilightFactor(Hours);
	const float Day = FMath::Max(0.f, FTimeOfDay::DaylightFactor(Hours) - Twilight);
	const float Night = FMath::Max(0.f, 1.f - Day - Twilight);
	const float TimeActivity = BlendTimeActivity(
		Fish.ActivityDay, Fish.ActivityTwilight, Fish.ActivityNight, Day, Twilight, Night);

	float WeatherMult = 1.f;
	if (!WeatherId.IsNone())
	{
		if (const float* Found = Fish.ActivityByWeather.Find(WeatherId))
		{
			WeatherMult = *Found;
		}
	}

	return TimeActivity * WeatherMult;
}

float FFishActivity::ComputeLakeActivity(
	const UFishSpeciesCatalog& Catalog,
	const FLakeDef* Lake,
	const TMap<FName, float>& LureAttraction,
	float Hours,
	FName WeatherId)
{
	float WeightSum = 0.f;
	float WeightedActivity = 0.f;

	for (const TObjectPtr<UFishData>& Entry : Catalog.Species)
	{
		if (!Entry)
		{
			continue;
		}

		float Weight = Entry->BaseSpawnWeight * GetLureAttraction(LureAttraction, Entry->SpeciesId);
		if (Lake)
		{
			Weight *= ULakeCatalog::GetSpeciesWeight(*Lake, Entry->SpeciesId);
		}

		if (Weight <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		WeightedActivity += Weight * ComputeSpeciesActivity(*Entry, Hours, WeatherId);
		WeightSum += Weight;
	}

	if (WeightSum <= KINDA_SMALL_NUMBER)
	{
		return 1.f;
	}

	return WeightedActivity / WeightSum;
}

float FFishActivity::BiteWaitMultiplierFromActivity(float LakeActivity)
{
	const float Clamped = FMath::Clamp(LakeActivity, 0.5f, 1.6f);
	return 1.f / Clamped;
}

EActivityRating FFishActivity::RateActivity(float LakeActivity)
{
	if (LakeActivity < 0.8f)
	{
		return EActivityRating::Poor;
	}
	if (LakeActivity < 1.15f)
	{
		return EActivityRating::Normal;
	}
	if (LakeActivity < 1.4f)
	{
		return EActivityRating::Good;
	}
	return EActivityRating::Excellent;
}

FText FFishActivity::BestPeriodLabel(const UFishData& Fish)
{
	const float Day = Fish.ActivityDay;
	const float Twilight = Fish.ActivityTwilight;
	const float Night = Fish.ActivityNight;
	const float MaxVal = FMath::Max3(Day, Twilight, Night);

	const bool bDay = FMath::IsNearlyEqual(Day, MaxVal);
	const bool bTwilight = FMath::IsNearlyEqual(Twilight, MaxVal);
	const bool bNight = FMath::IsNearlyEqual(Night, MaxVal);
	const int32 TieCount = (bDay ? 1 : 0) + (bTwilight ? 1 : 0) + (bNight ? 1 : 0);
	if (TieCount != 1)
	{
		return FText::GetEmpty();
	}

	if (bTwilight)
	{
		return NSLOCTEXT("FishActivity", "BestTwilight", "Best: dusk/dawn");
	}
	if (bNight)
	{
		return NSLOCTEXT("FishActivity", "BestNight", "Best: night");
	}
	return NSLOCTEXT("FishActivity", "BestDay", "Best: day");
}
