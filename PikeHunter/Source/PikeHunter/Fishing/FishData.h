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

	/** Stable id used for lure attraction and per-species profile stats (e.g. pike, perch, zander). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch")
	FName SpeciesId = FName(TEXT("pike"));

	/** Relative spawn weight before lure attraction is applied. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch", meta=(ClampMin="0.0"))
	float BaseSpawnWeight = 1.f;

	/** Pull force while resting (kg). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float RestPullKg = 1.5f;

	/** Pull force while running (kg). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float RunPullKg = 9.0f;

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
	float PullStaminaFloor = 0.8f;

	/**
	 * Per-second chance during Running (×2 during HeadShake) to bite through the leader:
	 * chance = BiteOffRiskPerSec * (1 - ToothProof). Pike/zander toothy; others 0.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float BiteOffRiskPerSec = 0.f;

	/**
	 * Modern fight mode only: multiplies phase pull. Legacy sim ignores this.
	 * Tune per species so SmartBot / ReelOnlyBot hit mode-51 bands without changing old numbers.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight|Modern", meta=(ClampMin="0.1"))
	float ModernPullMultiplier = 1.f;

	/** Display name for the catch screen. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch")
	FText SpeciesName = NSLOCTEXT("FishData", "NorthernPike", "Northern Pike");

	/** Minimum fish length (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch", meta=(ClampMin="1.0"))
	float MinLengthCm = 45.f;

	/** Maximum fish length (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch", meta=(ClampMin="1.0"))
	float MaxLengthCm = 120.f;

	/**
	 * Size roll skew: SizeAlpha = pow(Rand, SizeSkew).
	 * Values above 1 make large fish rarer.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch", meta=(ClampMin="0.1"))
	float SizeSkew = 2.2f;

	/** WeightKg = WeightCoefficient * LengthCm^3 (100 cm ≈ 5.8 kg). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch", meta=(ClampMin="0.0"))
	float WeightCoefficient = 0.0000058f;

	/** SizeAlpha at or above this is at least Uncommon. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch", meta=(ClampMin="0.0", ClampMax="1.0"))
	float UncommonFromAlpha = 0.45f;

	/** SizeAlpha at or above this is at least Rare. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch", meta=(ClampMin="0.0", ClampMax="1.0"))
	float RareFromAlpha = 0.75f;

	/** SizeAlpha at or above this is Legendary. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch", meta=(ClampMin="0.0", ClampMax="1.0"))
	float LegendaryFromAlpha = 0.92f;

	/** Fight pull scale at SizeAlpha 0. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch", meta=(ClampMin="0.0"))
	float PullScaleAtMinSize = 0.8f;

	/** Fight pull scale at SizeAlpha 1. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Catch", meta=(ClampMin="0.0"))
	float PullScaleAtMaxSize = 1.3f;

	/** Coin price per kilogram before rarity multiplier. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Economy", meta=(ClampMin="0.0"))
	float PricePerKg = 10.f;

	/**
	 * Sale price multiplier by EFishRarity order:
	 * Common, Uncommon, Rare, Legendary.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Economy")
	TArray<float> RarityPriceMultiplier = {1.0f, 1.6f, 2.8f, 6.0f};

	/** Base XP awarded for landing this species. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Economy", meta=(ClampMin="0.0"))
	float BaseXp = 25.f;

	/** Extra XP per centimeter of length. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Economy", meta=(ClampMin="0.0"))
	float XpPerCm = 0.6f;

	/**
	 * XP multiplier by EFishRarity order:
	 * Common, Uncommon, Rare, Legendary.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Economy")
	TArray<float> RarityXpMultiplier = {1.0f, 1.3f, 1.8f, 3.0f};

	/** Activity multiplier during daytime (see FFishActivity). Defaults = pike. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Activity", meta=(ClampMin="0.0", ClampMax="3.0"))
	float ActivityDay = 1.f;

	/** Activity multiplier around dawn/dusk. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Activity", meta=(ClampMin="0.0", ClampMax="3.0"))
	float ActivityTwilight = 1.7f;

	/** Activity multiplier at night. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Activity", meta=(ClampMin="0.0", ClampMax="3.0"))
	float ActivityNight = 0.6f;

	/**
	 * Per-weather activity multipliers (keys: clear / cloudy / rain / fog).
	 * Missing weather id → 1.0. Populated in UFishData constructor (pike defaults).
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Activity")
	TMap<FName, float> ActivityByWeather;

	UFishData();
};
