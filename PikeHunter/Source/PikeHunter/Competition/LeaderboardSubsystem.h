// Pike Hunter - per-species best-length leaderboards (local file + Steam-ready).

#pragma once

#include "CoreMinimal.h"
#include "Competition/LeaderboardBackend.h"
#include "Competition/LeaderboardTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LeaderboardSubsystem.generated.h"

class APawn;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeLeaderboard, Log, All);

UCLASS()
class ULeaderboardSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Board id for a species (e.g. pike → best_length_pike). None if unknown. */
	UFUNCTION(BlueprintPure, Category = "Leaderboard")
	static FName BoardIdForSpecies(FName SpeciesId);

	/** Fixed species order for Boards UI tabs. */
	static const TArray<FName>& GetSpeciesOrder();

	/**
	 * Server/host only: record a verified catch. Same PlayerName keeps one row
	 * (updates only when LengthCm is greater). Board capped at 50 rows.
	 */
	UFUNCTION(BlueprintCallable, Category = "Leaderboard")
	void SubmitVerifiedCatch(
		const FString& PlayerName,
		FName SpeciesId,
		float LengthCm,
		FName LakeId);

	/** Top Count entries (descending by length). Marks bIsLocalPlayer vs LocalPlayerName. */
	UFUNCTION(BlueprintCallable, Category = "Leaderboard")
	TArray<FLeaderboardEntry> GetTop(FName BoardId, int32 Count = 10);

	/** 1-based rank for PlayerName, or -1 if missing. */
	UFUNCTION(BlueprintCallable, Category = "Leaderboard")
	int32 GetRank(FName BoardId, const FString& PlayerName);

	/** Reload all known boards from the active backend (clears memory first). */
	UFUNCTION(BlueprintCallable, Category = "Leaderboard")
	void Reload();

	/** Active backend selection (Steam when STEAM + leaderboards exist, else local). */
	ILeaderboardBackend* SelectBackend();

	/** True when the selected backend is the local file store. */
	bool IsUsingLocalBackend() const;

	void SetLocalPlayerName(const FString& Name) { LocalPlayerName = Name; }
	const FString& GetLocalPlayerName() const { return LocalPlayerName; }

	/** Resolve display name for leaderboard rows from a pawn (server or local). */
	static FString ResolvePlayerNameForLeaderboard(const APawn* Pawn);

private:

	void EnsureBoardLoaded(FName BoardId);
	void PersistBoard(FName BoardId);
	void SortAndTrim(TArray<FLeaderboardEntry>& Entries) const;
	void MarkLocalFlags(TArray<FLeaderboardEntry>& Entries) const;
	bool IsServerAuthority() const;
	bool IsAutoTestContext() const;

	TMap<FName, TArray<FLeaderboardEntry>> Boards;

	TUniquePtr<FLocalFileLeaderboardBackend> LocalBackend;
	TUniquePtr<FSteamLeaderboardBackend> SteamBackend;
	ILeaderboardBackend* ActiveBackend = nullptr;

	FString LocalPlayerName;

	static constexpr int32 MaxBoardEntries = 50;
};
