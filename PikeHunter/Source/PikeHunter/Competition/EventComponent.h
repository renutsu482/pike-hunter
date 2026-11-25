// Pike Hunter - server-authoritative weekly challenges and seasons.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Competition/EventCatalog.h"
#include "EventComponent.generated.h"

class UPlayerProfileComponent;
struct FCatchRecord;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeEvent, Log, All);

/**
 * Tracks weekly challenge progress and season points. Server-authoritative.
 * Disabled during most autotest modes so economy numbers stay stable (on for 49/50).
 */
UCLASS(ClassGroup = (Competition), meta = (BlueprintSpawnableComponent))
class UEventComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UEventComponent();

	/** Optional override; empty uses UEventCatalog CDO. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	TObjectPtr<UEventCatalog> Catalog;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category = "Event")
	int32 SeasonIndex = 0;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category = "Event")
	int32 SeasonPoints = 0;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category = "Event")
	int32 WeekIndex = 0;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category = "Event")
	int32 WeeklyProgress = 0;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category = "Event")
	bool bWeeklyDone = false;

	/** Coins granted at the last season rollover (0 if none / no tier). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category = "Event")
	int32 LastSeasonRewardCoins = 0;

	/** Last season's tier when a reward was paid (for UI). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category = "Event")
	ESeasonTier LastSeasonRewardTier = ESeasonTier::None;

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	const UEventCatalog* ResolveCatalog() const;

	/**
	 * True when weekly/season progress should update.
	 * Off during autotest except modes 49 and 50.
	 */
	bool IsEventSystemEnabled() const;

	/**
	 * True when featured-species sell bonus may apply.
	 * Off during autotest unless mode 49/50 and bFeaturedSellTestEnabled.
	 */
	bool IsFeaturedSellEnabled() const;

	/** Featured species for the current WeekIndex, or NAME_None. */
	FName GetFeaturedSpeciesId() const;

	/** Current week's challenge def, or nullptr. */
	const FWeeklyChallengeDef* GetCurrentChallenge() const;

	/** Server: align week/season to NowUnix; grant season reward once on rollover. */
	void RefreshForNow();

	/**
	 * Server: advance weekly progress from a verified catch (6.1).
	 * Completing the challenge once per week awards SeasonPoints.
	 */
	void OnVerifiedCatch(const FCatchRecord& Rec);

	/** Server: add season points (tournament winner +50 / participant +10). */
	void AddSeasonPoints(int32 Amount);

	/** Server: clear event state (new profile / reset). */
	void ResetEvents();

	/** Server: restore from save (v8+). Then RefreshForNow. */
	void ApplyFromSave(
		int32 InSeasonIndex,
		int32 InSeasonPoints,
		int32 InWeekIndex,
		int32 InWeeklyProgress,
		bool bInWeeklyDone,
		int32 InLastSeasonRewardCoins,
		ESeasonTier InLastSeasonRewardTier = ESeasonTier::None);

	void CopyToSave(
		int32& OutSeasonIndex,
		int32& OutSeasonPoints,
		int32& OutWeekIndex,
		int32& OutWeeklyProgress,
		bool& bOutWeeklyDone,
		int32& OutLastSeasonRewardCoins) const;

	ESeasonTier GetCurrentTier() const;
	int32 GetNextTierThreshold() const;

#if !UE_BUILD_SHIPPING
	/** Mode 49/50: when true, featured sell multiplier applies even under autotest. */
	static bool bFeaturedSellTestEnabled;
#endif

protected:

	UPlayerProfileComponent* ResolveProfile() const;
	int32 ProgressDeltaForCatch(const FWeeklyChallengeDef& Def, const FCatchRecord& Rec) const;
	void CompleteWeeklyChallenge(const FWeeklyChallengeDef& Def);

	float RefreshAccumulator = 0.f;
};
