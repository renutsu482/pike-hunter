// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PikeHunterGameMode.generated.h"

/**
 * First-person GameMode with a hard room cap (session MaxPlayers, at most 4).
 */
UCLASS(abstract)
class APikeHunterGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APikeHunterGameMode();

	virtual void PreLogin(
		const FString& Options,
		const FString& Address,
		const FUniqueNetIdRepl& UniqueId,
		FString& ErrorMessage) override;

	/** Effective player cap: min(session NumPublicConnections, 4), default 4. */
	int32 GetRoomPlayerCap() const;
};
