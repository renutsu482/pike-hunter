// Pike Hunter - default lake catalog.

#include "Lake/LakeCatalog.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"

ULakeCatalog::ULakeCatalog()
{
	{
		FLakeDef Lake;
		Lake.LakeId = FName(TEXT("lake_01"));
		Lake.DisplayName = NSLOCTEXT("LakeCatalog", "Lake01Name", "Green Lake");
		Lake.Description = NSLOCTEXT("LakeCatalog", "Lake01Desc",
			"A calm starter lake with pike, perch, zander and some carp.");
		Lake.MapPath = TEXT("/Game/Lake/Lvl_Lake01");
		Lake.MinLevel = 1;
		Lake.Species.Add({FName(TEXT("pike")), 1.f});
		Lake.Species.Add({FName(TEXT("perch")), 1.f});
		Lake.Species.Add({FName(TEXT("zander")), 1.f});
		Lake.Species.Add({FName(TEXT("carp")), 0.5f});
		Lakes.Add(Lake);
	}

	{
		FLakeDef Lake;
		Lake.LakeId = FName(TEXT("lake_02"));
		Lake.DisplayName = NSLOCTEXT("LakeCatalog", "Lake02Name", "Misty Lake");
		Lake.Description = NSLOCTEXT("LakeCatalog", "Lake02Desc",
			"Foggy waters where zander thrives; carp common, catfish rare.");
		Lake.MapPath = TEXT("/Game/Lake/Lvl_Lake02");
		Lake.MinLevel = 5;
		Lake.Species.Add({FName(TEXT("pike")), 1.f});
		Lake.Species.Add({FName(TEXT("perch")), 0.5f});
		Lake.Species.Add({FName(TEXT("zander")), 1.5f});
		Lake.Species.Add({FName(TEXT("carp")), 1.f});
		Lake.Species.Add({FName(TEXT("catfish")), 0.25f});
		Lake.WeatherWeightMultipliers.Add(FName(TEXT("fog")), 4.f);
		Lake.WeatherWeightMultipliers.Add(FName(TEXT("clear")), 0.6f);
		Lake.WeatherWeightMultipliers.Add(FName(TEXT("cloudy")), 1.2f);
		Lakes.Add(Lake);
	}

	{
		FLakeDef Lake;
		Lake.LakeId = FName(TEXT("lake_03"));
		Lake.DisplayName = NSLOCTEXT("LakeCatalog", "Lake03Name", "Deep Lake");
		Lake.Description = NSLOCTEXT("LakeCatalog", "Lake03Desc",
			"A deep lake for experienced anglers. Catfish stronghold; no perch.");
		Lake.MapPath = TEXT("/Game/Lake/Lvl_Lake03");
		Lake.MinLevel = 10;
		Lake.Species.Add({FName(TEXT("pike")), 1.5f});
		Lake.Species.Add({FName(TEXT("zander")), 1.5f});
		Lake.Species.Add({FName(TEXT("carp")), 0.8f});
		Lake.Species.Add({FName(TEXT("catfish")), 1.2f});
		Lake.WeatherWeightMultipliers.Add(FName(TEXT("clear")), 1.3f);
		Lake.WeatherWeightMultipliers.Add(FName(TEXT("rain")), 0.8f);
		Lake.WeatherWeightMultipliers.Add(FName(TEXT("fog")), 0.4f);
		Lakes.Add(Lake);
	}
}

const ULakeCatalog* ULakeCatalog::Get()
{
	return GetDefault<ULakeCatalog>();
}

const FLakeDef* ULakeCatalog::Find(FName InLakeId) const
{
	if (InLakeId.IsNone())
	{
		return nullptr;
	}

	for (const FLakeDef& Entry : Lakes)
	{
		if (Entry.LakeId == InLakeId)
		{
			return &Entry;
		}
	}
	return nullptr;
}

FString ULakeCatalog::StripMapName(const FString& MapName)
{
	FString Name = FPackageName::GetShortName(MapName);

	// PIE worlds: UEDPIE_0_Lvl_Lake01 → Lvl_Lake01
	if (Name.StartsWith(TEXT("UEDPIE_")))
	{
		int32 First = INDEX_NONE;
		int32 Second = INDEX_NONE;
		if (Name.FindChar(TEXT('_'), First))
		{
			const int32 From = First + 1;
			for (int32 i = From; i < Name.Len(); ++i)
			{
				if (Name[i] == TEXT('_'))
				{
					Second = i;
					break;
				}
			}
			if (Second != INDEX_NONE && Second + 1 < Name.Len())
			{
				Name = Name.Mid(Second + 1);
			}
		}
	}

	return Name;
}

const FLakeDef* ULakeCatalog::FindByMapName(const FString& MapName) const
{
	const FString Wanted = StripMapName(MapName);
	if (Wanted.IsEmpty())
	{
		return nullptr;
	}

	for (const FLakeDef& Entry : Lakes)
	{
		if (StripMapName(Entry.MapPath) == Wanted)
		{
			return &Entry;
		}
	}
	return nullptr;
}

const FLakeDef* ULakeCatalog::GetCurrent(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}

	const ULakeCatalog* Catalog = Get();
	if (!Catalog)
	{
		return nullptr;
	}

	return Catalog->FindByMapName(World->GetMapName());
}

ELakeTravelResult ULakeCatalog::ValidateTravel(
	const ULakeCatalog* Catalog,
	FName TargetLakeId,
	int32 PlayerLevel,
	FName CurrentLakeId,
	bool bMapExists)
{
	if (!Catalog || !Catalog->Find(TargetLakeId))
	{
		return ELakeTravelResult::UnknownLake;
	}

	if (TargetLakeId == CurrentLakeId)
	{
		return ELakeTravelResult::SameLake;
	}

	const FLakeDef* Def = Catalog->Find(TargetLakeId);
	if (PlayerLevel < Def->MinLevel)
	{
		return ELakeTravelResult::LevelTooLow;
	}

	if (!bMapExists)
	{
		return ELakeTravelResult::MapMissing;
	}

	return ELakeTravelResult::Ok;
}

float ULakeCatalog::GetSpeciesWeight(const FLakeDef& Lake, FName SpeciesId)
{
	if (SpeciesId.IsNone())
	{
		return 0.f;
	}

	for (const FLakeSpeciesEntry& Entry : Lake.Species)
	{
		if (Entry.SpeciesId == SpeciesId)
		{
			return Entry.WeightMultiplier;
		}
	}
	return 0.f;
}
