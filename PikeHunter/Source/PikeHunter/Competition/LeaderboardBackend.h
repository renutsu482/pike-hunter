// Pike Hunter - leaderboard persistence backends (local file + Steam skeleton).

#pragma once

#include "CoreMinimal.h"
#include "Competition/LeaderboardTypes.h"

/**
 * Pure C++ storage interface. Subsystem owns the in-memory table;
 * backends only load/save arrays for one board id.
 */
class ILeaderboardBackend
{
public:
	virtual ~ILeaderboardBackend() = default;

	virtual TArray<FLeaderboardEntry> Load(FName BoardId) = 0;
	virtual void Save(FName BoardId, const TArray<FLeaderboardEntry>& Entries) = 0;
};

/** JSON files under Saved/Leaderboards/ (or Saved/Leaderboards/AutoTest/ during tests). */
class FLocalFileLeaderboardBackend : public ILeaderboardBackend
{
public:
	FLocalFileLeaderboardBackend() = default;

	virtual TArray<FLeaderboardEntry> Load(FName BoardId) override;
	virtual void Save(FName BoardId, const TArray<FLeaderboardEntry>& Entries) override;

	/** Absolute directory (AutoTest subfolder when fishing/net autotest CVar is active). */
	FString GetDirectory() const;

	/** Delete and recreate Saved/Leaderboards/AutoTest/. */
	void ClearAutoTestDirectory() const;

	/** True when pike.fishing.autotest or pike.net.autotest is > 0. */
	static bool IsAutoTestActive();

private:
	FString ResolveFilePath(FName BoardId) const;
};

/**
 * Steam OnlineSubsystem Leaderboards skeleton (Phase 7).
 * Compiles against IOnlineLeaderboards; real Write/Read are logged as untested.
 */
class FSteamLeaderboardBackend : public ILeaderboardBackend
{
public:
	virtual TArray<FLeaderboardEntry> Load(FName BoardId) override;
	virtual void Save(FName BoardId, const TArray<FLeaderboardEntry>& Entries) override;
};
