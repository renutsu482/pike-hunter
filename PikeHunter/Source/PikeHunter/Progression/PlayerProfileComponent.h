// Pike Hunter - server-authoritative player money, XP, level and trophies.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Fishing/FishingTypes.h"
#include "PlayerProfileComponent.generated.h"

class UFishData;
class UProfileHUDWidget;
class UProgressionData;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeProfile, Log, All);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLevelUp, int32, NewLevel);

/**
 * Replicated player profile. Decisions (sell / trophy / release) are applied on the server only.
 * ProgressionData may be left empty to use UProgressionData CDO defaults.
 */
UCLASS(ClassGroup=(Progression), meta=(BlueprintSpawnableComponent))
class UPlayerProfileComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UPlayerProfileComponent();

	/** Optional override; empty uses GetDefault<UProgressionData>(). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Progression")
	TObjectPtr<UProgressionData> ProgressionData;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	int32 Money = 0;

	/** Lifetime total XP (not XP within the current level). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	int32 Xp = 0;

	UPROPERTY(ReplicatedUsing=OnRep_Level, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	int32 Level = 1;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	int32 TotalCatches = 0;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	float BestLengthCm = 0.f;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	TArray<FCaughtFish> Trophies;

	/** Fired locally when Level increases (server Apply* and client OnRep_Level). */
	UPROPERTY(BlueprintAssignable, Category="Progression")
	FOnLevelUp OnLevelUp;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: sell fish for coins + XP. */
	void ApplySale(const FCaughtFish& Fish, const UFishData& FishData);

	/**
	 * Server: add fish to the trophy room + XP.
	 * Returns false if the room is full and the new fish is not larger than the smallest trophy.
	 */
	bool ApplyTrophy(const FCaughtFish& Fish, const UFishData& FishData);

	/** Server: release fish for reduced XP. */
	void ApplyRelease(const FCaughtFish& Fish, const UFishData& FishData);

	/** Sale price in coins (C++ helper; not exposed to Blueprints — UHT disallows USTRUCT refs). */
	static int32 ComputeSalePrice(const FCaughtFish& Fish, const UFishData& FishData);

	/** Base XP before sell/trophy/release factors. */
	static int32 ComputeXp(const FCaughtFish& Fish, const UFishData& FishData);

	/** Level derived from total XP using the progression curve (capped at MaxLevel). */
	UFUNCTION(BlueprintPure, Category="Progression")
	int32 ComputeLevelFromXp(int32 TotalXp) const;

	/** XP needed to go from Level to Level+1 (0 at MaxLevel). */
	UFUNCTION(BlueprintPure, Category="Progression")
	int32 GetXpToNextLevel() const;

	/** XP earned within the current level (for the HUD bar). */
	UFUNCTION(BlueprintPure, Category="Progression")
	int32 GetXpIntoCurrentLevel() const;

	UFUNCTION(BlueprintPure, Category="Progression")
	const UProgressionData* ResolveProgressionData() const;

protected:

	UFUNCTION()
	void OnRep_Level();

	/** Adds XP, updates Level, broadcasts OnLevelUp when it rises. */
	void GrantXp(int32 Amount);

	void RecordCatch(const FCaughtFish& Fish);

	UPROPERTY()
	TObjectPtr<UProfileHUDWidget> ProfileHUD;

	/** Previous level used to detect increases on OnRep_Level. */
	int32 PreviousReplicatedLevel = 1;
};
