// Pike Hunter - pure tournament scoring.

#include "Competition/TournamentScoring.h"

void FTournamentScoring::AddCatch(
	TArray<FTournamentEntry>& Entries,
	const FString& Key,
	const FString& Name,
	float LengthCm,
	double ServerTime)
{
	if (Key.IsEmpty() || LengthCm <= 0.f)
	{
		return;
	}

	FTournamentEntry* Found = nullptr;
	for (FTournamentEntry& E : Entries)
	{
		if (E.PlayerKey == Key)
		{
			Found = &E;
			break;
		}
	}

	if (!Found)
	{
		FTournamentEntry& NewEntry = Entries.AddDefaulted_GetRef();
		NewEntry.PlayerKey = Key;
		NewEntry.PlayerName = Name;
		Found = &NewEntry;
	}
	else if (!Name.IsEmpty())
	{
		Found->PlayerName = Name;
	}

	const float PrevScore = Score(*Found);

	Found->BestLengths.Add(LengthCm);
	Found->BestLengths.Sort([](float A, float B) { return A > B; });
	if (Found->BestLengths.Num() > 3)
	{
		Found->BestLengths.SetNum(3);
	}
	Found->CatchCount++;

	const float NewScore = Score(*Found);
	if (NewScore > PrevScore + KINDA_SMALL_NUMBER)
	{
		Found->FirstReachedTime = ServerTime;
	}
}

float FTournamentScoring::Score(const FTournamentEntry& Entry)
{
	float Sum = 0.f;
	for (const float L : Entry.BestLengths)
	{
		Sum += L;
	}
	return Sum;
}

TArray<int32> FTournamentScoring::Rank(const TArray<FTournamentEntry>& Entries)
{
	TArray<int32> Indices;
	Indices.Reserve(Entries.Num());
	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		Indices.Add(i);
	}

	Indices.Sort([&Entries](int32 A, int32 B)
	{
		const FTournamentEntry& EA = Entries[A];
		const FTournamentEntry& EB = Entries[B];
		const float SA = Score(EA);
		const float SB = Score(EB);
		if (!FMath::IsNearlyEqual(SA, SB, 0.01f))
		{
			return SA > SB;
		}
		if (!FMath::IsNearlyEqual(EA.FirstReachedTime, EB.FirstReachedTime, 1e-6))
		{
			return EA.FirstReachedTime < EB.FirstReachedTime;
		}
		return EA.PlayerName < EB.PlayerName;
	});

	return Indices;
}

TArray<FTournamentReward> FTournamentScoring::ComputeRewards(const TArray<FTournamentEntry>& Entries)
{
	TArray<FTournamentReward> Out;
	Out.Reserve(Entries.Num());

	const TArray<int32> Order = Rank(Entries);
	FString WinnerKey;
	for (const int32 Idx : Order)
	{
		if (Entries.IsValidIndex(Idx) && Entries[Idx].CatchCount >= 1)
		{
			WinnerKey = Entries[Idx].PlayerKey;
			break;
		}
	}

	for (const FTournamentEntry& E : Entries)
	{
		FTournamentReward R;
		R.PlayerKey = E.PlayerKey;
		if (E.CatchCount < 1)
		{
			Out.Add(R);
			continue;
		}
		if (!WinnerKey.IsEmpty() && E.PlayerKey == WinnerKey)
		{
			R.Coins = 500;
			R.Xp = 300;
			R.bIsWinner = true;
		}
		else
		{
			R.Coins = 50;
			R.Xp = 0;
			R.bIsWinner = false;
		}
		Out.Add(R);
	}
	return Out;
}
