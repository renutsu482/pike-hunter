// Pike Hunter - game mode for Lvl_MainMenu (no pawn, lobby state).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MainMenuGameMode.generated.h"

class ALobbyState;

UCLASS()
class AMainMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:

	AMainMenuGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void PreLogin(
		const FString& Options,
		const FString& Address,
		const FUniqueNetIdRepl& UniqueId,
		FString& ErrorMessage) override;

	ALobbyState* GetLobbyState() const { return LobbyState; }

protected:

	UPROPERTY()
	TObjectPtr<ALobbyState> LobbyState;

	void EnsureLobbyState();
};
