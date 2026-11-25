// Pike Hunter - two-process network autotest (pike.net.autotest).

#include "Net/NetAutoTest.h"
#include "Boats/Boat.h"
#include "Boats/BoatDock.h"
#include "Boats/BoatRiderComponent.h"
#include "Equipment/InventoryComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "PikeHunterCharacter.h"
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
	TEXT("Network autotest mode (0=off, 1=BASIC). Non-shipping only."),
	ECVF_Default);

namespace NetAutoTestPrivate
{
	constexpr float PlayerWaitSeconds = 60.f;
	constexpr float WeatherWaitSeconds = 10.f;
	constexpr float MoveWaitSeconds = 5.f;
	constexpr float BoardWaitSeconds = 25.f;
	constexpr float ClientLeaveWaitSeconds = 30.f;
	constexpr float HostMoveSettleSeconds = 3.0f;
	constexpr float MoveToleranceCm = 150.f;
	constexpr float HourTolerance = 0.5f;

	int32 GetMode()
	{
		const int32 FromCVar = CVarNetAutoTest.GetValueOnGameThread();
		if (FromCVar > 0)
		{
			return FromCVar;
		}

		// -ExecCmds can apply after subsystem init; parse command line as fallback.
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
}

#endif // !UE_BUILD_SHIPPING

void UNetAutoTestSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Phase = EPhase::WaitPlayers;
	bStarted = false;
	bFailed = false;
	bBoatRejectTried = false;
	bLoggedWaiting = false;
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
		bStarted = true;
		TestStartTime = World->GetTimeSeconds();
		PhaseStartTime = TestStartTime;
		Phase = EPhase::WaitPlayers;
		UE_LOG(LogPikeNetTest, Log, TEXT("NetTest: started mode %d netMode=%d"),
			Mode, static_cast<int32>(World->GetNetMode()));
	}

	if (Phase == EPhase::Done)
	{
		return;
	}

	if (Mode != 1)
	{
		Fail(FString::Printf(TEXT("unsupported mode %d"), Mode));
		return;
	}

	const ENetMode NetMode = World->GetNetMode();
	if (NetMode == NM_ListenServer || NetMode == NM_Standalone)
	{
		TickHost(DeltaTime);
	}
	else if (NetMode == NM_Client)
	{
		TickClient(DeltaTime);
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
	// Keep clearly inland of the temp dock so ToggleBoat rejects before teleport.
	const FVector Dock = ResolveDockLocation();
	return Dock + FVector(0.f, -2800.f, 80.f);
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
	UE_LOG(LogPikeNetTest, Error, TEXT("NetTest: BASIC FAIL %s"), *Reason);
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

void UNetAutoTestSubsystem::TickHost(float DeltaTime)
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
		// Give the client time to observe the move and attempt a rejected ToggleBoat.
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

			// Local host pawn must be the only one with a HUD when rendering.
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

void UNetAutoTestSubsystem::TickClient(float DeltaTime)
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
		// Temp dock is not replicated; host teleports us onto it — use location.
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
				Fail(TEXT("client boat RiderPawn mismatch"));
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
