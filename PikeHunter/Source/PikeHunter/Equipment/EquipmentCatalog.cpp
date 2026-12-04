// Pike Hunter - default equipment catalog.

#include "Equipment/EquipmentCatalog.h"

namespace EquipmentCatalogPrivate
{
	FEquipmentDef MakeDef(
		FName Id,
		const TCHAR* DisplayName,
		const TCHAR* Description,
		EEquipmentCategory Category,
		int32 Price,
		int32 RequiredLevel,
		FEquipmentStats Stats)
	{
		FEquipmentDef Def;
		Def.Id = Id;
		Def.DisplayName = FText::FromString(DisplayName);
		Def.Description = FText::FromString(Description);
		Def.Category = Category;
		Def.Price = Price;
		Def.RequiredLevel = RequiredLevel;
		Def.Stats = Stats;
		return Def;
	}
}

UEquipmentCatalog::UEquipmentCatalog()
{
	using namespace EquipmentCatalogPrivate;

	FEquipmentStats RodStarter;
	RodStarter.CastSpeedMultiplier = 1.f;
	Items.Add(MakeDef(
		FName(TEXT("rod_starter")), TEXT("Starter Rod"),
		TEXT("A basic rod that gets the job done."),
		EEquipmentCategory::Rod, 0, 1, RodStarter));

	FEquipmentStats RodTrail;
	RodTrail.CastSpeedMultiplier = 1.15f;
	RodTrail.BiteWindowBonusSeconds = 0.2f;
	Items.Add(MakeDef(
		FName(TEXT("rod_trail")), TEXT("Trail Rod"),
		TEXT("Casts farther and gives you more time to react."),
		EEquipmentCategory::Rod, 150, 3, RodTrail));

	FEquipmentStats RodPro;
	RodPro.CastSpeedMultiplier = 1.3f;
	RodPro.BiteWindowBonusSeconds = 0.4f;
	Items.Add(MakeDef(
		FName(TEXT("rod_pro")), TEXT("Pro Rod"),
		TEXT("A pro rod for long casts and a wider bite window."),
		EEquipmentCategory::Rod, 450, 6, RodPro));

	FEquipmentStats ReelStarter;
	Items.Add(MakeDef(
		FName(TEXT("reel_starter")), TEXT("Starter Reel"),
		TEXT("Simple reel with no special bonuses."),
		EEquipmentCategory::Reel, 0, 1, ReelStarter));

	FEquipmentStats ReelSmooth;
	// Drag must keep pace with stronger lines so tension (and stamina drain) stay useful.
	ReelSmooth.MaxDragMultiplier = 1.4f;
	ReelSmooth.ReelSpeedMultiplier = 1.25f;
	ReelSmooth.ReelPowerMultiplier = 1.15f;
	Items.Add(MakeDef(
		FName(TEXT("reel_smooth")), TEXT("Smooth Reel"),
		TEXT("Stronger drag and slightly faster retrieve."),
		EEquipmentCategory::Reel, 180, 3, ReelSmooth));

	FEquipmentStats ReelPro;
	ReelPro.MaxDragMultiplier = 1.45f;
	ReelPro.ReelSpeedMultiplier = 1.3f;
	ReelPro.ReelPowerMultiplier = 1.15f;
	Items.Add(MakeDef(
		FName(TEXT("reel_pro")), TEXT("Pro Reel"),
		TEXT("Top-tier drag, speed and pulling power."),
		EEquipmentCategory::Reel, 520, 6, ReelPro));

	FEquipmentStats LineMono;
	LineMono.LineBreakKg = 10.f;
	LineMono.MaxLineLengthCm = 10000.f;
	Items.Add(MakeDef(
		FName(TEXT("line_mono")), TEXT("10 kg Mono"),
		TEXT("Standard mono line with a 10 kg break strength."),
		EEquipmentCategory::Line, 0, 1, LineMono));

	FEquipmentStats LineBraid;
	LineBraid.LineBreakKg = 16.f;
	LineBraid.MaxLineLengthCm = 11000.f;
	Items.Add(MakeDef(
		FName(TEXT("line_braid")), TEXT("16 kg Braid"),
		TEXT("Stronger braid that reaches farther from the shore."),
		EEquipmentCategory::Line, 200, 4, LineBraid));

	FEquipmentStats LineFluoro;
	LineFluoro.LineBreakKg = 22.f;
	LineFluoro.MaxLineLengthCm = 12000.f;
	Items.Add(MakeDef(
		FName(TEXT("line_fluoro")), TEXT("22 kg Fluoro Braid"),
		TEXT("Heavy fluoro braid for big fish and long casts."),
		EEquipmentCategory::Line, 600, 8, LineFluoro));

	FEquipmentStats LureSpoon;
	LureSpoon.BiteWaitMultiplier = 1.f;
	LureSpoon.SizeBias = 0.f;
	LureSpoon.SpeciesAttraction.Add(FName(TEXT("pike")), 1.0f);
	LureSpoon.SpeciesAttraction.Add(FName(TEXT("perch")), 1.0f);
	LureSpoon.SpeciesAttraction.Add(FName(TEXT("zander")), 0.5f);
	LureSpoon.SpeciesAttraction.Add(FName(TEXT("carp")), 0.1f);
	LureSpoon.SpeciesAttraction.Add(FName(TEXT("catfish")), 0.05f);
	Items.Add(MakeDef(
		FName(TEXT("lure_spoon")), TEXT("Spoon"),
		TEXT("Classic spoon lure with no size bias."),
		EEquipmentCategory::Lure, 0, 1, LureSpoon));

	FEquipmentStats LureJerkbait;
	LureJerkbait.BiteWaitMultiplier = 0.85f;
	LureJerkbait.SizeBias = 0.18f;
	LureJerkbait.SpeciesAttraction.Add(FName(TEXT("pike")), 1.4f);
	LureJerkbait.SpeciesAttraction.Add(FName(TEXT("perch")), 0.6f);
	LureJerkbait.SpeciesAttraction.Add(FName(TEXT("zander")), 1.0f);
	LureJerkbait.SpeciesAttraction.Add(FName(TEXT("carp")), 0.1f);
	LureJerkbait.SpeciesAttraction.Add(FName(TEXT("catfish")), 0.1f);
	Items.Add(MakeDef(
		FName(TEXT("lure_jerkbait")), TEXT("Jerkbait"),
		TEXT("Attracts bites sooner and slightly larger fish."),
		EEquipmentCategory::Lure, 120, 2, LureJerkbait));

	FEquipmentStats LureSwimbait;
	LureSwimbait.BiteWaitMultiplier = 1.2f;
	LureSwimbait.SizeBias = 0.55f;
	LureSwimbait.SpeciesAttraction.Add(FName(TEXT("pike")), 1.2f);
	LureSwimbait.SpeciesAttraction.Add(FName(TEXT("perch")), 0.2f);
	LureSwimbait.SpeciesAttraction.Add(FName(TEXT("zander")), 2.0f);
	LureSwimbait.SpeciesAttraction.Add(FName(TEXT("carp")), 0.1f);
	LureSwimbait.SpeciesAttraction.Add(FName(TEXT("catfish")), 0.4f);
	Items.Add(MakeDef(
		FName(TEXT("lure_swimbait")), TEXT("Big Swimbait"),
		TEXT("Slower wait but a strong bias toward bigger fish."),
		EEquipmentCategory::Lure, 350, 5, LureSwimbait));

	FEquipmentStats BaitWorm;
	BaitWorm.BiteWaitMultiplier = 0.9f;
	BaitWorm.SizeBias = 0.f;
	BaitWorm.SpeciesAttraction.Add(FName(TEXT("perch")), 1.8f);
	BaitWorm.SpeciesAttraction.Add(FName(TEXT("carp")), 1.3f);
	BaitWorm.SpeciesAttraction.Add(FName(TEXT("zander")), 0.7f);
	BaitWorm.SpeciesAttraction.Add(FName(TEXT("pike")), 0.15f);
	BaitWorm.SpeciesAttraction.Add(FName(TEXT("catfish")), 0.4f);
	{
		FEquipmentDef Def = MakeDef(
			FName(TEXT("bait_worm")), TEXT("Worm Rig"),
			TEXT("Natural worm bait favored by perch and carp."),
			EEquipmentCategory::Lure, 80, 2, BaitWorm);
		Def.DisplayName = NSLOCTEXT("Equipment", "BaitWormName", "Worm Rig");
		Def.Description = NSLOCTEXT("Equipment", "BaitWormDesc",
			"Natural worm bait favored by perch and carp.");
		Items.Add(Def);
	}

	FEquipmentStats BaitBoilie;
	BaitBoilie.BiteWaitMultiplier = 1.25f;
	BaitBoilie.SizeBias = 0.1f;
	BaitBoilie.SpeciesAttraction.Add(FName(TEXT("carp")), 3.0f);
	BaitBoilie.SpeciesAttraction.Add(FName(TEXT("perch")), 0.1f);
	BaitBoilie.SpeciesAttraction.Add(FName(TEXT("pike")), 0.03f);
	BaitBoilie.SpeciesAttraction.Add(FName(TEXT("zander")), 0.05f);
	BaitBoilie.SpeciesAttraction.Add(FName(TEXT("catfish")), 0.4f);
	{
		FEquipmentDef Def = MakeDef(
			FName(TEXT("bait_boilie")), TEXT("Carp Boilie"),
			TEXT("Sweet boilie that carp love; bites come later."),
			EEquipmentCategory::Lure, 140, 4, BaitBoilie);
		Def.DisplayName = NSLOCTEXT("Equipment", "BaitBoilieName", "Carp Boilie");
		Def.Description = NSLOCTEXT("Equipment", "BaitBoilieDesc",
			"Sweet boilie that carp love; bites come later.");
		Items.Add(Def);
	}

	FEquipmentStats BaitDeadfish;
	BaitDeadfish.BiteWaitMultiplier = 1.1f;
	BaitDeadfish.SizeBias = 0.15f;
	BaitDeadfish.SpeciesAttraction.Add(FName(TEXT("catfish")), 3.0f);
	BaitDeadfish.SpeciesAttraction.Add(FName(TEXT("pike")), 1.2f);
	BaitDeadfish.SpeciesAttraction.Add(FName(TEXT("zander")), 1.4f);
	BaitDeadfish.SpeciesAttraction.Add(FName(TEXT("carp")), 0.05f);
	BaitDeadfish.SpeciesAttraction.Add(FName(TEXT("perch")), 0.1f);
	{
		FEquipmentDef Def = MakeDef(
			FName(TEXT("bait_deadfish")), TEXT("Dead Bait"),
			TEXT("Dead bait for big catfish and predators."),
			EEquipmentCategory::Lure, 260, 6, BaitDeadfish);
		Def.DisplayName = NSLOCTEXT("Equipment", "BaitDeadfishName", "Dead Bait");
		Def.Description = NSLOCTEXT("Equipment", "BaitDeadfishDesc",
			"Dead bait for big catfish and predators.");
		Items.Add(Def);
	}

	FEquipmentStats LeaderMono;
	LeaderMono.ToothProof = 0.f;
	{
		FEquipmentDef Def = MakeDef(
			FName(TEXT("leader_mono")), TEXT("Mono Leader"),
			TEXT("Basic mono leader. Pike teeth can cut it."),
			EEquipmentCategory::Leader, 0, 1, LeaderMono);
		Def.DisplayName = NSLOCTEXT("Equipment", "LeaderMonoName", "Mono Leader");
		Def.Description = NSLOCTEXT("Equipment", "LeaderMonoDesc",
			"Basic mono leader. Pike teeth can cut it.");
		Items.Add(Def);
	}

	FEquipmentStats LeaderFluoro;
	LeaderFluoro.ToothProof = 0.45f;
	LeaderFluoro.BiteWaitMultiplier = 0.95f;
	{
		FEquipmentDef Def = MakeDef(
			FName(TEXT("leader_fluoro")), TEXT("Fluorocarbon Leader"),
			TEXT("Nearly invisible; some tooth resistance."),
			EEquipmentCategory::Leader, 90, 3, LeaderFluoro);
		Def.DisplayName = NSLOCTEXT("Equipment", "LeaderFluoroName", "Fluorocarbon Leader");
		Def.Description = NSLOCTEXT("Equipment", "LeaderFluoroDesc",
			"Nearly invisible; some tooth resistance.");
		Items.Add(Def);
	}

	FEquipmentStats LeaderSteel;
	LeaderSteel.ToothProof = 1.f;
	LeaderSteel.BiteWaitMultiplier = 1.15f;
	{
		FEquipmentDef Def = MakeDef(
			FName(TEXT("leader_steel")), TEXT("Steel Leader"),
			TEXT("Wire leader stops bite-offs but spooks fish."),
			EEquipmentCategory::Leader, 160, 5, LeaderSteel);
		Def.DisplayName = NSLOCTEXT("Equipment", "LeaderSteelName", "Steel Leader");
		Def.Description = NSLOCTEXT("Equipment", "LeaderSteelDesc",
			"Wire leader stops bite-offs but spooks fish.");
		Items.Add(Def);
	}

	// Boats: Stats stay neutral; movement lives in UBoatCatalog.
	{
		FEquipmentDef Def = MakeDef(
			FName(TEXT("boat_none")), TEXT("On Foot"),
			TEXT("No boat. Fish from the shore."),
			EEquipmentCategory::Boat, 0, 1, FEquipmentStats());
		Def.DisplayName = NSLOCTEXT("Equipment", "BoatNoneName", "On Foot");
		Def.Description = NSLOCTEXT("Equipment", "BoatNoneDesc",
			"No boat. Fish from the shore.");
		Items.Add(Def);
	}
	{
		FEquipmentDef Def = MakeDef(
			FName(TEXT("boat_rowboat")), TEXT("Rowboat"),
			TEXT("Slow and quiet. Reaches the middle of small lakes."),
			EEquipmentCategory::Boat, 250, 3, FEquipmentStats());
		Def.DisplayName = NSLOCTEXT("Equipment", "BoatRowboatName", "Rowboat");
		Def.Description = NSLOCTEXT("Equipment", "BoatRowboatDesc",
			"Slow and quiet. Reaches the middle of small lakes.");
		Items.Add(Def);
	}
	{
		FEquipmentDef Def = MakeDef(
			FName(TEXT("boat_motor")), TEXT("Motor Boat"),
			TEXT("Fast. Opens the deeper parts of every lake."),
			EEquipmentCategory::Boat, 900, 6, FEquipmentStats());
		Def.DisplayName = NSLOCTEXT("Equipment", "BoatMotorName", "Motor Boat");
		Def.Description = NSLOCTEXT("Equipment", "BoatMotorDesc",
			"Fast. Opens the deeper parts of every lake.");
		Items.Add(Def);
	}
	{
		FEquipmentDef Def = MakeDef(
			FName(TEXT("boat_cruiser")), TEXT("Cruiser"),
			TEXT("Big and stable. The deep lake's best spots."),
			EEquipmentCategory::Boat, 2500, 10, FEquipmentStats());
		Def.DisplayName = NSLOCTEXT("Equipment", "BoatCruiserName", "Cruiser");
		Def.Description = NSLOCTEXT("Equipment", "BoatCruiserDesc",
			"Big and stable. The deep lake's best spots.");
		Items.Add(Def);
	}
}

const UEquipmentCatalog* UEquipmentCatalog::Get()
{
	return GetDefault<UEquipmentCatalog>();
}

const FEquipmentDef* UEquipmentCatalog::Find(FName Id) const
{
	if (Id.IsNone())
	{
		return nullptr;
	}

	for (const FEquipmentDef& Item : Items)
	{
		if (Item.Id == Id)
		{
			return &Item;
		}
	}
	return nullptr;
}

TArray<const FEquipmentDef*> UEquipmentCatalog::GetByCategory(EEquipmentCategory Category) const
{
	TArray<const FEquipmentDef*> Result;
	for (const FEquipmentDef& Item : Items)
	{
		if (Item.Category == Category)
		{
			Result.Add(&Item);
		}
	}
	return Result;
}

FName UEquipmentCatalog::GetStarterId(EEquipmentCategory Category) const
{
	for (const FEquipmentDef& Item : Items)
	{
		if (Item.Category == Category && Item.Price == 0)
		{
			return Item.Id;
		}
	}
	return NAME_None;
}
