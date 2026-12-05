// Pike Hunter - placeable boat dock.

#include "Boats/BoatDock.h"
#include "Components/SceneComponent.h"
#include "EngineUtils.h"

ABoatDock::ABoatDock()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	BoatSpawn = CreateDefaultSubobject<USceneComponent>(TEXT("BoatSpawn"));
	BoatSpawn->SetupAttachment(Root);
	BoatSpawn->SetRelativeLocation(FVector(400.f, 0.f, 0.f));

	DisembarkPoint = CreateDefaultSubobject<USceneComponent>(TEXT("DisembarkPoint"));
	DisembarkPoint->SetupAttachment(Root);
	DisembarkPoint->SetRelativeLocation(FVector(-150.f, 0.f, 0.f));
}

FBox ABoatDock::GetDockBounds() const
{
	FBox Box = GetComponentsBoundingBox(true);
	if (!Box.IsValid)
	{
		const FVector Loc = GetActorLocation();
		Box = FBox(Loc - FVector(50.f), Loc + FVector(50.f));
	}
	return Box;
}

float ABoatDock::DistanceToClosestPoint(const FVector& WorldLocation) const
{
	const FBox Box = GetDockBounds();
	const FVector Closest = Box.GetClosestPointTo(WorldLocation);
	return FVector::Dist(WorldLocation, Closest);
}

bool ABoatDock::IsLocationInZone(const FVector& WorldLocation) const
{
	return DistanceToClosestPoint(WorldLocation) <= DockZoneRadiusCm;
}

ABoatDock* ABoatDock::FindNearest(const UWorld* World, const FVector& Origin, float MaxDistance)
{
	if (!World || MaxDistance < 0.f)
	{
		return nullptr;
	}

	ABoatDock* Best = nullptr;
	float BestDist = MaxDistance;

	for (TActorIterator<ABoatDock> It(World); It; ++It)
	{
		ABoatDock* Dock = *It;
		if (!IsValid(Dock))
		{
			continue;
		}

		const float Dist = Dock->DistanceToClosestPoint(Origin);
		if (Dist <= BestDist)
		{
			BestDist = Dist;
			Best = Dock;
		}
	}

	return Best;
}
