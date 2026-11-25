// Pike Hunter - two/three-process network autotest (pike.net.autotest).

#include "Net/NetAutoTest.h"
#include "Boats/Boat.h"
#include "Boats/BoatDock.h"
#include "Boats/BoatRiderComponent.h"
#include "Equipment/InventoryComponent.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/FishingWater.h"
#include "Fishing/Lure.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "PikeHunterCharacter.h"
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
	TEXT("Network autotest mode (0=off, 1=BASIC, 2=FISHING, 3=PROFILE). Non-shipping only."),
	ECVF_Default);

namespace NetAutoTestPrivate
{
	constexpr float PlayerWaitSeconds = 90.f;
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

	/** Only one world per process may own the net test (avoids double-start on client travel). */
	static TWeakObjectPtr<UWorld> GClaimedWorld;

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

	if (ActiveMode != 1 && ActiveMode != 2 && ActiveMode != 3)
	{
		Fail(FString::Printf(TEXT("unsupported mode %d"), ActiveMode));
		return;
	}

	const ENetMode NetMode = World->GetNetMode();
	if (NetMode == NM_ListenServer || NetMode == NM_Standalone)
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
	UE_LOG(LogPikeNetTest, Error, TEXT("NetTest: %s %s"), Tag, *Reason);
	Phase = EPhase::FinishFail;
}

void UNetAutoTestSubsystem::SucceedBasic()
{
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
		if (!bHostForcedLand && (Now - PhaseStartTime) > 1.0)
		{
			if (St == EFishingState::FishBiting || St == EFishingState::Fighting)
			{
				Fish->NetTest_ForceHookAndLand();
				bHostForcedLand = true;
			}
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
			// Brief settle so clients observe Idle/CatchScreen before isolation recast.
			if ((Now - PhaseStartTime) < 2.0 && Fish->GetState() != EFishingState::Idle)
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
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client waiting (playerId=%d role=%d)"), LocalId, RoleIndex);
		}

		if (Chars.Num() >= 3 && Local && RoleIndex >= 1)
		{
			UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: client ready chars=%d playerId=%d role=%d"),
				Chars.Num(), LocalId, RoleIndex);
			Phase = (RoleIndex == 1) ? EPhase::FisherCast : EPhase::ObserverWatchLure;
			PhaseStartTime = Now;
			bCastStarted = false;
			bCastReleased = false;
			bSawFisherProgress = false;
		}
		else if ((Now - TestStartTime) > NetAutoTestPrivate::PlayerWaitSeconds)
		{
			Fail(FString::Printf(TEXT("client timeout chars=%d id=%d role=%d"), Chars.Num(), LocalId, RoleIndex));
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

		if (Fish->GetState() == EFishingState::CatchScreen && !bSellSent)
		{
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
			}

			// After catch screen, cast own lure for isolation (do not wait for Idle —
			// host may recast fisher quickly for the dual-lure check).
			if (bSawFisherProgress
				&& (FS == EFishingState::CatchScreen || FS == EFishingState::Idle)
				&& (Now - PhaseStartTime) > 3.0)
			{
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
