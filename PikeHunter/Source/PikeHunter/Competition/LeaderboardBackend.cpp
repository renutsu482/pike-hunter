// Pike Hunter - leaderboard persistence backends.

#include "Competition/LeaderboardBackend.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/OnlineLeaderboardInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "OnlineSubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogPikeLeaderboardBackend, Log, All);

namespace LeaderboardBackendPrivate
{
	bool ParseAutoTestCVar(const TCHAR* Name)
	{
		if (const IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			if (CVar->GetInt() > 0)
			{
				return true;
			}
		}
		const FString Cmd = FCommandLine::Get();
		const FString Key(Name);
		const int32 Idx = Cmd.Find(Key, ESearchCase::IgnoreCase);
		if (Idx != INDEX_NONE)
		{
			FString Number = Cmd.Mid(Idx + Key.Len()).TrimStart();
			if (Number.StartsWith(TEXT("=")))
			{
				Number.RightChopInline(1);
			}
			return FCString::Atoi(*Number) > 0;
		}
		return false;
	}

	bool EntryFromJsonObject(const TSharedPtr<FJsonObject>& Obj, FLeaderboardEntry& Out)
	{
		if (!Obj.IsValid())
		{
			return false;
		}
		Out.PlayerName = Obj->GetStringField(TEXT("PlayerName"));
		Out.Value = static_cast<float>(Obj->GetNumberField(TEXT("Value")));
		Out.SpeciesId = FName(*Obj->GetStringField(TEXT("SpeciesId")));
		Out.LakeId = FName(*Obj->GetStringField(TEXT("LakeId")));
		Out.UnixTime = static_cast<int64>(Obj->GetNumberField(TEXT("UnixTime")));
		Out.bIsLocalPlayer = false;
		return !Out.PlayerName.IsEmpty();
	}
}

bool FLocalFileLeaderboardBackend::IsAutoTestActive()
{
	return LeaderboardBackendPrivate::ParseAutoTestCVar(TEXT("pike.fishing.autotest"))
		|| LeaderboardBackendPrivate::ParseAutoTestCVar(TEXT("pike.net.autotest"));
}

FString FLocalFileLeaderboardBackend::GetDirectory() const
{
	FString Dir = FPaths::ProjectSavedDir() / TEXT("Leaderboards");
	if (IsAutoTestActive())
	{
		Dir /= TEXT("AutoTest");
	}
	return Dir;
}

void FLocalFileLeaderboardBackend::ClearAutoTestDirectory() const
{
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Leaderboards") / TEXT("AutoTest");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	IFileManager::Get().MakeDirectory(*Dir, true);
}

FString FLocalFileLeaderboardBackend::ResolveFilePath(FName BoardId) const
{
	return GetDirectory() / (BoardId.ToString() + TEXT(".json"));
}

TArray<FLeaderboardEntry> FLocalFileLeaderboardBackend::Load(FName BoardId)
{
	TArray<FLeaderboardEntry> Result;
	if (BoardId.IsNone())
	{
		return Result;
	}

	const FString Path = ResolveFilePath(BoardId);
	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *Path))
	{
		return Result;
	}

	TArray<TSharedPtr<FJsonValue>> Array;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Array))
	{
		UE_LOG(LogPikeLeaderboardBackend, Warning,
			TEXT("Corrupt leaderboard JSON (empty table): %s"), *Path);
		return Result;
	}

	for (const TSharedPtr<FJsonValue>& Val : Array)
	{
		if (!Val.IsValid() || Val->Type != EJson::Object)
		{
			continue;
		}
		FLeaderboardEntry Entry;
		if (LeaderboardBackendPrivate::EntryFromJsonObject(Val->AsObject(), Entry))
		{
			Result.Add(MoveTemp(Entry));
		}
	}
	return Result;
}

void FLocalFileLeaderboardBackend::Save(FName BoardId, const TArray<FLeaderboardEntry>& Entries)
{
	if (BoardId.IsNone())
	{
		return;
	}

	const FString Dir = GetDirectory();
	IFileManager::Get().MakeDirectory(*Dir, true);

	TArray<TSharedPtr<FJsonValue>> Array;
	Array.Reserve(Entries.Num());
	for (const FLeaderboardEntry& E : Entries)
	{
		const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("PlayerName"), E.PlayerName);
		Obj->SetNumberField(TEXT("Value"), E.Value);
		Obj->SetStringField(TEXT("SpeciesId"), E.SpeciesId.ToString());
		Obj->SetStringField(TEXT("LakeId"), E.LakeId.ToString());
		Obj->SetNumberField(TEXT("UnixTime"), static_cast<double>(E.UnixTime));
		Array.Add(MakeShared<FJsonValueObject>(Obj));
	}

	FString JsonText;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&JsonText);
	FJsonSerializer::Serialize(Array, Writer);

	const FString Path = ResolveFilePath(BoardId);
	if (!FFileHelper::SaveStringToFile(JsonText, *Path))
	{
		UE_LOG(LogPikeLeaderboardBackend, Warning, TEXT("Failed to save leaderboard: %s"), *Path);
	}
}

TArray<FLeaderboardEntry> FSteamLeaderboardBackend::Load(FName BoardId)
{
	// Untested: Phase 7 Steam. Real ReadLeaderboardsAroundRank not exercised in headless Null.
	IOnlineSubsystem* OSS = IOnlineSubsystem::Get();
	IOnlineLeaderboardsPtr LB = OSS ? OSS->GetLeaderboardsInterface() : nullptr;
	UE_LOG(LogPikeLeaderboardBackend, Log,
		TEXT("SteamLeaderboard Load(%s): interface=%s (UNTESTED — stub returns empty)"),
		*BoardId.ToString(),
		LB.IsValid() ? TEXT("ok") : TEXT("null"));
	(void)LB;
	return TArray<FLeaderboardEntry>();
}

void FSteamLeaderboardBackend::Save(FName BoardId, const TArray<FLeaderboardEntry>& Entries)
{
	// Untested: Phase 7 Steam. Real WriteLeaderboards / FlushLeaderboards not exercised.
	IOnlineSubsystem* OSS = IOnlineSubsystem::Get();
	IOnlineLeaderboardsPtr LB = OSS ? OSS->GetLeaderboardsInterface() : nullptr;
	UE_LOG(LogPikeLeaderboardBackend, Log,
		TEXT("SteamLeaderboard Save(%s) entries=%d: interface=%s (UNTESTED — no write)"),
		*BoardId.ToString(),
		Entries.Num(),
		LB.IsValid() ? TEXT("ok") : TEXT("null"));
	(void)LB;
}
