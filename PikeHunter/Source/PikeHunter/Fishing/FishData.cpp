// Pike Hunter - fish fight data asset.

#include "Fishing/FishData.h"

UFishData::UFishData()
{
	// Pike CDO defaults (catalog overrides perch / zander / carp / catfish).
	BiteOffRiskPerSec = 0.010f;
	ActivityByWeather.Add(FName(TEXT("clear")), 1.f);
	ActivityByWeather.Add(FName(TEXT("cloudy")), 1.3f);
	ActivityByWeather.Add(FName(TEXT("rain")), 1.2f);
	ActivityByWeather.Add(FName(TEXT("fog")), 1.2f);
}
