// Pike Hunter - default fish species catalog.

#include "Fishing/FishSpeciesCatalog.h"
#include "Fishing/FishData.h"

UFishSpeciesCatalog::UFishSpeciesCatalog()
{
	UFishData* Pike = CreateDefaultSubobject<UFishData>(TEXT("Pike"));
	Pike->SpeciesId = FName(TEXT("pike"));
	Pike->BaseSpawnWeight = 1.f;
	// Remaining fields keep UFishData CDO defaults (Northern Pike), including activity.
	Species.Add(Pike);

	UFishData* Perch = CreateDefaultSubobject<UFishData>(TEXT("Perch"));
	Perch->SpeciesId = FName(TEXT("perch"));
	Perch->BaseSpawnWeight = 1.f;
	Perch->SpeciesName = NSLOCTEXT("FishData", "EuropeanPerch", "European Perch");
	Perch->MinLengthCm = 15.f;
	Perch->MaxLengthCm = 50.f;
	Perch->SizeSkew = 1.8f;
	Perch->WeightCoefficient = 0.000014f;
	Perch->PricePerKg = 28.f;
	Perch->BaseXp = 20.f;
	Perch->XpPerCm = 1.2f;
	Perch->RestPullKg = 0.8f;
	Perch->RunPullKg = 3.0f;
	Perch->HeadShakePullKg = 4.5f;
	Perch->RestDurationMin = 1.5f;
	Perch->RestDurationMax = 3.f;
	Perch->RunDurationMin = 2.f;
	Perch->RunDurationMax = 4.f;
	Perch->StaminaDrainRunPerSec = 0.05f;
	Perch->StaminaDrainPerTensionPerSec = 0.07f;
	Perch->PullStaminaFloor = 0.6f;
	Perch->ActivityDay = 1.3f;
	Perch->ActivityTwilight = 1.0f;
	Perch->ActivityNight = 0.4f;
	Perch->ActivityByWeather.Empty();
	Perch->ActivityByWeather.Add(FName(TEXT("clear")), 1.2f);
	Perch->ActivityByWeather.Add(FName(TEXT("cloudy")), 1.0f);
	Perch->ActivityByWeather.Add(FName(TEXT("rain")), 0.8f);
	Perch->ActivityByWeather.Add(FName(TEXT("fog")), 0.7f);
	Species.Add(Perch);

	UFishData* Zander = CreateDefaultSubobject<UFishData>(TEXT("Zander"));
	Zander->SpeciesId = FName(TEXT("zander"));
	Zander->BaseSpawnWeight = 1.f;
	Zander->SpeciesName = NSLOCTEXT("FishData", "Zander", "Zander");
	Zander->MinLengthCm = 40.f;
	Zander->MaxLengthCm = 100.f;
	Zander->SizeSkew = 2.0f;
	Zander->WeightCoefficient = 0.0000072f;
	Zander->PricePerKg = 18.f;
	Zander->BaseXp = 28.f;
	Zander->XpPerCm = 0.7f;
	Zander->RestPullKg = 1.2f;
	Zander->RunPullKg = 6.0f;
	Zander->HeadShakePullKg = 8.5f;
	Zander->RestDurationMin = 2.f;
	Zander->RestDurationMax = 4.f;
	Zander->RunDurationMin = 3.f;
	Zander->RunDurationMax = 5.f;
	Zander->HeadShakeChancePerRun = 0.25f;
	Zander->PullStaminaFloor = 0.7f;
	Zander->ActivityDay = 0.6f;
	Zander->ActivityTwilight = 1.4f;
	Zander->ActivityNight = 1.6f;
	Zander->ActivityByWeather.Empty();
	Zander->ActivityByWeather.Add(FName(TEXT("clear")), 0.8f);
	Zander->ActivityByWeather.Add(FName(TEXT("cloudy")), 1.1f);
	Zander->ActivityByWeather.Add(FName(TEXT("rain")), 1.2f);
	Zander->ActivityByWeather.Add(FName(TEXT("fog")), 1.3f);
	Species.Add(Zander);
}

const UFishSpeciesCatalog* UFishSpeciesCatalog::Get()
{
	return GetDefault<UFishSpeciesCatalog>();
}

const UFishData* UFishSpeciesCatalog::Find(FName InSpeciesId) const
{
	if (InSpeciesId.IsNone())
	{
		return nullptr;
	}

	for (const TObjectPtr<UFishData>& Entry : Species)
	{
		if (Entry && Entry->SpeciesId == InSpeciesId)
		{
			return Entry.Get();
		}
	}
	return nullptr;
}
