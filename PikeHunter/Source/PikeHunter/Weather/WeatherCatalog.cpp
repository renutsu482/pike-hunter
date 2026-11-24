// Pike Hunter - default weather catalog.

#include "Weather/WeatherCatalog.h"
#include "Lake/LakeCatalog.h"

namespace WeatherCatalogPrivate
{
	FWeatherDef MakeDef(
		FName Id,
		const FText& DisplayName,
		float SunScale,
		float SkyScale,
		float FogScale,
		float Rain,
		float Weight,
		float MinMinutes,
		float MaxMinutes,
		FLinearColor FogTint = FLinearColor::White)
	{
		FWeatherDef Def;
		Def.WeatherId = Id;
		Def.DisplayName = DisplayName;
		Def.SunIntensityScale = SunScale;
		Def.SkyLightScale = SkyScale;
		Def.FogDensityScale = FogScale;
		Def.FogColorTint = FogTint;
		Def.RainIntensity = Rain;
		Def.Weight = Weight;
		Def.MinDurationMinutes = MinMinutes;
		Def.MaxDurationMinutes = MaxMinutes;
		return Def;
	}
}

UWeatherCatalog::UWeatherCatalog()
{
	using namespace WeatherCatalogPrivate;

	Weathers.Add(MakeDef(
		FName(TEXT("clear")),
		NSLOCTEXT("WeatherCatalog", "Clear", "Clear"),
		1.0f, 1.0f, 1.0f, 0.f, 4.f, 8.f, 15.f));

	Weathers.Add(MakeDef(
		FName(TEXT("cloudy")),
		NSLOCTEXT("WeatherCatalog", "Cloudy", "Cloudy"),
		0.45f, 0.7f, 1.3f, 0.f, 3.f, 6.f, 12.f,
		FLinearColor(0.85f, 0.88f, 0.92f)));

	Weathers.Add(MakeDef(
		FName(TEXT("rain")),
		NSLOCTEXT("WeatherCatalog", "Rain", "Rain"),
		0.25f, 0.5f, 1.6f, 0.7f, 2.f, 5.f, 10.f,
		FLinearColor(0.7f, 0.75f, 0.8f)));

	Weathers.Add(MakeDef(
		FName(TEXT("fog")),
		NSLOCTEXT("WeatherCatalog", "Fog", "Fog"),
		0.35f, 0.6f, 4.0f, 0.f, 1.5f, 5.f, 9.f,
		FLinearColor(0.75f, 0.78f, 0.8f)));
}

const UWeatherCatalog* UWeatherCatalog::Get()
{
	return GetDefault<UWeatherCatalog>();
}

const FWeatherDef* UWeatherCatalog::Find(FName Id) const
{
	if (Id.IsNone())
	{
		return nullptr;
	}

	for (const FWeatherDef& Entry : Weathers)
	{
		if (Entry.WeatherId == Id)
		{
			return &Entry;
		}
	}
	return nullptr;
}

FName UWeatherCatalog::PickNext(const UWeatherCatalog* Catalog, FName Previous, FRandomStream& Rng)
{
	return PickNext(Catalog, Previous, nullptr, Rng);
}

FName UWeatherCatalog::PickNext(const UWeatherCatalog* Catalog, FName Previous, const FLakeDef* Lake, FRandomStream& Rng)
{
	if (!Catalog || Catalog->Weathers.Num() == 0)
	{
		return NAME_None;
	}

	auto EffectiveWeight = [Lake](const FWeatherDef& Entry) -> float
	{
		if (Entry.Weight <= 0.f)
		{
			return 0.f;
		}
		float Mult = 1.f;
		if (Lake)
		{
			if (const float* Found = Lake->WeatherWeightMultipliers.Find(Entry.WeatherId))
			{
				Mult = *Found;
			}
		}
		return Entry.Weight * Mult;
	};

	float TotalWeight = 0.f;
	for (const FWeatherDef& Entry : Catalog->Weathers)
	{
		if (Entry.WeatherId != Previous)
		{
			TotalWeight += EffectiveWeight(Entry);
		}
	}

	if (TotalWeight <= KINDA_SMALL_NUMBER)
	{
		return Catalog->Weathers[0].WeatherId;
	}

	float Roll = Rng.FRandRange(0.f, TotalWeight);
	for (const FWeatherDef& Entry : Catalog->Weathers)
	{
		if (Entry.WeatherId == Previous)
		{
			continue;
		}
		const float W = EffectiveWeight(Entry);
		if (W <= 0.f)
		{
			continue;
		}
		Roll -= W;
		if (Roll <= 0.f)
		{
			return Entry.WeatherId;
		}
	}

	// Floating-point leftover: last non-previous positive-weight entry.
	for (int32 i = Catalog->Weathers.Num() - 1; i >= 0; --i)
	{
		const FWeatherDef& Entry = Catalog->Weathers[i];
		if (Entry.WeatherId != Previous && EffectiveWeight(Entry) > 0.f)
		{
			return Entry.WeatherId;
		}
	}

	return Catalog->Weathers[0].WeatherId;
}
