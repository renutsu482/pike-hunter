// Pike Hunter - server-authoritative milestone and daily quests.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Fishing/FishingTypes.h"
#include "Quests/QuestCatalog.h"
#include "QuestComponent.generated.h"

class UPlayerProfileComponent;
class UQuestCatalog;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeQuest, Log, All);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnQuestCompletedToast, FText, Title, int32, Coins, int32, Xp);

/** Compact replicated row for the Quests menu (visible quests only). */
USTRUCT(BlueprintType)
struct FQuestProgressEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Quest")
	FName QuestId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category="Quest")
	int32 Progress = 0;

	UPROPERTY(BlueprintReadOnly, Category="Quest")
	int32 Target = 1;

	UPROPERTY(BlueprintReadOnly, Category="Quest")
	bool bCompleted = false;

	UPROPERTY(BlueprintReadOnly, Category="Quest")
	bool bDaily = false;
};

/**
 * Tracks milestone and daily quest progress. Server-authoritative.
 * Disabled during most autotest modes so economy numbers stay stable.
 */
UCLASS(ClassGroup=(Quests), meta=(BlueprintSpawnableComponent))
class UQuestComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UQuestComponent();

	/** Optional override; empty uses UQuestCatalog CDO. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Quest")
	TObjectPtr<UQuestCatalog> Catalog;

	/** Per-quest progress counters (server). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Quest")
	TMap<FName, int32> Progress;

	/** Permanently completed milestone quest ids. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Quest")
	TArray<FName> CompletedQuests;

	/** Day number the current DailyIds were picked for. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Quest")
	int32 DailyDay = 0;

	/** Today's three daily quest ids. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Quest")
	TArray<FName> DailyIds;

	/** Daily quests completed today. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Quest")
	TArray<FName> DailyCompleted;

	/** Replicated compact list for the menu (open milestones + today's dailies). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Quest")
	TArray<FQuestProgressEntry> ReplicatedProgress;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	const UQuestCatalog* ResolveCatalog() const;

	/**
	 * True when catch decisions should update quests.
	 * Off during autotest except modes 34 and 35.
	 */
	bool IsQuestSystemEnabled() const;

	/** Server: refresh daily set if the calendar day changed. */
	void EnsureDaily();

	/**
	 * Server: apply a catch decision to active quests.
	 * CoinsEarned counts only for EarnCoins (sale coins, never quest rewards).
	 */
	void OnCatchDecided(const FCaughtFish& Fish, ECatchDecision Decision, int32 CoinsEarned);

	/** Server: clear all quest state (new profile / reset). */
	void ResetQuests();

	/** Server: restore from save (empty arrays → fresh EnsureDaily). */
	void ApplyFromSave(
		const TMap<FName, int32>& InProgress,
		const TArray<FName>& InCompleted,
		int32 InDailyDay,
		const TArray<FName>& InDailyIds,
		const TArray<FName>& InDailyCompleted);

	/** Copy current state for SaveProfile. */
	void CopyToSave(
		TMap<FName, int32>& OutProgress,
		TArray<FName>& OutCompleted,
		int32& OutDailyDay,
		TArray<FName>& OutDailyIds,
		TArray<FName>& OutDailyCompleted) const;

	/** Menu helpers: daily entries in DailyIds order (completed included). */
	TArray<FQuestProgressEntry> GetDailyMenuEntries() const;

	/**
	 * Menu helpers: unlocked incomplete milestones, nearest-to-done first,
	 * then completed milestones still listed as Done (capped for display).
	 */
	TArray<FQuestProgressEntry> GetMilestoneMenuEntries(int32 MaxCount = 10) const;

	/** Flat selectable list: dailies then milestones (for Up/Down). */
	TArray<FQuestProgressEntry> GetSelectableMenuEntries() const;

	int32 GetProgress(FName QuestId) const;
	bool IsCompleted(FName QuestId) const;

	/** Fired when a quest completes (HUD toast). */
	UPROPERTY(BlueprintAssignable, Category="Quest")
	FOnQuestCompletedToast OnQuestCompletedToast;

protected:

	UPlayerProfileComponent* ResolveProfile() const;

	void RebuildReplicatedProgress();
	void TryAdvanceQuest(const FQuestDef& Def, int32 Amount);
	void CompleteQuest(const FQuestDef& Def);
	bool IsQuestActive(const FQuestDef& Def) const;
	bool MatchesCatch(const FQuestDef& Def, const FCaughtFish& Fish, ECatchDecision Decision, int32 CoinsEarned, int32& OutAmount) const;

	float DailyCheckAccumulator = 0.f;
};
