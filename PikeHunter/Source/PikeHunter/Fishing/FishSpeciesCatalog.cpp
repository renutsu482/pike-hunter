// Pike Hunter - default fish species catalog.

#include "Fishing/FishSpeciesCatalog.h"
#include "Fishing/FishData.h"

UFishSpeciesCatalog::UFishSpeciesCatalog()
{
	UFishData* Pike = CreateDefaultSubobject<UFishData>(TEXT("Pike"));
	Pike->SpeciesId = FName(TEXT("pike"));
	Pike->BaseSpawnWeight = 1.f;
	Pike->ModernPullMultiplier = 0.88f;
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
	Perch->BiteOffRiskPerSec = 0.f;
	Perch->ModernPullMultiplier = 1.05f;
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
	Zander->BiteOffRiskPerSec = 0.004f;
	Zander->ModernPullMultiplier = 0.80f;
	Zander->ActivityDay = 0.6f;
	Zander->ActivityTwilight = 1.4f;
	Zander->ActivityNight = 1.6f;
	Zander->ActivityByWeather.Empty();
	Zander->ActivityByWeather.Add(FName(TEXT("clear")), 0.8f);
	Zander->ActivityByWeather.Add(FName(TEXT("cloudy")), 1.1f);
	Zander->ActivityByWeather.Add(FName(TEXT("rain")), 1.2f);
	Zander->ActivityByWeather.Add(FName(TEXT("fog")), 1.3f);
	Species.Add(Zander);

	UFishData* Carp = CreateDefaultSubobject<UFishData>(TEXT("Carp"));
	Carp->SpeciesId = FName(TEXT("carp"));
	Carp->BaseSpawnWeight = 1.f;
	Carp->SpeciesName = NSLOCTEXT("FishData", "CommonCarp", "Common Carp");
	Carp->MinLengthCm = 30.f;
	Carp->MaxLengthCm = 110.f;
	Carp->SizeSkew = 2.0f;
	Carp->WeightCoefficient = 0.000020f;
	Carp->PricePerKg = 12.f;
	Carp->BaseXp = 24.f;
	Carp->XpPerCm = 0.6f;
	Carp->RestPullKg = 1.6f;
	Carp->RunPullKg = 13.f;
	Carp->HeadShakePullKg = 15.f;
	Carp->RestDurationMin = 1.5f;
	Carp->RestDurationMax = 3.f;
	Carp->RunDurationMin = 3.f;
	Carp->RunDurationMax = 5.f;
	Carp->HeadShakeChancePerRun = 0.25f;
	Carp->StaminaRecoverPerSecWhenSlack = 0.f;
	// Tuned vs mode-29: long runs spool starter from mid-cast; high drain caps land times.
	Carp->StaminaDrainRunPerSec = 0.16f;
	Carp->StaminaDrainPerTensionPerSec = 0.2f;
	Carp->PullStaminaFloor = 0.65f;
	Carp->BiteOffRiskPerSec = 0.f;
	Carp->ModernPullMultiplier = 0.62f;
	Carp->ActivityDay = 1.0f;
	Carp->ActivityTwilight = 1.3f;
	Carp->ActivityNight = 0.8f;
	Carp->ActivityByWeather.Empty();
	Carp->ActivityByWeather.Add(FName(TEXT("clear")), 1.1f);
	Carp->ActivityByWeather.Add(FName(TEXT("cloudy")), 1.0f);
	Carp->ActivityByWeather.Add(FName(TEXT("rain")), 0.9f);
	Carp->ActivityByWeather.Add(FName(TEXT("fog")), 0.9f);
	Species.Add(Carp);

	UFishData* Catfish = CreateDefaultSubobject<UFishData>(TEXT("Catfish"));
	Catfish->SpeciesId = FName(TEXT("catfish"));
	Catfish->BaseSpawnWeight = 1.f;
	Catfish->SpeciesName = NSLOCTEXT("FishData", "WelsCatfish", "Wels Catfish");
	Catfish->MinLengthCm = 70.f;
	Catfish->MaxLengthCm = 250.f;
	Catfish->SizeSkew = 2.6f;
	Catfish->WeightCoefficient = 0.0000040f;
	Catfish->PricePerKg = 6.f;
	Catfish->BaseXp = 40.f;
	Catfish->XpPerCm = 0.5f;
	Catfish->RestPullKg = 2.5f;
	// Tuned vs mode-29: long runs spool starter from mid-cast; pro recovers; high drain for time.
	Catfish->RunPullKg = 15.f;
	Catfish->HeadShakePullKg = 17.f;
	Catfish->RestDurationMin = 1.5f;
	Catfish->RestDurationMax = 2.5f;
	Catfish->RunDurationMin = 3.5f;
	Catfish->RunDurationMax = 6.f;
	Catfish->HeadShakeChancePerRun = 0.3f;
	Catfish->StaminaRecoverPerSecWhenSlack = 0.f;
	Catfish->StaminaDrainRunPerSec = 0.22f;
	Catfish->StaminaDrainPerTensionPerSec = 0.25f;
	Catfish->PullStaminaFloor = 0.6f;
	Catfish->BiteOffRiskPerSec = 0.f;
	Catfish->ModernPullMultiplier = 0.55f;
	Catfish->ActivityDay = 0.3f;
	Catfish->ActivityTwilight = 1.2f;
	Catfish->ActivityNight = 1.8f;
	Catfish->ActivityByWeather.Empty();
	Catfish->ActivityByWeather.Add(FName(TEXT("clear")), 0.9f);
	Catfish->ActivityByWeather.Add(FName(TEXT("cloudy")), 1.0f);
	Catfish->ActivityByWeather.Add(FName(TEXT("rain")), 1.3f);
	Catfish->ActivityByWeather.Add(FName(TEXT("fog")), 1.1f);
	Species.Add(Catfish);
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
