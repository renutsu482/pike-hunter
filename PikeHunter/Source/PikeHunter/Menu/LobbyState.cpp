// Pike Hunter - replicated multiplayer lobby state.

#include "Menu/LobbyState.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Audio/PikeAudioTypes.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Lake/LakeCatalog.h"
#include "Net/UnrealNetwork.h"

ALobbyState::ALobbyState()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
}

void ALobbyState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALobbyState, RoomName);
	DOREPLIFETIME(ALobbyState, LakeId);
	DOREPLIFETIME(ALobbyState, MaxPlayers);
	DOREPLIFETIME(ALobbyState, Slots);
}

void ALobbyState::OnRep_Lobby()
{
	OnSlotsChanged.Broadcast();
}

void ALobbyState::NotifyToast(const FString& Message, bool bJoined)
{
	OnLobbyToast.Broadcast(Message);
	if (UWorld* World = GetWorld())
	{
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(World))
		{
			Audio->Play2D(bJoined ? EPikeSound::UiOpen : EPikeSound::UiClose);
		}
	}
}

void ALobbyState::Auth_InitRoom(const FString& InRoomName, int32 InMaxPlayers, FName InLakeId)
{
	if (!HasAuthority())
	{
		return;
	}
	RoomName = InRoomName.IsEmpty() ? TEXT("Room") : InRoomName;
	MaxPlayers = FMath::Clamp(InMaxPlayers, 2, 4);
	LakeId = InLakeId.IsNone() ? FName(TEXT("lake_01")) : InLakeId;
	Slots.SetNum(MaxPlayers);
	for (FLobbySlot& Slot : Slots)
	{
		Slot = FLobbySlot();
	}
	OnSlotsChanged.Broadcast();
}

void ALobbyState::Auth_RegisterPlayer(APlayerController* PC, const FString& PlayerName, int32 Level)
{
	if (!HasAuthority() || !PC)
	{
		return;
	}

	const int32 Existing = FindSlotIndexForController(PC);
	if (Existing != INDEX_NONE)
	{
		Slots[Existing].PlayerName = PlayerName.IsEmpty() ? TEXT("Player") : PlayerName;
		Slots[Existing].Level = FMath::Max(1, Level);
		OnSlotsChanged.Broadcast();
		return;
	}

	if (IsFull())
	{
		return;
	}

	int32 FreeIdx = INDEX_NONE;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (!Slots[i].bOccupied)
		{
			FreeIdx = i;
			break;
		}
	}
	if (FreeIdx == INDEX_NONE)
	{
		return;
	}

	const bool bFirst = CountOccupied() == 0;
	FLobbySlot& Slot = Slots[FreeIdx];
	Slot.bOccupied = true;
	Slot.Controller = PC;
	Slot.PlayerName = PlayerName.IsEmpty() ? TEXT("Player") : PlayerName;
	Slot.Level = FMath::Max(1, Level);
	Slot.bHost = bFirst;
	Slot.bReady = bFirst;

	if (!bFirst)
	{
		NotifyToast(FString::Printf(TEXT("%s joined"), *Slot.PlayerName), true);
	}
	OnSlotsChanged.Broadcast();
}

void ALobbyState::Auth_UnregisterPlayer(APlayerController* PC)
{
	if (!HasAuthority() || !PC)
	{
		return;
	}
	const int32 Idx = FindSlotIndexForController(PC);
	if (Idx == INDEX_NONE)
	{
		return;
	}

	const FString LeftName = Slots[Idx].PlayerName;
	const bool bWasHost = Slots[Idx].bHost;
	Slots[Idx] = FLobbySlot();

	if (!LeftName.IsEmpty())
	{
		NotifyToast(FString::Printf(TEXT("%s left"), *LeftName), false);
	}

	if (bWasHost)
	{
		for (FLobbySlot& Slot : Slots)
		{
			if (Slot.bOccupied)
			{
				Slot.bHost = true;
				Slot.bReady = true;
				break;
			}
		}
	}
	OnSlotsChanged.Broadcast();
}

void ALobbyState::Auth_UpdateProfile(APlayerController* PC, const FString& PlayerName, int32 Level)
{
	if (!HasAuthority() || !PC)
	{
		return;
	}
	const int32 Idx = FindSlotIndexForController(PC);
	if (Idx == INDEX_NONE)
	{
		Auth_RegisterPlayer(PC, PlayerName, Level);
		return;
	}
	Slots[Idx].PlayerName = PlayerName.IsEmpty() ? Slots[Idx].PlayerName : PlayerName;
	Slots[Idx].Level = FMath::Max(1, Level);
	OnSlotsChanged.Broadcast();
}

bool ALobbyState::Auth_SetReady(APlayerController* PC, bool bReady)
{
	if (!HasAuthority() || !PC)
	{
		return false;
	}
	const int32 Idx = FindSlotIndexForController(PC);
	if (Idx == INDEX_NONE)
	{
		return false;
	}
	if (Slots[Idx].bHost)
	{
		Slots[Idx].bReady = true; // host always ready
		OnSlotsChanged.Broadcast();
		return true;
	}
	Slots[Idx].bReady = bReady;
	OnSlotsChanged.Broadcast();
	return true;
}

bool ALobbyState::Auth_SetLake(APlayerController* PC, FName NewLakeId)
{
	if (!HasAuthority() || !IsPlayerHost(PC))
	{
		return false;
	}
	const ULakeCatalog* Catalog = ULakeCatalog::Get();
	const FLakeDef* Def = Catalog ? Catalog->Find(NewLakeId) : nullptr;
	if (!Def)
	{
		return false;
	}
	if (Def->MinLevel > GetLowestPlayerLevel())
	{
		return false;
	}
	LakeId = NewLakeId;
	OnSlotsChanged.Broadcast();
	return true;
}

bool ALobbyState::Auth_StartGame(APlayerController* PC)
{
	if (!HasAuthority() || !IsPlayerHost(PC))
	{
		return false;
	}
	if (!AreAllClientsReady() || CountOccupied() < 1)
	{
		return false;
	}
	TravelAllToLake();
	return true;
}

bool ALobbyState::AreAllClientsReady() const
{
	for (const FLobbySlot& Slot : Slots)
	{
		if (!Slot.bOccupied || Slot.bHost)
		{
			continue;
		}
		if (!Slot.bReady)
		{
			return false;
		}
	}
	return true;
}

int32 ALobbyState::GetLowestPlayerLevel() const
{
	int32 Lowest = MAX_int32;
	for (const FLobbySlot& Slot : Slots)
	{
		if (Slot.bOccupied)
		{
			Lowest = FMath::Min(Lowest, Slot.Level);
		}
	}
	return Lowest == MAX_int32 ? 1 : Lowest;
}

int32 ALobbyState::FindSlotIndexForController(const APlayerController* PC) const
{
	if (!PC)
	{
		return INDEX_NONE;
	}
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (Slots[i].bOccupied && Slots[i].Controller.Get() == PC)
		{
			return i;
		}
	}
	return INDEX_NONE;
}

int32 ALobbyState::CountOccupied() const
{
	int32 N = 0;
	for (const FLobbySlot& Slot : Slots)
	{
		if (Slot.bOccupied)
		{
			++N;
		}
	}
	return N;
}

bool ALobbyState::IsPlayerHost(const APlayerController* PC) const
{
	const int32 Idx = FindSlotIndexForController(PC);
	return Idx != INDEX_NONE && Slots[Idx].bHost;
}

bool ALobbyState::IsFull() const
{
	return CountOccupied() >= MaxPlayers && MaxPlayers > 0;
}

FString ALobbyState::GetLakeDisplayName() const
{
	if (const FLakeDef* Def = ULakeCatalog::Get() ? ULakeCatalog::Get()->Find(LakeId) : nullptr)
	{
		return Def->DisplayName.ToString();
	}
	return LakeId.ToString();
}

void ALobbyState::TravelAllToLake()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FLakeDef* Def = ULakeCatalog::Get() ? ULakeCatalog::Get()->Find(LakeId) : nullptr;
	const FString MapPath = Def && !Def->MapPath.IsEmpty() ? Def->MapPath : TEXT("/Game/Lake/Lvl_Lake01");
	World->ServerTravel(MapPath + TEXT("?listen"), true);
}
