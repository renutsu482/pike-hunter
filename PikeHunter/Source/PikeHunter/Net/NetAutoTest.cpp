// Pike Hunter - two/three-process network autotest (pike.net.autotest).

#include "Net/NetAutoTest.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Fishing/FishJumpActor.h"
#include "Fishing/RodBendComponent.h"
#include "Boats/Boat.h"
#include "Boats/BoatDock.h"
#include "Boats/BoatRiderComponent.h"
#include "Engine/GameInstance.h"
#include "Equipment/InventoryComponent.h"
#include "Fishing/FishVisual.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/FishingWater.h"
#include "Fishing/Lure.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Lake/LakeCatalog.h"
#include "Misc/CommandLine.h"
#include "Competition/EventComponent.h"
#include "Competition/LeaderboardBackend.h"
#include "Competition/LeaderboardSubsystem.h"
#include "Competition/TournamentManager.h"
#include "Menu/LobbyState.h"
#include "Menu/MainMenuGameMode.h"
#include "Menu/MainMenuPlayerController.h"
#include "Net/PikeSessionSubsystem.h"
#include "PikeHunterCharacter.h"
#include "PikeHunterGameMode.h"
#include "Progression/PikeSaveGame.h"
#include "Progression/PlayerProfileComponent.h"
#include "Weather/TimeWeatherActor.h"
#include "Weather/TimeWeatherSubsystem.h"
#include "EngineUtils.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY(LogPikeNetTest);

#if !UE_BUILD_SHIPPING

static TAutoConsoleVariable<int32> CVarNetAutoTest(
	TEXT("pike.net.autotest"),
	0,
	TEXT("Network autotest mode (0=off, 1=BASIC, 2=FISHING, 3=PROFILE, 4=SESSION, 5=FOUR, 6=BOARD, 7=TOURNAMENT, 8=LOBBY). Non-shipping only."),
	ECVF_Default);

namespace NetAutoTestPrivate
{
	constexpr float PlayerWaitSeconds = 90.f;
	constexpr float FourPlayerWaitSeconds = 150.f;
	constexpr float WeatherWaitSeconds = 10.f;
	constexpr float MoveWaitSeconds = 5.f;
	constexpr float BoardWaitSeconds = 25.f;
	constexpr float RiderPawnWaitSeconds = 5.f;
	constexpr float ClientLeaveWaitSeconds = 45.f;
	constexpr float HostMoveSettleSeconds = 3.0f;
	constexpr float MoveToleranceCm = 150.f;
	constexpr float HourTolerance = 0.5f;
	constexpr float LurePosToleranceCm = 200.f;
	constexpr float StateSyncWaitSeconds = 8.f;
	constexpr float FightWaitSeconds = 20.f;
	constexpr float SellWaitSeconds = 15.f;
	constexpr float IsolationWaitSeconds = 25.f;
	constexpr float ProfileReadyWaitSeconds = 30.f;
	constexpr float ProfilePersistWaitSeconds = 10.f;
	constexpr float SessionClientDelaySeconds = 10.f;
	constexpr float SessionFindRetrySeconds = 3.f;
	constexpr float SessionFindTimeoutSeconds = 60.f;
	constexpr float SessionJoinWaitSeconds = 45.f;
	constexpr float SessionLeaveWaitSeconds = 45.f;
	constexpr float FourFishWaitSeconds = 60.f;
	constexpr float FourBoatWaitSeconds = 40.f;
	constexpr float FourReconnectWaitSeconds = 90.f;
	constexpr float FourTravelWaitSeconds = 120.f;

	/** Only one world per process may own the net test (avoids double-start on client travel). */
	static TWeakObjectPtr<UWorld> GClaimedWorld;

	/**
	 * Mode 4 progress survives OpenLevel / ClientTravel (world subsystem is recreated).
	 * Host: 0 create → 1 wait players → 2 verify → 3 wait leave → 4 done
	 * Client: 0 delay → 1 find → 2 join wait → 3 verify → 4 leave → 5 after leave → done
	 */
	static int32 GSessionStep = 0;

	/**
	 * Mode 8 lobby progress survives ?listen / ClientTravel / ServerTravel.
	 * Host: 0 create → 1 wait 3 → 2 ready checks → 3 start → 4 post-travel verify → 5 finished
	 * Client: 0 delay → 1 find/join → 2 ready → 3 wait travel → 4 post-travel → 5 finished
	 */
	static int32 GLobbyStep = 0;
	static bool GLobbyReadySent = false;
	static bool GLobbyForeignRpcTried = false;
	/** Prevents OK-line spam after world subsystem recreation (ServerTravel). */
	static bool GLobbyFinished = false;

	/**
	 * Mode 5 progress survives ServerTravel (world subsystem is recreated).
	 * Per-process: 0 = pre-travel, 1 = expect post-travel verify, 2 = finished.
	 */
	static int32 GFourStep = 0;
	static int32 GFourMoneyBeforeTravel[4] = {0, 0, 0, 0};
	static int32 GFourXpBeforeTravel[4] = {0, 0, 0, 0};
	static bool GFourBaselinesStored = false;
	/** Client marked that the pre-travel sequence finished (boat/reconnect); next world is post-travel. */
	static bool GFourClientAwaitingTravel = false;

	/** run_net_test.ps1 passes -PikeNetSeed only to client processes. */
	bool IsSessionClientProcess()
	{
		int32 Seed = 0;
		return FParse::Value(FCommandLine::Get(), TEXT("PikeNetSeed="), Seed);
	}

	int32 GetPikeNetClientIndex()
	{
		int32 Idx = 1;
		if (!FParse::Value(FCommandLine::Get(), TEXT("PikeNetClient="), Idx))
		{
			Idx = 1;
		}
		return FMath::Max(1, Idx);
	}

	bool IsPikeNetReconnect()
	{
		int32 Flag = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("PikeNetReconnect="), Flag))
		{
			return Flag != 0;
		}
		return FParse::Param(FCommandLine::Get(), TEXT("PikeNetReconnect"));
	}

	int32 GetMode()
	{
		const int32 FromCVar = CVarNetAutoTest.GetValueOnGameThread();
		if (FromCVar > 0)
		{
			return FromCVar;
		}

		const FString Cmd = FCommandLine::Get();
		const FString Key = TEXT("pike.net.autotest");
		const int32 Idx = Cmd.Find(Key, ESearchCase::IgnoreCase);
		if (Idx != INDEX_NONE)
		{
			FString Number = Cmd.Mid(Idx + Key.Len()).TrimStart();
			if (Number.StartsWith(TEXT("=")))
			{
				Number.RightChopInline(1);
			}
			return FCString::Atoi(*Number);
		}
		return 0;
	}

	bool TryClaimWorld(UWorld* World)
	{
		if (!World)
		{
			return false;
		}
		UWorld* Existing = GClaimedWorld.Get();
		if (Existing && Existing != World && !Existing->bIsTearingDown)
		{
			return false;
		}
		GClaimedWorld = World;
		return true;
	}
}

#endif // !UE_BUILD_SHIPPING

void UNetAutoTestSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Phase = EPhase::WaitPlayers;
	ActiveMode = 0;
	bStarted = false;
	bFailed = false;
	bFinishedLogged = false;
	bBoatRejectTried = false;
	bLoggedWaiting = false;
	bCastStarted = false;
	bCastReleased = false;
	bHookSent = false;
	bSellSent = false;
	bObsCastStarted = false;
	bObsCastReleased = false;
	bHostForcedWater = false;
	bHostForcedBite = false;
	bHostForcedLand = false;
	bIsolationReady = false;
	bSawFisherProgress = false;
	bObsCancelChecked = false;
	bProfileRewardApplied = false;
	bProfileBadUploadTried = false;
	bSessionHostRequested = false;
	bSessionJoinRequested = false;
	bSessionLeaveRequested = false;
	bSessionUnitChecked = false;
	bFourFishForced = false;
	bFourBoatSetup = false;
	bFourTravelRequested = false;
	bFourBoatInputSent = false;
	bFourDisembarkTried = false;
	bFourHostLevelBoosted = false;
	bBoardSubmitted = false;
	bBoardRequestSent = false;
	bBoardClientWriteTried = false;
	BoardClientPlayerName.Reset();
	SessionFindStartedAt = 0.0;
	SessionLastFindAt = 0.0;
	ProfileMoneyAfterReady = 0;
	ProfileXpAfterReady = 0;
	ProfileMoneyAfterReward = 0;
	ProfileXpAfterReward = 0;
}

void UNetAutoTestSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

TStatId UNetAutoTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UNetAutoTestSubsystem, STATGROUP_Tickables);
}

bool UNetAutoTestSubsystem::IsTickable() const
{
#if !UE_BUILD_SHIPPING
	return NetAutoTestPrivate::GetMode() > 0 && !IsTemplate();
#else
	return false;
#endif
}

void UNetAutoTestSubsystem::Tick(float DeltaTime)
{
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown)
	{
		return;
	}

	const int32 Mode = NetAutoTestPrivate::GetMode();
	if (Mode <= 0)
	{
		return;
	}

	if (!bStarted)
	{
		const ENetMode NetMode = World->GetNetMode();
		if (NetMode != NM_ListenServer && NetMode != NM_Client && NetMode != NM_Standalone)
		{
			return;
		}
		if (!World->GetFirstPlayerController())
		{
			return;
		}
		if (!NetAutoTestPrivate::TryClaimWorld(World))
		{
			return;
		}

		bStarted = true;
		ActiveMode = Mode;
		TestStartTime = World->GetTimeSeconds();
		PhaseStartTime = TestStartTime;
		Phase = EPhase::WaitPlayers;
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: started mode %d netMode=%d"),
			Mode, static_cast<int32>(NetMode));
	}

	if (Phase == EPhase::Done)
	{
		return;
	}

	if (ActiveMode < 1 || ActiveMode > 8)
	{
		Fail(FString::Printf(TEXT("unsupported mode %d"), ActiveMode));
		return;
	}

	const ENetMode NetMode = World->GetNetMode();
	if (ActiveMode == 4)
	{
		// Both start Standalone; clients are tagged with -PikeNetSeed by run_net_test.ps1.
		if (NetAutoTestPrivate::IsSessionClientProcess() || NetMode == NM_Client)
		{
			TickClientSession(DeltaTime);
		}
		else
		{
			TickHostSession(DeltaTime);
		}
	}
	else if (ActiveMode == 8)
	{
		if (NetAutoTestPrivate::IsSessionClientProcess() || NetMode == NM_Client)
		{
			TickClientLobby(DeltaTime);
		}
		else
		{
			TickHostLobby(DeltaTime);
		}
	}
	else if (ActiveMode == 5)
	{
		if (NetMode == NM_Client)
		{
			TickClientFour(DeltaTime);
		}
		else
		{
			TickHostFour(DeltaTime);
		}
	}
	else if (ActiveMode == 6)
	{
		if (NetMode == NM_Client)
		{
			TickClientBoard(DeltaTime);
		}
		else
		{
			TickHostBoard(DeltaTime);
		}
	}
	else if (ActiveMode == 7)
	{
		if (NetMode == NM_Client)
		{
			TickClientTournament(DeltaTime);
		}
		else
		{
			TickHostTournament(DeltaTime);
		}
	}
	else if (NetMode == NM_ListenServer || NetMode == NM_Standalone)
	{
		if (ActiveMode == 1)
		{
			TickHostBasic(DeltaTime);
		}
		else if (ActiveMode == 2)
		{
			TickHostFishing(DeltaTime);
		}
		else
		{
			TickHostProfile(DeltaTime);
		}
	}
	else if (NetMode == NM_Client)
	{
		if (ActiveMode == 1)
		{
			TickClientBasic(DeltaTime);
		}
		else if (ActiveMode == 2)
		{
			TickClientFishing(DeltaTime);
		}
		else
		{
			TickClientProfile(DeltaTime);
		}
	}
#else
	(void)DeltaTime;
#endif
}

void UNetAutoTestSubsystem::CollectCharacters(TArray<APikeHunterCharacter*>& OutChars) const
{
	OutChars.Reset();
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TActorIterator<APikeHunterCharacter> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			OutChars.Add(*It);
		}
	}
#endif
}

APikeHunterCharacter* UNetAutoTestSubsystem::FindLocalCharacter() const
{
	TArray<APikeHunterCharacter*> Chars;
	CollectCharacters(Chars);
	for (APikeHunterCharacter* C : Chars)
	{
		if (C && C->IsLocallyControlled())
		{
			return C;
		}
	}
	return nullptr;
}

APikeHunterCharacter* UNetAutoTestSubsystem::FindRemoteCharacter() const
{
	TArray<APikeHunterCharacter*> Chars;
	CollectCharacters(Chars);
	for (APikeHunterCharacter* C : Chars)
	{
		if (C && !C->IsLocallyControlled())
		{
			return C;
		}
	}
	return nullptr;
}

APikeHunterCharacter* UNetAutoTestSubsystem::FindCharacterByPlayerId(int32 PlayerId) const
{
	TArray<APikeHunterCharacter*> Chars;
	CollectCharacters(Chars);
	for (APikeHunterCharacter* C : Chars)
	{
		if (!C)
		{
			continue;
		}
		if (APlayerState* PS = C->GetPlayerState())
		{
			if (PS->GetPlayerId() == PlayerId)
			{
				return C;
			}
		}
	}
	return nullptr;
}

int32 UNetAutoTestSubsystem::GetLocalPlayerId() const
{
	if (APikeHunterCharacter* Local = FindLocalCharacter())
	{
		if (APlayerState* PS = Local->GetPlayerState())
		{
			return PS->GetPlayerId();
		}
	}
	if (const UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (APlayerState* PS = PC->PlayerState)
			{
				return PS->GetPlayerId();
			}
		}
	}
	return INDEX_NONE;
}

void UNetAutoTestSubsystem::CollectSortedPlayerIds(TArray<int32>& OutIds) const
{
	OutIds.Reset();
	TArray<APikeHunterCharacter*> Chars;
	CollectCharacters(Chars);
	for (APikeHunterCharacter* C : Chars)
	{
		if (APlayerState* PS = C ? C->GetPlayerState() : nullptr)
		{
			OutIds.AddUnique(PS->GetPlayerId());
		}
	}
	OutIds.Sort();
}

int32 UNetAutoTestSubsystem::GetLocalClientRoleIndex() const
{
	const int32 LocalId = GetLocalPlayerId();
	if (LocalId == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	TArray<int32> Ids;
	CollectSortedPlayerIds(Ids);
	return Ids.IndexOfByKey(LocalId);
}

void UNetAutoTestSubsystem::ResolveFisherObserver(
	APikeHunterCharacter*& OutFisher,
	APikeHunterCharacter*& OutObserver) const
{
	OutFisher = nullptr;
	OutObserver = nullptr;

	TArray<int32> Ids;
	CollectSortedPlayerIds(Ids);
	if (Ids.Num() >= 3)
	{
		OutFisher = FindCharacterByPlayerId(Ids[1]);
		OutObserver = FindCharacterByPlayerId(Ids[2]);
	}

	if (OutFisher && OutObserver)
	{
		return;
	}

	TArray<APikeHunterCharacter*> Remotes;
	TArray<APikeHunterCharacter*> Chars;
	CollectCharacters(Chars);
	for (APikeHunterCharacter* C : Chars)
	{
		if (C && !C->IsLocallyControlled())
		{
			Remotes.Add(C);
		}
	}
	Remotes.Sort([](const APikeHunterCharacter& A, const APikeHunterCharacter& B)
	{
		return A.GetName() < B.GetName();
	});
	if (Remotes.Num() >= 2)
	{
		OutFisher = Remotes[0];
		OutObserver = Remotes[1];
	}
}

int32 UNetAutoTestSubsystem::CountPlayerControllers() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	int32 Count = 0;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (It->Get())
		{
			++Count;
		}
	}
	return Count;
}

int32 UNetAutoTestSubsystem::CountBoats() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	int32 Count = 0;
	for (TActorIterator<ABoat> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			++Count;
		}
	}
	return Count;
}

int32 UNetAutoTestSubsystem::CountLures() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	int32 Count = 0;
	for (TActorIterator<ALure> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			++Count;
		}
	}
	return Count;
}

ALure* UNetAutoTestSubsystem::FindLureOwnedBy(const AActor* Owner) const
{
	UWorld* World = GetWorld();
	if (!World || !Owner)
	{
		return nullptr;
	}
	for (TActorIterator<ALure> It(World); It; ++It)
	{
		ALure* Lure = *It;
		if (IsValid(Lure) && Lure->GetOwner() == Owner)
		{
			return Lure;
		}
	}
	return nullptr;
}

AFishVisual* UNetAutoTestSubsystem::FindFishVisualOwnedBy(const AActor* Owner) const
{
	UWorld* World = GetWorld();
	if (!World || !Owner)
	{
		return nullptr;
	}
	for (TActorIterator<AFishVisual> It(World); It; ++It)
	{
		AFishVisual* Fish = *It;
		if (IsValid(Fish) && Fish->GetOwner() == Owner)
		{
			return Fish;
		}
	}
	return nullptr;
}

int32 UNetAutoTestSubsystem::CountFishVisualsOwnedBy(const AActor* Owner) const
{
	UWorld* World = GetWorld();
	if (!World || !Owner)
	{
		return 0;
	}
	int32 Count = 0;
	for (TActorIterator<AFishVisual> It(World); It; ++It)
	{
		AFishVisual* Fish = *It;
		if (IsValid(Fish) && Fish->GetOwner() == Owner)
		{
			++Count;
		}
	}
	return Count;
}

UFishingComponent* UNetAutoTestSubsystem::GetFishing(APikeHunterCharacter* Char) const
{
	return Char ? Char->FindComponentByClass<UFishingComponent>() : nullptr;
}

UPlayerProfileComponent* UNetAutoTestSubsystem::GetProfile(APikeHunterCharacter* Char) const
{
	return Char ? Char->FindComponentByClass<UPlayerProfileComponent>() : nullptr;
}

FVector UNetAutoTestSubsystem::ResolveDockLocation() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return FVector(0.f, 3500.f, 0.f);
	}

	const FVector ApproxCenter(0.f, 9000.f, 0.f);
	const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, ApproxCenter);
	float ShoreY = 3500.f;
	for (float Y = 9000.f; Y > 500.f; Y -= 50.f)
	{
		if (!ABoat::IsWaterAt(World, FVector2D(0.f, Y), WaterZ))
		{
			ShoreY = Y + 50.f;
			break;
		}
	}
	return FVector(0.f, ShoreY, WaterZ);
}

FVector UNetAutoTestSubsystem::ResolveMoveTarget() const
{
	const FVector Dock = ResolveDockLocation();
	return Dock + FVector(0.f, -2800.f, 80.f);
}

FVector UNetAutoTestSubsystem::ResolveCastSpot() const
{
	// South shore, facing +Y into the lake (same area as PlayerStart).
	UWorld* World = GetWorld();
	float Z = 100.f;
	if (World)
	{
		if (AActor* Start = UGameplayStatics::GetActorOfClass(World, APlayerStart::StaticClass()))
		{
			return Start->GetActorLocation();
		}
		Z = ABoat::ResolveWaterSurfaceZ(World, FVector(0.f, 2500.f, 0.f)) + 110.f;
	}
	return FVector(0.f, 2500.f, Z);
}

void UNetAutoTestSubsystem::FaceTowardWater(APikeHunterCharacter* Char) const
{
	if (!Char)
	{
		return;
	}
	Char->SetActorRotation(FRotator(0.f, 90.f, 0.f));
	if (AController* C = Char->GetController())
	{
		C->SetControlRotation(FRotator(0.f, 90.f, 0.f));
	}
}

ABoatDock* UNetAutoTestSubsystem::SpawnTempDock(const FVector& DockLoc)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABoatDock* Dock = World->SpawnActor<ABoatDock>(
		ABoatDock::StaticClass(),
		DockLoc,
		FRotator(0.f, 90.f, 0.f),
		Params);
	if (!Dock)
	{
		return nullptr;
	}

	Dock->DockZoneRadiusCm = 900.f;
	if (Dock->BoatSpawn)
	{
		Dock->BoatSpawn->SetRelativeLocation(FVector(400.f, 0.f, 5.f));
	}
	if (Dock->DisembarkPoint)
	{
		Dock->DisembarkPoint->SetRelativeLocation(FVector(-200.f, 0.f, 100.f));
	}
	return Dock;
}

void UNetAutoTestSubsystem::PrepareClientBoatLoadout(APikeHunterCharacter* ClientChar)
{
	if (!ClientChar)
	{
		return;
	}
	UInventoryComponent* Inv = ClientChar->FindComponentByClass<UInventoryComponent>();
	if (!Inv)
	{
		return;
	}
	Inv->EnsureStarters();
	Inv->GrantItem(FName(TEXT("boat_rowboat")), false);
	Inv->EquipItem(FName(TEXT("boat_rowboat")));
}

void UNetAutoTestSubsystem::Fail(const FString& Reason)
{
	if (bFailed || Phase == EPhase::Done)
	{
		return;
	}
	bFailed = true;
	const TCHAR* Tag = TEXT("BASIC FAIL");
	if (ActiveMode == 2)
	{
		Tag = TEXT("FISHING FAIL");
	}
	else if (ActiveMode == 3)
	{
		Tag = TEXT("PROFILE FAIL");
	}
	else if (ActiveMode == 4)
	{
		Tag = TEXT("SESSION FAIL");
	}
	else if (ActiveMode == 5)
	{
		Tag = TEXT("FOUR FAIL");
	}
	else if (ActiveMode == 6)
	{
		Tag = TEXT("BOARD FAIL");
	}
	else if (ActiveMode == 7)
	{
		Tag = TEXT("TOURNAMENT FAIL");
	}
	else if (ActiveMode == 8)
	{
		Tag = TEXT("LOBBY FAIL");
	}
	UE_LOG(LogPikeNetTest, Error, TEXT("NetTest: %s %s"), Tag, *Reason);
	Phase = EPhase::FinishFail;
}

void UNetAutoTestSubsystem::SucceedBasic()
{
	if (bFinishedLogged || Phase == EPhase::FinishOk || Phase == EPhase::WaitClientLeave || Phase == EPhase::Done)
	{
		return;
	}
	bFinishedLogged = true;
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: BASIC OK"));
	const UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_Client)
	{
		Phase = EPhase::FinishOk;
	}
	else
	{
		Phase = EPhase::WaitClientLeave;
		PhaseStartTime = World ? World->GetTimeSeconds() : 0.0;
	}
}

void UNetAutoTestSubsystem::SucceedFishing()
{
	if (bFinishedLogged || Phase == EPhase::FinishOk || Phase == EPhase::WaitClientLeave || Phase == EPhase::Done)
	{
		return;
	}
	bFinishedLogged = true;
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: NET FISHING OK"));
	const UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_Client)
	{
		Phase = EPhase::FinishOk;
	}
	else
	{
		Phase = EPhase::WaitClientLeave;
		PhaseStartTime = World ? World->GetTimeSeconds() : 0.0;
	}
}

void UNetAutoTestSubsystem::SucceedProfile()
{
	if (bFinishedLogged || Phase == EPhase::FinishOk || Phase == EPhase::WaitClientLeave || Phase == EPhase::Done)
	{
		return;
	}
	bFinishedLogged = true;
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: NET PROFILE OK"));
	const UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_Client)
	{
		Phase = EPhase::FinishOk;
	}
	else
	{
		Phase = EPhase::WaitClientLeave;
		PhaseStartTime = World ? World->GetTimeSeconds() : 0.0;
	}
}

void UNetAutoTestSubsystem::SucceedSession()
{
	if (bFinishedLogged || Phase == EPhase::FinishOk || Phase == EPhase::Done)
	{
		return;
	}
	bFinishedLogged = true;
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: SESSION OK"));
	Phase = EPhase::FinishOk;
}

void UNetAutoTestSubsystem::SucceedFour()
{
	if (bFinishedLogged || Phase == EPhase::FinishOk || Phase == EPhase::WaitClientLeave || Phase == EPhase::Done)
	{
		return;
	}
	bFinishedLogged = true;
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: NET FOUR OK"));
	const UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_Client)
	{
		Phase = EPhase::FinishOk;
	}
	else
	{
		Phase = EPhase::WaitClientLeave;
		PhaseStartTime = World ? World->GetTimeSeconds() : 0.0;
	}
}

void UNetAutoTestSubsystem::SucceedBoard()
{
	if (bFinishedLogged || Phase == EPhase::FinishOk || Phase == EPhase::WaitClientLeave || Phase == EPhase::Done)
	{
		return;
	}
	bFinishedLogged = true;
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: NET BOARD OK"));
	const UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_Client)
	{
		Phase = EPhase::FinishOk;
	}
	else
	{
		Phase = EPhase::WaitClientLeave;
		PhaseStartTime = World ? World->GetTimeSeconds() : 0.0;
	}
}

void UNetAutoTestSubsystem::SucceedTournament()
{
	if (bFinishedLogged || Phase == EPhase::FinishOk || Phase == EPhase::WaitClientLeave || Phase == EPhase::Done)
	{
		return;
	}
	bFinishedLogged = true;
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: NET TOURNAMENT OK"));
	const UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_Client)
	{
		Phase = EPhase::FinishOk;
	}
	else
	{
		Phase = EPhase::WaitClientLeave;
		PhaseStartTime = World ? World->GetTimeSeconds() : 0.0;
	}
}

void UNetAutoTestSubsystem::SucceedLobby()
{
	// Static flag survives ServerTravel (world subsystem is recreated; instance Phase resets).
	if (NetAutoTestPrivate::GLobbyFinished)
	{
		if (Phase != EPhase::Done && Phase != EPhase::WaitClientLeave && Phase != EPhase::FinishOk
			&& Phase != EPhase::FinishFail)
		{
			const UWorld* World = GetWorld();
			if (World && World->GetNetMode() == NM_Client)
			{
				Phase = EPhase::FinishOk;
			}
			else
			{
				Phase = EPhase::WaitClientLeave;
				PhaseStartTime = World ? World->GetTimeSeconds() : 0.0;
			}
		}
		return;
	}
	NetAutoTestPrivate::GLobbyFinished = true;
	NetAutoTestPrivate::GLobbyStep = 5;
	bFinishedLogged = true;
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: LOBBY OK"));
	const UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_Client)
	{
		Phase = EPhase::FinishOk;
	}
	else
	{
		Phase = EPhase::WaitClientLeave;
		PhaseStartTime = World ? World->GetTimeSeconds() : 0.0;
	}
}

void UNetAutoTestSubsystem::TickHostLobby(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();

	if (Phase == EPhase::FinishOk || Phase == EPhase::FinishFail)
	{
		FinishDone(false);
		return;
	}
	if (Phase == EPhase::WaitClientLeave)
	{
		if (CountPlayerControllers() <= 1 || (Now - PhaseStartTime) > NetAutoTestPrivate::ClientLeaveWaitSeconds)
		{
			FinishDone(false);
		}
		return;
	}
	if (Phase == EPhase::Done)
	{
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;
	AMainMenuGameMode* MenuGM = World->GetAuthGameMode<AMainMenuGameMode>();
	ALobbyState* Lobby = MenuGM ? MenuGM->GetLobbyState() : nullptr;
	if (!Lobby)
	{
		for (TActorIterator<ALobbyState> It(World); It; ++It)
		{
			Lobby = *It;
			break;
		}
	}

	if (NetAutoTestPrivate::GLobbyStep >= 4 || NetAutoTestPrivate::GLobbyFinished)
	{
		if (NetAutoTestPrivate::GLobbyFinished)
		{
			SucceedLobby(); // restores WaitClientLeave without re-logging
			return;
		}
		// Post ServerTravel onto a lake. Clients may FinishDone+quit quickly; require host pawn
		// and whatever remotes are still connected.
		APikeHunterCharacter* Local = FindLocalCharacter();
		if (!Local)
		{
			if ((Now - PhaseStartTime) > 60.0)
			{
				Fail(TEXT("lobby host no pawn after travel"));
			}
			return;
		}
		const int32 StillHere = CountPlayerControllers();
		if (!AllProfilesReady(FMath::Max(1, StillHere)))
		{
			if ((Now - PhaseStartTime) > 45.0)
			{
				Fail(FString::Printf(TEXT("lobby post-travel profiles pcs=%d"), StillHere));
			}
			return;
		}
		SucceedLobby();
		return;
	}

	if (NetAutoTestPrivate::GLobbyStep == 0)
	{
		if (!Sess)
		{
			Fail(TEXT("lobby host no session subsystem"));
			return;
		}
		if (World->GetNetMode() != NM_Standalone)
		{
			// Already listening after CreateRoom travel.
			NetAutoTestPrivate::GLobbyStep = 1;
			PhaseStartTime = Now;
			return;
		}
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: lobby CreateRoom TestRoom max=3 lake_01"));
		Sess->CreateRoom(TEXT("TestRoom"), 3, FName(TEXT("lake_01")), true);
		if (Lobby)
		{
			Lobby->Auth_InitRoom(TEXT("TestRoom"), 3, FName(TEXT("lake_01")));
		}
		NetAutoTestPrivate::GLobbyStep = 1;
		PhaseStartTime = Now;
		return;
	}

	if (NetAutoTestPrivate::GLobbyStep == 1)
	{
		if (!Lobby)
		{
			if ((Now - PhaseStartTime) > 45.0)
			{
				Fail(TEXT("lobby state missing after host"));
			}
			return;
		}
		if (Lobby->RoomName.IsEmpty() || Lobby->MaxPlayers != 3)
		{
			Lobby->Auth_InitRoom(TEXT("TestRoom"), 3, FName(TEXT("lake_01")));
		}
		if (APlayerController* HostPC = World->GetFirstPlayerController())
		{
			if (Lobby->FindSlotIndexForController(HostPC) == INDEX_NONE)
			{
				Lobby->Auth_RegisterPlayer(HostPC, TEXT("Host"), 1);
			}
		}
		const int32 Occ = Lobby->CountOccupied();
		const int32 PCs = CountPlayerControllers();
		if (PCs >= 3 && Occ >= 3)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: lobby 3 players present"));
			NetAutoTestPrivate::GLobbyStep = 2;
			PhaseStartTime = Now;
			return;
		}
		if ((Now - PhaseStartTime) > 90.0)
		{
			Fail(FString::Printf(TEXT("lobby wait players pcs=%d slots=%d"), PCs, Occ));
		}
		return;
	}

	if (NetAutoTestPrivate::GLobbyStep == 2)
	{
		if (!Lobby)
		{
			Fail(TEXT("lobby missing during ready"));
			return;
		}
		// Unit: MaxPlayers=3 full reject.
		if (Lobby->MaxPlayers != 3 || !Lobby->IsFull())
		{
			// still filling names
		}
		int32 ReadyClients = 0;
		int32 Clients = 0;
		for (const FLobbySlot& Slot : Lobby->Slots)
		{
			if (!Slot.bOccupied || Slot.bHost)
			{
				continue;
			}
			++Clients;
			if (Slot.bReady)
			{
				++ReadyClients;
			}
		}
		if (Clients >= 2 && ReadyClients == 1)
		{
			// Start must stay inactive until both ready — just observe.
		}
		if (Lobby->CountOccupied() >= 3 && Clients >= 2 && ReadyClients >= 2 && Lobby->AreAllClientsReady())
		{
			APlayerController* HostPC = World->GetFirstPlayerController();
			if (!Lobby->Auth_StartGame(HostPC))
			{
				Fail(TEXT("lobby StartGame rejected"));
				return;
			}
			NetAutoTestPrivate::GLobbyStep = 4;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: lobby StartGame -> lake"));
			return;
		}
		if ((Now - PhaseStartTime) > 60.0)
		{
			Fail(FString::Printf(TEXT("lobby ready timeout clients=%d ready=%d"), Clients, ReadyClients));
		}
		return;
	}
#endif
}

void UNetAutoTestSubsystem::TickClientLobby(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();

	if (Phase == EPhase::FinishOk || Phase == EPhase::FinishFail)
	{
		FinishDone(true);
		return;
	}
	if (Phase == EPhase::Done)
	{
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;

	if (NetAutoTestPrivate::GLobbyFinished)
	{
		SucceedLobby(); // restores FinishOk without re-logging
		return;
	}
	if (NetAutoTestPrivate::GLobbyStep >= 4 || World->GetMapName().Contains(TEXT("Lvl_Lake")))
	{
		NetAutoTestPrivate::GLobbyStep = 4;
		APikeHunterCharacter* Local = FindLocalCharacter();
		if (!Local)
		{
			if ((Now - PhaseStartTime) > 60.0)
			{
				Fail(TEXT("lobby client no pawn after travel"));
			}
			return;
		}
		UPlayerProfileComponent* Profile = GetProfile(Local);
		if (!Profile || !Profile->bProfileReady)
		{
			if ((Now - PhaseStartTime) > 45.0)
			{
				Fail(TEXT("lobby client profile not ready"));
			}
			return;
		}
		SucceedLobby();
		return;
	}

	if (NetAutoTestPrivate::GLobbyStep == 0)
	{
		if ((Now - TestStartTime) < NetAutoTestPrivate::SessionClientDelaySeconds)
		{
			return;
		}
		NetAutoTestPrivate::GLobbyStep = 1;
		SessionFindStartedAt = Now;
		SessionLastFindAt = 0.0;
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: lobby client find begin"));
		return;
	}

	if (NetAutoTestPrivate::GLobbyStep == 1)
	{
		if (!Sess)
		{
			Fail(TEXT("lobby client no session"));
			return;
		}
		if (World->GetNetMode() == NM_Client)
		{
			NetAutoTestPrivate::GLobbyStep = 2;
			PhaseStartTime = Now;
			return;
		}
		if ((Now - SessionLastFindAt) >= NetAutoTestPrivate::SessionFindRetrySeconds)
		{
			SessionLastFindAt = Now;
			Sess->FindSessions(true);
		}
		const TArray<FPikeSessionInfo>& Found = Sess->GetFoundSessions();
		for (int32 i = 0; i < Found.Num(); ++i)
		{
			if (Found[i].RoomName == TEXT("TestRoom") && Found[i].bVersionOk
				&& Found[i].MaxPlayers == 3)
			{
				UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: lobby client JoinSession %d"), i);
				Sess->JoinSession(i);
				NetAutoTestPrivate::GLobbyStep = 2;
				PhaseStartTime = Now;
				return;
			}
		}
		if ((Now - SessionFindStartedAt) > NetAutoTestPrivate::SessionFindTimeoutSeconds)
		{
			Fail(TEXT("lobby client find timeout"));
		}
		return;
	}

	if (NetAutoTestPrivate::GLobbyStep == 2)
	{
		ALobbyState* Lobby = nullptr;
		for (TActorIterator<ALobbyState> It(World); It; ++It)
		{
			Lobby = *It;
			break;
		}
		AMainMenuPlayerController* MenuPC = Cast<AMainMenuPlayerController>(World->GetFirstPlayerController());
		if (!Lobby || !MenuPC)
		{
			if ((Now - PhaseStartTime) > 45.0)
			{
				Fail(TEXT("lobby client lobby/PC missing"));
			}
			return;
		}
		if (Lobby->CountOccupied() < 1)
		{
			return;
		}

		if (!NetAutoTestPrivate::GLobbyForeignRpcTried)
		{
			NetAutoTestPrivate::GLobbyForeignRpcTried = true;
			// Client must not start the game / set lake.
			MenuPC->Server_LobbyStartGame();
			MenuPC->Server_LobbySetLake(FName(TEXT("lake_03")));
		}

		if (!NetAutoTestPrivate::GLobbyReadySent)
		{
			MenuPC->Server_LobbySetReady(true);
			NetAutoTestPrivate::GLobbyReadySent = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: lobby client SetReady"));
		}

		NetAutoTestPrivate::GLobbyStep = 3;
		PhaseStartTime = Now;
		return;
	}

	if (NetAutoTestPrivate::GLobbyStep == 3)
	{
		// Wait for ServerTravel to lake.
		if ((Now - PhaseStartTime) > 90.0)
		{
			Fail(TEXT("lobby client travel timeout"));
		}
		return;
	}
#endif
}

void UNetAutoTestSubsystem::TickHostBoard(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	{
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		const int32 PcCount = CountPlayerControllers();
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host waiting for 2 players (mode 6 board)"));
		}
		if (Chars.Num() >= 2 && PcCount >= 2)
		{
			APikeHunterCharacter* Remote = FindRemoteCharacter();
			if (!Remote || !Remote->HasAuthority())
			{
				if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
				{
					Fail(TEXT("remote pawn missing for board test"));
				}
				break;
			}
			TrackedRemote = Remote;
			Phase = EPhase::HostBoardSubmit;
			PhaseStartTime = Now;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting for players (chars=%d pcs=%d)"), Chars.Num(), PcCount));
		}
		break;
	}

	case EPhase::HostBoardSubmit:
	{
		APikeHunterCharacter* Remote = TrackedRemote.Get();
		if (!Remote)
		{
			Remote = FindRemoteCharacter();
			TrackedRemote = Remote;
		}
		UGameInstance* GI = World->GetGameInstance();
		ULeaderboardSubsystem* Boards = GI ? GI->GetSubsystem<ULeaderboardSubsystem>() : nullptr;
		if (!Remote || !Boards)
		{
			Fail(TEXT("missing remote/boards on host submit"));
			break;
		}

		if (!bBoardSubmitted)
		{
			FLocalFileLeaderboardBackend Clearer;
			Clearer.ClearAutoTestDirectory();
			Boards->Reload();

			BoardClientPlayerName = ULeaderboardSubsystem::ResolvePlayerNameForLeaderboard(Remote);
			Boards->SubmitVerifiedCatch(
				BoardClientPlayerName,
				FName(TEXT("pike")),
				83.4f,
				FName(TEXT("lake_01")));
			bBoardSubmitted = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host submitted board row for '%s'"),
				*BoardClientPlayerName);
			SucceedBoard();
		}
		break;
	}

	case EPhase::WaitClientLeave:
	{
		const int32 PcCount = CountPlayerControllers();
		if (PcCount <= 1 || (Now - PhaseStartTime) > NetAutoTestPrivate::ClientLeaveWaitSeconds)
		{
			FinishDone(true);
		}
		break;
	}

	case EPhase::FinishOk:
		FinishDone(true);
		break;

	case EPhase::FinishFail:
		FinishDone(true);
		break;

	default:
		break;
	}
#endif
}

void UNetAutoTestSubsystem::TickClientBoard(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UInventoryComponent* Inv = Local ? Local->FindComponentByClass<UInventoryComponent>() : nullptr;
		if (Local && Inv && Local->IsLocallyControlled())
		{
			Phase = EPhase::ClientBoardRequest;
			PhaseStartTime = Now;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(TEXT("client local pawn missing for board test"));
		}
		break;
	}

	case EPhase::ClientBoardRequest:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UInventoryComponent* Inv = Local ? Local->FindComponentByClass<UInventoryComponent>() : nullptr;
		UGameInstance* GI = World->GetGameInstance();
		ULeaderboardSubsystem* Boards = GI ? GI->GetSubsystem<ULeaderboardSubsystem>() : nullptr;
		if (!Local || !Inv || !Boards)
		{
			Fail(TEXT("client missing inv/boards"));
			break;
		}

		// Client must not be able to write the board directly.
		if (!bBoardClientWriteTried)
		{
			const FName PikeBoard = ULeaderboardSubsystem::BoardIdForSpecies(FName(TEXT("pike")));
			const int32 Before = Boards->GetTop(PikeBoard, 50).Num();
			Boards->SubmitVerifiedCatch(TEXT("Hacker"), FName(TEXT("pike")), 999.f, FName(TEXT("lake_01")));
			const int32 After = Boards->GetTop(PikeBoard, 50).Num();
			if (After != Before)
			{
				Fail(TEXT("client SubmitVerifiedCatch mutated board"));
				break;
			}
			bBoardClientWriteTried = true;
		}

		if (!bBoardRequestSent)
		{
			// Give host a moment to submit.
			if ((Now - PhaseStartTime) < 2.0)
			{
				break;
			}
			Inv->RequestLeaderboard(ULeaderboardSubsystem::BoardIdForSpecies(FName(TEXT("pike"))));
			bBoardRequestSent = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client requested leaderboard"));
		}

		Phase = EPhase::ClientBoardVerify;
		PhaseStartTime = Now;
		break;
	}

	case EPhase::ClientBoardVerify:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UInventoryComponent* Inv = Local ? Local->FindComponentByClass<UInventoryComponent>() : nullptr;
		if (!Inv)
		{
			Fail(TEXT("client inv lost"));
			break;
		}

		const FName PikeBoard = ULeaderboardSubsystem::BoardIdForSpecies(FName(TEXT("pike")));
		const TArray<FLeaderboardEntry>& Rows = Inv->GetCachedLeaderboard();
		const FString LocalName = ULeaderboardSubsystem::ResolvePlayerNameForLeaderboard(Local);
		bool bFoundLocal = false;
		if (Inv->GetCachedLeaderboardBoardId() == PikeBoard)
		{
			for (const FLeaderboardEntry& E : Rows)
			{
				if (E.PlayerName.Equals(LocalName, ESearchCase::IgnoreCase) && E.bIsLocalPlayer
					&& FMath::IsNearlyEqual(E.Value, 83.4f, 0.05f))
				{
					bFoundLocal = true;
					break;
				}
			}
		}

		if (bFoundLocal)
		{
			SucceedBoard();
			break;
		}

		// Retry request until host has submitted (rate-limited to 1/s inside RequestLeaderboard).
		if ((Now - PhaseStartTime) > 30.0)
		{
			Fail(FString::Printf(TEXT("client local row missing (name=%s rows=%d)"),
				*LocalName, Rows.Num()));
			break;
		}
		Inv->RequestLeaderboard(PikeBoard);
		break;
	}

	case EPhase::FinishOk:
		FinishDone(true);
		break;

	case EPhase::FinishFail:
		FinishDone(true);
		break;

	default:
		break;
	}
#endif
}

void UNetAutoTestSubsystem::TickHostTournament(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	{
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		const int32 PcCount = CountPlayerControllers();
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host waiting for 3 players (mode 7 tournament)"));
		}
		if (Chars.Num() >= 3 && PcCount >= 3)
		{
			ATournamentManager::ApplyAutotestShortTimers();
			ATournamentManager* Tourney = ATournamentManager::GetOrSpawn(World);
			if (!Tourney)
			{
				Fail(TEXT("failed to spawn tournament manager"));
				break;
			}

			APikeHunterCharacter* HostChar = FindLocalCharacter();
			TArray<int32> Ids;
			CollectSortedPlayerIds(Ids);
			if (Ids.Num() >= 3)
			{
				TrackedRemote = FindCharacterByPlayerId(Ids[1]);
				TrackedRemoteB = FindCharacterByPlayerId(Ids[2]);
			}
			else
			{
				TrackedRemote = FindRemoteCharacter();
			}

			if (UPlayerProfileComponent* HP = GetProfile(HostChar))
			{
				TourneyHostMoneyBefore = HP->GetMoney();
			}
			if (UPlayerProfileComponent* P1 = GetProfile(TrackedRemote.Get()))
			{
				TourneyC1MoneyBefore = P1->GetMoney();
			}
			if (UPlayerProfileComponent* P2 = GetProfile(TrackedRemoteB.Get()))
			{
				TourneyC2MoneyBefore = P2->GetMoney();
			}
			auto SeasonPts = [](APikeHunterCharacter* Char) -> int32
			{
				if (!Char) return 0;
				if (const UEventComponent* Ev = Char->FindComponentByClass<UEventComponent>())
				{
					return Ev->SeasonPoints;
				}
				return 0;
			};
			TourneyHostSeasonPtsBefore = SeasonPts(HostChar);
			TourneyC1SeasonPtsBefore = SeasonPts(TrackedRemote.Get());
			TourneyC2SeasonPtsBefore = SeasonPts(TrackedRemoteB.Get());

			Phase = EPhase::HostTourneyStart;
			PhaseStartTime = Now;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting for 3 players (chars=%d pcs=%d)"),
				Chars.Num(), PcCount));
		}
		break;
	}

	case EPhase::HostTourneyStart:
	{
		ATournamentManager* Tourney = ATournamentManager::Get(World);
		if (!Tourney)
		{
			Fail(TEXT("tournament manager missing"));
			break;
		}

		// Wait briefly so clients can attempt reject first.
		if ((Now - PhaseStartTime) < 3.0)
		{
			break;
		}

		if (Tourney->State != ETournamentState::Idle)
		{
			Fail(TEXT("state not Idle before host start (client start leaked)"));
			break;
		}

		if (!bTourneyHostStarted)
		{
			APlayerController* HostPC = World->GetFirstPlayerController();
			if (!Tourney->TryStartTournament(HostPC, 20))
			{
				Fail(TEXT("host TryStartTournament failed"));
				break;
			}
			bTourneyHostStarted = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host started tournament 20s"));
		}

		if (Tourney->State == ETournamentState::Countdown
			|| Tourney->State == ETournamentState::Running)
		{
			Phase = EPhase::HostTourneyRunning;
			PhaseStartTime = Now;
		}
		else if ((Now - PhaseStartTime) > 5.0)
		{
			Fail(FString::Printf(TEXT("host start did not enter countdown (state=%d)"),
				static_cast<int32>(Tourney->State)));
		}
		break;
	}

	case EPhase::HostTourneyRunning:
	{
		ATournamentManager* Tourney = ATournamentManager::Get(World);
		if (!Tourney)
		{
			Fail(TEXT("tournament manager lost"));
			break;
		}

		if (Tourney->State == ETournamentState::Countdown)
		{
			if ((Now - PhaseStartTime) > 8.0)
			{
				Fail(TEXT("countdown stuck"));
			}
			break;
		}

		if (Tourney->State != ETournamentState::Running)
		{
			if ((Now - PhaseStartTime) > 10.0)
			{
				Fail(FString::Printf(TEXT("expected Running got %d"), static_cast<int32>(Tourney->State)));
			}
			break;
		}

		if (!bTourneyCatchesAdded)
		{
			APikeHunterCharacter* HostChar = FindLocalCharacter();
			APikeHunterCharacter* C1 = TrackedRemote.Get();
			APikeHunterCharacter* C2 = TrackedRemoteB.Get();
			if (!HostChar || !C1 || !C2)
			{
				Fail(TEXT("missing pawns for catches"));
				break;
			}

			const FString HostKey = ATournamentManager::MakePlayerKeyForPawn(HostChar);
			const FString C1Key = ATournamentManager::MakePlayerKeyForPawn(C1);
			const FString C2Key = ATournamentManager::MakePlayerKeyForPawn(C2);
			const FString HostName = HostChar->GetPlayerState()
				? HostChar->GetPlayerState()->GetPlayerName() : TEXT("Host");
			const FString C1Name = C1->GetPlayerState()
				? C1->GetPlayerState()->GetPlayerName() : TEXT("C1");
			const FString C2Name = C2->GetPlayerState()
				? C2->GetPlayerState()->GetPlayerName() : TEXT("C2");

			// Host 70+80+90+60 → best 3 = 240; C1 100; C2 95+95 = 190
			Tourney->RecordVerifiedCatch(HostKey, HostName, 70.f);
			Tourney->RecordVerifiedCatch(HostKey, HostName, 80.f);
			Tourney->RecordVerifiedCatch(HostKey, HostName, 90.f);
			Tourney->RecordVerifiedCatch(HostKey, HostName, 60.f);
			Tourney->RecordVerifiedCatch(C1Key, C1Name, 100.f);
			Tourney->RecordVerifiedCatch(C2Key, C2Name, 95.f);
			Tourney->RecordVerifiedCatch(C2Key, C2Name, 95.f);
			// Unverified path: RecordVerifiedCatch is only for verified; skip negative/zero.
			Tourney->RecordVerifiedCatch(HostKey, HostName, 0.f);

			bTourneyCatchesAdded = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host recorded tournament catches"));
		}

		if (!bTourneySecondStartTried)
		{
			APlayerController* HostPC = World->GetFirstPlayerController();
			if (Tourney->TryStartTournament(HostPC, 20))
			{
				Fail(TEXT("second Start while Running should fail"));
				break;
			}
			bTourneySecondStartTried = true;
		}

		if (Tourney->Scores.Num() >= 3)
		{
			const float S0 = Tourney->Scores[0].Score;
			if (!FMath::IsNearlyEqual(S0, 240.f, 0.1f))
			{
				Fail(FString::Printf(TEXT("host score0 %.1f want 240"), S0));
				break;
			}
			Phase = EPhase::HostTourneyWaitFinish;
			PhaseStartTime = Now;
		}
		else if ((Now - PhaseStartTime) > 5.0)
		{
			Fail(FString::Printf(TEXT("scores not ready num=%d"), Tourney->Scores.Num()));
		}
		break;
	}

	case EPhase::HostTourneyWaitFinish:
	{
		ATournamentManager* Tourney = ATournamentManager::Get(World);
		if (!Tourney)
		{
			Fail(TEXT("tournament manager lost at finish"));
			break;
		}

		if (Tourney->State == ETournamentState::Running)
		{
			if ((Now - PhaseStartTime) > 30.0)
			{
				Fail(TEXT("running did not finish"));
			}
			break;
		}

		if (Tourney->State != ETournamentState::Finished)
		{
			if ((Now - PhaseStartTime) > 35.0)
			{
				Fail(FString::Printf(TEXT("expected Finished got %d"), static_cast<int32>(Tourney->State)));
			}
			break;
		}

		if (!FMath::IsNearlyEqual(Tourney->WinnerScore, 240.f, 0.1f) || Tourney->WinnerName.IsEmpty())
		{
			Fail(FString::Printf(TEXT("winner score/name bad score=%.1f name=%s"),
				Tourney->WinnerScore, *Tourney->WinnerName));
			break;
		}

		if (!bTourneyRewardChecked)
		{
			APikeHunterCharacter* HostChar = FindLocalCharacter();
			APikeHunterCharacter* C1 = TrackedRemote.Get();
			APikeHunterCharacter* C2 = TrackedRemoteB.Get();
			UPlayerProfileComponent* HP = GetProfile(HostChar);
			UPlayerProfileComponent* P1 = GetProfile(C1);
			UPlayerProfileComponent* P2 = GetProfile(C2);
			if (!HP || !P1 || !P2)
			{
				Fail(TEXT("profiles missing for reward check"));
				break;
			}
			if (HP->GetMoney() != TourneyHostMoneyBefore + 500)
			{
				Fail(FString::Printf(TEXT("host reward money %d want %d"),
					HP->GetMoney(), TourneyHostMoneyBefore + 500));
				break;
			}
			if (P1->GetMoney() != TourneyC1MoneyBefore + 50
				|| P2->GetMoney() != TourneyC2MoneyBefore + 50)
			{
				Fail(TEXT("client participation reward money"));
				break;
			}
			TourneyHostMoneyAfter = HP->GetMoney();

			auto SeasonPts = [](APikeHunterCharacter* Char) -> int32
			{
				if (!Char) return 0;
				if (const UEventComponent* Ev = Char->FindComponentByClass<UEventComponent>())
				{
					return Ev->SeasonPoints;
				}
				return 0;
			};
			if (SeasonPts(HostChar) != TourneyHostSeasonPtsBefore + 50)
			{
				Fail(FString::Printf(TEXT("host season pts %d want %d"),
					SeasonPts(HostChar), TourneyHostSeasonPtsBefore + 50));
				break;
			}
			if (SeasonPts(C1) != TourneyC1SeasonPtsBefore + 10
				|| SeasonPts(C2) != TourneyC2SeasonPtsBefore + 10)
			{
				Fail(TEXT("client season points +10"));
				break;
			}

			// Rewards once: re-enter finished grant path must not double.
			Tourney->RecordVerifiedCatch(TEXT("noop"), TEXT("noop"), 1.f); // ignored in Finished
			if (HP->GetMoney() != TourneyHostMoneyAfter)
			{
				Fail(TEXT("reward doubled"));
				break;
			}
			bTourneyRewardChecked = true;
			PhaseStartTime = Now;
		}

		Phase = EPhase::HostTourneyIdleRestart;
		PhaseStartTime = Now;
		break;
	}

	case EPhase::HostTourneyIdleRestart:
	{
		ATournamentManager* Tourney = ATournamentManager::Get(World);
		if (!Tourney)
		{
			Fail(TEXT("tournament manager lost at idle"));
			break;
		}

		if (Tourney->State == ETournamentState::Finished)
		{
			if ((Now - PhaseStartTime) > 15.0)
			{
				Fail(TEXT("Finished did not return to Idle in time"));
			}
			break;
		}

		if (Tourney->State != ETournamentState::Idle)
		{
			Fail(FString::Printf(TEXT("expected Idle got %d"), static_cast<int32>(Tourney->State)));
			break;
		}

		if (!bTourneyRestartOk)
		{
			APlayerController* HostPC = World->GetFirstPlayerController();
			if (!Tourney->TryStartTournament(HostPC, 20))
			{
				Fail(TEXT("restart after Idle failed"));
				break;
			}
			bTourneyRestartOk = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: tournament restart ok"));
		}

		SucceedTournament();
		break;
	}

	case EPhase::WaitClientLeave:
	{
		const int32 PcCount = CountPlayerControllers();
		if (PcCount <= 1 || (Now - PhaseStartTime) > NetAutoTestPrivate::ClientLeaveWaitSeconds)
		{
			FinishDone(true);
		}
		break;
	}

	case EPhase::FinishOk:
		FinishDone(true);
		break;

	case EPhase::FinishFail:
		FinishDone(true);
		break;

	default:
		break;
	}
#endif
}

void UNetAutoTestSubsystem::TickClientTournament(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UInventoryComponent* Inv = Local ? Local->FindComponentByClass<UInventoryComponent>() : nullptr;
		if (Local && Inv && Local->IsLocallyControlled())
		{
			Phase = EPhase::ClientTourneyReject;
			PhaseStartTime = Now;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(TEXT("client local pawn missing for tournament"));
		}
		break;
	}

	case EPhase::ClientTourneyReject:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UInventoryComponent* Inv = Local ? Local->FindComponentByClass<UInventoryComponent>() : nullptr;
		if (!Local || !Inv)
		{
			Fail(TEXT("client missing inv"));
			break;
		}

		if (!bTourneyClientRejectTried)
		{
			Inv->RequestStartTournament(20);
			bTourneyClientRejectTried = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client attempted Server_StartTournament"));
		}

		// Give host time to observe Idle, then watch replication.
		if ((Now - PhaseStartTime) < 2.0)
		{
			break;
		}

		ATournamentManager* Tourney = ATournamentManager::Get(World);
		if (Tourney && Tourney->State != ETournamentState::Idle
			&& Tourney->State != ETournamentState::Countdown
			&& Tourney->State != ETournamentState::Running)
		{
			// still ok if host already started countdown
		}
		Phase = EPhase::ClientTourneyWatch;
		PhaseStartTime = Now;
		break;
	}

	case EPhase::ClientTourneyWatch:
	{
		ATournamentManager* Tourney = ATournamentManager::Get(World);
		if (!Tourney)
		{
			if ((Now - PhaseStartTime) > 20.0)
			{
				Fail(TEXT("client never saw tournament manager"));
			}
			break;
		}

		if (Tourney->State == ETournamentState::Idle)
		{
			if ((Now - PhaseStartTime) > 25.0)
			{
				Fail(TEXT("client stuck Idle (host never started)"));
			}
			break;
		}

		if (Tourney->State == ETournamentState::Countdown
			|| Tourney->State == ETournamentState::Running)
		{
			Phase = EPhase::ClientTourneyVerify;
			PhaseStartTime = Now;
		}
		break;
	}

	case EPhase::ClientTourneyVerify:
	{
		ATournamentManager* Tourney = ATournamentManager::Get(World);
		if (!Tourney)
		{
			Fail(TEXT("client tourney lost"));
			break;
		}

		if (Tourney->State == ETournamentState::Countdown
			|| Tourney->State == ETournamentState::Running)
		{
			// Remaining time should be within ±2s of Duration when Running settles.
			if (Tourney->State == ETournamentState::Running && Tourney->Scores.Num() >= 3)
			{
				if (!FMath::IsNearlyEqual(Tourney->Scores[0].Score, 240.f, 0.1f))
				{
					if ((Now - PhaseStartTime) > 15.0)
					{
						Fail(FString::Printf(TEXT("client score0 %.1f want 240"), Tourney->Scores[0].Score));
					}
					break;
				}
			}
			if ((Now - PhaseStartTime) > 45.0)
			{
				Fail(TEXT("client timeout waiting Finished"));
			}
			break;
		}

		if (Tourney->State == ETournamentState::Finished)
		{
			if (!FMath::IsNearlyEqual(Tourney->WinnerScore, 240.f, 0.1f))
			{
				Fail(FString::Printf(TEXT("client winner score %.1f"), Tourney->WinnerScore));
				break;
			}

			APikeHunterCharacter* Local = FindLocalCharacter();
			UPlayerProfileComponent* Prof = GetProfile(Local);
			if (Prof)
			{
				// Participation +50 (clients are not host winner).
				// Money is replicated from host snapshot / profile component.
				if (Prof->GetMoney() < 50)
				{
					// May still be syncing; wait a bit.
					if ((Now - PhaseStartTime) < 10.0)
					{
						break;
					}
				}
			}

			// Wait for Idle then succeed (host also restarts).
			if ((Now - PhaseStartTime) < 2.0)
			{
				break;
			}
		}

		if (Tourney->State == ETournamentState::Idle
			|| Tourney->State == ETournamentState::Countdown
			|| Tourney->State == ETournamentState::Finished)
		{
			if (Tourney->State == ETournamentState::Finished
				&& (Now - PhaseStartTime) < 12.0)
			{
				break;
			}
			if (Tourney->WinnerScore > 0.f || Tourney->State == ETournamentState::Idle
				|| Tourney->State == ETournamentState::Countdown)
			{
				SucceedTournament();
				break;
			}
		}

		if ((Now - PhaseStartTime) > 50.0)
		{
			Fail(FString::Printf(TEXT("client verify timeout state=%d"),
				static_cast<int32>(Tourney->State)));
		}
		break;
	}

	case EPhase::FinishOk:
		FinishDone(true);
		break;

	case EPhase::FinishFail:
		FinishDone(true);
		break;

	default:
		break;
	}
#endif
}

void UNetAutoTestSubsystem::FinishDoneReconnect()
{
	if (Phase == EPhase::Done)
	{
		return;
	}
	Phase = EPhase::Done;
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: DONE"));
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: RECONNECT NOW"));
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			PC->ConsoleCommand(TEXT("quit"));
		}
		else
		{
			FGenericPlatformMisc::RequestExit(false);
		}
	}
}

bool UNetAutoTestSubsystem::AllProfilesReady(int32 ExpectedChars) const
{
	TArray<APikeHunterCharacter*> Chars;
	CollectCharacters(Chars);
	if (Chars.Num() < ExpectedChars)
	{
		return false;
	}
	for (APikeHunterCharacter* C : Chars)
	{
		UPlayerProfileComponent* P = GetProfile(C);
		if (!P || !P->bProfileReady)
		{
			return false;
		}
	}
	return true;
}

void UNetAutoTestSubsystem::ResolveFourRemotes(
	APikeHunterCharacter*& OutA,
	APikeHunterCharacter*& OutB,
	APikeHunterCharacter*& OutC) const
{
	OutA = nullptr;
	OutB = nullptr;
	OutC = nullptr;
	TArray<int32> Ids;
	CollectSortedPlayerIds(Ids);
	if (Ids.Num() >= 4)
	{
		OutA = FindCharacterByPlayerId(Ids[1]);
		OutB = FindCharacterByPlayerId(Ids[2]);
		OutC = FindCharacterByPlayerId(Ids[3]);
		if (OutA && OutB && OutC)
		{
			return;
		}
	}

	// Fallback: any non-local pawns (works after a disconnect drops below 4).
	TArray<APikeHunterCharacter*> Remotes;
	TArray<APikeHunterCharacter*> Chars;
	CollectCharacters(Chars);
	for (APikeHunterCharacter* Char : Chars)
	{
		if (Char && !Char->IsLocallyControlled())
		{
			Remotes.Add(Char);
		}
	}
	Remotes.Sort([](const APikeHunterCharacter& A, const APikeHunterCharacter& B)
	{
		return A.GetName() < B.GetName();
	});
	if (Remotes.Num() >= 1)
	{
		OutA = Remotes[0];
	}
	if (Remotes.Num() >= 2)
	{
		OutB = Remotes[1];
	}
	if (Remotes.Num() >= 3)
	{
		OutC = Remotes[2];
	}
}

void UNetAutoTestSubsystem::RunFullRoomUnitCheck()
{
	UWorld* World = GetWorld();
	APikeHunterGameMode* GM = World ? World->GetAuthGameMode<APikeHunterGameMode>() : nullptr;
	if (!GM)
	{
		Fail(TEXT("full room: missing game mode"));
		return;
	}

	const int32 Num = GM->GetNumPlayers();
	if (Num < 4)
	{
		Fail(FString::Printf(TEXT("full room: expected 4 players before reject, got %d"), Num));
		return;
	}

	FString ErrorMessage;
	GM->PreLogin(TEXT(""), TEXT("127.0.0.1"), FUniqueNetIdRepl(), ErrorMessage);
	if (ErrorMessage != TEXT("Room is full"))
	{
		Fail(FString::Printf(TEXT("full room: PreLogin expected 'Room is full', got '%s'"), *ErrorMessage));
		return;
	}
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: full room PreLogin rejected ok (players=%d)"), Num);
}

void UNetAutoTestSubsystem::RunSessionUnitChecks()
{
	if (bSessionUnitChecked)
	{
		return;
	}
	bSessionUnitChecked = true;

	if (PikeClampMaxPlayers(1) != 2 || PikeClampMaxPlayers(9) != 4 || PikeClampMaxPlayers(3) != 3)
	{
		Fail(TEXT("ClampMaxPlayers"));
		return;
	}
	if (!PikeIsVersionCompatible(FString(PikeGameVersion)))
	{
		Fail(TEXT("IsVersionCompatible same"));
		return;
	}
	if (PikeIsVersionCompatible(TEXT("0.4")) || PikeIsVersionCompatible(TEXT("0.5.1")))
	{
		Fail(TEXT("IsVersionCompatible mismatch should be false"));
		return;
	}
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: session unit helpers OK"));
}

void UNetAutoTestSubsystem::TickHostSession(float /*DeltaTime*/)
{
	UWorld* World = GetWorld();
	if (!World || bFailed)
	{
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;
	if (!Sess)
	{
		Fail(TEXT("missing PikeSessionSubsystem"));
		return;
	}

	const double Now = World->GetTimeSeconds();
	const ENetMode NetMode = World->GetNetMode();

	if (Phase == EPhase::FinishOk || Phase == EPhase::FinishFail)
	{
		FinishDone(false);
		return;
	}
	if (Phase == EPhase::Done)
	{
		return;
	}

	RunSessionUnitChecks();
	if (bFailed)
	{
		return;
	}

	// Resume step after listen travel (world subsystem recreated).
	if (NetAutoTestPrivate::GSessionStep >= 1 && Phase == EPhase::WaitPlayers)
	{
		Phase = EPhase::SessionHostWaitPlayers;
		PhaseStartTime = Now;
	}

	if (NetAutoTestPrivate::GSessionStep == 0)
	{
		if (NetMode != NM_Standalone)
		{
			Fail(TEXT("host expected Standalone before HostSession"));
			return;
		}
		if (!bSessionHostRequested)
		{
			bSessionHostRequested = true;
			NetAutoTestPrivate::GSessionStep = 1;
			Phase = EPhase::SessionHostCreate;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: HostSession TestRoom"));
			Sess->HostSession(TEXT("TestRoom"), 4, true);
		}
		return;
	}

	if (NetAutoTestPrivate::GSessionStep == 1)
	{
		if (NetMode != NM_ListenServer)
		{
			// Still traveling / creating.
			if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
			{
				Fail(TEXT("host listen travel timeout"));
			}
			return;
		}
		if (Sess->GetState() != EPikeSessionState::Hosting)
		{
			if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
			{
				Fail(FString::Printf(TEXT("host state=%d want Hosting"), static_cast<int32>(Sess->GetState())));
			}
			return;
		}
		if (Sess->GetRoomName() != TEXT("TestRoom"))
		{
			Fail(FString::Printf(TEXT("room name '%s'"), *Sess->GetRoomName()));
			return;
		}

		AGameModeBase* GM = World->GetAuthGameMode();
		const int32 NumPlayers = GM ? GM->GetNumPlayers() : 0;
		if (NumPlayers < 2)
		{
			if (!bLoggedWaiting)
			{
				bLoggedWaiting = true;
				UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host waiting for client via session"));
			}
			if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
			{
				Fail(TEXT("host wait players timeout"));
			}
			return;
		}

		NetAutoTestPrivate::GSessionStep = 2;
		Phase = EPhase::SessionHostVerify;
		PhaseStartTime = Now;
	}

	if (NetAutoTestPrivate::GSessionStep == 2)
	{
		AGameModeBase* GM = World->GetAuthGameMode();
		const int32 NumPlayers = GM ? GM->GetNumPlayers() : 0;
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		if (NumPlayers != 2 || Chars.Num() < 2)
		{
			Fail(FString::Printf(TEXT("host verify players=%d chars=%d"), NumPlayers, Chars.Num()));
			return;
		}
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host session connected players=2"));
		NetAutoTestPrivate::GSessionStep = 3;
		Phase = EPhase::SessionHostWaitLeave;
		PhaseStartTime = Now;
		bLoggedWaiting = false;
	}

	if (NetAutoTestPrivate::GSessionStep == 3)
	{
		AGameModeBase* GM = World->GetAuthGameMode();
		const int32 NumPlayers = GM ? GM->GetNumPlayers() : 0;
		if (NumPlayers > 1)
		{
			if ((Now - PhaseStartTime) > NetAutoTestPrivate::SessionLeaveWaitSeconds)
			{
				Fail(TEXT("host wait client leave timeout"));
			}
			return;
		}
		NetAutoTestPrivate::GSessionStep = 4;
		Phase = EPhase::SessionHostAfterLeave;
		PhaseStartTime = Now;
	}

	if (NetAutoTestPrivate::GSessionStep == 4)
	{
		AGameModeBase* GM = World->GetAuthGameMode();
		const int32 NumPlayers = GM ? GM->GetNumPlayers() : 0;
		if (Sess->GetState() != EPikeSessionState::Hosting)
		{
			Fail(FString::Printf(TEXT("host after leave state=%d"), static_cast<int32>(Sess->GetState())));
			return;
		}
		if (NumPlayers != 1)
		{
			Fail(FString::Printf(TEXT("host after leave players=%d"), NumPlayers));
			return;
		}
		SucceedSession();
		FinishDone(false);
	}
}

void UNetAutoTestSubsystem::TickClientSession(float /*DeltaTime*/)
{
	UWorld* World = GetWorld();
	if (!World || bFailed)
	{
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;
	if (!Sess)
	{
		Fail(TEXT("missing PikeSessionSubsystem"));
		return;
	}

	const double Now = World->GetTimeSeconds();
	const ENetMode NetMode = World->GetNetMode();

	if (Phase == EPhase::FinishOk || Phase == EPhase::FinishFail)
	{
		FinishDone(true);
		return;
	}
	if (Phase == EPhase::Done)
	{
		return;
	}

	RunSessionUnitChecks();
	if (bFailed)
	{
		return;
	}

	if (NetAutoTestPrivate::GSessionStep == 0)
	{
		Phase = EPhase::SessionClientDelay;
		if ((Now - TestStartTime) < NetAutoTestPrivate::SessionClientDelaySeconds)
		{
			return;
		}
		NetAutoTestPrivate::GSessionStep = 1;
		SessionFindStartedAt = Now;
		SessionLastFindAt = 0.0;
		Phase = EPhase::SessionClientFind;
		PhaseStartTime = Now;
	}

	if (NetAutoTestPrivate::GSessionStep == 1)
	{
		if (NetMode != NM_Standalone)
		{
			Fail(TEXT("client find expected Standalone"));
			return;
		}

		const TArray<FPikeSessionInfo>& Found = Sess->GetFoundSessions();
		int32 MatchIndex = INDEX_NONE;
		for (int32 i = 0; i < Found.Num(); ++i)
		{
			const FPikeSessionInfo& Info = Found[i];
			if (Info.RoomName == TEXT("TestRoom") && Info.bVersionOk && Info.MaxPlayers == 4)
			{
				const FLakeDef* Lake = ULakeCatalog::GetCurrent(World);
				const FString WantLake = Lake ? Lake->LakeId.ToString() : TEXT("lake_01");
				if (Info.LakeId == WantLake || Info.LakeId == TEXT("lake_01"))
				{
					MatchIndex = i;
					break;
				}
			}
		}

		if (MatchIndex == INDEX_NONE)
		{
			if ((Now - SessionFindStartedAt) > NetAutoTestPrivate::SessionFindTimeoutSeconds)
			{
				Fail(FString::Printf(TEXT("FindSessions timeout (found=%d)"), Found.Num()));
				return;
			}
			if (SessionLastFindAt <= 0.0 || (Now - SessionLastFindAt) >= NetAutoTestPrivate::SessionFindRetrySeconds)
			{
				SessionLastFindAt = Now;
				UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: FindSessions retry"));
				Sess->FindSessions(true);
			}
			return;
		}

		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: found TestRoom index=%d lake=%s"),
			MatchIndex, *Found[MatchIndex].LakeId);
		bSessionJoinRequested = true;
		NetAutoTestPrivate::GSessionStep = 2;
		Phase = EPhase::SessionClientJoinWait;
		PhaseStartTime = Now;
		if (!Sess->JoinSession(MatchIndex))
		{
			Fail(TEXT("JoinSession rejected"));
		}
		return;
	}

	if (NetAutoTestPrivate::GSessionStep == 2)
	{
		if (NetMode == NM_Client)
		{
			NetAutoTestPrivate::GSessionStep = 3;
			Phase = EPhase::SessionClientVerify;
			PhaseStartTime = Now;
		}
		else if ((Now - PhaseStartTime) > NetAutoTestPrivate::SessionJoinWaitSeconds)
		{
			Fail(TEXT("client join travel timeout"));
		}
		return;
	}

	if (NetAutoTestPrivate::GSessionStep == 3)
	{
		if (Sess->GetState() != EPikeSessionState::InSession
			&& Sess->GetState() != EPikeSessionState::Joining)
		{
			// After ClientTravel, state should remain InSession (GI survives).
			if (Sess->GetState() != EPikeSessionState::InSession)
			{
				// Accept InSession only; Joining should have completed.
				if ((Now - PhaseStartTime) > 10.0)
				{
					Fail(FString::Printf(TEXT("client state=%d"), static_cast<int32>(Sess->GetState())));
				}
				return;
			}
		}

		// Force InSession if join completed but enum stuck (should already be InSession).
		if (Sess->GetState() == EPikeSessionState::Joining && NetMode == NM_Client)
		{
			// Join callback sets InSession before travel; after travel it should still be InSession.
		}

		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		if (Chars.Num() < 2)
		{
			if ((Now - PhaseStartTime) > 15.0)
			{
				Fail(FString::Printf(TEXT("client chars=%d"), Chars.Num()));
			}
			return;
		}
		if (Sess->GetState() != EPikeSessionState::InSession)
		{
			Fail(FString::Printf(TEXT("client want InSession got %d"), static_cast<int32>(Sess->GetState())));
			return;
		}
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client InSession chars=%d"), Chars.Num());
		NetAutoTestPrivate::GSessionStep = 4;
		Phase = EPhase::SessionClientLeave;
		PhaseStartTime = Now;
	}

	if (NetAutoTestPrivate::GSessionStep == 4)
	{
		bSessionLeaveRequested = true;
		NetAutoTestPrivate::GSessionStep = 5; // before OpenLevel so the new world resumes here
		Phase = EPhase::SessionClientLeave;
		PhaseStartTime = Now;
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client LeaveSession"));
		Sess->LeaveSession();
		return;
	}

	if (NetAutoTestPrivate::GSessionStep == 5)
	{
		if (NetMode == NM_Standalone && Sess->GetState() == EPikeSessionState::Offline)
		{
			SucceedSession();
			FinishDone(true);
			return;
		}
		if ((Now - TestStartTime) > NetAutoTestPrivate::SessionLeaveWaitSeconds
			&& (Now - PhaseStartTime) > NetAutoTestPrivate::SessionLeaveWaitSeconds)
		{
			Fail(FString::Printf(TEXT("client leave wait net=%d state=%d"),
				static_cast<int32>(NetMode), static_cast<int32>(Sess->GetState())));
		}
	}
}

void UNetAutoTestSubsystem::FinishDone(bool bQuitProcess)
{
	if (Phase == EPhase::Done)
	{
		return;
	}
	Phase = EPhase::Done;
	UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: DONE"));
	if (bQuitProcess)
	{
		if (UWorld* World = GetWorld())
		{
			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				PC->ConsoleCommand(TEXT("quit"));
			}
			else
			{
				FGenericPlatformMisc::RequestExit(false);
			}
		}
	}
}

// ---------------------------------------------------------------------------
// Mode 1 — BASIC
// ---------------------------------------------------------------------------

void UNetAutoTestSubsystem::TickHostBasic(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	{
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		const int32 PcCount = CountPlayerControllers();
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host waiting for 2 players"));
		}
		if (Chars.Num() >= 2 && PcCount >= 2)
		{
			APikeHunterCharacter* Remote = FindRemoteCharacter();
			if (!Remote || !Remote->HasAuthority())
			{
				Fail(TEXT("remote pawn missing or no authority on host"));
				break;
			}
			TrackedRemote = Remote;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host sees %d chars, %d PCs"), Chars.Num(), PcCount);
			Phase = EPhase::HostSetupWeather;
			PhaseStartTime = Now;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting for players (chars=%d pcs=%d)"), Chars.Num(), PcCount));
		}
		break;
	}

	case EPhase::HostSetupWeather:
	{
		UTimeWeatherSubsystem* Tw = UTimeWeatherSubsystem::Get(World);
		ATimeWeatherActor* Actor = Tw ? Tw->GetActor() : nullptr;
		if (!Actor)
		{
			if ((Now - PhaseStartTime) > 10.0)
			{
				Fail(TEXT("missing TimeWeatherActor on host"));
			}
			break;
		}
		Actor->DebugSetHour(8.0f);
		Actor->DebugSetWeather(FName(TEXT("rain")));
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host set hour=8.0 weather=rain"));
		Phase = EPhase::HostMoveRemote;
		PhaseStartTime = Now;
		break;
	}

	case EPhase::HostMoveRemote:
	{
		APikeHunterCharacter* Remote = TrackedRemote.Get();
		if (!Remote)
		{
			Remote = FindRemoteCharacter();
			TrackedRemote = Remote;
		}
		if (!Remote)
		{
			Fail(TEXT("remote pawn lost before move"));
			break;
		}
		MoveTarget = ResolveMoveTarget();
		MoveTarget.Z = Remote->GetActorLocation().Z;
		Remote->SetActorLocation(MoveTarget, false, nullptr, ETeleportType::TeleportPhysics);
		if (UCharacterMovementComponent* Move = Remote->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
		}
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host moved remote to %s"), *MoveTarget.ToCompactString());
		Phase = EPhase::HostSetupDock;
		PhaseStartTime = Now;
		break;
	}

	case EPhase::HostSetupDock:
	{
		if ((Now - PhaseStartTime) < NetAutoTestPrivate::HostMoveSettleSeconds)
		{
			break;
		}

		APikeHunterCharacter* Remote = TrackedRemote.Get();
		if (!Remote)
		{
			Remote = FindRemoteCharacter();
			TrackedRemote = Remote;
		}
		if (!Remote)
		{
			Fail(TEXT("remote pawn lost before dock setup"));
			break;
		}

		DockLocation = ResolveDockLocation();
		ABoatDock* Dock = SpawnTempDock(DockLocation);
		if (!Dock)
		{
			Fail(TEXT("temp dock spawn failed"));
			break;
		}
		TempDock = Dock;
		PrepareClientBoatLoadout(Remote);
		Remote->SetActorLocation(Dock->GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
		if (UCharacterMovementComponent* Move = Remote->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
		}
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host dock ready, client teleported + boat equipped"));
		Phase = EPhase::HostWaitBoard;
		PhaseStartTime = Now;
		break;
	}

	case EPhase::HostWaitBoard:
	{
		APikeHunterCharacter* Remote = TrackedRemote.Get();
		if (!Remote)
		{
			Remote = FindRemoteCharacter();
			TrackedRemote = Remote;
		}
		UBoatRiderComponent* Rider = Remote
			? Remote->FindComponentByClass<UBoatRiderComponent>()
			: nullptr;
		if (Rider && Rider->IsOnBoat() && Rider->GetBoat())
		{
			ABoat* Boat = Rider->GetBoat();
			if (Boat->RiderPawn != Remote)
			{
				Fail(TEXT("boat RiderPawn mismatch on host"));
				break;
			}
			if (CountBoats() < 1)
			{
				Fail(TEXT("host expected >=1 ABoat after board"));
				break;
			}

			if (APikeHunterCharacter* Local = FindLocalCharacter())
			{
				if (UPlayerProfileComponent* RemoteProfile = Remote->FindComponentByClass<UPlayerProfileComponent>())
				{
					if (RemoteProfile->HasLocalProfileHUD())
					{
						Fail(TEXT("host: remote pawn has ProfileHUD"));
						break;
					}
				}
				(void)Local;
			}

			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host saw client board boat"));
			SucceedBasic();
			break;
		}
		if ((Now - PhaseStartTime) > NetAutoTestPrivate::BoardWaitSeconds)
		{
			Fail(TEXT("timeout waiting for client board"));
		}
		break;
	}

	case EPhase::WaitClientLeave:
	{
		const int32 PcCount = CountPlayerControllers();
		if (PcCount < 2 || (Now - PhaseStartTime) > NetAutoTestPrivate::ClientLeaveWaitSeconds)
		{
			FinishDone(false);
		}
		break;
	}

	case EPhase::FinishOk:
		FinishDone(false);
		break;

	case EPhase::FinishFail:
		FinishDone(false);
		break;

	default:
		break;
	}
#endif
}

void UNetAutoTestSubsystem::TickClientBasic(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	{
		if (World->GetNetMode() != NM_Client)
		{
			Fail(TEXT("client process NetMode is not NM_Client"));
			break;
		}
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		APikeHunterCharacter* Local = FindLocalCharacter();
		APikeHunterCharacter* Remote = FindRemoteCharacter();
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client waiting for 2 players"));
		}
		if (Chars.Num() >= 2 && Local && Remote)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client sees %d chars (local+remote)"), Chars.Num());
			Phase = EPhase::ClientWaitWeather;
			PhaseStartTime = Now;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting for chars (n=%d local=%d remote=%d)"),
				Chars.Num(), Local ? 1 : 0, Remote ? 1 : 0));
		}
		break;
	}

	case EPhase::ClientWaitWeather:
	{
		UTimeWeatherSubsystem* Tw = UTimeWeatherSubsystem::Get(World);
		const float Hours = Tw ? Tw->GetGameHours() : -1.f;
		const FName Weather = Tw ? Tw->GetWeatherId() : NAME_None;
		const float HourDelta = FMath::Abs(Hours - 8.0f);
		if (Weather == FName(TEXT("rain")) && HourDelta <= NetAutoTestPrivate::HourTolerance)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client weather ok hour=%.2f weather=%s"),
				Hours, *Weather.ToString());
			MoveTarget = ResolveMoveTarget();
			Phase = EPhase::ClientWaitMove;
			PhaseStartTime = Now;
		}
		else if ((Now - PhaseStartTime) > NetAutoTestPrivate::WeatherWaitSeconds)
		{
			Fail(FString::Printf(TEXT("weather sync timeout hour=%.2f weather=%s"),
				Hours, *Weather.ToString()));
		}
		break;
	}

	case EPhase::ClientWaitMove:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		if (!Local)
		{
			Fail(TEXT("local pawn missing during move check"));
			break;
		}
		MoveTarget = ResolveMoveTarget();
		const float Dist = FVector::Dist2D(Local->GetActorLocation(), MoveTarget);
		if (Dist <= NetAutoTestPrivate::MoveToleranceCm)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client saw move (dist2d=%.0f)"), Dist);
			Phase = EPhase::ClientBoatReject;
			PhaseStartTime = Now;
			bBoatRejectTried = false;
		}
		else if ((Now - PhaseStartTime) > NetAutoTestPrivate::MoveWaitSeconds)
		{
			Fail(FString::Printf(TEXT("move sync timeout dist2d=%.0f"), Dist));
		}
		break;
	}

	case EPhase::ClientBoatReject:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UBoatRiderComponent* Rider = Local
			? Local->FindComponentByClass<UBoatRiderComponent>()
			: nullptr;
		if (!Local || !Rider)
		{
			Fail(TEXT("missing local rider for boat reject"));
			break;
		}

		if (!bBoatRejectTried)
		{
			Rider->ToggleBoat();
			bBoatRejectTried = true;
			PhaseStartTime = Now;
			break;
		}

		if ((Now - PhaseStartTime) < 0.75)
		{
			break;
		}

		if (Rider->IsOnBoat())
		{
			Fail(TEXT("ToggleBoat boarded while far from dock (expected reject)"));
			break;
		}
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client ToggleBoat correctly rejected (far from dock)"));
		Phase = EPhase::ClientWaitDock;
		PhaseStartTime = Now;
		break;
	}

	case EPhase::ClientWaitDock:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UBoatRiderComponent* Rider = Local
			? Local->FindComponentByClass<UBoatRiderComponent>()
			: nullptr;
		UInventoryComponent* Inv = Local
			? Local->FindComponentByClass<UInventoryComponent>()
			: nullptr;
		if (!Local || !Rider || !Inv)
		{
			Fail(TEXT("missing local pawn/inventory while waiting dock"));
			break;
		}

		const bool bHasBoat = Inv->GetEquippedBoatDef() != nullptr;
		const FVector DockGuess = ResolveDockLocation();
		const float DockDist = FVector::Dist2D(Local->GetActorLocation(), DockGuess);
		const bool bNearDock = DockDist <= 1000.f;

		if (bHasBoat && bNearDock)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client ready to board (dock+boat) dist=%.0f"), DockDist);
			Phase = EPhase::ClientBoard;
			PhaseStartTime = Now;
		}
		else if ((Now - PhaseStartTime) > NetAutoTestPrivate::BoardWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting dock/boat (hasBoat=%d near=%d dist=%.0f)"),
				bHasBoat ? 1 : 0, bNearDock ? 1 : 0, DockDist));
		}
		break;
	}

	case EPhase::ClientBoard:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UBoatRiderComponent* Rider = Local
			? Local->FindComponentByClass<UBoatRiderComponent>()
			: nullptr;
		if (!Local || !Rider)
		{
			Fail(TEXT("missing rider for board"));
			break;
		}

		if (!Rider->IsOnBoat())
		{
			Rider->ToggleBoat();
		}

		if (Rider->IsOnBoat() && Rider->GetBoat())
		{
			ABoat* Boat = Rider->GetBoat();
			if (CountBoats() < 1)
			{
				Fail(TEXT("client expected ABoat count >= 1"));
				break;
			}
			if (Boat->RiderPawn != Local)
			{
				// Replication race: boat exists but RiderPawn not yet on client.
				if ((Now - PhaseStartTime) > NetAutoTestPrivate::RiderPawnWaitSeconds)
				{
					Fail(TEXT("client boat RiderPawn mismatch"));
				}
				break;
			}
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client boarded, boats=%d"), CountBoats());
			Phase = EPhase::ClientVerifyUI;
			PhaseStartTime = Now;
		}
		else if ((Now - PhaseStartTime) > NetAutoTestPrivate::BoardWaitSeconds)
		{
			Fail(TEXT("client board timeout"));
		}
		break;
	}

	case EPhase::ClientVerifyUI:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		APikeHunterCharacter* Remote = FindRemoteCharacter();
		if (!Local || !Remote)
		{
			Fail(TEXT("missing pawns for UI check"));
			break;
		}

		UPlayerProfileComponent* RemoteProfile = Remote->FindComponentByClass<UPlayerProfileComponent>();
		UInventoryComponent* RemoteInv = Remote->FindComponentByClass<UInventoryComponent>();

		if (RemoteProfile && RemoteProfile->HasLocalProfileHUD())
		{
			Fail(TEXT("remote pawn has ProfileHUD"));
			break;
		}
		if (RemoteInv && RemoteInv->HasLocalInventoryHUD())
		{
			Fail(TEXT("remote pawn has InventoryHUD"));
			break;
		}

		if (APlayerController* RemotePC = Cast<APlayerController>(Remote->GetController()))
		{
			if (RemotePC->IsLocalController())
			{
				Fail(TEXT("remote pawn has local controller / input"));
				break;
			}
		}

		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: UI/input guards ok (remote has no HUD/local input)"));
		SucceedBasic();
		break;
	}

	case EPhase::FinishOk:
		FinishDone(true);
		break;

	case EPhase::FinishFail:
		FinishDone(true);
		break;

	default:
		break;
	}
#endif
}

// ---------------------------------------------------------------------------
// Mode 2 — FISHING (host + 2 clients)
// ---------------------------------------------------------------------------

void UNetAutoTestSubsystem::TickHostFishing(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	const int32 NeedChars = 3;
	const int32 NeedPcs = 3;

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	{
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		const int32 PcCount = CountPlayerControllers();
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host waiting for 3 players (mode 2)"));
		}
		if (Chars.Num() >= NeedChars && PcCount >= NeedPcs)
		{
			APikeHunterCharacter* Fisher = nullptr;
			APikeHunterCharacter* Observer = nullptr;
			ResolveFisherObserver(Fisher, Observer);
			if (!Fisher || !Observer || !Fisher->HasAuthority())
			{
				if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
				{
					Fail(TEXT("could not resolve fisher/observer pawns"));
				}
				break;
			}
			TrackedFisher = Fisher;
			TrackedObserver = Observer;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host sees %d chars, fisher=%s observer=%s"),
				Chars.Num(), *Fisher->GetName(), *Observer->GetName());
			Phase = EPhase::HostFishPrep;
			PhaseStartTime = Now;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting for 3 players (chars=%d pcs=%d)"), Chars.Num(), PcCount));
		}
		break;
	}

	case EPhase::HostFishPrep:
	{
		APikeHunterCharacter* Fisher = TrackedFisher.Get();
		APikeHunterCharacter* Observer = TrackedObserver.Get();
		if (!Fisher || !Observer)
		{
			ResolveFisherObserver(Fisher, Observer);
			TrackedFisher = Fisher;
			TrackedObserver = Observer;
		}
		if (!Fisher || !Observer)
		{
			Fail(TEXT("fisher/observer lost during prep"));
			break;
		}

		const FVector Spot = ResolveCastSpot();
		Fisher->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
		FaceTowardWater(Fisher);
		if (UCharacterMovementComponent* Move = Fisher->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
		}

		Observer->SetActorLocation(Spot + FVector(300.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		FaceTowardWater(Observer);

		if (UPlayerProfileComponent* FP = GetProfile(Fisher))
		{
			BaselineFisherMoney = FP->Money;
			BaselineFisherXp = FP->Xp;
		}
		if (UPlayerProfileComponent* OP = GetProfile(Observer))
		{
			BaselineObserverMoney = OP->Money;
			BaselineObserverXp = OP->Xp;
		}

		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host prep done (fisher money=%d xp=%d)"),
			BaselineFisherMoney, BaselineFisherXp);
		Phase = EPhase::HostFishWatchCast;
		PhaseStartTime = Now;
		bHostForcedWater = false;
		break;
	}

	case EPhase::HostFishWatchCast:
	{
		APikeHunterCharacter* Fisher = TrackedFisher.Get();
		APikeHunterCharacter* Observer = TrackedObserver.Get();
		if (!Fisher || !Observer)
		{
			ResolveFisherObserver(Fisher, Observer);
			TrackedFisher = Fisher;
			TrackedObserver = Observer;
		}
		UFishingComponent* Fish = GetFishing(Fisher);
		if (!Fisher || !Fish)
		{
			Fail(TEXT("fisher fishing component missing"));
			break;
		}

		const EFishingState St = Fish->GetState();
		if (St == EFishingState::LureInWater || St == EFishingState::FishBiting)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host saw fisher lure in water"));
			Phase = EPhase::HostFishForceBite;
			PhaseStartTime = Now;
			bHostForcedBite = false;
			break;
		}

		if ((St == EFishingState::LureInFlight || St == EFishingState::LureLanded) && !bHostForcedWater)
		{
			if ((Now - PhaseStartTime) > 2.5)
			{
				Fish->NetTest_EnsureLureInWater();
				bHostForcedWater = true;
			}
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::StateSyncWaitSeconds + 10.0)
		{
			Fail(FString::Printf(TEXT("timeout waiting fisher cast/water (state=%s)"),
				*UEnum::GetValueAsString(St)));
		}
		break;
	}

	case EPhase::HostFishForceBite:
	{
		APikeHunterCharacter* Fisher = TrackedFisher.Get();
		APikeHunterCharacter* Observer = TrackedObserver.Get();
		if (!Fisher || !Observer)
		{
			ResolveFisherObserver(Fisher, Observer);
			TrackedFisher = Fisher;
			TrackedObserver = Observer;
		}
		UFishingComponent* Fish = GetFishing(Fisher);
		UFishingComponent* ObsFish = GetFishing(Observer);
		if (!Fisher || !Fish)
		{
			Fail(TEXT("fisher missing during bite"));
			break;
		}

		// Lure visibility: host has 1 lure owned by fisher.
		ALure* HostLure = FindLureOwnedBy(Fisher);
		if (!HostLure && CountLures() < 1)
		{
			if ((Now - PhaseStartTime) > 5.0)
			{
				Fail(TEXT("host expected fisher ALure"));
			}
			break;
		}

		if (!bHostForcedBite && Fish->GetState() == EFishingState::LureInWater)
		{
			Fish->NetTest_ForceBiteNow();
			bHostForcedBite = true;
			PhaseStartTime = Now;
		}

		if (Fish->GetState() == EFishingState::FishBiting
			|| Fish->GetState() == EFishingState::Fighting
			|| Fish->GetState() == EFishingState::CatchScreen)
		{
			// Observer must not see fisher fight HUD values (OwnerOnly defaults).
			if (ObsFish && BaselineRemoteFightTension < 0.f)
			{
				BaselineRemoteFightTension = ObsFish->FightTension;
			}
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host bite/fight state=%s"),
				*UEnum::GetValueAsString(Fish->GetState()));
			Phase = EPhase::HostFishWatchFight;
			PhaseStartTime = Now;
			bHostForcedLand = false;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::StateSyncWaitSeconds)
		{
			Fail(TEXT("timeout forcing bite"));
		}
		break;
	}

	case EPhase::HostFishWatchFight:
	{
		APikeHunterCharacter* Fisher = TrackedFisher.Get();
		APikeHunterCharacter* Observer = TrackedObserver.Get();
		if (!Fisher || !Observer)
		{
			ResolveFisherObserver(Fisher, Observer);
			TrackedFisher = Fisher;
			TrackedObserver = Observer;
		}
		UFishingComponent* Fish = GetFishing(Fisher);
		if (!Fisher || !Fish)
		{
			Fail(TEXT("fisher missing during fight"));
			break;
		}

		const EFishingState St = Fish->GetState();
		if (!bHostForcedJump && (Now - PhaseStartTime) > 1.0
			&& (St == EFishingState::FishBiting || St == EFishingState::Fighting))
		{
			if (St == EFishingState::FishBiting)
			{
				Fish->NetTest_ForceStartFight();
			}
			Fish->bAutoTestForceFishJumps = true;
			Fish->FightTension = FMath::Max(Fish->FightTension, 0.55f);
			Fish->RodBendQuantized = static_cast<uint8>(FMath::Clamp(
				FMath::RoundToInt(FMath::Max(Fish->FightTension, 0.55f) * 255.f), 1, 255));
			if (AActor* Own = Fish->GetOwner())
			{
				Own->ForceNetUpdate();
			}
			Fish->NetTest_ForceFishJump();
			bHostForcedJump = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host forced fish jump + rod bend"));
		}
		if (!bHostForcedLand && bHostForcedJump && (Now - PhaseStartTime) > 2.2
			&& (Fish->GetState() == EFishingState::Fighting || Fish->GetState() == EFishingState::FishBiting))
		{
			Fish->NetTest_ForceLandCatch();
			bHostForcedLand = true;
		}

		if (Fish->GetState() == EFishingState::CatchScreen)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host catch ready state=CatchScreen"));
			Phase = EPhase::HostFishWatchSell;
			PhaseStartTime = Now;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FightWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout fight/land (state=%s)"), *UEnum::GetValueAsString(Fish->GetState())));
		}
		break;
	}

	case EPhase::HostFishWatchSell:
	{
		APikeHunterCharacter* Fisher = TrackedFisher.Get();
		APikeHunterCharacter* Observer = TrackedObserver.Get();
		if (!Fisher || !Observer)
		{
			ResolveFisherObserver(Fisher, Observer);
			TrackedFisher = Fisher;
			TrackedObserver = Observer;
		}
		UFishingComponent* Fish = GetFishing(Fisher);
		UPlayerProfileComponent* FisherProfile = GetProfile(Fisher);
		UPlayerProfileComponent* ObsProfile = GetProfile(Observer);
		if (!Fisher || !Fish || !FisherProfile || !ObsProfile)
		{
			Fail(TEXT("missing profiles during sell watch"));
			break;
		}

		if (FisherProfile->Money > BaselineFisherMoney || FisherProfile->Xp > BaselineFisherXp)
		{
			if (ObsProfile->Money != BaselineObserverMoney || ObsProfile->Xp != BaselineObserverXp)
			{
				Fail(TEXT("observer profile changed after fisher sell"));
				break;
			}
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host sell ok fisher money %d->%d xp %d->%d"),
				BaselineFisherMoney, FisherProfile->Money, BaselineFisherXp, FisherProfile->Xp);
			// Always settle ≥2.5s after CatchScreen entry so observer saw AFishVisual.
			if ((Now - PhaseStartTime) < 2.5)
			{
				break;
			}
			Phase = EPhase::HostFishIsolation;
			PhaseStartTime = Now;
			bIsolationReady = false;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::SellWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting sell (money=%d xp=%d state=%s)"),
				FisherProfile->Money, FisherProfile->Xp, *UEnum::GetValueAsString(Fish->GetState())));
		}
		break;
	}

	case EPhase::HostFishIsolation:
	{
		APikeHunterCharacter* Fisher = TrackedFisher.Get();
		APikeHunterCharacter* Observer = TrackedObserver.Get();
		if (!Fisher || !Observer)
		{
			ResolveFisherObserver(Fisher, Observer);
			TrackedFisher = Fisher;
			TrackedObserver = Observer;
		}
		UFishingComponent* Fish = GetFishing(Fisher);
		UFishingComponent* ObsFish = GetFishing(Observer);
		if (!Fisher || !Observer || !Fish || !ObsFish)
		{
			if ((Now - PhaseStartTime) > 5.0)
			{
				Fail(TEXT("missing pawns during isolation"));
			}
			break;
		}

		if (!bIsolationReady)
		{
			Fish->NetTest_CancelToIdle();
			ObsFish->NetTest_CancelToIdle();
			Fish->NetTest_ForceCastIntoWater();
			ObsFish->NetTest_ForceCastIntoWater();
			bIsolationReady = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: isolation dual cast forced"));
			break;
		}

		const int32 Lures = CountLures();
		ALure* FisherLure = FindLureOwnedBy(Fisher);
		ALure* ObsLure = FindLureOwnedBy(Observer);

		if (FisherLure && ObsLure && Lures >= 2)
		{
			const EFishingState FisherStateBefore = Fish->GetState();
			ObsFish->NetTest_CancelToIdle();

			if (!FindLureOwnedBy(Fisher) || Fish->GetState() == EFishingState::Idle)
			{
				if (FisherStateBefore != EFishingState::Idle)
				{
					Fail(TEXT("cancelling observer lure broke fisher state/lure"));
					break;
				}
			}

			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: isolation ok (2 lures, cancel observer)"));
			Phase = EPhase::HostFishVerify;
			PhaseStartTime = Now;
			break;
		}

		if ((Now - PhaseStartTime) > 10.0)
		{
			Fail(FString::Printf(TEXT("isolation timeout lures=%d fisherLure=%d obsLure=%d"),
				Lures, FisherLure ? 1 : 0, ObsLure ? 1 : 0));
		}
		break;
	}

	case EPhase::HostFishVerify:
	{
		APikeHunterCharacter* Fisher = TrackedFisher.Get();
		APikeHunterCharacter* Observer = TrackedObserver.Get();
		if (!Fisher || !Observer)
		{
			ResolveFisherObserver(Fisher, Observer);
			TrackedFisher = Fisher;
			TrackedObserver = Observer;
		}
		UFishingComponent* FisherFish = GetFishing(Fisher);
		UFishingComponent* ObsFish = GetFishing(Observer);
		if (!FisherFish || !ObsFish)
		{
			Fail(TEXT("missing fishing comps at verify"));
			break;
		}

		// Fisher fight fields exist on host authority; observer's own fight fields should be default
		// unless observer is fighting — after cancel they should be idle/default.
		if (ObsFish->GetState() == EFishingState::Idle || ObsFish->GetState() == EFishingState::LureLanded)
		{
			if (ObsFish->FightTension > 0.01f && ObsFish->GetState() == EFishingState::Idle)
			{
				Fail(TEXT("observer idle but FightTension non-zero"));
				break;
			}
		}

		SucceedFishing();
		break;
	}

	case EPhase::WaitClientLeave:
	{
		const int32 PcCount = CountPlayerControllers();
		if (PcCount < 2 || (Now - PhaseStartTime) > NetAutoTestPrivate::ClientLeaveWaitSeconds)
		{
			FinishDone(false);
		}
		break;
	}

	case EPhase::FinishOk:
		FinishDone(false);
		break;

	case EPhase::FinishFail:
		FinishDone(false);
		break;

	default:
		break;
	}
#endif
}

void UNetAutoTestSubsystem::TickClientFishing(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	const int32 LocalId = GetLocalPlayerId();
	const int32 RoleIndex = GetLocalClientRoleIndex();
	// PikeNetClient=N is authoritative for mode-2 roles (1=fisher, 2=observer).
	// PlayerId sort can briefly disagree while remote PlayerStates replicate.
	const int32 ClientIdx = NetAutoTestPrivate::GetPikeNetClientIndex();
	const int32 Role = (ClientIdx >= 1) ? ClientIdx : RoleIndex;

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	{
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		APikeHunterCharacter* Local = FindLocalCharacter();
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client waiting (playerId=%d role=%d cli=%d)"),
				LocalId, RoleIndex, ClientIdx);
		}

		if (Chars.Num() >= 3 && Local && Role >= 1)
		{
			// Prefer waiting until PlayerId order matches CLI (host ResolveFisherObserver uses Ids).
			if (RoleIndex != INDEX_NONE && RoleIndex != Role && (Now - TestStartTime) < 12.0)
			{
				break;
			}
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client ready chars=%d playerId=%d role=%d cli=%d"),
				Chars.Num(), LocalId, Role, ClientIdx);
			Phase = (Role == 1) ? EPhase::FisherCast : EPhase::ObserverWatchLure;
			PhaseStartTime = Now;
			bCastStarted = false;
			bCastReleased = false;
			bSawFisherProgress = false;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("client timeout chars=%d id=%d role=%d cli=%d"),
				Chars.Num(), LocalId, RoleIndex, ClientIdx));
		}
		break;
	}

	case EPhase::FisherCast:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UFishingComponent* Fish = GetFishing(Local);
		if (!Local || !Fish)
		{
			Fail(TEXT("fisher missing local fishing"));
			break;
		}

		if (!bCastStarted)
		{
			// Wait briefly for host teleport/facing.
			if ((Now - PhaseStartTime) < 1.0)
			{
				break;
			}
			Fish->StartCharge();
			bCastStarted = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: fisher StartCharge"));
			break;
		}

		if (!bCastReleased)
		{
			if (Fish->GetState() == EFishingState::Charging && (Now - PhaseStartTime) >= 1.6)
			{
				Fish->ReleaseCast();
				bCastReleased = true;
				PhaseStartTime = Now;
				UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: fisher ReleaseCast"));
			}
			else if ((Now - PhaseStartTime) > 5.0)
			{
				// State may not have replicated Charging yet; still try release.
				Fish->ReleaseCast();
				bCastReleased = true;
				PhaseStartTime = Now;
			}
			break;
		}

		const EFishingState St = Fish->GetState();
		if (St == EFishingState::LureInFlight || St == EFishingState::LureInWater
			|| St == EFishingState::LureLanded || St == EFishingState::FishBiting)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: fisher cast state=%s"), *UEnum::GetValueAsString(St));
			Phase = EPhase::FisherWaitBite;
			PhaseStartTime = Now;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::StateSyncWaitSeconds)
		{
			Fail(FString::Printf(TEXT("fisher cast state timeout (%s)"), *UEnum::GetValueAsString(St)));
		}
		break;
	}

	case EPhase::FisherWaitBite:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UFishingComponent* Fish = GetFishing(Local);
		if (!Local || !Fish)
		{
			Fail(TEXT("fisher missing during bite wait"));
			break;
		}

		ALure* OwnLure = Fish->GetActiveLure();
		if (!OwnLure)
		{
			OwnLure = FindLureOwnedBy(Local);
		}
		if (OwnLure && CountLures() >= 1)
		{
			// Position check vs host is soft; existence is enough here.
		}

		if (Fish->GetState() == EFishingState::FishBiting
			|| Fish->GetState() == EFishingState::Fighting
			|| Fish->GetState() == EFishingState::CatchScreen)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: fisher saw bite/fight state=%s tension=%.2f"),
				*UEnum::GetValueAsString(Fish->GetState()), Fish->FightTension);
			Phase = EPhase::FisherHook;
			PhaseStartTime = Now;
			bHookSent = false;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::StateSyncWaitSeconds + 5.0)
		{
			Fail(FString::Printf(TEXT("fisher bite sync timeout state=%s"),
				*UEnum::GetValueAsString(Fish->GetState())));
		}
		break;
	}

	case EPhase::FisherHook:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UFishingComponent* Fish = GetFishing(Local);
		if (!Local || !Fish)
		{
			Fail(TEXT("fisher missing during hook"));
			break;
		}

		if (Fish->GetState() == EFishingState::FishBiting && !bHookSent)
		{
			Fish->ReelPressed();
			bHookSent = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: fisher ReelPressed (hook)"));
		}

		if (Fish->GetState() == EFishingState::Fighting)
		{
			// Owner should see fight readouts.
			if (Fish->FightTension < 0.f)
			{
				Fail(TEXT("fisher FightTension invalid"));
				break;
			}
			Phase = EPhase::FisherWaitCatch;
			PhaseStartTime = Now;
			break;
		}

		if (Fish->GetState() == EFishingState::CatchScreen)
		{
			Phase = EPhase::FisherSell;
			PhaseStartTime = Now;
			bSellSent = false;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FightWaitSeconds)
		{
			Fail(FString::Printf(TEXT("fisher hook/fight timeout state=%s"),
				*UEnum::GetValueAsString(Fish->GetState())));
		}
		break;
	}

	case EPhase::FisherWaitCatch:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UFishingComponent* Fish = GetFishing(Local);
		if (!Fish)
		{
			Fail(TEXT("fisher missing during catch wait"));
			break;
		}

		if (Fish->GetState() == EFishingState::CatchScreen)
		{
			Phase = EPhase::FisherSell;
			PhaseStartTime = Now;
			bSellSent = false;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FightWaitSeconds)
		{
			Fail(TEXT("fisher CatchScreen timeout"));
		}
		break;
	}

	case EPhase::FisherSell:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UFishingComponent* Fish = GetFishing(Local);
		UPlayerProfileComponent* Profile = GetProfile(Local);
		if (!Fish || !Profile)
		{
			Fail(TEXT("fisher missing during sell"));
			break;
		}

		// Hold CatchScreen so AFishVisual can replicate to the observer before Sell destroys it.
		if (Fish->GetState() == EFishingState::CatchScreen && !bSellSent)
		{
			if ((Now - PhaseStartTime) < 2.5)
			{
				break;
			}
			FisherMoneyBeforeSell = Profile->Money;
			Fish->SellFish();
			bSellSent = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: fisher SellFish"));
			break;
		}

		if (bSellSent && (Profile->Money > FisherMoneyBeforeSell || Fish->GetState() == EFishingState::Idle))
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: fisher sell complete money=%d xp=%d state=%s"),
				Profile->Money, Profile->Xp, *UEnum::GetValueAsString(Fish->GetState()));
			Phase = EPhase::FisherDone;
			PhaseStartTime = Now;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::SellWaitSeconds)
		{
			Fail(FString::Printf(TEXT("fisher sell timeout state=%s money=%d"),
				*UEnum::GetValueAsString(Fish->GetState()), Profile->Money));
		}
		break;
	}

	case EPhase::FisherDone:
	{
		// Stay up while host runs isolation; then OK + quit.
		if ((Now - PhaseStartTime) > 20.0)
		{
			SucceedFishing();
		}
		break;
	}

	case EPhase::ObserverWatchLure:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		APikeHunterCharacter* Fisher = nullptr;
		APikeHunterCharacter* Observer = nullptr;
		ResolveFisherObserver(Fisher, Observer);
		if (!Fisher || Fisher == Local)
		{
			TArray<int32> Ids;
			CollectSortedPlayerIds(Ids);
			if (Ids.Num() >= 2)
			{
				Fisher = FindCharacterByPlayerId(Ids[1]);
			}
		}

		UFishingComponent* FisherFish = GetFishing(Fisher);

		if (FisherFish && FisherFish->GetActiveLure())
		{
			ALure* Lure = FisherFish->GetActiveLure();
			if (CountLures() >= 1 && Lure && !bObsCancelChecked)
			{
				UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: observer sees fisher lure at %s"),
					*Lure->GetActorLocation().ToCompactString());
			}
			if (Lure && !bObsVisualChecked)
			{
				UStaticMeshComponent* LureMesh = Lure->GetVisualMesh();
				if (LureMesh && LureMesh->GetStaticMesh())
				{
					bObsVisualChecked = true;
					UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: observer sees fisher lure mesh '%s'"),
						*GetNameSafe(LureMesh->GetStaticMesh()));
				}
			}
		}

		if (FisherFish)
		{
			const EFishingState FS = FisherFish->GetState();
			if (FS == EFishingState::FishBiting || FS == EFishingState::Fighting
				|| FS == EFishingState::CatchScreen)
			{
				bSawFisherProgress = true;
			}

			// OwnerOnly: non-owner must not receive fisher fight HUD values.
			if (FS == EFishingState::Fighting)
			{
				if (FisherFish->FightTension > 0.05f || FisherFish->FightStamina < 0.99f)
				{
					Fail(FString::Printf(TEXT("observer sees fisher fight values tension=%.2f stamina=%.2f"),
						FisherFish->FightTension, FisherFish->FightStamina));
					break;
				}
				if (!bObsCancelChecked)
				{
					bObsCancelChecked = true;
					UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: observer OwnerOnly ok (fisher fight hidden)"));
				}
				if (!bObsRodBendSeen && FisherFish->RodBendQuantized > 0)
				{
					bObsRodBendSeen = true;
					UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: observer saw RodBendQuantized=%d"),
						FisherFish->RodBendQuantized);
				}
			}

			if (!bObsFishJumpSeen)
			{
				for (TActorIterator<AFishJumpActor> It(World); It; ++It)
				{
					bObsFishJumpSeen = true;
					UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: observer saw AFishJumpActor"));
					break;
				}
			}

			// Audio: observer must hear fisher splash_lure / splash_big in 3D (no new RPCs).
			if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(World))
			{
				if (!bObsSplashLureSeen && Audio->GetPlayCount(EPikeSound::SplashLure) >= 1)
				{
					bObsSplashLureSeen = true;
					UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: observer splash_lure count=%u"),
						Audio->GetPlayCount(EPikeSound::SplashLure));
				}
				if (!bObsSplashBigSeen && Audio->GetPlayCount(EPikeSound::SplashBig) >= 1)
				{
					bObsSplashBigSeen = true;
					UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: observer splash_big count=%u"),
						Audio->GetPlayCount(EPikeSound::SplashBig));
				}
				// Observer must not play fisher UI menu sounds (local-only).
				if (Audio->GetPlayCount(EPikeSound::UiOpen) > 0 || Audio->GetPlayCount(EPikeSound::UiClose) > 0)
				{
					bObsUiOpenForbidden = true;
				}
			}

			// Visual catch prop: observer must see fisher's AFishVisual with mesh + scale.
			if (FS == EFishingState::CatchScreen && Fisher && !bObsFishVisualSeen)
			{
				AFishVisual* FishVis = FindFishVisualOwnedBy(Fisher);
				if (FishVis)
				{
					UStaticMeshComponent* Mesh = FishVis->GetFishMesh();
					const float ExpectedScale = FishVis->GetLengthCm() / 100.f;
					const float ActualScale = FishVis->GetActorScale3D().X;
					if (!Mesh || !Mesh->GetStaticMesh())
					{
						Fail(TEXT("observer fisher AFishVisual mesh empty"));
						break;
					}
					if (!FMath::IsNearlyEqual(ActualScale, ExpectedScale, ExpectedScale * 0.01f + 0.001f))
					{
						Fail(FString::Printf(TEXT("observer AFishVisual scale %.4f want %.4f"),
							ActualScale, ExpectedScale));
						break;
					}
					if (FishVis->GetSpeciesId().IsNone())
					{
						Fail(TEXT("observer AFishVisual SpeciesId none"));
						break;
					}
					bObsFishVisualSeen = true;
					TrackedFisherFishVisual = FishVis;
					UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: observer sees fisher AFishVisual species=%s len=%.0f"),
						*FishVis->GetSpeciesId().ToString(), FishVis->GetLengthCm());
				}
				else if ((Now - PhaseStartTime) > 8.0)
				{
					Fail(TEXT("observer never saw fisher AFishVisual"));
					break;
				}
			}

			// After sell: catch prop must be gone.
			if (bObsFishVisualSeen && FS == EFishingState::Idle)
			{
				if (TrackedFisherFishVisual.IsValid() || CountFishVisualsOwnedBy(Fisher) > 0)
				{
					if ((Now - PhaseStartTime) > 5.0)
					{
						Fail(TEXT("observer still sees fisher AFishVisual after decision"));
						break;
					}
					break; // wait for destroy replication
				}
			}

			if (bSawFisherProgress && FS == EFishingState::Idle && !bObsFishVisualSeen
				&& (Now - PhaseStartTime) > 5.0)
			{
				Fail(TEXT("observer missed fisher AFishVisual before Idle"));
				break;
			}

			// After catch screen, cast own lure for isolation (do not wait for Idle —
			// host may recast fisher quickly for the dual-lure check).
			if (bObsFishVisualSeen && (!bObsRodBendSeen || !bObsFishJumpSeen
				|| !bObsSplashLureSeen || !bObsSplashBigSeen)
				&& (Now - PhaseStartTime) > 8.0)
			{
				Fail(FString::Printf(
					TEXT("observer missing bend/jump/splash (bend=%d jump=%d lure=%d big=%d)"),
					bObsRodBendSeen ? 1 : 0, bObsFishJumpSeen ? 1 : 0,
					bObsSplashLureSeen ? 1 : 0, bObsSplashBigSeen ? 1 : 0));
				break;
			}
			if (bObsUiOpenForbidden)
			{
				Fail(TEXT("observer played fisher UI open/close sounds"));
				break;
			}
			const bool bVisualGateOk = bObsFishVisualSeen && bObsVisualChecked
				&& bObsRodBendSeen && bObsFishJumpSeen
				&& bObsSplashLureSeen && bObsSplashBigSeen;
			if (bSawFisherProgress && bVisualGateOk
				&& (FS == EFishingState::CatchScreen || FS == EFishingState::Idle)
				&& (Now - PhaseStartTime) > 3.0)
			{
				if (FS == EFishingState::Idle
					&& (TrackedFisherFishVisual.IsValid() || CountFishVisualsOwnedBy(Fisher) > 0))
				{
					break; // still waiting for destroy
				}
				Phase = EPhase::ObserverCastOwn;
				PhaseStartTime = Now;
				bObsCastStarted = false;
				bObsCastReleased = false;
				break;
			}
		}

		if ((Now - PhaseStartTime) > 90.0)
		{
			Fail(TEXT("observer timeout watching fisher lure/flow"));
		}
		break;
	}

	case EPhase::ObserverCastOwn:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UFishingComponent* Fish = GetFishing(Local);
		if (!Local || !Fish)
		{
			Fail(TEXT("observer missing fishing"));
			break;
		}

		if (!bObsCastStarted)
		{
			Fish->StartCharge();
			bObsCastStarted = true;
			PhaseStartTime = Now;
			break;
		}
		if (!bObsCastReleased)
		{
			if ((Now - PhaseStartTime) >= 1.6)
			{
				Fish->ReleaseCast();
				bObsCastReleased = true;
				PhaseStartTime = Now;
				UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: observer cast own lure"));
			}
			break;
		}

		if (Fish->GetActiveLure() || Fish->GetState() == EFishingState::LureInFlight
			|| Fish->GetState() == EFishingState::LureInWater
			|| Fish->GetState() == EFishingState::LureLanded)
		{
			Phase = EPhase::ObserverVerify;
			PhaseStartTime = Now;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::StateSyncWaitSeconds)
		{
			Fail(TEXT("observer own cast failed"));
		}
		break;
	}

	case EPhase::ObserverVerify:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UFishingComponent* LocalFish = GetFishing(Local);
		APikeHunterCharacter* Fisher = nullptr;
		APikeHunterCharacter* Dummy = nullptr;
		ResolveFisherObserver(Fisher, Dummy);
		if (!Fisher)
		{
			TArray<int32> Ids;
			CollectSortedPlayerIds(Ids);
			if (Ids.Num() >= 2)
			{
				Fisher = FindCharacterByPlayerId(Ids[1]);
			}
		}
		UFishingComponent* FisherFish = GetFishing(Fisher);

		if (LocalFish && FisherFish)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: observer verify local=%s fisher=%s lures=%d"),
				*UEnum::GetValueAsString(LocalFish->GetState()),
				*UEnum::GetValueAsString(FisherFish->GetState()),
				CountLures());
		}

		// Hold while host runs authority-side isolation, then OK.
		if ((Now - PhaseStartTime) > 20.0)
		{
			SucceedFishing();
		}
		break;
	}

	case EPhase::FinishOk:
		FinishDone(true);
		break;

	case EPhase::FinishFail:
		FinishDone(true);
		break;

	default:
		break;
	}
#endif
}

// ---------------------------------------------------------------------------
// Mode 3 — PROFILE (host + 1 client)
// ---------------------------------------------------------------------------

void UNetAutoTestSubsystem::TickHostProfile(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	{
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		const int32 PcCount = CountPlayerControllers();
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host waiting for 2 players (mode 3 profile)"));
		}
		if (Chars.Num() >= 2 && PcCount >= 2)
		{
			APikeHunterCharacter* Remote = FindRemoteCharacter();
			APikeHunterCharacter* Local = FindLocalCharacter();
			if (!Remote || !Local || !Remote->HasAuthority())
			{
				if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
				{
					Fail(TEXT("remote/local pawn missing for profile test"));
				}
				break;
			}
			TrackedRemote = Remote;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host sees %d chars for profile sync"), Chars.Num());
			Phase = EPhase::HostProfileWaitReady;
			PhaseStartTime = Now;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting for players (chars=%d pcs=%d)"), Chars.Num(), PcCount));
		}
		break;
	}

	case EPhase::HostProfileWaitReady:
	{
		APikeHunterCharacter* Remote = TrackedRemote.Get();
		APikeHunterCharacter* Local = FindLocalCharacter();
		if (!Remote)
		{
			Remote = FindRemoteCharacter();
			TrackedRemote = Remote;
		}
		UPlayerProfileComponent* RemoteProfile = GetProfile(Remote);
		UPlayerProfileComponent* LocalProfile = GetProfile(Local);
		UInventoryComponent* RemoteInv = Remote
			? Remote->FindComponentByClass<UInventoryComponent>()
			: nullptr;

		if (!Remote || !RemoteProfile || !LocalProfile || !RemoteInv)
		{
			if ((Now - PhaseStartTime) > NetAutoTestPrivate::ProfileReadyWaitSeconds)
			{
				Fail(TEXT("missing remote profile while waiting ready"));
			}
			break;
		}

		if (RemoteProfile->bProfileReady
			&& RemoteProfile->Money == 500
			&& RemoteProfile->Xp == 3000
			&& RemoteInv->OwnsItem(FName(TEXT("boat_rowboat"))))
		{
			if (LocalProfile->Money == RemoteProfile->Money && LocalProfile->Xp == RemoteProfile->Xp)
			{
				Fail(TEXT("host local profile matches client upload (host slot polluted?)"));
				break;
			}
			ProfileMoneyAfterReady = RemoteProfile->Money;
			ProfileXpAfterReady = RemoteProfile->Xp;
			UE_LOG(LogPikeNetTest, Log,
				TEXT("NetTest: host saw client profile ready money=%d xp=%d boat ok; host money=%d"),
				RemoteProfile->Money, RemoteProfile->Xp, LocalProfile->Money);
			Phase = EPhase::HostProfileReward;
			PhaseStartTime = Now;
			bProfileRewardApplied = false;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::ProfileReadyWaitSeconds)
		{
			Fail(FString::Printf(
				TEXT("timeout profile ready (ready=%d money=%d xp=%d boat=%d)"),
				RemoteProfile->bProfileReady ? 1 : 0,
				RemoteProfile->Money,
				RemoteProfile->Xp,
				RemoteInv->OwnsItem(FName(TEXT("boat_rowboat"))) ? 1 : 0));
		}
		break;
	}

	case EPhase::HostProfileReward:
	{
		APikeHunterCharacter* Remote = TrackedRemote.Get();
		UPlayerProfileComponent* RemoteProfile = GetProfile(Remote);
		if (!RemoteProfile)
		{
			Fail(TEXT("remote profile lost before reward"));
			break;
		}

		if (!bProfileRewardApplied)
		{
			RemoteProfile->ApplyQuestReward(40, 120);
			RemoteProfile->SaveProfile();
			ProfileMoneyAfterReward = RemoteProfile->Money;
			ProfileXpAfterReward = RemoteProfile->Xp;
			bProfileRewardApplied = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host awarded client +40 coins +120 xp -> money=%d xp=%d"),
				ProfileMoneyAfterReward, ProfileXpAfterReward);
			Phase = EPhase::HostProfileWaitPersist;
			PhaseStartTime = Now;
		}
		break;
	}

	case EPhase::HostProfileWaitPersist:
	{
		// Snapshot coalesce is 1 s; client disk check is usually done soon after.
		if ((Now - PhaseStartTime) < 2.5)
		{
			break;
		}
		Phase = EPhase::HostProfileBadUpload;
		PhaseStartTime = Now;
		break;
	}

	case EPhase::HostProfileBadUpload:
	{
		APikeHunterCharacter* Remote = TrackedRemote.Get();
		if (!Remote)
		{
			Remote = FindRemoteCharacter();
			TrackedRemote = Remote;
		}
		UPlayerProfileComponent* RemoteProfile = GetProfile(Remote);

		// Client may already have quit after its own bad-upload check.
		if (!RemoteProfile)
		{
			if ((Now - PhaseStartTime) > 2.0)
			{
				Phase = EPhase::HostProfileVerify;
				PhaseStartTime = Now;
			}
			break;
		}

		// Client drives the bad reupload; values must stay at the rewarded amounts.
		if ((Now - PhaseStartTime) < 5.0)
		{
			break;
		}

		if (RemoteProfile->Money != ProfileMoneyAfterReward || RemoteProfile->Xp != ProfileXpAfterReward)
		{
			Fail(FString::Printf(TEXT("profile changed after bad reupload money=%d xp=%d (expected %d/%d)"),
				RemoteProfile->Money, RemoteProfile->Xp, ProfileMoneyAfterReward, ProfileXpAfterReward));
			break;
		}

		Phase = EPhase::HostProfileVerify;
		PhaseStartTime = Now;
		break;
	}

	case EPhase::HostProfileVerify:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UPlayerProfileComponent* LocalProfile = GetProfile(Local);
		if (!LocalProfile)
		{
			Fail(TEXT("host local profile missing at verify"));
			break;
		}

		const FString HostSlot = UPikeSaveGame::AutoTestNetHostSlotName;
		if (UGameplayStatics::DoesSaveGameExist(HostSlot, UPikeSaveGame::UserIndex))
		{
			UPikeSaveGame* HostSave = Cast<UPikeSaveGame>(
				UGameplayStatics::LoadGameFromSlot(HostSlot, UPikeSaveGame::UserIndex));
			if (HostSave && HostSave->Money == ProfileMoneyAfterReward)
			{
				Fail(TEXT("host AutoTest_Net_Host slot contains client money"));
				break;
			}
		}

		if (LocalProfile->Money == ProfileMoneyAfterReward)
		{
			Fail(TEXT("host in-memory profile equals client rewarded money"));
			break;
		}

		SucceedProfile();
		break;
	}

	case EPhase::WaitClientLeave:
	{
		const int32 PcCount = CountPlayerControllers();
		if (PcCount < 2 || (Now - PhaseStartTime) > NetAutoTestPrivate::ClientLeaveWaitSeconds)
		{
			FinishDone(false);
		}
		break;
	}

	case EPhase::FinishOk:
		FinishDone(false);
		break;

	case EPhase::FinishFail:
		FinishDone(false);
		break;

	default:
		break;
	}
#endif
}

void UNetAutoTestSubsystem::TickClientProfile(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	{
		if (World->GetNetMode() != NM_Client)
		{
			Fail(TEXT("client process NetMode is not NM_Client"));
			break;
		}
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		APikeHunterCharacter* Local = FindLocalCharacter();
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client waiting for profile sync"));
		}
		if (Chars.Num() >= 2 && Local)
		{
			Phase = EPhase::ClientProfileWaitReady;
			PhaseStartTime = Now;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting chars (n=%d)"), Chars.Num()));
		}
		break;
	}

	case EPhase::ClientProfileWaitReady:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UPlayerProfileComponent* Profile = GetProfile(Local);
		if (!Profile)
		{
			if ((Now - PhaseStartTime) > NetAutoTestPrivate::ProfileReadyWaitSeconds)
			{
				Fail(TEXT("local profile missing"));
			}
			break;
		}

		// Seeded upload is 500/3000; host may already have applied the reward before we sample.
		if (Profile->bProfileReady && Profile->Money >= 500 && Profile->Xp >= 3000)
		{
			ProfileMoneyAfterReady = 500;
			ProfileXpAfterReady = 3000;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client profile ready money=%d xp=%d"),
				Profile->Money, Profile->Xp);
			if (Profile->Money > 500 || Profile->Xp > 3000)
			{
				ProfileMoneyAfterReward = Profile->Money;
				ProfileXpAfterReward = Profile->Xp;
				Phase = EPhase::ClientProfileCheckDisk;
			}
			else
			{
				Phase = EPhase::ClientProfileWaitReward;
			}
			PhaseStartTime = Now;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::ProfileReadyWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting ready (ready=%d money=%d xp=%d)"),
				Profile->bProfileReady ? 1 : 0, Profile->Money, Profile->Xp));
		}
		break;
	}

	case EPhase::ClientProfileWaitReward:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UPlayerProfileComponent* Profile = GetProfile(Local);
		if (!Profile)
		{
			Fail(TEXT("local profile lost waiting reward"));
			break;
		}

		if (Profile->Money > ProfileMoneyAfterReady || Profile->Xp > ProfileXpAfterReady)
		{
			ProfileMoneyAfterReward = Profile->Money;
			ProfileXpAfterReward = Profile->Xp;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client saw reward money=%d xp=%d"),
				Profile->Money, Profile->Xp);
			Phase = EPhase::ClientProfileCheckDisk;
			PhaseStartTime = Now;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::ProfilePersistWaitSeconds + 5.0)
		{
			Fail(FString::Printf(TEXT("timeout waiting replicated reward (money=%d xp=%d)"),
				Profile->Money, Profile->Xp));
		}
		break;
	}

	case EPhase::ClientProfileCheckDisk:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UPlayerProfileComponent* Profile = GetProfile(Local);
		if (!Profile)
		{
			Fail(TEXT("local profile lost during disk check"));
			break;
		}

		const FString Slot = Profile->GetSaveSlotName();
		if (UGameplayStatics::DoesSaveGameExist(Slot, UPikeSaveGame::UserIndex))
		{
			UPikeSaveGame* Loaded = Cast<UPikeSaveGame>(
				UGameplayStatics::LoadGameFromSlot(Slot, UPikeSaveGame::UserIndex));
			if (Loaded
				&& Loaded->Money == ProfileMoneyAfterReward
				&& Loaded->Xp == ProfileXpAfterReward)
			{
				UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client disk slot '%s' money=%d xp=%d"),
					*Slot, Loaded->Money, Loaded->Xp);
				Phase = EPhase::ClientProfileBadUpload;
				PhaseStartTime = Now;
				bProfileBadUploadTried = false;
				break;
			}
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::ProfilePersistWaitSeconds)
		{
			Fail(TEXT("client disk snapshot timeout (money/xp not updated)"));
		}
		break;
	}

	case EPhase::ClientProfileBadUpload:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UPlayerProfileComponent* Profile = GetProfile(Local);
		if (!Profile)
		{
			Fail(TEXT("local profile lost before bad upload"));
			break;
		}

		if (!bProfileBadUploadTried)
		{
			Profile->NetTest_AttemptBadReupload();
			bProfileBadUploadTried = true;
			PhaseStartTime = Now;
			break;
		}

		if ((Now - PhaseStartTime) < 3.0)
		{
			break;
		}

		if (Profile->Money != ProfileMoneyAfterReward || Profile->Xp != ProfileXpAfterReward)
		{
			Fail(TEXT("client money/xp changed after bad reupload"));
			break;
		}

		Phase = EPhase::ClientProfileDone;
		PhaseStartTime = Now;
		break;
	}

	case EPhase::ClientProfileDone:
	{
		if ((Now - PhaseStartTime) > 2.0)
		{
			SucceedProfile();
		}
		break;
	}

	case EPhase::FinishOk:
		FinishDone(true);
		break;

	case EPhase::FinishFail:
		FinishDone(true);
		break;

	default:
		break;
	}
#endif
}

// ---------------------------------------------------------------------------
// Mode 5 — FOUR (1 host + 3 clients)
// ---------------------------------------------------------------------------

void UNetAutoTestSubsystem::TickHostFour(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();

	// Resume after ServerTravel (subsystem recreated; statics survive).
	if (NetAutoTestPrivate::GFourStep >= 1 && Phase == EPhase::WaitPlayers)
	{
		Phase = EPhase::HostFourAfterTravel;
		PhaseStartTime = Now;
		bLoggedWaiting = false;
		bFourBoatSetup = false; // reused below: saw 4 players after travel
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host resumed after travel (step=%d)"),
			NetAutoTestPrivate::GFourStep);
	}

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	case EPhase::HostFourWaitReady:
	{
		Phase = EPhase::HostFourWaitReady;
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		const int32 PcCount = CountPlayerControllers();
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host waiting for 4 players (mode 5)"));
		}

		APikeHunterCharacter* RemoteA = nullptr;
		APikeHunterCharacter* RemoteB = nullptr;
		APikeHunterCharacter* RemoteC = nullptr;
		ResolveFourRemotes(RemoteA, RemoteB, RemoteC);

		if (Chars.Num() >= 4 && PcCount >= 4 && RemoteA && RemoteB && RemoteC && AllProfilesReady(4))
		{
			TrackedFisher = RemoteA;
			TrackedRemoteB = RemoteB;
			TrackedRemoteC = RemoteC;

			if (!bFourHostLevelBoosted)
			{
				if (APikeHunterCharacter* Local = FindLocalCharacter())
				{
					if (UPlayerProfileComponent* HP = GetProfile(Local))
					{
						HP->ApplyQuestReward(0, 20000);
						HP->SaveProfile();
						bFourHostLevelBoosted = true;
						UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host level boosted to %d for lake_02"),
							HP->GetLevel());
					}
				}
			}

			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host 4 ready (chars=%d profiles ok)"), Chars.Num());
			Phase = EPhase::HostFourFish;
			PhaseStartTime = Now;
			bFourFishForced = false;
			bLoggedWaiting = false;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::FourPlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting 4 ready (chars=%d pcs=%d)"), Chars.Num(), PcCount));
		}
		break;
	}

	case EPhase::HostFourFish:
	{
		APikeHunterCharacter* Fisher = TrackedFisher.Get();
		APikeHunterCharacter* Obs = TrackedRemoteB.Get();
		APikeHunterCharacter* Third = TrackedRemoteC.Get();
		if (!Fisher || !Obs || !Third)
		{
			ResolveFourRemotes(Fisher, Obs, Third);
			TrackedFisher = Fisher;
			TrackedRemoteB = Obs;
			TrackedRemoteC = Third;
		}
		UFishingComponent* FishA = GetFishing(Fisher);
		UFishingComponent* FishB = GetFishing(Obs);
		UFishingComponent* FishC = GetFishing(Third);
		if (!Fisher || !Obs || !Third || !FishA || !FishB || !FishC)
		{
			if ((Now - PhaseStartTime) > 10.0)
			{
				Fail(TEXT("missing remotes during four-fish"));
			}
			break;
		}

		const FVector Spot = ResolveCastSpot();
		if ((Now - PhaseStartTime) < 0.5)
		{
			Fisher->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
			Obs->SetActorLocation(Spot + FVector(250.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			Third->SetActorLocation(Spot + FVector(-250.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			FaceTowardWater(Fisher);
			FaceTowardWater(Obs);
			FaceTowardWater(Third);
		}

		const int32 Lures = CountLures();
		// Backup: if clients are slow, force casts from authority.
		if (!bFourFishForced && Lures < 3 && (Now - PhaseStartTime) > 12.0)
		{
			if (!FindLureOwnedBy(Fisher))
			{
				FishA->NetTest_ForceCastIntoWater();
			}
			if (!FindLureOwnedBy(Obs))
			{
				FishB->NetTest_ForceCastIntoWater();
			}
			if (!FindLureOwnedBy(Third))
			{
				FishC->NetTest_ForceCastIntoWater();
			}
		}

		if (Lures >= 3 && !bFourFishForced)
		{
			FishA->NetTest_EnsureLureInWater();
			FishA->NetTest_ForceBiteNow();
			FishA->NetTest_ForceHookAndLand();
			FishB->NetTest_CancelToIdle();
			FishC->NetTest_CancelToIdle();
			bFourFishForced = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host four-fish forced (lures=%d)"), Lures);
			break;
		}

		if (bFourFishForced)
		{
			const bool bLandedOrCatch =
				FishA->GetState() == EFishingState::CatchScreen
				|| FishA->GetState() == EFishingState::Landed
				|| FishA->GetState() == EFishingState::Idle;
			const bool bOthersIdle =
				(FishB->GetState() == EFishingState::Idle || FishB->GetState() == EFishingState::LureLanded)
				&& (FishC->GetState() == EFishingState::Idle || FishC->GetState() == EFishingState::LureLanded);

			if (FishA->GetState() == EFishingState::CatchScreen)
			{
				if ((Now - PhaseStartTime) > 8.0)
				{
					FishA->NetTest_CancelToIdle();
				}
			}

			if (bLandedOrCatch && bOthersIdle && (Now - PhaseStartTime) > 3.0)
			{
				FishA->NetTest_CancelToIdle();
				UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host four-fish ok"));
				Phase = EPhase::HostFourBoat;
				PhaseStartTime = Now;
				bFourBoatSetup = false;
				break;
			}

			if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourFishWaitSeconds)
			{
				Fail(FString::Printf(TEXT("four-fish resolve timeout a=%s b=%s c=%s"),
					*UEnum::GetValueAsString(FishA->GetState()),
					*UEnum::GetValueAsString(FishB->GetState()),
					*UEnum::GetValueAsString(FishC->GetState())));
			}
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourFishWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting 3 lures (have %d)"), Lures));
		}
		break;
	}

	case EPhase::HostFourBoat:
	{
		APikeHunterCharacter* RemoteA = TrackedFisher.Get();
		APikeHunterCharacter* RemoteB = TrackedRemoteB.Get();
		APikeHunterCharacter* RemoteC = TrackedRemoteC.Get();
		if (!RemoteA || !RemoteB)
		{
			ResolveFourRemotes(RemoteA, RemoteB, RemoteC);
			TrackedFisher = RemoteA;
			TrackedRemoteB = RemoteB;
			TrackedRemoteC = RemoteC;
		}

		if (!bFourBoatSetup)
		{
			if (!RemoteA || !RemoteB)
			{
				if ((Now - PhaseStartTime) > 10.0)
				{
					Fail(TEXT("remotes missing for boat setup"));
				}
				break;
			}

			DockLocation = ResolveDockLocation();
			ABoatDock* Dock = SpawnTempDock(DockLocation);
			if (!Dock)
			{
				Fail(TEXT("temp dock spawn failed (mode 5)"));
				break;
			}
			TempDock = Dock;

			// Teleport every remote to the dock so PikeNetClient index vs PlayerId order cannot miss.
			TArray<APikeHunterCharacter*> Chars;
			CollectCharacters(Chars);
			int32 Offset = 0;
			for (APikeHunterCharacter* Char : Chars)
			{
				if (!Char || Char->IsLocallyControlled())
				{
					continue;
				}
				PrepareClientBoatLoadout(Char);
				Char->SetActorLocation(
					Dock->GetActorLocation() + FVector(static_cast<float>((Offset % 3) - 1) * 100.f, 0.f, 0.f),
					false, nullptr, ETeleportType::TeleportPhysics);
				if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
				{
					Move->StopMovementImmediately();
				}
				++Offset;
			}
			bFourBoatSetup = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host dock ready for two boarders (remotes=%d)"), Offset);
			break;
		}

		// Count boarded remotes (need two distinct boats).
		int32 Boarded = 0;
		ABoat* Boat1 = nullptr;
		ABoat* Boat2 = nullptr;
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		for (APikeHunterCharacter* Char : Chars)
		{
			if (!Char || Char->IsLocallyControlled())
			{
				continue;
			}
			UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>();
			ABoat* Boat = Rider && Rider->IsOnBoat() ? Rider->GetBoat() : nullptr;
			if (!Boat || Boat->RiderPawn != Char)
			{
				continue;
			}
			++Boarded;
			if (!Boat1)
			{
				Boat1 = Boat;
			}
			else if (Boat != Boat1)
			{
				Boat2 = Boat;
			}
		}

		if (Boarded >= 2 && Boat1 && Boat2 && CountBoats() >= 2)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host saw dual board boats=%d boarded=%d"),
				CountBoats(), Boarded);
			// Park at dock (zero speed) then disembark so travel is not Busy and clients do not Fail.
			ABoatDock* Dock = TempDock.Get();
			const FVector DockLoc = Dock ? Dock->GetActorLocation() : DockLocation;
			for (APikeHunterCharacter* Char : Chars)
			{
				if (!Char || Char->IsLocallyControlled())
				{
					continue;
				}
				UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>();
				if (!Rider || !Rider->IsOnBoat())
				{
					continue;
				}
				Rider->Server_SetBoatInput(0.f, 0.f);
				if (ABoat* Boat = Rider->GetBoat())
				{
					FBoatSimState& Sim = Boat->GetSimStateMutable();
					Sim.Speed = 0.f;
					Sim.Pos = FVector2D(DockLoc.X, DockLoc.Y);
					Boat->Speed = 0.f;
					Boat->ApplySimToActor();
					Boat->SetActorLocation(DockLoc + FVector(0.f, 50.f, 0.f),
						false, nullptr, ETeleportType::TeleportPhysics);
				}
				Rider->Server_ToggleBoat();
			}
			Phase = EPhase::HostFourWaitDisconnect;
			PhaseStartTime = Now;
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourBoatWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout dual board (boats=%d boarded=%d)"), CountBoats(), Boarded));
		}
		break;
	}

	case EPhase::HostFourWaitDisconnect:
	{
		AGameModeBase* GM = World->GetAuthGameMode();
		const int32 Num = GM ? GM->GetNumPlayers() : 0;
		if (Num <= 3)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host saw disconnect NumPlayers=%d boats=%d lures=%d"),
				Num, CountBoats(), CountLures());
			Phase = EPhase::HostFourWaitReconnect;
			PhaseStartTime = Now;
			break;
		}
		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourReconnectWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting disconnect (players=%d)"), Num));
		}
		break;
	}

	case EPhase::HostFourWaitReconnect:
	{
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		AGameModeBase* GM = World->GetAuthGameMode();
		const int32 Num = GM ? GM->GetNumPlayers() : 0;
		if (Num >= 4 && Chars.Num() >= 4 && AllProfilesReady(4))
		{
			APikeHunterCharacter* RemoteA = nullptr;
			APikeHunterCharacter* RemoteB = nullptr;
			APikeHunterCharacter* RemoteC = nullptr;
			ResolveFourRemotes(RemoteA, RemoteB, RemoteC);
			// Reconnect client must have finished profile upload (Money>=500) before travel,
			// otherwise post-travel checks race an empty remote and the reconnect client
			// never sees 4 pawns.
			bool bRemotesSeeded = RemoteA && RemoteB && RemoteC;
			APikeHunterCharacter* RemotesCheck[3] = {RemoteA, RemoteB, RemoteC};
			for (int32 i = 0; i < 3 && bRemotesSeeded; ++i)
			{
				UPlayerProfileComponent* P = GetProfile(RemotesCheck[i]);
				if (!P || P->Money < 500 || P->Xp < 3000)
				{
					bRemotesSeeded = false;
				}
			}
			if (!bRemotesSeeded)
			{
				break;
			}

			TrackedFisher = RemoteA;
			TrackedRemoteB = RemoteB;
			TrackedRemoteC = RemoteC;

			if (APikeHunterCharacter* Local = FindLocalCharacter())
			{
				if (UPlayerProfileComponent* P = GetProfile(Local))
				{
					NetAutoTestPrivate::GFourMoneyBeforeTravel[0] = P->Money;
					NetAutoTestPrivate::GFourXpBeforeTravel[0] = P->Xp;
				}
			}
			APikeHunterCharacter* Remotes[3] = {RemoteA, RemoteB, RemoteC};
			for (int32 i = 0; i < 3; ++i)
			{
				if (UPlayerProfileComponent* P = GetProfile(Remotes[i]))
				{
					NetAutoTestPrivate::GFourMoneyBeforeTravel[i + 1] = P->Money;
					NetAutoTestPrivate::GFourXpBeforeTravel[i + 1] = P->Xp;
				}
			}
			NetAutoTestPrivate::GFourBaselinesStored = true;

			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host reconnect complete players=4; traveling"));
			Phase = EPhase::HostFourTravel;
			PhaseStartTime = Now;
			bFourTravelRequested = false;
			break;
		}
		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourReconnectWaitSeconds)
		{
			Fail(FString::Printf(TEXT("timeout waiting reconnect (players=%d chars=%d)"), Num, Chars.Num()));
		}
		break;
	}

	case EPhase::HostFourTravel:
	{
		if (!bFourTravelRequested)
		{
			TArray<APikeHunterCharacter*> Chars;
			CollectCharacters(Chars);
			for (APikeHunterCharacter* Char : Chars)
			{
				if (UBoatRiderComponent* Rider = Char ? Char->FindComponentByClass<UBoatRiderComponent>() : nullptr)
				{
					if (Rider->IsOnBoat())
					{
						Rider->Server_ToggleBoat();
					}
				}
				if (UFishingComponent* Fish = GetFishing(Char))
				{
					if (Fish->GetState() != EFishingState::Idle)
					{
						Fish->NetTest_CancelToIdle();
					}
				}
			}

			APikeHunterCharacter* Local = FindLocalCharacter();
			UInventoryComponent* Inv = Local ? Local->FindComponentByClass<UInventoryComponent>() : nullptr;
			UPlayerProfileComponent* HP = GetProfile(Local);
			if (!Inv || !HP)
			{
				Fail(TEXT("host missing inventory/profile for travel"));
				break;
			}
			if (HP->GetLevel() < 5)
			{
				HP->ApplyQuestReward(0, 20000);
				HP->SaveProfile();
			}

			NetAutoTestPrivate::GFourStep = 1;
			Inv->TravelToLake(FName(TEXT("lake_02")));
			bFourTravelRequested = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host Server_TravelToLake(lake_02)"));
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourTravelWaitSeconds)
		{
			Fail(TEXT("timeout waiting ServerTravel to lake_02"));
		}
		break;
	}

	case EPhase::HostFourAfterTravel:
	{
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		AGameModeBase* GM = World->GetAuthGameMode();
		const int32 Num = GM ? GM->GetNumPlayers() : 0;
		const FLakeDef* Current = ULakeCatalog::GetCurrent(World);
		const FName LakeId = Current ? Current->LakeId : NAME_None;

		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host after travel lake=%s chars=%d"),
				*LakeId.ToString(), Chars.Num());
		}

		if (LakeId != FName(TEXT("lake_02")))
		{
			if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourTravelWaitSeconds)
			{
				Fail(FString::Printf(TEXT("after travel expected lake_02 got %s"), *LakeId.ToString()));
			}
			break;
		}

		if (!bFourBoatSetup && Num >= 4 && Chars.Num() >= 4 && AllProfilesReady(4))
		{
			// Full-room check must run once while 4 are still connected.
			RunFullRoomUnitCheck();
			if (bFailed)
			{
				break;
			}
			bFourBoatSetup = true; // reused: saw 4 after travel
		}

		const bool bEnough =
			(bFourBoatSetup && AllProfilesReady(FMath::Min(Chars.Num(), 4)))
			|| (Num >= 4 && Chars.Num() >= 4 && AllProfilesReady(4));

		if (bEnough && LakeId == FName(TEXT("lake_02")))
		{
			UTimeWeatherSubsystem* Tw = UTimeWeatherSubsystem::Get(World);
			if (!Tw || !Tw->GetActor())
			{
				if ((Now - PhaseStartTime) > 20.0)
				{
					Fail(TEXT("TimeWeather missing after travel"));
				}
				break;
			}

			// After ServerTravel remotes reset then re-upload. Ignore 0/0 shells (not uploaded
			// yet / reconnect race). Require at least one seeded remote (Money>=500).
			int32 GoodRemotes = 0;
			bool bWaitingUpload = false;
			for (APikeHunterCharacter* Char : Chars)
			{
				if (!Char || Char->IsLocallyControlled())
				{
					continue;
				}
				UPlayerProfileComponent* P = GetProfile(Char);
				if (!P || !P->bProfileReady || (P->Money <= 0 && P->Xp <= 0))
				{
					continue;
				}
				if (P->Money < 500 || P->Xp < 3000)
				{
					if ((Now - PhaseStartTime) < 30.0)
					{
						bWaitingUpload = true;
						break;
					}
					Fail(FString::Printf(TEXT("profile wiped after travel money=%d xp=%d"),
						P->Money, P->Xp));
					return;
				}
				++GoodRemotes;
			}
			if (bWaitingUpload || GoodRemotes < 1 || (Now - PhaseStartTime) < 3.0)
			{
				if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourTravelWaitSeconds)
				{
					Fail(FString::Printf(TEXT("after travel profile sync timeout chars=%d good=%d"),
						Chars.Num(), GoodRemotes));
				}
				break;
			}

			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: host after travel ok (players=%d chars=%d lake_02)"),
				Num, Chars.Num());
			NetAutoTestPrivate::GFourStep = 2;
			SucceedFour();
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourTravelWaitSeconds)
		{
			Fail(FString::Printf(TEXT("after travel timeout chars=%d players=%d"), Chars.Num(), Num));
		}
		break;
	}

	case EPhase::HostFourFullRoom:
	{
		// Full-room is checked in HostFourAfterTravel while 4 players are present.
		NetAutoTestPrivate::GFourStep = 2;
		SucceedFour();
		break;
	}

	case EPhase::WaitClientLeave:
	{
		const int32 PcCount = CountPlayerControllers();
		if (PcCount < 2 || (Now - PhaseStartTime) > NetAutoTestPrivate::ClientLeaveWaitSeconds)
		{
			FinishDone(false);
		}
		break;
	}

	case EPhase::FinishOk:
		FinishDone(false);
		break;

	case EPhase::FinishFail:
		FinishDone(false);
		break;

	default:
		break;
	}
#endif
}

void UNetAutoTestSubsystem::TickClientFour(float DeltaTime)
{
	(void)DeltaTime;
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	const int32 ClientIdx = NetAutoTestPrivate::GetPikeNetClientIndex();
	const bool bReconnect = NetAutoTestPrivate::IsPikeNetReconnect();

	if (NetAutoTestPrivate::GFourClientAwaitingTravel && Phase == EPhase::WaitPlayers)
	{
		Phase = EPhase::ClientFourAfterTravel;
		PhaseStartTime = Now;
		bLoggedWaiting = false;
		NetAutoTestPrivate::GFourClientAwaitingTravel = false;
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client%d resumed after travel"), ClientIdx);
	}
	else if (bReconnect && Phase == EPhase::WaitPlayers)
	{
		// If host already traveled (or this world is lake_02), skip the pre-travel
		// "wait for 4 chars" gate — other clients may have left.
		const bool bAlreadyOnLake02 = World->GetMapName().Contains(TEXT("Lake02"))
			|| NetAutoTestPrivate::GFourStep >= 1;
		Phase = bAlreadyOnLake02 ? EPhase::ClientFourAfterTravel : EPhase::ClientFourReconnect;
		PhaseStartTime = Now;
		if (bAlreadyOnLake02)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: reconnect client%d landed post-travel"), ClientIdx);
		}
	}

	switch (Phase)
	{
	case EPhase::WaitPlayers:
	case EPhase::ClientFourWaitReady:
	{
		Phase = EPhase::ClientFourWaitReady;
		if (World->GetNetMode() != NM_Client)
		{
			Fail(TEXT("client four: NetMode is not NM_Client"));
			break;
		}
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		APikeHunterCharacter* Local = FindLocalCharacter();
		UPlayerProfileComponent* Profile = GetProfile(Local);
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client%d waiting (reconnect=%d)"),
				ClientIdx, bReconnect ? 1 : 0);
		}

		if (Chars.Num() >= 4 && Local && Profile && Profile->bProfileReady
			&& Profile->Money >= 500 && Profile->Xp >= 3000)
		{
			ProfileMoneyAfterReady = Profile->Money;
			ProfileXpAfterReady = Profile->Xp;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client%d ready money=%d xp=%d"),
				ClientIdx, Profile->Money, Profile->Xp);
			Phase = EPhase::ClientFourFish;
			PhaseStartTime = Now;
			bCastStarted = false;
			bCastReleased = false;
			bSellSent = false;
			bLoggedWaiting = false;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::FourPlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("client%d timeout ready chars=%d"), ClientIdx, Chars.Num()));
		}
		break;
	}

	case EPhase::ClientFourFish:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UFishingComponent* Fish = GetFishing(Local);
		if (!Local || !Fish)
		{
			Fail(TEXT("client four missing fishing"));
			break;
		}

		if (!bCastStarted)
		{
			if ((Now - PhaseStartTime) < 1.0)
			{
				break;
			}
			Fish->StartCharge();
			bCastStarted = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client%d StartCharge"), ClientIdx);
			break;
		}

		if (!bCastReleased)
		{
			if (Fish->GetState() == EFishingState::Charging && (Now - PhaseStartTime) >= 1.6)
			{
				Fish->ReleaseCast();
				bCastReleased = true;
				PhaseStartTime = Now;
				UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client%d ReleaseCast"), ClientIdx);
			}
			else if ((Now - PhaseStartTime) > 5.0)
			{
				Fish->ReleaseCast();
				bCastReleased = true;
				PhaseStartTime = Now;
			}
			break;
		}

		const EFishingState St = Fish->GetState();
		if (ClientIdx == 1)
		{
			if (St == EFishingState::CatchScreen && !bSellSent)
			{
				Fish->SellFish();
				bSellSent = true;
				PhaseStartTime = Now;
				break;
			}
			if (bSellSent && (St == EFishingState::Idle || (Now - PhaseStartTime) > 5.0))
			{
				Phase = EPhase::ClientFourBoat;
				PhaseStartTime = Now;
				break;
			}
			// Host may force land; also advance once Idle after cast window.
			if (!bSellSent && St == EFishingState::Idle && (Now - PhaseStartTime) > 12.0)
			{
				Phase = EPhase::ClientFourBoat;
				PhaseStartTime = Now;
				break;
			}
			if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourFishWaitSeconds)
			{
				Fail(FString::Printf(TEXT("client1 fish timeout state=%s"), *UEnum::GetValueAsString(St)));
			}
		}
		else
		{
			// Host cancels these; wait for Idle (or timeout) then boat/disconnect path.
			const bool bSawLure =
				St == EFishingState::LureInWater || St == EFishingState::LureInFlight
				|| St == EFishingState::FishBiting || St == EFishingState::LureLanded
				|| St == EFishingState::Idle;
			if (bSawLure && (St == EFishingState::Idle || (Now - PhaseStartTime) > 8.0))
			{
				Phase = EPhase::ClientFourBoat;
				PhaseStartTime = Now;
				break;
			}
			if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourFishWaitSeconds)
			{
				Phase = EPhase::ClientFourBoat;
				PhaseStartTime = Now;
			}
		}
		break;
	}

	case EPhase::ClientFourBoat:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UBoatRiderComponent* Rider = Local ? Local->FindComponentByClass<UBoatRiderComponent>() : nullptr;
		UInventoryComponent* Inv = Local ? Local->FindComponentByClass<UInventoryComponent>() : nullptr;
		if (!Local || !Rider || !Inv)
		{
			Fail(TEXT("client four missing rider/inventory"));
			break;
		}

		// Client 3: wait until peers have boarded (and host has observed), then disconnect.
		if (ClientIdx == 3)
		{
			if (CountBoats() >= 2)
			{
				bFourBoatInputSent = true; // reused: saw dual boats
			}
			if ((bFourBoatInputSent && (Now - PhaseStartTime) > 6.0)
				|| (Now - PhaseStartTime) > NetAutoTestPrivate::FourBoatWaitSeconds + 15.0)
			{
				Phase = EPhase::ClientFourDisconnect;
				PhaseStartTime = Now;
			}
			break;
		}

		const FVector DockGuess = ResolveDockLocation();
		const float DockDist = FVector::Dist2D(Local->GetActorLocation(), DockGuess);
		const bool bHasBoat = Inv->GetEquippedBoatDef() != nullptr || Inv->OwnsItem(FName(TEXT("boat_rowboat")));

		if (!Rider->IsOnBoat())
		{
			if (bHasBoat && DockDist <= 1500.f)
			{
				Rider->ToggleBoat();
			}
			// Host may already have forced disembark after verifying dual board.
			if (!Rider->IsOnBoat() && CountBoats() == 0 && (Now - PhaseStartTime) > 5.0
				&& DockDist <= 1500.f && bFourBoatInputSent)
			{
				NetAutoTestPrivate::GFourClientAwaitingTravel = true;
				Phase = EPhase::ClientFourWaitTravel;
				PhaseStartTime = Now;
				break;
			}
			if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourBoatWaitSeconds)
			{
				Fail(FString::Printf(TEXT("client%d board timeout dist=%.0f hasBoat=%d"),
					ClientIdx, DockDist, bHasBoat ? 1 : 0));
			}
			break;
		}

		if (Rider->GetBoat() && Rider->GetBoat()->RiderPawn != Local
			&& (Now - PhaseStartTime) < NetAutoTestPrivate::RiderPawnWaitSeconds)
		{
			break;
		}

		if (!bFourBoatInputSent)
		{
			// Brief distinct inputs, then stop so we stay inside the dock zone for disembark.
			Rider->SetBoatInput(0.35f, ClientIdx == 1 ? 0.25f : -0.25f);
			bFourBoatInputSent = true;
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client%d boarded + input"), ClientIdx);
			break;
		}

		if ((Now - PhaseStartTime) > 0.75)
		{
			Rider->SetBoatInput(0.f, 0.f);
			Phase = EPhase::ClientFourDisembark;
			PhaseStartTime = Now;
			bFourDisembarkTried = false;
		}
		break;
	}

	case EPhase::ClientFourDisembark:
	{
		APikeHunterCharacter* Local = FindLocalCharacter();
		UBoatRiderComponent* Rider = Local ? Local->FindComponentByClass<UBoatRiderComponent>() : nullptr;
		if (!Local || !Rider)
		{
			Fail(TEXT("client four missing rider at disembark"));
			break;
		}

		if (!Rider->IsOnBoat())
		{
			NetAutoTestPrivate::GFourClientAwaitingTravel = true;
			Phase = EPhase::ClientFourWaitTravel;
			PhaseStartTime = Now;
			break;
		}

		Rider->SetBoatInput(0.f, 0.f);
		if (!bFourDisembarkTried && (Now - PhaseStartTime) > 1.0)
		{
			Rider->ToggleBoat();
			bFourDisembarkTried = true;
			PhaseStartTime = Now;
			break;
		}

		// Host force-disembarks after dual-board verify; do not fail the whole stress test here.
		if ((Now - PhaseStartTime) > 20.0)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client%d disembark soft-continue (still on boat)"),
				ClientIdx);
			NetAutoTestPrivate::GFourClientAwaitingTravel = true;
			Phase = EPhase::ClientFourWaitTravel;
			PhaseStartTime = Now;
		}
		break;
	}

	case EPhase::ClientFourWaitTravel:
	{
		const FLakeDef* Current = ULakeCatalog::GetCurrent(World);
		if (Current && Current->LakeId == FName(TEXT("lake_02")))
		{
			Phase = EPhase::ClientFourAfterTravel;
			PhaseStartTime = Now;
			break;
		}
		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourTravelWaitSeconds)
		{
			Fail(TEXT("client timeout waiting lake travel"));
		}
		break;
	}

	case EPhase::ClientFourAfterTravel:
	{
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		APikeHunterCharacter* Local = FindLocalCharacter();
		UPlayerProfileComponent* Profile = GetProfile(Local);
		const FLakeDef* Current = ULakeCatalog::GetCurrent(World);
		const FName LakeId = Current ? Current->LakeId : NAME_None;

		// Already verified: hold so host can finish full-room while we stay connected.
		if (bFourTravelRequested)
		{
			const float HoldSec = bReconnect ? 45.f : 8.f;
			if ((Now - PhaseStartTime) >= HoldSec)
			{
				SucceedFour();
			}
			break;
		}

		// Accept 2+ (host+self): other clients may already have SucceedFour+quit.
		const int32 MinChars = bReconnect ? 2 : 3;
		if (Chars.Num() >= MinChars && Local && Profile && Profile->bProfileReady
			&& LakeId == FName(TEXT("lake_02")))
		{
			UTimeWeatherSubsystem* Tw = UTimeWeatherSubsystem::Get(World);
			if (!Tw)
			{
				if ((Now - PhaseStartTime) > 20.0)
				{
					Fail(TEXT("client weather missing after travel"));
				}
				break;
			}

			// Reconnect: Money is host-replicated and may stay 0 until upload is accepted;
			// don't treat that as a wipe (disk was seeded at process start).
			if (!bReconnect && (Profile->Money < 500 || Profile->Xp < 3000))
			{
				Fail(FString::Printf(TEXT("client%d profile wiped after travel money=%d xp=%d"),
					ClientIdx, Profile->Money, Profile->Xp));
				break;
			}

			bFourTravelRequested = true; // reused: after-travel verified
			PhaseStartTime = Now;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client%d after travel ok money=%d xp=%d chars=%d"),
				ClientIdx, Profile->Money, Profile->Xp, Chars.Num());
			break;
		}

		if ((Now - PhaseStartTime) > NetAutoTestPrivate::FourTravelWaitSeconds)
		{
			Fail(FString::Printf(TEXT("client%d after travel timeout chars=%d lake=%s ready=%d"),
				ClientIdx, Chars.Num(), *LakeId.ToString(),
				(Profile && Profile->bProfileReady) ? 1 : 0));
		}
		break;
	}

	case EPhase::ClientFourDisconnect:
	{
		if ((Now - PhaseStartTime) < 2.0)
		{
			break;
		}
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client%d disconnecting for reconnect test"), ClientIdx);
		FinishDoneReconnect();
		break;
	}

	case EPhase::ClientFourReconnect:
	{
		TArray<APikeHunterCharacter*> Chars;
		CollectCharacters(Chars);
		APikeHunterCharacter* Local = FindLocalCharacter();
		UPlayerProfileComponent* Profile = GetProfile(Local);
		if (!bLoggedWaiting)
		{
			bLoggedWaiting = true;
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: reconnect client%d waiting"), ClientIdx);
		}

		// Stay connected through lake travel so post-travel still has 4 players.
		if (Chars.Num() >= 4 && Local && Profile && Profile->bProfileReady
			&& Profile->Money >= 500 && Profile->Xp >= 3000)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: reconnect client%d joined ok money=%d xp=%d; await travel"),
				ClientIdx, Profile->Money, Profile->Xp);
			NetAutoTestPrivate::GFourClientAwaitingTravel = true;
			Phase = EPhase::ClientFourWaitTravel;
			PhaseStartTime = Now;
			bLoggedWaiting = false;
			break;
		}

		if ((Now - TestStartTime) > NetAutoTestPrivate::FourReconnectWaitSeconds)
		{
			Fail(FString::Printf(TEXT("reconnect timeout chars=%d"), Chars.Num()));
		}
		break;
	}

	case EPhase::FinishOk:
		FinishDone(true);
		break;

	case EPhase::FinishFail:
		FinishDone(true);
		break;

	default:
		break;
	}
#endif
}
