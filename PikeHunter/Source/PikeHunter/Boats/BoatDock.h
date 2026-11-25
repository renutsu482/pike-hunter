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

	/** Board / leave radius around the dock root (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dock", meta=(ClampMin="1.0"))
	float DockZoneRadiusCm = 900.f;

	/** Nearest dock within MaxDistance, or nullptr. */
	static ABoatDock* FindNearest(const UWorld* World, const FVector& Origin, float MaxDistance);
};
