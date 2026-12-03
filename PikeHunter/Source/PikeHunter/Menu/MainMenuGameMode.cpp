// Pike Hunter - main menu game mode.

#include "Menu/MainMenuGameMode.h"
#include "Menu/LobbyState.h"
#include "Menu/MainMenuPlayerController.h"
#include "Net/PikeSessionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

AMainMenuGameMode::AMainMenuGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = AMainMenuPlayerController::StaticClass();
	SpectatorClass = nullptr;
	bStartPlayersAsSpectators = false;
}

void AMainMenuGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	EnsureLobbyState();
}

void AMainMenuGameMode::EnsureLobbyState()
{
	if (LobbyState || !HasAuthority() || !GetWorld())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.Name = TEXT("LobbyState");
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	LobbyState = GetWorld()->SpawnActor<ALobbyState>(ALobbyState::StaticClass(), Params);
}

void AMainMenuGameMode::PreLogin(
	const FString& Options,
	const FString& Address,
	const FUniqueNetIdRepl& UniqueId,
	FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (!ErrorMessage.IsEmpty())
	{
		return;
	}

	int32 Cap = 4;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UPikeSessionSubsystem* Sess = GI->GetSubsystem<UPikeSessionSubsystem>())
		{
			Cap = Sess->GetMaxPlayers() > 0 ? Sess->GetMaxPlayers() : Cap;
		}
	}
	if (LobbyState)
	{
		Cap = LobbyState->MaxPlayers > 0 ? LobbyState->MaxPlayers : Cap;
		if (LobbyState->IsFull())
		{
			ErrorMessage = TEXT("Room is full");
		}
	}
	else if (GetNumPlayers() >= Cap)
	{
		ErrorMessage = TEXT("Room is full");
	}
}

void AMainMenuGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	EnsureLobbyState();
	if (AMainMenuPlayerController* MenuPC = Cast<AMainMenuPlayerController>(NewPlayer))
	{
		MenuPC->Client_OnJoinedMenu();
	}
}

void AMainMenuGameMode::Logout(AController* Exiting)
{
	if (LobbyState)
	{
		LobbyState->Auth_UnregisterPlayer(Cast<APlayerController>(Exiting));
	}
	Super::Logout(Exiting);
}
