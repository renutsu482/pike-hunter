// Pike Hunter - data asset describing a fishing rod's casting behavior.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "FishingRodData.generated.h"

class ALure;

/**
 * Data-driven fishing rod settings. Create instances in the editor
 * (Miscellaneous > Data Asset > FishingRodData) and assign to UFishingComponent::RodData.
 */
UCLASS(BlueprintType)
class UFishingRodData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	/** Seconds of holding the cast input needed to reach full power. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting", meta=(ClampMin="0.01"))
	float ChargeTimeSeconds = 1.5f;

	/** Lure launch speed at zero power (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting", meta=(ClampMin="0.0"))
	float MinCastSpeed = 600.f;

	/** Lure launch speed at full power (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting", meta=(ClampMin="0.0"))
	float MaxCastSpeed = 2200.f;

	/** Extra upward angle (degrees) added on top of the aim direction. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting")
	float CastPitchOffsetDegrees = 12.f;

	/** Gravity scale applied to the lure while flying. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting")
	float LureGravityScale = 1.f;

	/** If the lure does not land on the ground or reach water within this time, it is reeled in automatically (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting", meta=(ClampMin="0.5"))
	float MaxLureFlightTimeSeconds = 6.f;

	/** Distance in front of the view location where the lure spawns (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting")
	float LureSpawnForwardOffset = 80.f;

	/** Lure actor class to spawn on cast. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting")
	TSubclassOf<ALure> LureClass;

	// Bite timing. Later these move to fish-species / lake DataAssets.
	/** Minimum seconds to wait after the lure enters water before a bite. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite", meta=(ClampMin="0.5"))
	float MinBiteWaitSeconds = 4.f;

	/** Maximum seconds to wait after the lure enters water before a bite. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite", meta=(ClampMin="0.5"))
	float MaxBiteWaitSeconds = 12.f;

	/** How long the player has to reel and set the hook after a bite starts (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite", meta=(ClampMin="0.2"))
	float BiteWindowSeconds = 1.5f;
};
