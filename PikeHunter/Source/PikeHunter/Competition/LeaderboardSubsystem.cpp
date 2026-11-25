// Pike Hunter - per-species best-length leaderboards.

#include "Competition/LeaderboardSubsystem.h"
#include "Competition/LeaderboardBackend.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Misc/DateTime.h"
#include "OnlineSubsystem.h"

DEFINE_LOG_CATEGORY(LogPikeLeaderboard);

void ULeaderboardSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	LocalBackend = MakeUnique<FLocalFileLeaderboardBackend>();
	SteamBackend = MakeUnique<FSteamLeaderboardBackend>();
	ActiveBackend = SelectBackend();

	LocalPlayerName = TEXT("You");
	Boards.Reset();

	// Defer disk load until Submit/GetTop/Reload so Autotest CVars (ExecCmds) are visible.
	UE_LOG(LogPikeLeaderboard, Log, TEXT("Initialized backend=%s"),
		IsUsingLocalBackend() ? TEXT("local") : TEXT("steam"));
}

void ULeaderboardSubsystem::Deinitialize()
{
	Boards.Reset();
	ActiveBackend = nullptr;
	LocalBackend.Reset();
	SteamBackend.Reset();
	Super::Deinitialize();
}

const TArray<FName>& ULeaderboardSubsystem::GetSpeciesOrder()
{
	static const TArray<FName> Order = {
		FName(TEXT("pike")),
		FName(TEXT("perch")),
		FName(TEXT("zander")),
		FName(TEXT("carp")),
		FName(TEXT("catfish"))
	};
	return Order;
}

FName ULeaderboardSubsystem::BoardIdForSpecies(FName SpeciesId)
{
	if (SpeciesId == FName(TEXT("pike")))
	{
		return FName(TEXT("best_length_pike"));
	}
	if (SpeciesId == FName(TEXT("perch")))
	{
		return FName(TEXT("best_length_perch"));
	}
	if (SpeciesId == FName(TEXT("zander")))
	{
		return FName(TEXT("best_length_zander"));
	}
	if (SpeciesId == FName(TEXT("carp")))
	{
		return FName(TEXT("best_length_carp"));
	}
	if (SpeciesId == FName(TEXT("catfish")))
	{
		return FName(TEXT("best_length_catfish"));
	}
	return NAME_None;
}

ILeaderboardBackend* ULeaderboardSubsystem::SelectBackend()
{
	IOnlineSubsystem* OSS = IOnlineSubsystem::Get();
	if (OSS
		&& OSS->GetSubsystemName() == FName(TEXT("STEAM"))
		&& OSS->GetLeaderboardsInterface().IsValid()
		&& SteamBackend)
	{
		return SteamBackend.Get();
	}
	return LocalBackend.Get();
}

bool ULeaderboardSubsystem::IsUsingLocalBackend() const
{
	return ActiveBackend == LocalBackend.Get();
}

bool ULeaderboardSubsystem::IsAutoTestContext() const
{
	return FLocalFileLeaderboardBackend::IsAutoTestActive();
}

bool ULeaderboardSubsystem::IsServerAuthority() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const ENetMode Mode = World->GetNetMode();
	return Mode != NM_Client;
}

FString ULeaderboardSubsystem::ResolvePlayerNameForLeaderboard(const APawn* Pawn)
{
	const UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
	const bool bStandalone = World && World->GetNetMode() == NM_Standalone;
	if (bStandalone)
	{
		return TEXT("You");
	}

	if (Pawn)
	{
		if (const APlayerState* PS = Pawn->GetPlayerState())
		{
			const FString Name = PS->GetPlayerName();
			if (!Name.IsEmpty())
			{
				return Name;
			}
		}
	}
	return TEXT("Player");
}

void ULeaderboardSubsystem::EnsureBoardLoaded(FName BoardId)
{
	if (BoardId.IsNone() || Boards.Contains(BoardId))
	{
		return;
	}
	if (ActiveBackend)
	{
		Boards.Add(BoardId, ActiveBackend->Load(BoardId));
	}
	else
	{
		Boards.Add(BoardId, TArray<FLeaderboardEntry>());
	}
	SortAndTrim(Boards.FindChecked(BoardId));
}

void ULeaderboardSubsystem::PersistBoard(FName BoardId)
{
	if (!ActiveBackend || BoardId.IsNone())
	{
		return;
	}
	if (const TArray<FLeaderboardEntry>* Entries = Boards.Find(BoardId))
	{
		ActiveBackend->Save(BoardId, *Entries);
	}
}

void ULeaderboardSubsystem::SortAndTrim(TArray<FLeaderboardEntry>& Entries) const
{
	Entries.Sort([](const FLeaderboardEntry& A, const FLeaderboardEntry& B)
	{
		if (!FMath::IsNearlyEqual(A.Value, B.Value))
		{
			return A.Value > B.Value;
		}
		return A.UnixTime < B.UnixTime;
	});
	if (Entries.Num() > MaxBoardEntries)
	{
		Entries.SetNum(MaxBoardEntries);
	}
}

void ULeaderboardSubsystem::MarkLocalFlags(TArray<FLeaderboardEntry>& Entries) const
{
	for (FLeaderboardEntry& E : Entries)
	{
		E.bIsLocalPlayer = !LocalPlayerName.IsEmpty()
			&& E.PlayerName.Equals(LocalPlayerName, ESearchCase::IgnoreCase);
	}
}

void ULeaderboardSubsystem::SubmitVerifiedCatch(
	const FString& PlayerName,
	FName SpeciesId,
	float LengthCm,
	FName LakeId)
{
	if (!IsServerAuthority())
	{
		UE_LOG(LogPikeLeaderboard, Warning,
			TEXT("SubmitVerifiedCatch rejected on client (name=%s species=%s)"),
			*PlayerName, *SpeciesId.ToString());
		return;
	}

	if (PlayerName.IsEmpty() || SpeciesId.IsNone() || LengthCm <= 0.f)
	{
		return;
	}

	const FName BoardId = BoardIdForSpecies(SpeciesId);
	if (BoardId.IsNone())
	{
		return;
	}

	EnsureBoardLoaded(BoardId);
	TArray<FLeaderboardEntry>& Entries = Boards.FindChecked(BoardId);

	const int32 ExistingIdx = Entries.IndexOfByPredicate([&PlayerName](const FLeaderboardEntry& E)
	{
		return E.PlayerName.Equals(PlayerName, ESearchCase::IgnoreCase);
	});

	if (ExistingIdx != INDEX_NONE)
	{
		if (LengthCm <= Entries[ExistingIdx].Value)
		{
			return;
		}
		Entries[ExistingIdx].Value = LengthCm;
		Entries[ExistingIdx].SpeciesId = SpeciesId;
		Entries[ExistingIdx].LakeId = LakeId;
		Entries[ExistingIdx].UnixTime = FDateTime::UtcNow().ToUnixTimestamp();
	}
	else
	{
		FLeaderboardEntry Entry;
		Entry.PlayerName = PlayerName;
		Entry.Value = LengthCm;
		Entry.SpeciesId = SpeciesId;
		Entry.LakeId = LakeId;
		Entry.UnixTime = FDateTime::UtcNow().ToUnixTimestamp();
		Entries.Add(Entry);
	}

	SortAndTrim(Entries);
	PersistBoard(BoardId);

	UE_LOG(LogPikeLeaderboard, Log, TEXT("Submit %s %.1f cm on %s (lake=%s) rows=%d"),
		*PlayerName, LengthCm, *BoardId.ToString(), *LakeId.ToString(), Entries.Num());
}

TArray<FLeaderboardEntry> ULeaderboardSubsystem::GetTop(FName BoardId, int32 Count)
{
	TArray<FLeaderboardEntry> Result;
	if (BoardId.IsNone() || Count <= 0)
	{
		return Result;
	}

	EnsureBoardLoaded(BoardId);
	const TArray<FLeaderboardEntry>* Entries = Boards.Find(BoardId);
	if (!Entries)
	{
		return Result;
	}

	const int32 N = FMath::Min(Count, Entries->Num());
	Result.Reserve(N);
	for (int32 i = 0; i < N; ++i)
	{
		Result.Add((*Entries)[i]);
	}
	MarkLocalFlags(Result);
	return Result;
}

int32 ULeaderboardSubsystem::GetRank(FName BoardId, const FString& PlayerName)
{
	if (BoardId.IsNone() || PlayerName.IsEmpty())
	{
		return -1;
	}
	EnsureBoardLoaded(BoardId);
	const TArray<FLeaderboardEntry>* Entries = Boards.Find(BoardId);
	if (!Entries)
	{
		return -1;
	}
	for (int32 i = 0; i < Entries->Num(); ++i)
	{
		if ((*Entries)[i].PlayerName.Equals(PlayerName, ESearchCase::IgnoreCase))
		{
			return i + 1;
		}
	}
	return -1;
}

void ULeaderboardSubsystem::Reload()
{
	Boards.Reset();
	ActiveBackend = SelectBackend();
	for (const FName SpeciesId : GetSpeciesOrder())
	{
		EnsureBoardLoaded(BoardIdForSpecies(SpeciesId));
	}
}
