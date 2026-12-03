// Pike Hunter - Online Subsystem session host/find/join/leave (LAN Null now, Steam-ready).

#pragma once

#include "CoreMinimal.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PikeSessionSubsystem.generated.h"

class FOnlineSessionSearch;

/** Single advertised game version string (host + join gate). Change in one place only. */
inline constexpr TCHAR PikeGameVersion[] = TEXT("0.5");

UENUM(BlueprintType)
enum class EPikeSessionState : uint8
{
	Offline UMETA(DisplayName = "Offline"),
	Hosting UMETA(DisplayName = "Hosting"),
	Joining UMETA(DisplayName = "Joining"),
	InSession UMETA(DisplayName = "In Session")
};

USTRUCT(BlueprintType)
struct FPikeSessionInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	FString SessionId;

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	FString RoomName;

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	FString HostName;

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	FString LakeId;

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	int32 CurPlayers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	int32 MaxPlayers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	int32 PingMs = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	bool bVersionOk = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPikeSessionsFound, const TArray<FPikeSessionInfo>&, Results);

/** Clamp advertised/host MaxPlayers into the supported 2..4 range (1→2, 9→4). */
int32 PikeClampMaxPlayers(int32 MaxPlayers);

/** True when OtherVersion matches PikeGameVersion exactly. */
bool PikeIsVersionCompatible(const FString& OtherVersion);

/**
 * GameInstance subsystem wrapping IOnlineSession.
 * Survives OpenLevel / ClientTravel so net autotest mode 4 can resume after host listen travel.
 */
UCLASS()
class UPikeSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Pike|Session")
	void HostSession(const FString& RoomName, int32 MaxPlayers = 4, bool bLan = true);

	/**
	 * Menu lobby host: advertise LakeId, then ?listen travel to the main menu map
	 * (does not open a lake until ALobbyState::Auth_StartGame).
	 */
	UFUNCTION(BlueprintCallable, Category = "Pike|Session")
	void CreateRoom(const FString& RoomName, int32 MaxPlayers, FName LakeId, bool bLan = true);

	UFUNCTION(BlueprintCallable, Category = "Pike|Session")
	void FindSessions(bool bLan = true);

	UFUNCTION(BlueprintCallable, Category = "Pike|Session")
	bool JoinSession(int32 ResultIndex);

	/** Direct ClientTravel join (e.g. "127.0.0.1:7777"). */
	UFUNCTION(BlueprintCallable, Category = "Pike|Session")
	void ConnectByAddress(const FString& Address);

	UFUNCTION(BlueprintCallable, Category = "Pike|Session")
	void LeaveSession();

	/** After leaving a lobby, open the main menu instead of the current lake. */
	UFUNCTION(BlueprintCallable, Category = "Pike|Session")
	void LeaveSessionToMenu();

	UFUNCTION(BlueprintPure, Category = "Pike|Session")
	EPikeSessionState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category = "Pike|Session")
	FString GetRoomName() const { return CurrentRoomName; }

	UFUNCTION(BlueprintPure, Category = "Pike|Session")
	int32 GetMaxPlayers() const { return CurrentMaxPlayers; }

	UFUNCTION(BlueprintPure, Category = "Pike|Session")
	FName GetAdvertisedLakeId() const { return CurrentLakeId; }

	UFUNCTION(BlueprintPure, Category = "Pike|Session")
	const TArray<FPikeSessionInfo>& GetFoundSessions() const { return FoundSessions; }

	UPROPERTY(BlueprintAssignable, Category = "Pike|Session")
	FOnPikeSessionsFound OnSessionsFound;

	/** Custom setting keys (also used when reading search results). */
	static const FName SettingKeyRoomName;
	static const FName SettingKeyLakeId;
	static const FName SettingKeyGameVersion;

private:

	IOnlineSessionPtr GetSessionInterface() const;
	FUniqueNetIdRepl GetLocalNetId() const;
	FString ResolveCurrentMapPath() const;
	FString ResolveCurrentLakeId() const;
	void TravelToMapAsListen();
	void TravelToMapSolo();
	void BeginCreateSession(const FString& RoomName, int32 MaxPlayers, bool bLan);

	static FString GetMainMenuMapPath();
	void FillSessionInfoFromResult(const FOnlineSessionSearchResult& Result, FPikeSessionInfo& Out) const;
	void WriteLocalLanBeaconFile() const;
	void ClearLocalLanBeaconFile() const;
	void MergeLocalLanBeaconResults();
	FString ResolveListenConnectString() const;
	static FString GetLocalLanBeaconPath();

	void OnCreateSessionComplete(FName SessionName, bool bWasSuccessful);
	void OnDestroySessionComplete(FName SessionName, bool bWasSuccessful);
	void OnFindSessionsComplete(bool bWasSuccessful);
	void OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void HandlePostLoadMap(UWorld* LoadedWorld);

	EPikeSessionState State = EPikeSessionState::Offline;
	FString CurrentRoomName;
	int32 CurrentMaxPlayers = 4;
	FName CurrentLakeId = FName(TEXT("lake_01"));
	bool bPendingLan = true;
	FString PendingRoomName;
	int32 PendingMaxPlayers = 4;
	FName PendingLakeId = FName(TEXT("lake_01"));
	FString PendingTravelMap;
	bool bTravelToMenuOnLeave = false;
	bool bDestroyThenCreate = false;
	bool bDestroyForLeave = false;

	TArray<FPikeSessionInfo> FoundSessions;
	TSharedPtr<FOnlineSessionSearch> SessionSearch;
	TArray<FOnlineSessionSearchResult> RawSearchResults;
	/** Parallel to FoundSessions: non-empty means Join uses ClientTravel (localhost beacon). */
	TArray<FString> ResultConnectOverrides;

	FOnCreateSessionCompleteDelegate CreateCompleteDelegate;
	FOnDestroySessionCompleteDelegate DestroyCompleteDelegate;
	FOnFindSessionsCompleteDelegate FindCompleteDelegate;
	FOnJoinSessionCompleteDelegate JoinCompleteDelegate;
	FDelegateHandle CreateCompleteHandle;
	FDelegateHandle DestroyCompleteHandle;
	FDelegateHandle FindCompleteHandle;
	FDelegateHandle JoinCompleteHandle;
};
