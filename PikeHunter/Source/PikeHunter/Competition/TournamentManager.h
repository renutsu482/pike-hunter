// Pike Hunter - server-authoritative live tournament (replicated scores).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "Competition/TournamentScoring.h"
#include "TournamentManager.generated.h"

class APlayerController;
class APlayerState;
class UPlayerProfileComponent;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeTournament, Log, All);

UENUM(BlueprintType)
enum class ETournamentState : uint8
{
	Idle,
	Countdown,
	Running,
	Finished
};

/** Compact replicated scoreboard row. */
USTRUCT(BlueprintType)
struct FTournamentScoreRow
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tournament")
	FString PlayerKey;

	UPROPERTY(BlueprintReadOnly, Category = "Tournament")
	FString PlayerName;

	UPROPERTY(BlueprintReadOnly, Category = "Tournament")
	float Score = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Tournament")
	int32 Catches = 0;

	/** Filled on clients in OnRep / HUD (not authoritative). */
	UPROPERTY(BlueprintReadOnly, Category = "Tournament")
	bool bIsLocal = false;
};

UENUM(BlueprintType)
enum class ETournamentRewardKind : uint8
{
	None,
	Winner,
	Participant
};

/**
 * Always-relevant replicated tournament. Spawned once by the host at runtime.
 * Solo works (host = local player). SaveVersion unchanged.
 */
UCLASS()
class ATournamentManager : public AInfo
{
	GENERATED_BODY()

public:

	ATournamentManager();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(ReplicatedUsing = OnRep_State, BlueprintReadOnly, Category = "Tournament")
	ETournamentState State = ETournamentState::Idle;

	/** World server time when the current state ends (countdown / running / finished). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tournament")
	double StateEndServerTime = 0.0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tournament")
	int32 DurationSeconds = 600;

	UPROPERTY(ReplicatedUsing = OnRep_Scores, BlueprintReadOnly, Category = "Tournament")
	TArray<FTournamentScoreRow> Scores;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tournament")
	FString WinnerName;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tournament")
	float WinnerScore = 0.f;

	/** Default countdown before Running (overridden for autotest). */
	static int32 CountdownSeconds;
	/** Default Finished → Idle display (overridden for autotest). */
	static int32 FinishedDisplaySeconds;
	/** Allowed menu durations (minutes). */
	static const int32 DurationChoicesMinutes[3];

	/** Short timers for net/autotest (countdown 3 s, finished 10 s, allow Duration < 60). */
	static void ApplyAutotestShortTimers();
	static void ResetDefaultTimers();
	static bool bAllowShortDurationForTest;

	/** Find existing manager, or spawn on authority. */
	static ATournamentManager* Get(const UWorld* World);
	static ATournamentManager* GetOrSpawn(UWorld* World);

	/** PlayerKey helper: "local" solo; UniqueId or Name#Id online. */
	static FString MakePlayerKey(const APlayerState* PS, bool bStandalone);
	static FString MakePlayerKeyForPawn(const APawn* Pawn);

	/** True when this controller may start a tournament (listen host / standalone). */
	static bool IsCallerHost(const UWorld* World, const APlayerController* Caller);

	/**
	 * Server RPC: start tournament. Rejects non-host callers and non-Idle state.
	 * Duration clamped to 60..1800. Ownership: manager is owned by host PC so
	 * only the host connection can invoke; clients use Inventory Server proxy
	 * which still ends here via TryStartTournament (reject log).
	 */
	UFUNCTION(Server, Reliable)
	void Server_StartTournament(int32 InDurationSeconds);

	/** Authority entry used by host menu and by Inventory Server proxy. */
	bool TryStartTournament(APlayerController* Caller, int32 InDurationSeconds);

	/** Server-only: record a verified catch while Running. */
	void RecordVerifiedCatch(const FString& PlayerKey, const FString& PlayerName, float LengthCm);

	/** Seconds remaining in the current state (client uses GetServerWorldTimeSeconds). */
	float GetRemainingSeconds() const;

	/** Local client's reward kind after Finished (set by Character Client RPC). */
	ETournamentRewardKind GetLocalRewardKind() const { return LocalRewardKind; }
	void SetLocalRewardKind(ETournamentRewardKind Kind) { LocalRewardKind = Kind; }

	/** Menu duration choice index 0/1/2 → 5/10/15 min. */
	static int32 ClampDurationChoiceIndex(int32 Index);
	static int32 MinutesForChoiceIndex(int32 Index);
	static int32 SecondsForChoiceIndex(int32 Index);

protected:

	UFUNCTION()
	void OnRep_State();

	UFUNCTION()
	void OnRep_Scores();

	void AdvanceStateMachine();
	void EnterCountdown(int32 InDurationSeconds);
	void EnterRunning();
	void EnterFinished();
	void EnterIdle();
	void RebuildScoreRows();
	void GrantRewardsOnce();
	void MarkScoresLocalFlags();
	UPlayerProfileComponent* FindProfileForKey(const FString& PlayerKey) const;
	APlayerController* FindControllerForKey(const FString& PlayerKey) const;

	TArray<FTournamentEntry> Entries;
	bool bRewardsGranted = false;
	ETournamentRewardKind LocalRewardKind = ETournamentRewardKind::None;
	double FinishedHudStartServerTime = 0.0;
};
