// Pike Hunter - placeable boat dock (board / disembark zone).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BoatDock.generated.h"

class USceneComponent;

/**
 * Dock marker for boarding and leaving boats. Visual planks are level static meshes (not this actor).
 * BoatSpawn sits on the water; DisembarkPoint sits on the shore/pier.
 */
UCLASS()
class ABoatDock : public AActor
{
	GENERATED_BODY()

public:

	ABoatDock();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dock")
	TObjectPtr<USceneComponent> Root;

	/** Where the boat sits while docked (over water). Default ~400 cm along +X from root. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dock")
	TObjectPtr<USceneComponent> BoatSpawn;

	/** Where the player stands after getting off. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dock")
	TObjectPtr<USceneComponent> DisembarkPoint;

	/** Board / leave radius from the nearest dock surface point (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dock", meta=(ClampMin="1.0"))
	float DockZoneRadiusCm = 1200.f;

	/** Distance from WorldLocation to the closest point on this dock's component bounds (cm). */
	float DistanceToClosestPoint(const FVector& WorldLocation) const;

	/** True when DistanceToClosestPoint <= DockZoneRadiusCm. */
	bool IsLocationInZone(const FVector& WorldLocation) const;

	/** Axis-aligned bounds of dock components (for line-clip / UX tests). */
	FBox GetDockBounds() const;

	/** Nearest dock within MaxDistance (center), or nullptr. */
	static ABoatDock* FindNearest(const UWorld* World, const FVector& Origin, float MaxDistance);
};
