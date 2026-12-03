// Pike Hunter - replicated multiplayer lobby state (room name, lake, slots).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "LobbyState.generated.h"

class APlayerController;

USTRUCT(BlueprintType)
struct FLobbySlot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Lobby")
	FString PlayerName;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby")
	int32 Level = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby")
	bool bReady = false;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby")
	bool bHost = false;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby")
	bool bOccupied = false;

	/** Server-only: controller that owns this slot (not replicated). */
	UPROPERTY(NotReplicated)
	TWeakObjectPtr<APlayerController> Controller;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLobbyToast, const FString&, Message);
DECLARE_MULTICAST_DELEGATE(FOnLobbySlotsChanged);

/**
 * Always-relevant replicated lobby info spawned by AMainMenuGameMode.
 * Mutations go through authority helpers called from AMainMenuPlayerController Server RPCs.
 */
UCLASS()
class ALobbyState : public AInfo
{
	GENERATED_BODY()

public:

	ALobbyState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby, BlueprintReadOnly, Category = "Lobby")
	FString RoomName;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby, BlueprintReadOnly, Category = "Lobby")
	FName LakeId = FName(TEXT("lake_01"));

	UPROPERTY(ReplicatedUsing = OnRep_Lobby, BlueprintReadOnly, Category = "Lobby")
	int32 MaxPlayers = 4;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby, BlueprintReadOnly, Category = "Lobby")
	TArray<FLobbySlot> Slots;

	UPROPERTY(BlueprintAssignable, Category = "Lobby")
	FOnLobbyToast OnLobbyToast;

	FOnLobbySlotsChanged OnSlotsChanged;

	UFUNCTION()
	void OnRep_Lobby();

	/** Host initializes room fields after CreateRoom. */
	void Auth_InitRoom(const FString& InRoomName, int32 InMaxPlayers, FName InLakeId);

	void Auth_RegisterPlayer(APlayerController* PC, const FString& PlayerName, int32 Level);
	void Auth_UnregisterPlayer(APlayerController* PC);
	void Auth_UpdateProfile(APlayerController* PC, const FString& PlayerName, int32 Level);

	/** Returns false if caller is not in a slot (or is host trying to unready — host stays ready). */
	bool Auth_SetReady(APlayerController* PC, bool bReady);

	/** Host only. Rejects lakes above the lowest player level. */
	bool Auth_SetLake(APlayerController* PC, FName NewLakeId);

	/** Host only; requires all clients ready. */
	bool Auth_StartGame(APlayerController* PC);

	bool AreAllClientsReady() const;
	int32 GetLowestPlayerLevel() const;
	int32 FindSlotIndexForController(const APlayerController* PC) const;
	int32 CountOccupied() const;
	bool IsPlayerHost(const APlayerController* PC) const;
	bool IsFull() const;
	FString GetLakeDisplayName() const;

private:

	void NotifyToast(const FString& Message, bool bJoined);
	void TravelAllToLake();
};
