// Pike Hunter - live tournament manager.

#include "Competition/TournamentManager.h"
#include "Competition/EventComponent.h"
#include "Progression/PlayerProfileComponent.h"
#include "PikeHunterCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY(LogPikeTournament);

int32 ATournamentManager::CountdownSeconds = 10;
int32 ATournamentManager::FinishedDisplaySeconds = 30;
bool ATournamentManager::bAllowShortDurationForTest = false;
const int32 ATournamentManager::DurationChoicesMinutes[3] = { 5, 10, 15 };

void ATournamentManager::ApplyAutotestShortTimers()
{
	CountdownSeconds = 3;
	FinishedDisplaySeconds = 10;
	bAllowShortDurationForTest = true;
}

void ATournamentManager::ResetDefaultTimers()
{
	CountdownSeconds = 10;
	FinishedDisplaySeconds = 30;
	bAllowShortDurationForTest = false;
}

ATournamentManager::ATournamentManager()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
}

void ATournamentManager::BeginPlay()
{
	Super::BeginPlay();
	MarkScoresLocalFlags();
}

void ATournamentManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATournamentManager, State);
	DOREPLIFETIME(ATournamentManager, StateEndServerTime);
	DOREPLIFETIME(ATournamentManager, DurationSeconds);
	DOREPLIFETIME(ATournamentManager, Scores);
	DOREPLIFETIME(ATournamentManager, WinnerName);
	DOREPLIFETIME(ATournamentManager, WinnerScore);
}

ATournamentManager* ATournamentManager::Get(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<ATournamentManager> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

ATournamentManager* ATournamentManager::GetOrSpawn(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	if (ATournamentManager* Existing = Get(World))
	{
		return Existing;
	}
	if (!World->GetAuthGameMode() && World->GetNetMode() != NM_Standalone)
	{
		// Clients never spawn; wait for replication.
		return nullptr;
	}
	if (World->GetNetMode() == NM_Client)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATournamentManager* Spawned = World->SpawnActor<ATournamentManager>(
		ATournamentManager::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Spawned)
	{
		if (APlayerController* HostPC = World->GetFirstPlayerController())
		{
			Spawned->SetOwner(HostPC);
		}
		UE_LOG(LogPikeTournament, Log, TEXT("Spawned tournament manager"));
	}
	return Spawned;
}

FString ATournamentManager::MakePlayerKey(const APlayerState* PS, bool bStandalone)
{
	if (bStandalone || !PS)
	{
		return TEXT("local");
	}
	// Prefer UniqueNetId string when the OSS provides a concrete id; else Name#PlayerId.
	const FUniqueNetIdRepl& Id = PS->GetUniqueId();
	if (Id.IsValid())
	{
		if (const TSharedPtr<const FUniqueNetId>& NetId = Id.GetUniqueNetId())
		{
			if (NetId.IsValid())
			{
				return NetId->ToString();
			}
		}
	}
	return FString::Printf(TEXT("%s#%d"), *PS->GetPlayerName(), PS->GetPlayerId());
}

FString ATournamentManager::MakePlayerKeyForPawn(const APawn* Pawn)
{
	if (!Pawn)
	{
		return TEXT("local");
	}
	const UWorld* World = Pawn->GetWorld();
	const bool bStandalone = World && World->GetNetMode() == NM_Standalone;
	return MakePlayerKey(Pawn->GetPlayerState(), bStandalone);
}

bool ATournamentManager::IsCallerHost(const UWorld* World, const APlayerController* Caller)
{
	if (!World || !Caller)
	{
		return false;
	}
	const ENetMode NetMode = World->GetNetMode();
	if (NetMode == NM_Standalone)
	{
		return Caller->IsLocalController();
	}
	if (NetMode == NM_ListenServer)
	{
		return Caller->IsLocalController();
	}
	return false;
}

int32 ATournamentManager::ClampDurationChoiceIndex(int32 Index)
{
	return FMath::Clamp(Index, 0, 2);
}

int32 ATournamentManager::MinutesForChoiceIndex(int32 Index)
{
	Index = ClampDurationChoiceIndex(Index);
	return DurationChoicesMinutes[Index];
}

int32 ATournamentManager::SecondsForChoiceIndex(int32 Index)
{
	return MinutesForChoiceIndex(Index) * 60;
}

void ATournamentManager::Server_StartTournament_Implementation(int32 InDurationSeconds)
{
	// Direct Server RPC on the manager (host-owned). Non-host ownership cannot invoke;
	// clients use InventoryComponent::Server_StartTournament which calls TryStartTournament.
	APlayerController* Caller = Cast<APlayerController>(GetOwner());
	if (!Caller)
	{
		if (UWorld* World = GetWorld())
		{
			Caller = World->GetFirstPlayerController();
		}
	}
	TryStartTournament(Caller, InDurationSeconds);
}

bool ATournamentManager::TryStartTournament(APlayerController* Caller, int32 InDurationSeconds)
{
	if (!HasAuthority())
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!IsCallerHost(World, Caller))
	{
		UE_LOG(LogPikeTournament, Warning,
			TEXT("Server_StartTournament rejected: caller is not host"));
		return false;
	}

	if (State != ETournamentState::Idle)
	{
		UE_LOG(LogPikeTournament, Warning,
			TEXT("Server_StartTournament rejected: state=%d"), static_cast<int32>(State));
		return false;
	}

	EnterCountdown(InDurationSeconds);
	return true;
}

static double TournamentServerNow(const UWorld* World)
{
	if (!World)
	{
		return 0.0;
	}
	if (const AGameStateBase* GS = World->GetGameState())
	{
		return GS->GetServerWorldTimeSeconds();
	}
	return World->GetTimeSeconds();
}

void ATournamentManager::EnterCountdown(int32 InDurationSeconds)
{
	const int32 MinDur = bAllowShortDurationForTest ? 5 : 60;
	DurationSeconds = FMath::Clamp(InDurationSeconds, MinDur, 1800);
	Entries.Reset();
	Scores.Reset();
	WinnerName.Reset();
	WinnerScore = 0.f;
	bRewardsGranted = false;
	LocalRewardKind = ETournamentRewardKind::None;

	State = ETournamentState::Countdown;
	const double Now = TournamentServerNow(GetWorld());
	StateEndServerTime = Now + static_cast<double>(CountdownSeconds);
	ForceNetUpdate();
	UE_LOG(LogPikeTournament, Log, TEXT("Tournament countdown %d s, duration %d s"),
		CountdownSeconds, DurationSeconds);
}

void ATournamentManager::EnterRunning()
{
	State = ETournamentState::Running;
	const double Now = TournamentServerNow(GetWorld());
	StateEndServerTime = Now + static_cast<double>(DurationSeconds);
	ForceNetUpdate();
	UE_LOG(LogPikeTournament, Log, TEXT("Tournament running for %d s"), DurationSeconds);
}

void ATournamentManager::EnterFinished()
{
	State = ETournamentState::Finished;
	const double Now = TournamentServerNow(GetWorld());
	StateEndServerTime = Now + static_cast<double>(FinishedDisplaySeconds);
	FinishedHudStartServerTime = Now;

	WinnerName.Reset();
	WinnerScore = 0.f;
	const TArray<int32> Order = FTournamentScoring::Rank(Entries);
	for (const int32 Idx : Order)
	{
		if (Entries.IsValidIndex(Idx) && Entries[Idx].CatchCount >= 1)
		{
			WinnerName = Entries[Idx].PlayerName;
			WinnerScore = FTournamentScoring::Score(Entries[Idx]);
			break;
		}
	}

	RebuildScoreRows();
	GrantRewardsOnce();
	ForceNetUpdate();
	UE_LOG(LogPikeTournament, Log, TEXT("Tournament finished winner='%s' score=%.1f"),
		*WinnerName, WinnerScore);
}

void ATournamentManager::EnterIdle()
{
	State = ETournamentState::Idle;
	StateEndServerTime = 0.0;
	ForceNetUpdate();
	UE_LOG(LogPikeTournament, Log, TEXT("Tournament idle"));
}

void ATournamentManager::RecordVerifiedCatch(
	const FString& PlayerKey,
	const FString& PlayerName,
	float LengthCm)
{
	if (!HasAuthority() || State != ETournamentState::Running)
	{
		return;
	}
	if (PlayerKey.IsEmpty() || LengthCm <= 0.f)
	{
		return;
	}

	const double Now = TournamentServerNow(GetWorld());
	FTournamentScoring::AddCatch(Entries, PlayerKey, PlayerName, LengthCm, Now);
	RebuildScoreRows();
	ForceNetUpdate();
}

void ATournamentManager::RebuildScoreRows()
{
	const TArray<int32> Order = FTournamentScoring::Rank(Entries);
	Scores.Reset();
	Scores.Reserve(Order.Num());
	for (const int32 Idx : Order)
	{
		const FTournamentEntry& E = Entries[Idx];
		FTournamentScoreRow Row;
		Row.PlayerKey = E.PlayerKey;
		Row.PlayerName = E.PlayerName;
		Row.Score = FTournamentScoring::Score(E);
		Row.Catches = E.CatchCount;
		Scores.Add(Row);
	}
	MarkScoresLocalFlags();
}

void ATournamentManager::MarkScoresLocalFlags()
{
	FString LocalKey;
	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (PC->IsLocalController())
			{
				LocalKey = MakePlayerKey(PC->PlayerState, World->GetNetMode() == NM_Standalone);
			}
		}
	}
	for (FTournamentScoreRow& Row : Scores)
	{
		Row.bIsLocal = !LocalKey.IsEmpty() && Row.PlayerKey == LocalKey;
	}
}

void ATournamentManager::GrantRewardsOnce()
{
	if (bRewardsGranted || !HasAuthority())
	{
		return;
	}
	bRewardsGranted = true;

	const TArray<FTournamentReward> Rewards = FTournamentScoring::ComputeRewards(Entries);
	for (const FTournamentReward& R : Rewards)
	{
		if (R.Coins <= 0 && R.Xp <= 0)
		{
			continue;
		}
		UPlayerProfileComponent* Profile = FindProfileForKey(R.PlayerKey);
		if (!Profile)
		{
			UE_LOG(LogPikeTournament, Log,
				TEXT("Reward skipped (offline) key=%s coins=%d xp=%d"),
				*R.PlayerKey, R.Coins, R.Xp);
			continue;
		}

		Profile->ApplyQuestReward(R.Coins, R.Xp);

		// Season points: winner +50, participant +10 (zero-catch entries get 0 coins/xp and are skipped above).
		if (AActor* OwnerActor = Profile->GetOwner())
		{
			if (UEventComponent* Events = OwnerActor->FindComponentByClass<UEventComponent>())
			{
				Events->AddSeasonPoints(R.bIsWinner ? 50 : 10);
			}
		}

		Profile->SaveProfile();

		const ETournamentRewardKind Kind = R.bIsWinner
			? ETournamentRewardKind::Winner
			: ETournamentRewardKind::Participant;

		if (APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(Profile->GetOwner()))
		{
			Char->Client_NotifyTournamentReward(Kind);
		}

		UE_LOG(LogPikeTournament, Log, TEXT("Reward key=%s coins=%d xp=%d winner=%d"),
			*R.PlayerKey, R.Coins, R.Xp, R.bIsWinner ? 1 : 0);
	}
}

UPlayerProfileComponent* ATournamentManager::FindProfileForKey(const FString& PlayerKey) const
{
	UWorld* World = GetWorld();
	if (!World || PlayerKey.IsEmpty())
	{
		return nullptr;
	}
	for (TActorIterator<APikeHunterCharacter> It(World); It; ++It)
	{
		APikeHunterCharacter* Char = *It;
		if (!Char)
		{
			continue;
		}
		if (MakePlayerKeyForPawn(Char) == PlayerKey)
		{
			return Char->FindComponentByClass<UPlayerProfileComponent>();
		}
	}
	return nullptr;
}

APlayerController* ATournamentManager::FindControllerForKey(const FString& PlayerKey) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC)
		{
			continue;
		}
		const bool bStandalone = World->GetNetMode() == NM_Standalone;
		if (MakePlayerKey(PC->PlayerState, bStandalone) == PlayerKey)
		{
			return PC;
		}
	}
	return nullptr;
}

float ATournamentManager::GetRemainingSeconds() const
{
	if (State == ETournamentState::Idle || !GetWorld())
	{
		return 0.f;
	}
	const double Now = TournamentServerNow(GetWorld());
	return static_cast<float>(FMath::Max(0.0, StateEndServerTime - Now));
}

void ATournamentManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	(void)DeltaSeconds;
	if (HasAuthority())
	{
		AdvanceStateMachine();
	}
}

void ATournamentManager::AdvanceStateMachine()
{
	if (State == ETournamentState::Idle || !GetWorld())
	{
		return;
	}
	const double Now = TournamentServerNow(GetWorld());
	if (Now < StateEndServerTime)
	{
		return;
	}

	switch (State)
	{
	case ETournamentState::Countdown:
		EnterRunning();
		break;
	case ETournamentState::Running:
		EnterFinished();
		break;
	case ETournamentState::Finished:
		EnterIdle();
		break;
	default:
		break;
	}
}

void ATournamentManager::OnRep_State()
{
	if (State == ETournamentState::Idle)
	{
		LocalRewardKind = ETournamentRewardKind::None;
	}
}

void ATournamentManager::OnRep_Scores()
{
	MarkScoresLocalFlags();
}
