// Pike Hunter - data asset describing fish fight behavior.
// Later these values come from lake / species tables.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "FishData.generated.h"

/**
 * Fight behavior for a fish species. Defaults are tuned for pike.
 * Assign to UFishingComponent::FishData, or leave empty to use CDO defaults.
 */
UCLASS(BlueprintType)
class UFishData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	/** Pull force while resting (kg). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float RestPullKg = 1.5f;

	/** Pull force while running (kg). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float RunPullKg = 7.0f;

	/** Pull force during a head shake (kg). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float HeadShakePullKg = 11.0f;

	/** Minimum resting phase duration (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.1"))
	float RestDurationMin = 2.f;

	/** Maximum resting phase duration (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.1"))
	float RestDurationMax = 4.f;

	/** Minimum running phase duration (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.1"))
	float RunDurationMin = 3.f;

	/** Maximum running phase duration (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.1"))
	float RunDurationMax = 6.f;

	/** Head shake phase duration (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.05"))
	float HeadShakeDuration = 0.6f;

	/** Chance to head-shake after a run finishes (0..1). Ignored when exhausted. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0", ClampMax="1.0"))
	float HeadShakeChancePerRun = 0.35f;

	/** Stamina drained per second while running. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float StaminaDrainRunPerSec = 0.03f;

	/** Extra stamina drain per second scaled by current tension. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float StaminaDrainPerTensionPerSec = 0.05f;

	/** Stamina recovered per second while line is slack. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float StaminaRecoverPerSecWhenSlack = 0.02f;

	/** Below this stamina, runs weaken and the fish can be landed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0", ClampMax="1.0"))
	float ExhaustedStamina = 0.25f;

	/**
	 * Pull multiplier floor: FishPull = PhasePull * (Floor + (1 - Floor) * Stamina).
	 * Keeps a minimum pull even when stamina is low.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0", ClampMax="1.0"))
	float PullStaminaFloor = 0.4f;
};
