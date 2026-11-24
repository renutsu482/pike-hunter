// Pike Hunter - built-in weather catalog (CDO defaults; no asset required).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WeatherCatalog.generated.h"

struct FLakeDef;

USTRUCT(BlueprintType)
struct FWeatherDef
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather")
	FName WeatherId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather")
	FText DisplayName;

	/** Multiplier on sun intensity (0..1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather", meta=(ClampMin="0", ClampMax="1"))
	float SunIntensityScale = 1.f;

	/** Multiplier on sky light intensity (0..1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather", meta=(ClampMin="0", ClampMax="1"))
	float SkyLightScale = 1.f;

	/** Multiplier on fog density (>= 0). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather", meta=(ClampMin="0"))
	float FogDensityScale = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather")
	FLinearColor FogColorTint = FLinearColor::White;

	/** Rain amount 0..1 (data + HUD for now; visuals later). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather", meta=(ClampMin="0", ClampMax="1"))
	float RainIntensity = 0.f;

	/** Weighted random pick weight. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather", meta=(ClampMin="0"))
	float Weight = 1.f;

	/** Real-world minutes this weather lasts (min). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather", meta=(ClampMin="0"))
	float MinDurationMinutes = 5.f;

	/** Real-world minutes this weather lasts (max). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather", meta=(ClampMin="0"))
	float MaxDurationMinutes = 10.f;
};

/**
 * Built-in list of weather presets.
 * Leave references empty to use GetDefault<UWeatherCatalog>().
 */
UCLASS(BlueprintType)
class UWeatherCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UWeatherCatalog();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weather")
	TArray<FWeatherDef> Weathers;

	/** CDO catalog used when no asset is assigned. */
	static const UWeatherCatalog* Get();

	const FWeatherDef* Find(FName Id) const;

	/**
	 * Weighted pick that avoids Previous when possible.
	 * If all weights are 0 (or only Previous remains), returns the first entry's id.
	 */
	static FName PickNext(const UWeatherCatalog* Catalog, FName Previous, FRandomStream& Rng);

	/**
	 * Same as PickNext, but scales each weather weight by Lake->WeatherWeightMultipliers
	 * (missing key = 1.0). Lake == nullptr behaves identically to the 3-arg overload.
	 */
	static FName PickNext(const UWeatherCatalog* Catalog, FName Previous, const FLakeDef* Lake, FRandomStream& Rng);
};
