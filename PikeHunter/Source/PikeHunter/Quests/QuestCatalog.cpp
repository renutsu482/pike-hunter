// Pike Hunter - default quest catalog (milestones + daily pool).

#include "Quests/QuestCatalog.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DateTime.h"

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarQuestDay(
	TEXT("pike.quest.day"),
	0,
	TEXT("Override CurrentDayNumber when > 0 (autotest / debug). 0 = use UTC Julian day."),
	ECVF_Default);
#endif

namespace QuestCatalogPrivate
{
	FQuestDef Make(
		const TCHAR* Id,
		const FText& Title,
		const FText& Desc,
		EQuestKind Kind,
		FName SpeciesId,
		float MinLengthCm,
		int32 Target,
		int32 MinLevel,
		int32 RewardMoney,
		int32 RewardXp,
		bool bDaily)
	{
		FQuestDef Def;
		Def.QuestId = FName(Id);
		Def.Title = Title;
		Def.Description = Desc;
		Def.Kind = Kind;
		Def.SpeciesId = SpeciesId;
		Def.MinLengthCm = MinLengthCm;
		Def.Target = Target;
		Def.MinLevel = MinLevel;
		Def.RewardMoney = RewardMoney;
		Def.RewardXp = RewardXp;
		Def.bDaily = bDaily;
		return Def;
	}
}

UQuestCatalog::UQuestCatalog()
{
	using namespace QuestCatalogPrivate;

	const FName Pike(TEXT("pike"));
	const FName Perch(TEXT("perch"));
	const FName Zander(TEXT("zander"));
	const FName Carp(TEXT("carp"));
	const FName Catfish(TEXT("catfish"));

	// ----- Permanent milestones (bDaily=false) -----
	Quests.Add(Make(TEXT("q_first_catch"),
		NSLOCTEXT("QuestCatalog", "QFirstCatchTitle", "First Catch"),
		NSLOCTEXT("QuestCatalog", "QFirstCatchDesc", "Catch any fish."),
		EQuestKind::CatchAny, NAME_None, 0.f, 1, 1, 30, 40, false));

	Quests.Add(Make(TEXT("q_catch_10"),
		NSLOCTEXT("QuestCatalog", "QCatch10Title", "Getting Started"),
		NSLOCTEXT("QuestCatalog", "QCatch10Desc", "Catch 10 fish of any kind."),
		EQuestKind::CatchAny, NAME_None, 0.f, 10, 1, 100, 120, false));

	Quests.Add(Make(TEXT("q_catch_50"),
		NSLOCTEXT("QuestCatalog", "QCatch50Title", "Dedicated Angler"),
		NSLOCTEXT("QuestCatalog", "QCatch50Desc", "Catch 50 fish of any kind."),
		EQuestKind::CatchAny, NAME_None, 0.f, 50, 3, 400, 400, false));

	Quests.Add(Make(TEXT("q_first_pike"),
		NSLOCTEXT("QuestCatalog", "QFirstPikeTitle", "First Pike"),
		NSLOCTEXT("QuestCatalog", "QFirstPikeDesc", "Catch a Northern Pike."),
		EQuestKind::CatchSpecies, Pike, 0.f, 1, 1, 40, 50, false));

	Quests.Add(Make(TEXT("q_first_perch"),
		NSLOCTEXT("QuestCatalog", "QFirstPerchTitle", "First Perch"),
		NSLOCTEXT("QuestCatalog", "QFirstPerchDesc", "Catch a European Perch."),
		EQuestKind::CatchSpecies, Perch, 0.f, 1, 1, 50, 70, false));

	Quests.Add(Make(TEXT("q_first_zander"),
		NSLOCTEXT("QuestCatalog", "QFirstZanderTitle", "First Zander"),
		NSLOCTEXT("QuestCatalog", "QFirstZanderDesc", "Catch a Zander."),
		EQuestKind::CatchSpecies, Zander, 0.f, 1, 1, 70, 100, false));

	Quests.Add(Make(TEXT("q_first_carp"),
		NSLOCTEXT("QuestCatalog", "QFirstCarpTitle", "First Carp"),
		NSLOCTEXT("QuestCatalog", "QFirstCarpDesc", "Catch a Carp."),
		EQuestKind::CatchSpecies, Carp, 0.f, 1, 2, 100, 140, false));

	Quests.Add(Make(TEXT("q_first_catfish"),
		NSLOCTEXT("QuestCatalog", "QFirstCatfishTitle", "First Catfish"),
		NSLOCTEXT("QuestCatalog", "QFirstCatfishDesc", "Catch a Catfish."),
		EQuestKind::CatchSpecies, Catfish, 0.f, 1, 5, 150, 200, false));

	Quests.Add(Make(TEXT("q_pike_80"),
		NSLOCTEXT("QuestCatalog", "QPike80Title", "Big Pike"),
		NSLOCTEXT("QuestCatalog", "QPike80Desc", "Catch a pike at least 80 cm."),
		EQuestKind::CatchMinLength, Pike, 80.f, 1, 2, 150, 150, false));

	Quests.Add(Make(TEXT("q_zander_70"),
		NSLOCTEXT("QuestCatalog", "QZander70Title", "Big Zander"),
		NSLOCTEXT("QuestCatalog", "QZander70Desc", "Catch a zander at least 70 cm."),
		EQuestKind::CatchMinLength, Zander, 70.f, 1, 3, 150, 150, false));

	Quests.Add(Make(TEXT("q_carp_80"),
		NSLOCTEXT("QuestCatalog", "QCarp80Title", "Big Carp"),
		NSLOCTEXT("QuestCatalog", "QCarp80Desc", "Catch a carp at least 80 cm."),
		EQuestKind::CatchMinLength, Carp, 80.f, 1, 4, 180, 180, false));

	Quests.Add(Make(TEXT("q_catfish_150"),
		NSLOCTEXT("QuestCatalog", "QCatfish150Title", "Monster Catfish"),
		NSLOCTEXT("QuestCatalog", "QCatfish150Desc", "Catch a catfish at least 150 cm."),
		EQuestKind::CatchMinLength, Catfish, 150.f, 1, 6, 400, 400, false));

	Quests.Add(Make(TEXT("q_trophy_1"),
		NSLOCTEXT("QuestCatalog", "QTrophy1Title", "First Trophy"),
		NSLOCTEXT("QuestCatalog", "QTrophy1Desc", "Mount 1 fish in the trophy room."),
		EQuestKind::Trophy, NAME_None, 0.f, 1, 1, 60, 80, false));

	Quests.Add(Make(TEXT("q_trophy_5"),
		NSLOCTEXT("QuestCatalog", "QTrophy5Title", "Trophy Hunter"),
		NSLOCTEXT("QuestCatalog", "QTrophy5Desc", "Mount 5 fish in the trophy room."),
		EQuestKind::Trophy, NAME_None, 0.f, 5, 4, 300, 300, false));

	Quests.Add(Make(TEXT("q_earn_1000"),
		NSLOCTEXT("QuestCatalog", "QEarn1000Title", "First Thousand"),
		NSLOCTEXT("QuestCatalog", "QEarn1000Desc", "Earn 1000 coins from selling fish."),
		EQuestKind::EarnCoins, NAME_None, 0.f, 1000, 2, 200, 200, false));

	Quests.Add(Make(TEXT("q_earn_5000"),
		NSLOCTEXT("QuestCatalog", "QEarn5000Title", "Market Regular"),
		NSLOCTEXT("QuestCatalog", "QEarn5000Desc", "Earn 5000 coins from selling fish."),
		EQuestKind::EarnCoins, NAME_None, 0.f, 5000, 5, 800, 600, false));

	// ----- Daily pool (bDaily=true) -----
	Quests.Add(Make(TEXT("d_catch_5"),
		NSLOCTEXT("QuestCatalog", "DCatch5Title", "Daily Haul"),
		NSLOCTEXT("QuestCatalog", "DCatch5Desc", "Catch 5 fish today."),
		EQuestKind::CatchAny, NAME_None, 0.f, 5, 1, 60, 60, true));

	Quests.Add(Make(TEXT("d_catch_pike_2"),
		NSLOCTEXT("QuestCatalog", "DCatchPike2Title", "Pike Pair"),
		NSLOCTEXT("QuestCatalog", "DCatchPike2Desc", "Catch 2 pike today."),
		EQuestKind::CatchSpecies, Pike, 0.f, 2, 1, 80, 70, true));

	Quests.Add(Make(TEXT("d_catch_perch_3"),
		NSLOCTEXT("QuestCatalog", "DCatchPerch3Title", "Perch Trio"),
		NSLOCTEXT("QuestCatalog", "DCatchPerch3Desc", "Catch 3 perch today."),
		EQuestKind::CatchSpecies, Perch, 0.f, 3, 1, 60, 60, true));

	Quests.Add(Make(TEXT("d_catch_zander_1"),
		NSLOCTEXT("QuestCatalog", "DCatchZander1Title", "Daily Zander"),
		NSLOCTEXT("QuestCatalog", "DCatchZander1Desc", "Catch 1 zander today."),
		EQuestKind::CatchSpecies, Zander, 0.f, 1, 2, 70, 70, true));

	Quests.Add(Make(TEXT("d_catch_carp_1"),
		NSLOCTEXT("QuestCatalog", "DCatchCarp1Title", "Daily Carp"),
		NSLOCTEXT("QuestCatalog", "DCatchCarp1Desc", "Catch 1 carp today."),
		EQuestKind::CatchSpecies, Carp, 0.f, 1, 2, 70, 70, true));

	Quests.Add(Make(TEXT("d_length_70"),
		NSLOCTEXT("QuestCatalog", "DLength70Title", "Seventy Centimeters"),
		NSLOCTEXT("QuestCatalog", "DLength70Desc", "Catch any fish at least 70 cm."),
		EQuestKind::CatchMinLength, NAME_None, 70.f, 1, 2, 100, 90, true));

	Quests.Add(Make(TEXT("d_release_2"),
		NSLOCTEXT("QuestCatalog", "DRelease2Title", "Catch and Release"),
		NSLOCTEXT("QuestCatalog", "DRelease2Desc", "Release 2 fish today."),
		EQuestKind::Release, NAME_None, 0.f, 2, 1, 50, 80, true));

	Quests.Add(Make(TEXT("d_earn_150"),
		NSLOCTEXT("QuestCatalog", "DEarn150Title", "Small Payday"),
		NSLOCTEXT("QuestCatalog", "DEarn150Desc", "Earn 150 coins from sales today."),
		EQuestKind::EarnCoins, NAME_None, 0.f, 150, 1, 60, 50, true));

	Quests.Add(Make(TEXT("d_trophy_1"),
		NSLOCTEXT("QuestCatalog", "DTrophy1Title", "Daily Trophy"),
		NSLOCTEXT("QuestCatalog", "DTrophy1Desc", "Mount 1 trophy today."),
		EQuestKind::Trophy, NAME_None, 0.f, 1, 2, 80, 90, true));

	Quests.Add(Make(TEXT("d_catfish_1"),
		NSLOCTEXT("QuestCatalog", "DCatfish1Title", "Daily Catfish"),
		NSLOCTEXT("QuestCatalog", "DCatfish1Desc", "Catch 1 catfish today."),
		EQuestKind::CatchSpecies, Catfish, 0.f, 1, 5, 200, 150, true));
}

const UQuestCatalog* UQuestCatalog::Get()
{
	return GetDefault<UQuestCatalog>();
}

const FQuestDef* UQuestCatalog::Find(FName QuestId) const
{
	if (QuestId.IsNone())
	{
		return nullptr;
	}

	for (const FQuestDef& Entry : Quests)
	{
		if (Entry.QuestId == QuestId)
		{
			return &Entry;
		}
	}
	return nullptr;
}

TArray<FName> UQuestCatalog::PickDailyQuests(
	const UQuestCatalog* Catalog,
	int32 DayNumber,
	int32 PlayerLevel,
	int32 Count)
{
	TArray<FName> Result;
	if (!Catalog || Count <= 0)
	{
		return Result;
	}

	TArray<FName> Pool;
	for (const FQuestDef& Def : Catalog->Quests)
	{
		if (Def.bDaily && Def.MinLevel <= PlayerLevel && !Def.QuestId.IsNone())
		{
			Pool.Add(Def.QuestId);
		}
	}

	if (Pool.Num() == 0)
	{
		return Result;
	}

	// Deterministic shuffle seeded by day number (level only filters the pool).
	FRandomStream Rng(DayNumber);
	for (int32 i = Pool.Num() - 1; i > 0; --i)
	{
		const int32 j = Rng.RandRange(0, i);
		Pool.Swap(i, j);
	}

	const int32 Take = FMath::Min(Count, Pool.Num());
	Result.Reserve(Take);
	for (int32 i = 0; i < Take; ++i)
	{
		Result.Add(Pool[i]);
	}
	return Result;
}

int32 UQuestCatalog::CurrentDayNumber()
{
#if !UE_BUILD_SHIPPING
	const int32 Override = CVarQuestDay.GetValueOnGameThread();
	if (Override > 0)
	{
		return Override;
	}
#endif
	return static_cast<int32>(FDateTime::UtcNow().GetDate().GetJulianDay());
}
