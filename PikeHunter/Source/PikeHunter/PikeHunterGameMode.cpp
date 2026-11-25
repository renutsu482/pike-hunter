// Copyright Epic Games, Inc. All Rights Reserved.

#include "PikeHunterGameMode.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"

APikeHunterGameMode::APikeHunterGameMode()
{
	// stub
}

int32 APikeHunterGameMode::GetRoomPlayerCap() const
{
	int32 Cap = 4;
	if (const IOnlineSessionPtr Sessions = Online::GetSessionInterface(GetWorld()))
	{
		if (const FNamedOnlineSession* Named = Sessions->GetNamedSession(NAME_GameSession))
		{
			if (Named->SessionSettings.NumPublicConnections > 0)
			{
				Cap = Named->SessionSettings.NumPublicConnections;
			}
		}
	}
	return FMath::Clamp(Cap, 1, 4);
}

void APikeHunterGameMode::PreLogin(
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

	const int32 Cap = GetRoomPlayerCap();
	if (GetNumPlayers() >= Cap)
	{
		ErrorMessage = TEXT("Room is full");
	}
}
