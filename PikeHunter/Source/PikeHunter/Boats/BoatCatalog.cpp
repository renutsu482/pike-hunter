// Pike Hunter - default boat movement catalog.

#include "Boats/BoatCatalog.h"

UBoatCatalog::UBoatCatalog()
{
	{
		FBoatDef Boat;
		Boat.BoatId = FName(TEXT("boat_rowboat"));
		Boat.MaxSpeedCmPerSec = 320.f;
		Boat.AccelCmPerSec2 = 120.f;
		Boat.BrakeCmPerSec2 = 250.f;
		Boat.TurnRateDegPerSec = 55.f;
		Boat.LowSpeedTurnScale = 0.6f;
		Boat.WaterDragPerSec = 0.35f;
		Boat.MeshScale = FVector(1.f);
		Boat.bMotorized = false;
		Boat.SeatOffset = FVector::ZeroVector;
		Boats.Add(Boat);
	}

	{
		FBoatDef Boat;
		Boat.BoatId = FName(TEXT("boat_motor"));
		Boat.MaxSpeedCmPerSec = 1100.f;
		Boat.AccelCmPerSec2 = 380.f;
		Boat.BrakeCmPerSec2 = 500.f;
		Boat.TurnRateDegPerSec = 70.f;
		Boat.LowSpeedTurnScale = 0.35f;
		Boat.WaterDragPerSec = 0.25f;
		Boat.MeshScale = FVector(1.25f);
		Boat.bMotorized = true;
		Boat.SeatOffset = FVector::ZeroVector;
		Boats.Add(Boat);
	}

	{
		FBoatDef Boat;
		Boat.BoatId = FName(TEXT("boat_cruiser"));
		Boat.MaxSpeedCmPerSec = 1500.f;
		Boat.AccelCmPerSec2 = 300.f;
		Boat.BrakeCmPerSec2 = 450.f;
		Boat.TurnRateDegPerSec = 45.f;
		Boat.LowSpeedTurnScale = 0.25f;
		Boat.WaterDragPerSec = 0.2f;
		Boat.MeshScale = FVector(1.7f);
		Boat.bMotorized = true;
		Boat.SeatOffset = FVector::ZeroVector;
		Boats.Add(Boat);
	}
}

const UBoatCatalog* UBoatCatalog::Get()
{
	return GetDefault<UBoatCatalog>();
}

const FBoatDef* UBoatCatalog::Find(FName BoatId) const
{
	if (BoatId.IsNone())
	{
		return nullptr;
	}

	for (const FBoatDef& Entry : Boats)
	{
		if (Entry.BoatId == BoatId)
		{
			return &Entry;
		}
	}
	return nullptr;
}

float UBoatCatalog::EffectiveMaxSpeed(const FBoatDef& Def)
{
	return Def.MaxSpeedCmPerSec;
}
