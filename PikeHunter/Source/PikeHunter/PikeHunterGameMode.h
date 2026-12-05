// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PikeHunterGameMode.generated.h"

/**
 * First-person GameMode with a hard room cap (session MaxPlayers, at most 4).
 * Also forces rock foliage instances to block pawns (Nanite ISM collision can be missing at runtime).
 */
UCLASS(abstract)
class APikeHunterGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APikeHunterGameMode();

	virtual void BeginPlay() override;

	virtual void PreLogin(
		const FString& Options,
		const FString& Address,
		const FUniqueNetIdRepl& UniqueId,
		FString& ErrorMessage) override;

	/** Effective player cap: min(session NumPublicConnections, 4), default 4. */
	int32 GetRoomPlayerCap() const;

protected:

	/**
	 * Ensure rock InstancedStaticMesh components block pawns (idempotent).
	 * Spawns flattened sphere proxies sized to each rock instance (no oversized cubes).
	 */
	void EnsureRockFoliageBlocksPawns();
};
