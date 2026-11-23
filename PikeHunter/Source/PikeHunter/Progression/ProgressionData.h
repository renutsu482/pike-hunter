// Pike Hunter - progression / economy tuning data asset.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ProgressionData.generated.h"

/**
 * Money, XP curve and catch-decision multipliers.
 * Assign to UPlayerProfileComponent::ProgressionData, or leave empty to use CDO defaults.
 */
UCLASS(BlueprintType)
class UProgressionData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	/** Starting coins for a new profile. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Progression", meta=(ClampMin="0"))
	int32 StartingMoney = 50;

	/** Highest reachable level. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Progression", meta=(ClampMin="1"))
	int32 MaxLevel = 50;

	/** XpToNextLevel(L) = Round(XpBase * L^XpExponent). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Progression", meta=(ClampMin="1.0"))
	float XpBase = 100.f;

	/** Exponent for the XP curve (see XpBase). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Progression", meta=(ClampMin="0.1"))
	float XpExponent = 1.4f;

	/** XP factor when selling a fish. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Progression", meta=(ClampMin="0.0"))
	float SellXpFactor = 1.0f;

	/** XP factor when keeping a fish as a trophy. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Progression", meta=(ClampMin="0.0"))
	float TrophyXpFactor = 1.25f;

	/** XP factor when releasing a fish. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Progression", meta=(ClampMin="0.0"))
	float ReleaseXpFactor = 0.6f;

	/** Maximum number of trophies the player can keep. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Progression", meta=(ClampMin="1"))
	int32 TrophyCapacity = 10;

	/** XP required to advance from Level to Level+1. */
	UFUNCTION(BlueprintPure, Category="Progression")
	int32 XpToNextLevel(int32 Level) const;
};
