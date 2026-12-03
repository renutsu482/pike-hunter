// Pike Hunter - main menu player controller.

#include "Menu/MainMenuPlayerController.h"
#include "Menu/LobbyState.h"
#include "Menu/MainMenuGameMode.h"
#include "Menu/MainMenuWidget.h"
#include "Fishing/StageShotTool.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Lake/LakeCatalog.h"
#include "Progression/PikeSaveGame.h"
#include "Progression/ProgressionData.h"
#include "Weather/TimeWeatherActor.h"

AMainMenuPlayerController::AMainMenuPlayerController()
{
	bShowMouseCursor = true;
	PrimaryActorTick.bCanEverTick = true;
}

void AMainMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();

	bShowMouseCursor = true;
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);

	SetupMenuCamera();
	ApplyGoldenHour();
	EnsureMenuWidget();
	StartMenuAmbience();
	ReportProfileToLobby();
}

void AMainMenuPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopMenuAmbience();
	if (MenuWidget)
	{
		MenuWidget->RemoveFromParent();
		MenuWidget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void AMainMenuPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplyCameraSway(DeltaSeconds);

#if !UE_BUILD_SHIPPING
	PikeTickMenuStageShots(this, DeltaSeconds);
	AutoTest_TickMainMenu(DeltaSeconds);
#endif
}

void AMainMenuPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	// Escape / navigation handled via widget focus + key events on the widget.
}

void AMainMenuPlayerController::SetupMenuCamera()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	MenuCamera = nullptr;
	for (TActorIterator<ACameraActor> It(World); It; ++It)
	{
		ACameraActor* Cam = *It;
		if (Cam && Cam->ActorHasTag(FName(TEXT("MenuCamera"))))
		{
			MenuCamera = Cam;
			break;
		}
	}
	if (!MenuCamera)
	{
		for (TActorIterator<ACameraActor> It(World); It; ++It)
		{
			MenuCamera = *It;
			break;
		}
	}
	if (!MenuCamera)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		MenuCamera = World->SpawnActor<ACameraActor>(
			ACameraActor::StaticClass(),
			FVector(0.f, -2500.f, 350.f),
			FRotator(-8.f, 90.f, 0.f),
			Params);
		if (MenuCamera)
		{
			MenuCamera->Tags.Add(FName(TEXT("MenuCamera")));
		}
	}

	if (MenuCamera)
	{
		CameraBaseLocation = MenuCamera->GetActorLocation();
		CameraBaseRotation = MenuCamera->GetActorRotation();
		SetViewTarget(MenuCamera);
		bCameraReady = true;
	}
}

void AMainMenuPlayerController::ApplyCameraSway(float DeltaSeconds)
{
	if (!bCameraReady || !MenuCamera)
	{
		return;
	}
	CameraSwayTime += DeltaSeconds;
	constexpr float Period = 45.f;
	const float Phase = CameraSwayTime * (2.f * PI / Period);
	const float Yaw = 7.f * FMath::Sin(Phase);
	const float Pitch = 1.5f * FMath::Sin(Phase * 0.7f + 0.4f);
	const FVector Drift(
		25.f * FMath::Sin(Phase * 0.55f),
		25.f * FMath::Cos(Phase * 0.4f),
		12.f * FMath::Sin(Phase * 0.35f + 1.2f));

	MenuCamera->SetActorLocation(CameraBaseLocation + Drift);
	MenuCamera->SetActorRotation(CameraBaseRotation + FRotator(Pitch, Yaw, 0.f));
	if (GetViewTarget() != MenuCamera)
	{
		SetViewTarget(MenuCamera);
	}
}

void AMainMenuPlayerController::ApplyGoldenHour()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TActorIterator<ATimeWeatherActor> It(World); It; ++It)
	{
		It->DebugSetHour(18.f + 20.f / 60.f);
		It->DebugSetWeather(FName(TEXT("clear")));
		break;
	}
}

void AMainMenuPlayerController::EnsureMenuWidget()
{
	if (MenuWidget || !IsLocalController())
	{
		return;
	}
	MenuWidget = CreateWidget<UMainMenuWidget>(this, UMainMenuWidget::StaticClass());
	if (MenuWidget)
	{
		MenuWidget->AddToViewport(100);
		MenuWidget->SetOwningMenuPC(this);
		MenuWidget->ShowMain();
	}
}

void AMainMenuPlayerController::StartMenuAmbience()
{
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Audio->SetMenuOpen(true);
		Audio->ForceAmbienceUpdate();
		Audio->SetLoopVolume(EPikeSound::AmbWindLoop, 0.5f, 0.5f);
		Audio->SetLoopVolume(EPikeSound::AmbWaterLoop, 0.5f, 0.5f);
		Audio->SetLoopVolume(EPikeSound::AmbBirdsLoop, 0.5f, 0.5f);
	}
}

void AMainMenuPlayerController::StopMenuAmbience()
{
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Audio->SetMenuOpen(false);
	}
}

ALobbyState* AMainMenuPlayerController::FindLobbyState() const
{
	if (const AMainMenuGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AMainMenuGameMode>() : nullptr)
	{
		if (ALobbyState* Lobby = GM->GetLobbyState())
		{
			return Lobby;
		}
	}
	for (TActorIterator<ALobbyState> It(GetWorld()); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

AMainMenuPlayerController::FMenuProfileSnapshot AMainMenuPlayerController::LoadMenuProfile() const
{
	FMenuProfileSnapshot Snap;
	const FString Slot = UPikeSaveGame::DefaultSlotName;
#if !UE_BUILD_SHIPPING
	if (const IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.fishing.autotest")))
	{
		if (CVar->GetInt() == 60)
		{
			// Autotest may inject a simulated profile via widget helpers; default disk slot still OK.
		}
	}
#endif
	if (!UGameplayStatics::DoesSaveGameExist(Slot, UPikeSaveGame::UserIndex))
	{
		return Snap;
	}
	if (UPikeSaveGame* Save = Cast<UPikeSaveGame>(
		UGameplayStatics::LoadGameFromSlot(Slot, UPikeSaveGame::UserIndex)))
	{
		Snap.bHasSave = true;
		Snap.Money = Save->Money;
		Snap.LastLakeId = Save->LastLakeId.IsNone() ? FName(TEXT("lake_01")) : Save->LastLakeId;
		const UProgressionData* Prog = GetDefault<UProgressionData>();
		int32 Level = 1;
		int32 Remaining = FMath::Max(Save->Xp, 0);
		if (Prog)
		{
			while (Level < Prog->MaxLevel)
			{
				const int32 Need = Prog->XpToNextLevel(Level);
				if (Remaining < Need)
				{
					break;
				}
				Remaining -= Need;
				++Level;
			}
		}
		Snap.Level = Level;
	}
	return Snap;
}

bool AMainMenuPlayerController::HasSaveProfile() const
{
	return LoadMenuProfile().bHasSave;
}

FString AMainMenuPlayerController::ResolveContinueMapPath() const
{
	const FMenuProfileSnapshot Snap = LoadMenuProfile();
	if (!Snap.bHasSave)
	{
		return TEXT("/Game/Lake/Lvl_Lake01");
	}
	const ULakeCatalog* Catalog = ULakeCatalog::Get();
	const FLakeDef* Def = Catalog ? Catalog->Find(Snap.LastLakeId) : nullptr;
	if (!Def || Def->MinLevel > Snap.Level)
	{
		return TEXT("/Game/Lake/Lvl_Lake01");
	}
	return Def->MapPath.IsEmpty() ? TEXT("/Game/Lake/Lvl_Lake01") : Def->MapPath;
}

void AMainMenuPlayerController::RequestOpenLevel(const FString& MapPath)
{
	if (bAutoTestBlockTravel)
	{
		AutoTestPendingTravelMap = MapPath;
		return;
	}
	UGameplayStatics::OpenLevel(this, FName(*MapPath));
}

void AMainMenuPlayerController::ReportProfileToLobby()
{
	const FMenuProfileSnapshot Snap = LoadMenuProfile();
	ALobbyState* Lobby = FindLobbyState();
	const bool bInRoom = Lobby && (!Lobby->RoomName.IsEmpty() || Lobby->CountOccupied() > 0);
	const ENetMode NetMode = GetWorld() ? GetWorld()->GetNetMode() : NM_Standalone;
	if (!bInRoom && NetMode == NM_Standalone)
	{
		return;
	}
	if (GetLocalRole() == ROLE_Authority)
	{
		if (Lobby)
		{
			Lobby->Auth_RegisterPlayer(this, Snap.PlayerName, Snap.Level);
		}
	}
	else
	{
		Server_LobbyReportProfile(Snap.PlayerName, Snap.Level);
	}
}

void AMainMenuPlayerController::Server_LobbyReportProfile_Implementation(const FString& PlayerName, int32 Level)
{
	if (ALobbyState* Lobby = FindLobbyState())
	{
		Lobby->Auth_UpdateProfile(this, PlayerName, Level);
	}
}

void AMainMenuPlayerController::Server_LobbySetReady_Implementation(bool bReady)
{
	if (ALobbyState* Lobby = FindLobbyState())
	{
		Lobby->Auth_SetReady(this, bReady);
	}
}

void AMainMenuPlayerController::Server_LobbySetLake_Implementation(FName LakeId)
{
	if (ALobbyState* Lobby = FindLobbyState())
	{
		Lobby->Auth_SetLake(this, LakeId);
	}
}

void AMainMenuPlayerController::Server_LobbyStartGame_Implementation()
{
	if (ALobbyState* Lobby = FindLobbyState())
	{
		Lobby->Auth_StartGame(this);
	}
}

void AMainMenuPlayerController::Client_OnJoinedMenu_Implementation()
{
	EnsureMenuWidget();
	ReportProfileToLobby();
	if (MenuWidget)
	{
		const ENetMode NetMode = GetWorld() ? GetWorld()->GetNetMode() : NM_Standalone;
		ALobbyState* Lobby = FindLobbyState();
		const bool bShowLobby = (NetMode == NM_Client)
			|| (NetMode == NM_ListenServer && Lobby && !Lobby->RoomName.IsEmpty());
		if (bShowLobby)
		{
			MenuWidget->ShowLobby();
		}
		else
		{
			MenuWidget->ShowMain();
		}
	}
}

void AMainMenuPlayerController::HandleEscape()
{
	if (MenuWidget)
	{
		MenuWidget->HandleEscape();
	}
}

void AMainMenuPlayerController::HandleMenuNavigate(int32 Delta)
{
	if (MenuWidget)
	{
		MenuWidget->Navigate(Delta);
	}
}

void AMainMenuPlayerController::HandleMenuConfirm()
{
	if (MenuWidget)
	{
		MenuWidget->ConfirmSelection();
	}
}

FVector AMainMenuPlayerController::GetMenuCameraLocation() const
{
	return MenuCamera ? MenuCamera->GetActorLocation() : FVector::ZeroVector;
}

FRotator AMainMenuPlayerController::GetMenuCameraRotation() const
{
	return MenuCamera ? MenuCamera->GetActorRotation() : FRotator::ZeroRotator;
}

void AMainMenuPlayerController::AdvanceMenuCameraSway(float DeltaSeconds)
{
	ApplyCameraSway(DeltaSeconds);
}

#if !UE_BUILD_SHIPPING
void AMainMenuPlayerController::AutoTest_TickMainMenu(float /*DeltaTime*/)
{
	const IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.fishing.autotest"));
	const int32 Mode = CVar ? CVar->GetInt() : 0;
	if (Mode != 60 || bAutoTestFinished || !IsLocalController())
	{
		return;
	}

	UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (!bAutoTestQueued)
	{
		if (Now < 1.0)
		{
			return;
		}
		bAutoTestQueued = true;
		bAutoTestBlockTravel = true;
		AutoTestPhase = 0;
		AutoTestPhaseStart = Now;
		UE_LOG(LogTemp, Log, TEXT("AutoTest: running main menu checks"));
	}

	if (MenuWidget)
	{
		MenuWidget->AutoTest_RunMainMenu();
		bAutoTestFinished = true;
	}
}
#endif
