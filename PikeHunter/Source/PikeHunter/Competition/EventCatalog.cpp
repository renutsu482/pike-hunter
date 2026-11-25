// Pike Hunter - default event catalog (weekly challenges + featured + tiers).

#include "Competition/EventCatalog.h"

namespace EventCatalogPrivate
{
	FWeeklyChallengeDef Make(
		const TCHAR* Id,
		const FText& Title,
		const FText& Desc,
		EChallengeKind Kind,
		FName SpeciesId,
		float MinLengthCm,
		int32 Target,
		int32 SeasonPoints)
	{
		FWeeklyChallengeDef Def;
		Def.Id = FName(Id);
		Def.Title = Title;
		Def.Description = Desc;
		Def.Kind = Kind;
		Def.SpeciesId = SpeciesId;
		Def.MinLengthCm = MinLengthCm;
		Def.Target = Target;
		Def.SeasonPoints = SeasonPoints;
		return Def;
	}
}

UEventCatalog::UEventCatalog()
{
	using namespace EventCatalogPrivate;

	const FName Pike(TEXT("pike"));
	const FName Perch(TEXT("perch"));
	const FName Zander(TEXT("zander"));
	const FName Carp(TEXT("carp"));
	const FName Catfish(TEXT("catfish"));

	WeeklyChallenges.Add(Make(TEXT("w_pike_giants"),
		NSLOCTEXT("EventCatalog", "WPikeGiantsTitle", "Pike Giants"),
		NSLOCTEXT("EventCatalog", "WPikeGiantsDesc", "Catch 3 pike at least 80 cm."),
		EChallengeKind::CatchCountMinLength, Pike, 80.f, 3, 100));

	WeeklyChallenges.Add(Make(TEXT("w_carp_week"),
		NSLOCTEXT("EventCatalog", "WCarpWeekTitle", "Carp Week"),
		NSLOCTEXT("EventCatalog", "WCarpWeekDesc", "Catch 5 carp."),
		EChallengeKind::CatchCount, Carp, 0.f, 5, 100));

	WeeklyChallenges.Add(Make(TEXT("w_zander_run"),
		NSLOCTEXT("EventCatalog", "WZanderRunTitle", "Zander Run"),
		NSLOCTEXT("EventCatalog", "WZanderRunDesc", "Catch 4 zander at least 55 cm."),
		EChallengeKind::CatchCountMinLength, Zander, 55.f, 4, 100));

	WeeklyChallenges.Add(Make(TEXT("w_total_length"),
		NSLOCTEXT("EventCatalog", "WTotalLengthTitle", "Length Challenge"),
		NSLOCTEXT("EventCatalog", "WTotalLengthDesc", "Catch 600 cm total length (any species)."),
		EChallengeKind::TotalLength, NAME_None, 0.f, 600, 100));

	WeeklyChallenges.Add(Make(TEXT("w_deep_zone"),
		NSLOCTEXT("EventCatalog", "WDeepZoneTitle", "Deep Water"),
		NSLOCTEXT("EventCatalog", "WDeepZoneDesc", "Catch 3 fish in an offshore zone."),
		EChallengeKind::ZoneCatches, NAME_None, 0.f, 3, 120));

	WeeklyChallenges.Add(Make(TEXT("w_perch_party"),
		NSLOCTEXT("EventCatalog", "WPerchPartyTitle", "Perch Party"),
		NSLOCTEXT("EventCatalog", "WPerchPartyDesc", "Catch 8 European Perch."),
		EChallengeKind::CatchCount, Perch, 0.f, 8, 80));

	FeaturedSpeciesOrder = { Pike, Perch, Zander, Carp, Catfish };

	SeasonTiers = FSeasonTierDef();
	FeaturedSellMultiplier = 1.25f;
}

const UEventCatalog* UEventCatalog::Get()
{
	return GetDefault<UEventCatalog>();
}

const FWeeklyChallengeDef* UEventCatalog::FindChallenge(FName Id) const
{
	if (Id.IsNone())
	{
		return nullptr;
	}
	for (const FWeeklyChallengeDef& Def : WeeklyChallenges)
	{
		if (Def.Id == Id)
		{
			return &Def;
		}
	}
	return nullptr;
}

const FWeeklyChallengeDef* UEventCatalog::ChallengeForWeek(int32 WeekIndex) const
{
	if (WeeklyChallenges.Num() == 0)
	{
		return nullptr;
	}
	const int32 SafeWeek = FMath::Max(0, WeekIndex);
	return &WeeklyChallenges[SafeWeek % WeeklyChallenges.Num()];
}

FName UEventCatalog::FeaturedSpeciesForWeek(int32 WeekIndex) const
{
	if (FeaturedSpeciesOrder.Num() == 0)
	{
		return NAME_None;
	}
	const int32 SafeWeek = FMath::Max(0, WeekIndex);
	return FeaturedSpeciesOrder[SafeWeek % FeaturedSpeciesOrder.Num()];
}

ESeasonTier UEventCatalog::TierForPoints(const FSeasonTierDef& Tiers, int32 SeasonPoints)
{
	if (SeasonPoints >= Tiers.LegendPoints)
	{
		return ESeasonTier::Legend;
	}
	if (SeasonPoints >= Tiers.GoldPoints)
	{
		return ESeasonTier::Gold;
	}
	if (SeasonPoints >= Tiers.SilverPoints)
	{
		return ESeasonTier::Silver;
	}
	if (SeasonPoints >= Tiers.BronzePoints)
	{
		return ESeasonTier::Bronze;
	}
	return ESeasonTier::None;
}

int32 UEventCatalog::RewardCoinsForTier(const FSeasonTierDef& Tiers, ESeasonTier Tier)
{
	switch (Tier)
	{
	case ESeasonTier::Bronze: return Tiers.BronzeRewardCoins;
	case ESeasonTier::Silver: return Tiers.SilverRewardCoins;
	case ESeasonTier::Gold: return Tiers.GoldRewardCoins;
	case ESeasonTier::Legend: return Tiers.LegendRewardCoins;
	default: return 0;
	}
}

FText UEventCatalog::TierDisplayName(ESeasonTier Tier)
{
	switch (Tier)
	{
	case ESeasonTier::Bronze:
		return NSLOCTEXT("EventCatalog", "TierBronze", "Bronze");
	case ESeasonTier::Silver:
		return NSLOCTEXT("EventCatalog", "TierSilver", "Silver");
	case ESeasonTier::Gold:
		return NSLOCTEXT("EventCatalog", "TierGold", "Gold");
	case ESeasonTier::Legend:
		return NSLOCTEXT("EventCatalog", "TierLegend", "Legend");
	default:
		return NSLOCTEXT("EventCatalog", "TierNone", "None");
	}
}
