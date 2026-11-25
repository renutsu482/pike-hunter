// Pike Hunter - boat movement definitions (CDO defaults; no asset required).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "BoatCatalog.generated.h"

/** Movement / seating data for one boat. BoatId matches EquipmentCatalog item id. */
USTRUCT(BlueprintType)
struct FBoatDef
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat")
	FName BoatId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat", meta=(ClampMin="0"))
	float MaxSpeedCmPerSec = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat", meta=(ClampMin="0"))
	float AccelCmPerSec2 = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat", meta=(ClampMin="0"))
	float BrakeCmPerSec2 = 0.f;

	/** Yaw turn rate at full speed (degrees per second). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat", meta=(ClampMin="0"))
	float TurnRateDegPerSec = 0.f;

	/** Turn scale when nearly stopped (0..1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat", meta=(ClampMin="0.0", ClampMax="1.0"))
	float LowSpeedTurnScale = 1.f;

	/** Speed fraction lost per second when throttle is released. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat", meta=(ClampMin="0"))
	float WaterDragPerSec = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat")
	FVector MeshScale = FVector::OneVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat")
	bool bMotorized = false;

	/** Player seat offset relative to the boat root. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat")
	FVector SeatOffset = FVector::ZeroVector;
};

/**
 * Built-in boat movement catalog (rowboat / motor / cruiser).
 * boat_none is equipment-only and is not listed here (Find returns null).
 */
UCLASS(BlueprintType)
class UBoatCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UBoatCatalog();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boat")
	TArray<FBoatDef> Boats;

	/** CDO catalog used when no asset is assigned. */
	static const UBoatCatalog* Get();

	/** Find by BoatId, or nullptr if unknown / boat_none. */
	const FBoatDef* Find(FName BoatId) const;

	/** Effective top speed (cm/s). Step 4.2 may extend this; for now returns MaxSpeedCmPerSec. */
	static float EffectiveMaxSpeed(const FBoatDef& Def);
};
