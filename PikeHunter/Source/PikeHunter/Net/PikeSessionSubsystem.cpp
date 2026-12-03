// Pike Hunter - Online Subsystem session host/find/join/leave.

#include "Net/PikeSessionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Lake/LakeCatalog.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogPikeSession, Log, All);

const FName UPikeSessionSubsystem::SettingKeyRoomName(TEXT("PH_ROOM"));
const FName UPikeSessionSubsystem::SettingKeyLakeId(TEXT("PH_LAKE"));
const FName UPikeSessionSubsystem::SettingKeyGameVersion(TEXT("PH_VER"));

int32 PikeClampMaxPlayers(int32 MaxPlayers)
{
	return FMath::Clamp(MaxPlayers, 2, 4);
}

bool PikeIsVersionCompatible(const FString& OtherVersion)
{
	return OtherVersion.Equals(FString(PikeGameVersion), ESearchCase::CaseSensitive);
}

#if !UE_BUILD_SHIPPING
namespace PikeSessionConsole
{
	UPikeSessionSubsystem* Resolve(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		UGameInstance* GI = World->GetGameInstance();
		return GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;
	}

	static FAutoConsoleCommandWithWorldAndArgs GHostCmd(
		TEXT("pike.net.host"),
		TEXT("Host a LAN session: pike.net.host [RoomName] [MaxPlayers=4]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UPikeSessionSubsystem* Sess = Resolve(World);
			if (!Sess)
			{
				return;
			}
			const FString Name = Args.Num() > 0 ? Args[0] : TEXT("Room");
			const int32 MaxP = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 4;
			Sess->HostSession(Name, MaxP, true);
		}));

	static FAutoConsoleCommandWithWorldAndArgs GFindCmd(
		TEXT("pike.net.find"),
		TEXT("Find LAN sessions."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& /*Args*/, UWorld* World)
		{
			if (UPikeSessionSubsystem* Sess = Resolve(World))
			{
				Sess->FindSessions(true);
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs GJoinCmd(
		TEXT("pike.net.join"),
		TEXT("Join a found session by index: pike.net.join <i>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UPikeSessionSubsystem* Sess = Resolve(World);
			if (!Sess || Args.Num() < 1)
			{
				UE_LOG(LogPikeSession, Warning, TEXT("pike.net.join <index> required"));
				return;
			}
			Sess->JoinSession(FCString::Atoi(*Args[0]));
		}));

	static FAutoConsoleCommandWithWorldAndArgs GLeaveCmd(
		TEXT("pike.net.leave"),
		TEXT("Leave / destroy the current session."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& /*Args*/, UWorld* World)
		{
			if (UPikeSessionSubsystem* Sess = Resolve(World))
			{
				Sess->LeaveSession();
			}
		}));
}
#endif

void UPikeSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	CreateCompleteDelegate = FOnCreateSessionCompleteDelegate::CreateUObject(
		this, &UPikeSessionSubsystem::OnCreateSessionComplete);
	DestroyCompleteDelegate = FOnDestroySessionCompleteDelegate::CreateUObject(
		this, &UPikeSessionSubsystem::OnDestroySessionComplete);
	FindCompleteDelegate = FOnFindSessionsCompleteDelegate::CreateUObject(
		this, &UPikeSessionSubsystem::OnFindSessionsComplete);
	JoinCompleteDelegate = FOnJoinSessionCompleteDelegate::CreateUObject(
		this, &UPikeSessionSubsystem::OnJoinSessionComplete);

	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UPikeSessionSubsystem::HandlePostLoadMap);
}

void UPikeSessionSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateCompleteHandle);
		Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyCompleteHandle);
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindCompleteHandle);
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinCompleteHandle);
	}
	Super::Deinitialize();
}

void UPikeSessionSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	if (!LoadedWorld || LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	// Refresh localhost beacon after ?listen travel so port/timestamp stay valid.
	if (State == EPikeSessionState::Hosting)
	{
		WriteLocalLanBeaconFile();
	}
}

IOnlineSessionPtr UPikeSessionSubsystem::GetSessionInterface() const
{
	return Online::GetSessionInterface(GetWorld());
}

FUniqueNetIdRepl UPikeSessionSubsystem::GetLocalNetId() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const ULocalPlayer* LP = World->GetFirstLocalPlayerFromController())
		{
			return LP->GetPreferredUniqueNetId();
		}
	}
	return FUniqueNetIdRepl();
}

FString UPikeSessionSubsystem::ResolveCurrentMapPath() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const FLakeDef* Lake = ULakeCatalog::GetCurrent(World))
		{
			if (!Lake->MapPath.IsEmpty())
			{
				return Lake->MapPath;
			}
		}

		FString MapName = UGameplayStatics::GetCurrentLevelName(World, true);
		if (!MapName.IsEmpty())
		{
			return MapName;
		}
	}
	return TEXT("/Game/Lake/Lvl_Lake01");
}

FString UPikeSessionSubsystem::ResolveCurrentLakeId() const
{
	if (!CurrentLakeId.IsNone())
	{
		return CurrentLakeId.ToString();
	}
	if (!PendingLakeId.IsNone())
	{
		return PendingLakeId.ToString();
	}
	if (const UWorld* World = GetWorld())
	{
		if (const FLakeDef* Lake = ULakeCatalog::GetCurrent(World))
		{
			return Lake->LakeId.ToString();
		}
	}
	return TEXT("lake_01");
}

FString UPikeSessionSubsystem::GetMainMenuMapPath()
{
	return TEXT("/Game/Menu/Lvl_MainMenu");
}

FString UPikeSessionSubsystem::GetLocalLanBeaconPath()
{
	return FPaths::ProjectSavedDir() / TEXT("PikeLanBeacon.txt");
}

FString UPikeSessionSubsystem::ResolveListenConnectString() const
{
	int32 Port = 7777;
	FParse::Value(FCommandLine::Get(), TEXT("Port="), Port);
	if (const UWorld* World = GetWorld())
	{
		if (World->URL.Port > 0)
		{
			Port = World->URL.Port;
		}
	}
	return FString::Printf(TEXT("127.0.0.1:%d"), Port);
}

void UPikeSessionSubsystem::WriteLocalLanBeaconFile() const
{
	/*
	 * Windows does not deliver UDP broadcast (255.255.255.255) to other sockets on the
	 * same machine, so OnlineSubsystemNull LAN FindSessions often returns 0 results for
	 * two local processes. We also advertise on localhost via a short-lived file the
	 * client merges into FindSessions results (Steam/internet path unaffected).
	 */
	const FString Path = GetLocalLanBeaconPath();
	const FString Body = FString::Printf(
		TEXT("%s\n%s\n%s\n%d\n%s\n%lld\n"),
		*CurrentRoomName,
		*ResolveCurrentLakeId(),
		PikeGameVersion,
		CurrentMaxPlayers,
		*ResolveListenConnectString(),
		static_cast<long long>(FDateTime::UtcNow().ToUnixTimestamp()));
	if (FFileHelper::SaveStringToFile(Body, *Path))
	{
		UE_LOG(LogPikeSession, Log, TEXT("Session: wrote local LAN beacon %s"), *Path);
	}
	else
	{
		UE_LOG(LogPikeSession, Warning, TEXT("Session: failed to write LAN beacon %s"), *Path);
	}
}

void UPikeSessionSubsystem::ClearLocalLanBeaconFile() const
{
	const FString Path = GetLocalLanBeaconPath();
	IFileManager::Get().Delete(*Path, false, true, true);
}

void UPikeSessionSubsystem::MergeLocalLanBeaconResults()
{
	const FString Path = GetLocalLanBeaconPath();
	FString Body;
	if (!FFileHelper::LoadFileToString(Body, *Path))
	{
		return;
	}

	TArray<FString> Lines;
	Body.ParseIntoArrayLines(Lines, false);
	if (Lines.Num() < 6)
	{
		return;
	}

	const FString& Room = Lines[0];
	const FString& Lake = Lines[1];
	const FString& Ver = Lines[2];
	const int32 MaxP = FCString::Atoi(*Lines[3]);
	const FString& Connect = Lines[4];
	const int64 Stamp = FCString::Atoi64(*Lines[5]);
	const int64 Now = FDateTime::UtcNow().ToUnixTimestamp();
	if (Now - Stamp > 180)
	{
		UE_LOG(LogPikeSession, Log, TEXT("Session: local LAN beacon stale (%lld s)"), Now - Stamp);
		return;
	}

	for (const FPikeSessionInfo& Existing : FoundSessions)
	{
		if (Existing.RoomName == Room && Existing.LakeId == Lake)
		{
			return; // OSS already found it
		}
	}

	FPikeSessionInfo Info;
	Info.SessionId = FString::Printf(TEXT("localbeacon-%s"), *Room);
	Info.RoomName = Room;
	Info.HostName = TEXT("LocalHost");
	Info.LakeId = Lake;
	Info.CurPlayers = 1;
	Info.MaxPlayers = MaxP;
	Info.PingMs = 0;
	Info.bVersionOk = PikeIsVersionCompatible(Ver);
	FoundSessions.Add(Info);
	RawSearchResults.Add(FOnlineSessionSearchResult()); // placeholder; join uses override
	ResultConnectOverrides.Add(Connect);
	UE_LOG(LogPikeSession, Log, TEXT("Session: merged localhost beacon room='%s' %s"), *Room, *Connect);
}

void UPikeSessionSubsystem::TravelToMapAsListen()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FString MapPath = PendingTravelMap.IsEmpty() ? ResolveCurrentMapPath() : PendingTravelMap;
	PendingTravelMap.Reset();
	UE_LOG(LogPikeSession, Log, TEXT("Session: OpenLevel listen %s"), *MapPath);
	UGameplayStatics::OpenLevel(World, FName(*MapPath), true, TEXT("listen"));
}

void UPikeSessionSubsystem::TravelToMapSolo()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FString MapPath = bTravelToMenuOnLeave
		? GetMainMenuMapPath()
		: (PendingTravelMap.IsEmpty() ? ResolveCurrentMapPath() : PendingTravelMap);
	bTravelToMenuOnLeave = false;
	PendingTravelMap.Reset();
	UE_LOG(LogPikeSession, Log, TEXT("Session: OpenLevel solo %s"), *MapPath);
	UGameplayStatics::OpenLevel(World, FName(*MapPath), true, TEXT(""));
}

void UPikeSessionSubsystem::HostSession(const FString& RoomName, int32 MaxPlayers, bool bLan)
{
	const FString Name = RoomName.IsEmpty() ? TEXT("Room") : RoomName;
	const int32 Clamped = PikeClampMaxPlayers(MaxPlayers);

	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (!Sessions.IsValid())
	{
		UE_LOG(LogPikeSession, Error, TEXT("HostSession: no session interface (is OnlineSubsystem Null enabled?)"));
		return;
	}

	PendingRoomName = Name;
	PendingMaxPlayers = Clamped;
	bPendingLan = bLan;
	// CreateRoom may pre-set PendingLakeId / PendingTravelMap; only fill defaults here.
	if (PendingLakeId.IsNone())
	{
		PendingLakeId = FName(TEXT("lake_01"));
		if (const UWorld* World = GetWorld())
		{
			if (const FLakeDef* Lake = ULakeCatalog::GetCurrent(World))
			{
				PendingLakeId = Lake->LakeId;
			}
		}
	}
	bDestroyForLeave = false;
	bTravelToMenuOnLeave = false;

	if (Sessions->GetNamedSession(NAME_GameSession))
	{
		bDestroyThenCreate = true;
		DestroyCompleteHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(DestroyCompleteDelegate);
		if (!Sessions->DestroySession(NAME_GameSession))
		{
			Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyCompleteHandle);
			bDestroyThenCreate = false;
			BeginCreateSession(Name, Clamped, bLan);
		}
		return;
	}

	BeginCreateSession(Name, Clamped, bLan);
}

void UPikeSessionSubsystem::CreateRoom(const FString& RoomName, int32 MaxPlayers, FName LakeId, bool bLan)
{
	const FName RequestedLake = LakeId.IsNone() ? FName(TEXT("lake_01")) : LakeId;
	CurrentLakeId = RequestedLake;
	HostSession(RoomName, MaxPlayers, bLan);
	// HostSession intentionally defaults to the current lake for its legacy in-game path.
	// Restore menu-lobby intent before the asynchronous create callback performs travel.
	PendingLakeId = RequestedLake;
	CurrentLakeId = RequestedLake;
	PendingTravelMap = GetMainMenuMapPath();
}

void UPikeSessionSubsystem::ConnectByAddress(const FString& Address)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || Address.IsEmpty())
	{
		UE_LOG(LogPikeSession, Warning, TEXT("ConnectByAddress: missing PC or address"));
		return;
	}
	State = EPikeSessionState::Joining;
	UE_LOG(LogPikeSession, Log, TEXT("ConnectByAddress: ClientTravel %s"), *Address);
	PC->ClientTravel(Address, TRAVEL_Absolute);
}

void UPikeSessionSubsystem::LeaveSessionToMenu()
{
	bTravelToMenuOnLeave = true;
	LeaveSession();
}

void UPikeSessionSubsystem::BeginCreateSession(const FString& RoomName, int32 MaxPlayers, bool bLan)
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (!Sessions.IsValid())
	{
		return;
	}

	const FUniqueNetIdRepl NetId = GetLocalNetId();
	if (!NetId.IsValid())
	{
		UE_LOG(LogPikeSession, Error, TEXT("HostSession: invalid local net id"));
		return;
	}

	FOnlineSessionSettings Settings;
	Settings.bIsLANMatch = bLan;
	Settings.NumPublicConnections = MaxPlayers;
	Settings.NumPrivateConnections = 0;
	Settings.bShouldAdvertise = true;
	Settings.bAllowJoinInProgress = true;
	Settings.bAllowJoinViaPresence = false;
	Settings.bUsesPresence = false;
	Settings.bUseLobbiesIfAvailable = false;
	Settings.bIsDedicated = false;
	Settings.BuildUniqueId = 1;

	CurrentLakeId = PendingLakeId.IsNone() ? FName(*ResolveCurrentLakeId()) : PendingLakeId;
	const FString LakeStr = CurrentLakeId.ToString();

	Settings.Set(SettingKeyRoomName, RoomName, EOnlineDataAdvertisementType::ViaOnlineService);
	Settings.Set(SettingKeyLakeId, LakeStr, EOnlineDataAdvertisementType::ViaOnlineService);
	Settings.Set(SettingKeyGameVersion, FString(PikeGameVersion), EOnlineDataAdvertisementType::ViaOnlineService);

	CreateCompleteHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(CreateCompleteDelegate);
	CurrentRoomName = RoomName;
	CurrentMaxPlayers = MaxPlayers;

	UE_LOG(LogPikeSession, Log, TEXT("HostSession: creating '%s' max=%d lan=%d ver=%s lake=%s"),
		*RoomName, MaxPlayers, bLan ? 1 : 0, PikeGameVersion, *LakeStr);

	if (!Sessions->CreateSession(*NetId, NAME_GameSession, Settings))
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateCompleteHandle);
		CurrentRoomName.Reset();
		State = EPikeSessionState::Offline;
		UE_LOG(LogPikeSession, Error, TEXT("HostSession: CreateSession call failed"));
	}
}

void UPikeSessionSubsystem::OnCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateCompleteHandle);
	}

	if (!bWasSuccessful)
	{
		State = EPikeSessionState::Offline;
		CurrentRoomName.Reset();
		UE_LOG(LogPikeSession, Error, TEXT("HostSession: create failed"));
		return;
	}

	State = EPikeSessionState::Hosting;
	UE_LOG(LogPikeSession, Log, TEXT("HostSession: created '%s' — traveling with ?listen"), *CurrentRoomName);

	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		Sessions->StartSession(NAME_GameSession);
	}

	WriteLocalLanBeaconFile();
	TravelToMapAsListen();
}

void UPikeSessionSubsystem::FindSessions(bool bLan)
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (!Sessions.IsValid())
	{
		UE_LOG(LogPikeSession, Error, TEXT("FindSessions: no session interface"));
		FoundSessions.Reset();
		OnSessionsFound.Broadcast(FoundSessions);
		return;
	}

	const FUniqueNetIdRepl NetId = GetLocalNetId();
	if (!NetId.IsValid())
	{
		UE_LOG(LogPikeSession, Error, TEXT("FindSessions: invalid local net id"));
		FoundSessions.Reset();
		OnSessionsFound.Broadcast(FoundSessions);
		return;
	}

	SessionSearch = MakeShared<FOnlineSessionSearch>();
	SessionSearch->bIsLanQuery = bLan;
	SessionSearch->MaxSearchResults = 32;
	SessionSearch->PingBucketSize = 50;
	// Empty query: Null LAN returns all advertised sessions on the beacon.

	FindCompleteHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(FindCompleteDelegate);

	UE_LOG(LogPikeSession, Log, TEXT("FindSessions: lan=%d"), bLan ? 1 : 0);
	if (!Sessions->FindSessions(*NetId, SessionSearch.ToSharedRef()))
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindCompleteHandle);
		FoundSessions.Reset();
		RawSearchResults.Reset();
		OnSessionsFound.Broadcast(FoundSessions);
		UE_LOG(LogPikeSession, Error, TEXT("FindSessions: call failed"));
	}
}

void UPikeSessionSubsystem::FillSessionInfoFromResult(const FOnlineSessionSearchResult& Result, FPikeSessionInfo& Out) const
{
	Out = FPikeSessionInfo();
	Out.SessionId = Result.GetSessionIdStr();
	Out.HostName = Result.Session.OwningUserName;
	Out.PingMs = Result.PingInMs;
	Out.MaxPlayers = Result.Session.SessionSettings.NumPublicConnections;
	const int32 Open = Result.Session.NumOpenPublicConnections;
	Out.CurPlayers = FMath::Max(0, Out.MaxPlayers - Open);

	Result.Session.SessionSettings.Get(SettingKeyRoomName, Out.RoomName);
	Result.Session.SessionSettings.Get(SettingKeyLakeId, Out.LakeId);
	FString Version;
	Result.Session.SessionSettings.Get(SettingKeyGameVersion, Version);
	Out.bVersionOk = PikeIsVersionCompatible(Version);
	if (Out.RoomName.IsEmpty())
	{
		Out.RoomName = Out.SessionId;
	}
}

void UPikeSessionSubsystem::OnFindSessionsComplete(bool bWasSuccessful)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindCompleteHandle);
	}

	FoundSessions.Reset();
	RawSearchResults.Reset();
	ResultConnectOverrides.Reset();

	if (bWasSuccessful && SessionSearch.IsValid())
	{
		RawSearchResults = SessionSearch->SearchResults;
		FoundSessions.Reserve(RawSearchResults.Num());
		ResultConnectOverrides.Reserve(RawSearchResults.Num());
		for (const FOnlineSessionSearchResult& Result : RawSearchResults)
		{
			FPikeSessionInfo Info;
			FillSessionInfoFromResult(Result, Info);
			FoundSessions.Add(Info);
			ResultConnectOverrides.Add(FString());
		}
	}

	MergeLocalLanBeaconResults();

	UE_LOG(LogPikeSession, Log, TEXT("FindSessions: done ok=%d count=%d"),
		bWasSuccessful ? 1 : 0, FoundSessions.Num());
	OnSessionsFound.Broadcast(FoundSessions);
}

bool UPikeSessionSubsystem::JoinSession(int32 ResultIndex)
{
	if (!FoundSessions.IsValidIndex(ResultIndex) || !RawSearchResults.IsValidIndex(ResultIndex))
	{
		UE_LOG(LogPikeSession, Warning, TEXT("JoinSession: bad index %d"), ResultIndex);
		return false;
	}

	const FPikeSessionInfo& Info = FoundSessions[ResultIndex];
	if (!Info.bVersionOk)
	{
		UE_LOG(LogPikeSession, Warning, TEXT("JoinSession: version mismatch for '%s'"), *Info.RoomName);
		return false;
	}
	if (Info.CurPlayers >= Info.MaxPlayers && Info.MaxPlayers > 0)
	{
		UE_LOG(LogPikeSession, Warning, TEXT("JoinSession: room full '%s'"), *Info.RoomName);
		return false;
	}

	const FString ConnectOverride = ResultConnectOverrides.IsValidIndex(ResultIndex)
		? ResultConnectOverrides[ResultIndex]
		: FString();

	// Localhost beacon path (same-machine Null LAN): travel directly.
	if (!ConnectOverride.IsEmpty())
	{
		UWorld* World = GetWorld();
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC)
		{
			UE_LOG(LogPikeSession, Error, TEXT("JoinSession: no PC for localhost travel"));
			return false;
		}
		State = EPikeSessionState::InSession;
		CurrentRoomName = Info.RoomName;
		CurrentMaxPlayers = Info.MaxPlayers;
		UE_LOG(LogPikeSession, Log, TEXT("JoinSession: localhost beacon travel %s room='%s'"),
			*ConnectOverride, *Info.RoomName);
		PC->ClientTravel(ConnectOverride, TRAVEL_Absolute);
		return true;
	}

	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (!Sessions.IsValid())
	{
		return false;
	}

	const FUniqueNetIdRepl NetId = GetLocalNetId();
	if (!NetId.IsValid())
	{
		return false;
	}

	State = EPikeSessionState::Joining;
	CurrentRoomName = Info.RoomName;
	CurrentMaxPlayers = Info.MaxPlayers;
	JoinCompleteHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(JoinCompleteDelegate);

	UE_LOG(LogPikeSession, Log, TEXT("JoinSession: index=%d room='%s'"), ResultIndex, *Info.RoomName);
	if (!Sessions->JoinSession(*NetId, NAME_GameSession, RawSearchResults[ResultIndex]))
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinCompleteHandle);
		State = EPikeSessionState::Offline;
		CurrentRoomName.Reset();
		UE_LOG(LogPikeSession, Error, TEXT("JoinSession: call failed"));
		return false;
	}
	return true;
}

void UPikeSessionSubsystem::OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinCompleteHandle);
	}

	if (Result != EOnJoinSessionCompleteResult::Success)
	{
		State = EPikeSessionState::Offline;
		CurrentRoomName.Reset();
		UE_LOG(LogPikeSession, Error, TEXT("JoinSession: failed result=%d"), static_cast<int32>(Result));
		return;
	}

	IOnlineSessionPtr Sessions = GetSessionInterface();
	FString ConnectString;
	if (!Sessions.IsValid() || !Sessions->GetResolvedConnectString(NAME_GameSession, ConnectString))
	{
		State = EPikeSessionState::Offline;
		CurrentRoomName.Reset();
		UE_LOG(LogPikeSession, Error, TEXT("JoinSession: no connect string"));
		return;
	}

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		State = EPikeSessionState::Offline;
		UE_LOG(LogPikeSession, Error, TEXT("JoinSession: no player controller"));
		return;
	}

	State = EPikeSessionState::InSession;
	UE_LOG(LogPikeSession, Log, TEXT("JoinSession: ClientTravel %s"), *ConnectString);
	PC->ClientTravel(ConnectString, TRAVEL_Absolute);
}

void UPikeSessionSubsystem::LeaveSession()
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	bDestroyThenCreate = false;
	bDestroyForLeave = true;

	const ENetMode NetMode = GetWorld() ? GetWorld()->GetNetMode() : NM_Standalone;
	const bool bWasHost = (State == EPikeSessionState::Hosting) || (NetMode == NM_ListenServer);
	if (bWasHost)
	{
		ClearLocalLanBeaconFile();
	}

	if (Sessions.IsValid() && Sessions->GetNamedSession(NAME_GameSession))
	{
		DestroyCompleteHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(DestroyCompleteDelegate);
		if (!Sessions->DestroySession(NAME_GameSession))
		{
			Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyCompleteHandle);
			bDestroyForLeave = false;
			State = EPikeSessionState::Offline;
			CurrentRoomName.Reset();
			TravelToMapSolo();
		}
		return;
	}

	bDestroyForLeave = false;
	State = EPikeSessionState::Offline;
	CurrentRoomName.Reset();
	TravelToMapSolo();
}

void UPikeSessionSubsystem::OnDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyCompleteHandle);
	}

	UE_LOG(LogPikeSession, Log, TEXT("DestroySession: ok=%d thenCreate=%d leave=%d"),
		bWasSuccessful ? 1 : 0, bDestroyThenCreate ? 1 : 0, bDestroyForLeave ? 1 : 0);

	if (bDestroyThenCreate)
	{
		bDestroyThenCreate = false;
		BeginCreateSession(PendingRoomName, PendingMaxPlayers, bPendingLan);
		return;
	}

	if (bDestroyForLeave)
	{
		bDestroyForLeave = false;
		State = EPikeSessionState::Offline;
		CurrentRoomName.Reset();
		TravelToMapSolo();
	}
}
