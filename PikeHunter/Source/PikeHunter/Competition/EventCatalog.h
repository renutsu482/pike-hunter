// Pike Hunter - weekly challenge / featured species / season tier catalog (CDO).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "EventCatalog.generated.h"

UENUM(BlueprintType)
enum class EChallengeKind : uint8
{
	CatchCount UMETA(DisplayName = "Catch Count"),
	CatchCountMinLength UMETA(DisplayName = "Catch Count Min Length"),
	TotalLength UMETA(DisplayName = "Total Length"),
	ZoneCatches UMETA(DisplayName = "Zone Catches")
};

UENUM(BlueprintType)
enum class ESeasonTier : uint8
{
	None UMETA(DisplayName = "None"),
	Bronze UMETA(DisplayName = "Bronze"),
	Silver UMETA(DisplayName = "Silver"),
	Gold UMETA(DisplayName = "Gold"),
	Legend UMETA(DisplayName = "Legend")
};

USTRUCT(BlueprintType)
struct FWeeklyChallengeDef
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	FName Id = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	FText Title;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	EChallengeKind Kind = EChallengeKind::CatchCount;

	/** NAME_None = any species. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	FName SpeciesId = NAME_None;

	/** Required length for CatchCountMinLength. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event", meta = (ClampMin = "0"))
	float MinLengthCm = 0.f;

	/**
	 * Target units: catch count, or total cm for TotalLength.
	 * ZoneCatches: number of verified catches with a non-empty ZoneId.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event", meta = (ClampMin = "1"))
	int32 Target = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event", meta = (ClampMin = "0"))
	int32 SeasonPoints = 0;
};

USTRUCT(BlueprintType)
struct FSeasonTierDef
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	int32 BronzePoints = 100;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	int32 SilverPoints = 300;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	int32 GoldPoints = 600;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	int32 LegendPoints = 1000;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	int32 BronzeRewardCoins = 100;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	int32 SilverRewardCoins = 300;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	int32 GoldRewardCoins = 700;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	int32 LegendRewardCoins = 1500;
};

/**
 * Built-in weekly challenges, featured species rotation, season tiers.
 * Leave empty references to use GetDefault / Get().
 */
UCLASS(BlueprintType)
class UEventCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UEventCatalog();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	TArray<FWeeklyChallengeDef> WeeklyChallenges;

	/** Featured sell rotation order (WeekIndex % Num). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	TArray<FName> FeaturedSpeciesOrder;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event")
	FSeasonTierDef SeasonTiers;

	/** Sell price multiplier for the featured species (1.25 = +25%). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Event", meta = (ClampMin = "1.0"))
	float FeaturedSellMultiplier = 1.25f;

	static const UEventCatalog* Get();

	const FWeeklyChallengeDef* FindChallenge(FName Id) const;

	/** WeekIndex % WeeklyChallenges.Num(); nullptr if empty. */
	const FWeeklyChallengeDef* ChallengeForWeek(int32 WeekIndex) const;

	/** WeekIndex % FeaturedSpeciesOrder.Num(); NAME_None if empty. */
	FName FeaturedSpeciesForWeek(int32 WeekIndex) const;

	static ESeasonTier TierForPoints(const FSeasonTierDef& Tiers, int32 SeasonPoints);
	static int32 RewardCoinsForTier(const FSeasonTierDef& Tiers, ESeasonTier Tier);
	static FText TierDisplayName(ESeasonTier Tier);
};
