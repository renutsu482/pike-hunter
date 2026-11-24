// Pike Hunter - built-in quest definitions (CDO defaults; no asset required).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "QuestCatalog.generated.h"

UENUM(BlueprintType)
enum class EQuestKind : uint8
{
	CatchAny UMETA(DisplayName = "Catch Any"),
	CatchSpecies UMETA(DisplayName = "Catch Species"),
	CatchMinLength UMETA(DisplayName = "Catch Min Length"),
	Release UMETA(DisplayName = "Release"),
	Trophy UMETA(DisplayName = "Trophy"),
	EarnCoins UMETA(DisplayName = "Earn Coins")
};

/** Sell / Trophy / Release decision from the catch screen. */
UENUM(BlueprintType)
enum class ECatchDecision : uint8
{
	Sell UMETA(DisplayName = "Sell"),
	Trophy UMETA(DisplayName = "Trophy"),
	Release UMETA(DisplayName = "Release")
};

USTRUCT(BlueprintType)
struct FQuestDef
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest")
	FName QuestId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest")
	FText Title;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest")
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest")
	EQuestKind Kind = EQuestKind::CatchAny;

	/** NAME_None = any species (CatchSpecies / CatchMinLength). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest")
	FName SpeciesId = NAME_None;

	/** Required length for CatchMinLength. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest", meta=(ClampMin="0"))
	float MinLengthCm = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest", meta=(ClampMin="1"))
	int32 Target = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest", meta=(ClampMin="1"))
	int32 MinLevel = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest", meta=(ClampMin="0"))
	int32 RewardMoney = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest", meta=(ClampMin="0"))
	int32 RewardXp = 0;

	/** True = daily pool; false = permanent milestone. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest")
	bool bDaily = false;
};

/**
 * Catalog of milestone and daily quests. Leave empty references to use GetDefault.
 */
UCLASS(BlueprintType)
class UQuestCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UQuestCatalog();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest")
	TArray<FQuestDef> Quests;

	/** CDO catalog used when no asset is assigned. */
	static const UQuestCatalog* Get();

	/** Find by QuestId, or nullptr if unknown. */
	const FQuestDef* Find(FName QuestId) const;

	/**
	 * Pick Count unique daily quests eligible for PlayerLevel.
	 * Seeded by DayNumber so the same day+level always yields the same set.
	 */
	static TArray<FName> PickDailyQuests(
		const UQuestCatalog* Catalog,
		int32 DayNumber,
		int32 PlayerLevel,
		int32 Count);

	/**
	 * UTC calendar day number (Julian day). Shipping: always UTC.
	 * Non-shipping: CVar pike.quest.day (>0) overrides for tests.
	 */
	static int32 CurrentDayNumber();
};
