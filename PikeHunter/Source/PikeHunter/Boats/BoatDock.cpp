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

ABoatDock* ABoatDock::FindNearest(const UWorld* World, const FVector& Origin, float MaxDistance)
{
	if (!World || MaxDistance < 0.f)
	{
		return nullptr;
	}

	ABoatDock* Best = nullptr;
	float BestDistSq = MaxDistance * MaxDistance;

	for (TActorIterator<ABoatDock> It(World); It; ++It)
	{
		ABoatDock* Dock = *It;
		if (!IsValid(Dock))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Origin, Dock->GetActorLocation());
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Dock;
		}
	}

	return Best;
}
