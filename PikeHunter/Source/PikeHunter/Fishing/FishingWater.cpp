// Pike Hunter - simple water body (box volume + visual surface) that the lure floats on.

#include "Fishing/FishingWater.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/Lure.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"

AFishingWater::AFishingWater()
{
	PrimaryActorTick.bCanEverTick = false;

	// Static level actor, every machine has its own copy. Only the server reacts to overlaps.
	bReplicates = false;

	WaterVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("WaterVolume"));
	WaterVolume->InitBoxExtent(FVector(5000.f, 5000.f, 150.f));
	WaterVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	WaterVolume->SetCollisionObjectType(ECC_WorldStatic);
	// Only the lure (WorldDynamic) is detected. Characters can walk through the volume.
	WaterVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	WaterVolume->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	WaterVolume->SetGenerateOverlapEvents(true);
	WaterVolume->SetCanEverAffectNavigation(false);
	SetRootComponent(WaterVolume);

	SurfaceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SurfaceMesh"));
	SurfaceMesh->SetupAttachment(WaterVolume);
	SurfaceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SurfaceMesh->SetGenerateOverlapEvents(false);
	SurfaceMesh->SetCanEverAffectNavigation(false);
}

void AFishingWater::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		WaterVolume->OnComponentBeginOverlap.AddDynamic(this, &AFishingWater::HandleWaterBeginOverlap);
	}
}

float AFishingWater::GetSurfaceWorldZ() const
{
	// Center of the top face of the box, in world space (accounts for scale and rotation).
	const FVector TopCenterLocal(0.f, 0.f, WaterVolume->GetUnscaledBoxExtent().Z);
	return static_cast<float>(WaterVolume->GetComponentTransform().TransformPosition(TopCenterLocal).Z);
}

void AFishingWater::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (!WaterVolume || !SurfaceMesh)
	{
		return;
	}

	// SurfaceMesh is attached to the box, so it already inherits the box scale.
	// Only the box extent (unscaled) and the base mesh size are needed here.
	const FVector Extent = WaterVolume->GetUnscaledBoxExtent();
	const float BaseSize = FMath::Max(SurfaceMeshBaseSize, 1.f);

	SurfaceMesh->SetRelativeLocation(FVector(0.f, 0.f, Extent.Z));
	SurfaceMesh->SetRelativeScale3D(FVector((Extent.X * 2.f) / BaseSize, (Extent.Y * 2.f) / BaseSize, 1.f));
}

void AFishingWater::HandleWaterBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority())
	{
		return;
	}

	if (ALure* Lure = Cast<ALure>(OtherActor))
	{
		// Tall water volumes cover air above the lake; only accept entry near/below the surface.
		const float SurfaceZ = GetSurfaceWorldZ();
		const float LureZ = Lure->GetActorLocation().Z;
		if (LureZ > SurfaceZ + 25.f)
		{
			UE_LOG(LogPikeFishing, Verbose,
				TEXT("Lure '%s' overlapped water '%s' but is still %.0f cm above surface — ignore."),
				*Lure->GetName(), *GetName(), LureZ - SurfaceZ);
			return;
		}
		UE_LOG(LogPikeFishing, Verbose, TEXT("Lure '%s' overlapped water '%s'."), *Lure->GetName(), *GetName());
		Lure->EnterWater(this);
	}
}
