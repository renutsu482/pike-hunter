// Pike Hunter - simple water body (box volume + visual surface) that the lure floats on.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FishingWater.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;

/**
 * Water body. The box volume detects the lure (server only) and the surface mesh is purely visual.
 * Assign a plane mesh and water material to SurfaceMesh in a Blueprint subclass.
 * The top face of the box is the water surface.
 */
UCLASS()
class AFishingWater : public AActor
{
	GENERATED_BODY()

public:

	AFishingWater();

	/** World Z of the top face of the water volume (the water surface). */
	UFUNCTION(BlueprintPure, Category="Water")
	float GetSurfaceWorldZ() const;

	virtual void OnConstruction(const FTransform& Transform) override;

protected:

	virtual void BeginPlay() override;

	/** Server only. Tells a lure that it entered the water. */
	UFUNCTION()
	void HandleWaterBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	/** Size (cm) of the engine Plane mesh on X and Y, used to scale the surface mesh to the volume. */
	UPROPERTY(EditDefaultsOnly, Category="Water", meta=(ClampMin="1.0"))
	float SurfaceMeshBaseSize = 100.f;

	/** Detects the lure. Only overlaps the WorldDynamic channel, everything else ignores it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UBoxComponent> WaterVolume;

	/** Visual water surface. No collision, mesh and material are assigned in a Blueprint. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> SurfaceMesh;
};
