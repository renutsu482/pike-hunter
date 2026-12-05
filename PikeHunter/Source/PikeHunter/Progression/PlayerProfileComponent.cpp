// Pike Hunter - server-authoritative player money, XP, level and trophies.

#include "Progression/PlayerProfileComponent.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Competition/EventCatalog.h"
#include "Competition/EventComponent.h"
#include "Competition/EventSchedule.h"
#include "Equipment/EquipmentCatalog.h"
#include "Equipment/EquipmentTypes.h"
#include "Equipment/InventoryComponent.h"
#include "Fishing/FishData.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Lake/LakeCatalog.h"
#include "Progression/PikeSaveGame.h"
#include "Progression/ProfileHUDWidget.h"
#include "Progression/ProgressionData.h"
#include "Quests/QuestComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY(LogPikeProfile);
DEFINE_LOG_CATEGORY(LogPikeSave);

/** Process-lifetime guard so startup lake travel runs at most once. */
static bool GbStartupLakeTravelDone = false;

/** Process-lifetime: only wipe net autotest host slot once (survives ServerTravel). */
static bool GbNetAutoTestHostSlotCleared = false;

namespace PlayerProfilePrivate
{
	float RarityMultiplier(const TArray<float>& Values, EFishRarity Rarity, float Fallback)
	{
		const int32 Index = static_cast<int32>(Rarity);
		if (Values.IsValidIndex(Index))
		{
			return Values[Index];
		}
		return Fallback;
	}

	int32 ParseAutoTestCVar(const TCHAR* Key)
	{
		if (const IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Key))
		{
			const int32 FromCVar = CVar->GetInt();
			if (FromCVar > 0)
			{
				return FromCVar;
			}
		}

		// -ExecCmds often applies after BeginPlay; parse the raw command line so
		// LoadProfile picks the autotest slot before any disk I/O.
		const FString Cmd = FCommandLine::Get();
		const int32 Idx = Cmd.Find(Key, ESearchCase::IgnoreCase);
		if (Idx != INDEX_NONE)
		{
			const FString After = Cmd.Mid(Idx + FCString::Strlen(Key)).TrimStart();
			FString Number = After;
			if (Number.StartsWith(TEXT("=")))
			{
				Number.RightChopInline(1);
			}
			return FCString::Atoi(*Number);
		}
		return 0;
	}

	int32 GetAutoTestMode()
	{
		return ParseAutoTestCVar(TEXT("pike.fishing.autotest"));
	}

	int32 GetNetAutoTestMode()
	{
		return ParseAutoTestCVar(TEXT("pike.net.autotest"));
	}

	int32 GetShotsMode()
	{
		return ParseAutoTestCVar(TEXT("pike.shots"));
	}

	FString PlayerLabel(const AActor* Owner)
	{
		if (const APawn* Pawn = Cast<APawn>(Owner))
		{
			if (const APlayerState* PS = Pawn->GetPlayerState())
			{
				return FString::Printf(TEXT("playerId=%d"), PS->GetPlayerId());
			}
			return Pawn->GetName();
		}
		return Owner ? Owner->GetName() : TEXT("?");
	}

	bool IsRemoteListenServerPawn(const UPlayerProfileComponent* Comp)
	{
		if (!Comp)
		{
			return false;
		}
		const APawn* OwnerPawn = Cast<APawn>(Comp->GetOwner());
		const UWorld* World = Comp->GetWorld();
		if (!OwnerPawn || !World || !OwnerPawn->HasAuthority())
		{
			return false;
		}
		return World->GetNetMode() == NM_ListenServer && !OwnerPawn->IsLocallyControlled();
	}

#if !UE_BUILD_SHIPPING
	void ResetSaveCommand(const TArray<FString>& /*Args*/)
	{
		UWorld* World = nullptr;
		if (GEngine)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.World() && Context.WorldType != EWorldType::Editor
					&& Context.WorldType != EWorldType::EditorPreview)
				{
					World = Context.World();
					break;
				}
			}
		}

		if (!World || World->GetNetMode() == NM_Client)
		{
			UE_LOG(LogPikeSave, Warning, TEXT("pike.save.reset: server only"));
			return;
		}

		UPlayerProfileComponent::DeleteSlot(UPikeSaveGame::DefaultSlotName);

		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* PC = It->Get();
			APawn* Pawn = PC ? PC->GetPawn() : nullptr;
			UPlayerProfileComponent* Profile = Pawn
				? Pawn->FindComponentByClass<UPlayerProfileComponent>()
				: nullptr;
			if (Profile && Pawn->HasAuthority())
			{
				Profile->ResetProfileToDefaults();
				UE_LOG(LogPikeSave, Log, TEXT("pike.save.reset: profile reset money=%d"), Profile->Money);
			}
		}
	}

	static FAutoConsoleCommand CCmdSaveReset(
		TEXT("pike.save.reset"),
		TEXT("Delete the real Profile save slot and reset in-memory profile to starting defaults (server only)."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&ResetSaveCommand));
#endif
}

UPlayerProfileComponent::UPlayerProfileComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UPlayerProfileComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UPlayerProfileComponent, Money);
	DOREPLIFETIME(UPlayerProfileComponent, Xp);
	DOREPLIFETIME(UPlayerProfileComponent, Level);
	DOREPLIFETIME(UPlayerProfileComponent, TotalCatches);
	DOREPLIFETIME(UPlayerProfileComponent, BestLengthCm);
	DOREPLIFETIME(UPlayerProfileComponent, Trophies);
	DOREPLIFETIME(UPlayerProfileComponent, SpeciesRecords);
	DOREPLIFETIME(UPlayerProfileComponent, bProfileReady);
}

bool UPlayerProfileComponent::ShouldPersistToDisk() const
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !OwnerPawn->HasAuthority() || !OwnerPawn->IsPlayerControlled())
	{
		return false;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const ENetMode NetMode = World->GetNetMode();
	if (NetMode == NM_Client)
	{
		return false;
	}

	// Listen-server remote pawns must not read/write the host's save slot.
	if (NetMode == NM_ListenServer && !OwnerPawn->IsLocallyControlled())
	{
		return false;
	}

	return true;
}

void UPlayerProfileComponent::BeginPlay()
{
	Super::BeginPlay();

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const UWorld* World = GetWorld();
	const ENetMode NetMode = World ? World->GetNetMode() : NM_Standalone;

	const bool bServerPlayer = OwnerPawn
		&& OwnerPawn->HasAuthority()
		&& OwnerPawn->IsPlayerControlled();

	if (bServerPlayer)
	{
		if (ShouldPersistToDisk())
		{
#if !UE_BUILD_SHIPPING
			// Autotest modes (except persistence follow-ups) start from a clean slot.
			const int32 AutoTestMode = PlayerProfilePrivate::GetAutoTestMode();
			const int32 NetAutoTestMode = PlayerProfilePrivate::GetNetAutoTestMode();
			if (NetAutoTestMode > 0)
			{
				// Deleting on every BeginPlay would wipe Level/LastLakeId after ServerTravel.
				if (!GbNetAutoTestHostSlotCleared)
				{
					DeleteSlot(GetSaveSlotName());
					GbNetAutoTestHostSlotCleared = true;
				}
			}
			else if (AutoTestMode > 0
				&& AutoTestMode != 10
				&& AutoTestMode != 12
				&& AutoTestMode != 15
				&& AutoTestMode != 21
				&& AutoTestMode != 23
				&& AutoTestMode != 33
				&& AutoTestMode != 35
				&& AutoTestMode != 41
				&& AutoTestMode != 50)
			{
				DeleteSlot(GetSaveSlotName());
			}
			// Mode 50: pin event clock to mode 49's leave value before Load/RefreshForNow.
			if (AutoTestMode == 50)
			{
				if (IConsoleVariable* Utc = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.event.utc_override")))
				{
					const int32 EpochPlusHour = static_cast<int32>(
						FDateTime(2026, 11, 23, 0, 0, 0).ToUnixTimestamp() + 3600);
					Utc->Set(EpochPlusHour, ECVF_SetByCode);
				}
			}
#endif
			LoadProfile();
			bProfileReady = true;

			// Prefer traveling to the saved lake before syncing LastLakeId to the current map.
			if (!TryStartupLakeTravel())
			{
#if !UE_BUILD_SHIPPING
				// Autotest needs the raw saved LastLakeId (e.g. mode 23). Syncing from the
				// current map would overwrite lake_02 with lake_01. Mode 37 calls Sync explicitly.
				// Stage shots also pin -Map and must not rewrite the player's LastLakeId.
				if (PlayerProfilePrivate::GetAutoTestMode() <= 0
					&& PlayerProfilePrivate::GetNetAutoTestMode() <= 0
					&& PlayerProfilePrivate::GetShotsMode() <= 0)
#endif
				{
					SyncLastLakeIdFromWorld();
				}
			}
		}
		else
		{
			// Remote listen-server pawn: default profile until the client uploads.
			ResetProfileToDefaults();
			bProfileReady = false;
		}
	}

	PreviousReplicatedLevel = Level;

	// Owning client: push local disk profile to the host (if any).
	if (OwnerPawn && OwnerPawn->IsLocallyControlled() && NetMode == NM_Client)
	{
		TryUploadLocalProfileToHost();
	}

	if (!FApp::CanEverRender())
	{
		return;
	}

	if (!OwnerPawn || !OwnerPawn->IsLocallyControlled())
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController());
	if (!PC)
	{
		return;
	}

	ProfileHUD = CreateWidget<UProfileHUDWidget>(PC);
	if (ProfileHUD)
	{
		ProfileHUD->SetProfileComponent(this);
		ProfileHUD->AddToViewport();
	}
}

void UPlayerProfileComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SnapshotCoalesceTimer);
	}

	if (ShouldPersistToDisk())
	{
		SaveProfile();
	}
	else if (PlayerProfilePrivate::IsRemoteListenServerPawn(this))
	{
		// Best-effort final snapshot before the pawn goes away.
		bSnapshotDirty = true;
		FlushQueuedSnapshot();
	}

	if (ProfileHUD)
	{
		ProfileHUD->RemoveFromParent();
		ProfileHUD = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

const UProgressionData* UPlayerProfileComponent::ResolveProgressionData() const
{
	return ProgressionData ? ProgressionData.Get() : GetDefault<UProgressionData>();
}

FString UPlayerProfileComponent::GetSaveSlotName() const
{
	if (PlayerProfilePrivate::GetNetAutoTestMode() > 0)
	{
		const UWorld* World = GetWorld();
		if (World && World->GetNetMode() == NM_Client)
		{
			int32 ClientIdx = 1;
			if (!FParse::Value(FCommandLine::Get(), TEXT("PikeNetClient="), ClientIdx))
			{
				ClientIdx = 1;
			}
			return UPikeSaveGame::MakeAutoTestNetClientSlotName(ClientIdx);
		}
		return UPikeSaveGame::AutoTestNetHostSlotName;
	}
	if (PlayerProfilePrivate::GetAutoTestMode() > 0)
	{
		return UPikeSaveGame::AutoTestSlotName;
	}
	return UPikeSaveGame::DefaultSlotName;
}

void UPlayerProfileComponent::DeleteSlot(const FString& Slot)
{
	if (Slot.IsEmpty())
	{
		return;
	}
	UGameplayStatics::DeleteGameInSlot(Slot, UPikeSaveGame::UserIndex);
}

void UPlayerProfileComponent::ResetProfileToDefaults()
{
	const UProgressionData* Data = ResolveProgressionData();
	Money = Data ? Data->StartingMoney : 50;
	Xp = 0;
	Level = 1;
	TotalCatches = 0;
	BestLengthCm = 0.f;
	Trophies.Reset();
	CatchCountBySpecies.Reset();
	BestLengthBySpecies.Reset();
	SpeciesRecords.Reset();
	SessionCatchLog.Reset();
	LastLakeId = FName(TEXT("lake_01"));
	PreviousReplicatedLevel = 1;

	if (AActor* OwnerActor = GetOwner())
	{
		if (UQuestComponent* Quests = OwnerActor->FindComponentByClass<UQuestComponent>())
		{
			Quests->ResetQuests();
		}
		if (UEventComponent* Events = OwnerActor->FindComponentByClass<UEventComponent>())
		{
			Events->ResetEvents();
		}
	}
}

bool UPlayerProfileComponent::TrySpend(int32 Amount)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return false;
	}

	if (Amount <= 0)
	{
		return true;
	}

	if (Money < Amount)
	{
		return false;
	}

	Money -= Amount;
	return true;
}

#if !UE_BUILD_SHIPPING
void UPlayerProfileComponent::AddMoneyForTest(int32 Amount)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	if (Amount > 0)
	{
		Money += Amount;
	}
}

void UPlayerProfileComponent::MaybeSeedNetClientSaveFromCommandLine()
{
	int32 Seed = 0;
	const bool bHasSeed = FParse::Value(FCommandLine::Get(), TEXT("PikeNetSeed="), Seed);
	const int32 NetMode = PlayerProfilePrivate::GetNetAutoTestMode();

	int32 ClientIdx = 1;
	if (!FParse::Value(FCommandLine::Get(), TEXT("PikeNetClient="), ClientIdx))
	{
		ClientIdx = 1;
	}
	const FString Slot = UPikeSaveGame::MakeAutoTestNetClientSlotName(ClientIdx);

	const bool bSeedProfile = bHasSeed && (Seed == 3 || Seed == 5 || Seed == 8);

	// Modes 1/2/4 must start without leftover client slots (shared SaveGames folder).
	if ((NetMode > 0 || bHasSeed) && !bSeedProfile)
	{
		DeleteSlot(UPikeSaveGame::AutoTestNetClientSlotName);
		DeleteSlot(UPikeSaveGame::MakeAutoTestNetClientSlotName(2));
		DeleteSlot(UPikeSaveGame::MakeAutoTestNetClientSlotName(3));
		UE_LOG(LogPikeSave, Log, TEXT("PikeNetSeed=%d: cleared stale net client slots"), Seed);
		return;
	}

	if (!bSeedProfile)
	{
		return;
	}

	UPikeSaveGame* SaveObject = Cast<UPikeSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
	if (!SaveObject)
	{
		UE_LOG(LogPikeSave, Error, TEXT("PikeNetSeed: failed to create save object"));
		return;
	}

	SaveObject->SaveVersion = UPikeSaveGame::CurrentSaveVersion;
	SaveObject->Money = 500;
	SaveObject->Xp = 3000;
	SaveObject->TotalCatches = 1;
	SaveObject->BestLengthCm = 55.f;
	SaveObject->LastLakeId = FName(TEXT("lake_01"));
	SaveObject->CatchCountBySpecies.Add(FName(TEXT("pike")), 1);
	SaveObject->BestLengthBySpecies.Add(FName(TEXT("pike")), 55.f);
	SaveObject->QuestProgress.Add(FName(TEXT("q_first_catch")), 1);

	const UEquipmentCatalog* Cat = UEquipmentCatalog::Get();
	SaveObject->EquippedItems.SetNum(EquipmentCategoryCount);
	if (Cat)
	{
		for (int32 i = 0; i < EquipmentCategoryCount; ++i)
		{
			const EEquipmentCategory Category = static_cast<EEquipmentCategory>(i);
			const FName StarterId = Cat->GetStarterId(Category);
			SaveObject->EquippedItems[i] = StarterId;
			if (!StarterId.IsNone())
			{
				SaveObject->OwnedItems.AddUnique(StarterId);
			}
		}
	}
	SaveObject->OwnedItems.AddUnique(FName(TEXT("boat_rowboat")));
	const int32 BoatIdx = static_cast<int32>(EEquipmentCategory::Boat);
	if (SaveObject->EquippedItems.IsValidIndex(BoatIdx))
	{
		SaveObject->EquippedItems[BoatIdx] = FName(TEXT("boat_rowboat"));
	}

	const bool bOk = UGameplayStatics::SaveGameToSlot(SaveObject, Slot, UPikeSaveGame::UserIndex);
	UE_LOG(LogPikeSave, Log,
		TEXT("PikeNetSeed=%d: wrote slot '%s' money=500 xp=3000 boat_rowboat -> %s"),
		Seed, *Slot, bOk ? TEXT("ok") : TEXT("FAILED"));
}

void UPlayerProfileComponent::NetTest_AttemptBadReupload()
{
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const UWorld* World = GetWorld();
	if (!OwnerPawn || !World || World->GetNetMode() != NM_Client || !OwnerPawn->IsLocallyControlled())
	{
		return;
	}

	UPikeSaveGame* Bad = Cast<UPikeSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
	if (!Bad)
	{
		return;
	}

	Bad->SaveVersion = UPikeSaveGame::CurrentSaveVersion;
	Bad->Money = 999999999;
	Bad->Xp = 0;
	Bad->OwnedItems = { FName(TEXT("item_does_not_exist_xyz")) };
	Bad->EquippedItems = { FName(TEXT("item_does_not_exist_xyz")) };

	TArray<uint8> Bytes;
	if (!UGameplayStatics::SaveGameToMemory(Bad, Bytes) || Bytes.Num() == 0)
	{
		return;
	}

	const int32 UploadId = NextUploadId++;
	const int32 Total = FMath::DivideAndRoundUp(Bytes.Num(), ProfileChunkSizeBytes);
	for (int32 Index = 0; Index < Total; ++Index)
	{
		const int32 Offset = Index * ProfileChunkSizeBytes;
		const int32 Count = FMath::Min(ProfileChunkSizeBytes, Bytes.Num() - Offset);
		TArray<uint8> Chunk;
		Chunk.Append(Bytes.GetData() + Offset, Count);
		Server_UploadProfileChunk(UploadId, Index, Total, Chunk);
	}

	UE_LOG(LogPikeSave, Log, TEXT("NetTest: sent bad reupload (%d bytes, money=999999999)"), Bytes.Num());
}
#endif

UPikeSaveGame* UPlayerProfileComponent::BuildSaveObject() const
{
	UPikeSaveGame* SaveObject = Cast<UPikeSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
	if (!SaveObject)
	{
		return nullptr;
	}

	SaveObject->SaveVersion = UPikeSaveGame::CurrentSaveVersion;
	SaveObject->Money = Money;
	SaveObject->Xp = Xp;
	SaveObject->TotalCatches = TotalCatches;
	SaveObject->BestLengthCm = BestLengthCm;
	SaveObject->Trophies = Trophies;
	SaveObject->CatchCountBySpecies = CatchCountBySpecies;
	SaveObject->BestLengthBySpecies = BestLengthBySpecies;
	SaveObject->LastLakeId = LastLakeId.IsNone() ? FName(TEXT("lake_01")) : LastLakeId;

	if (const AActor* OwnerActor = GetOwner())
	{
		if (const UInventoryComponent* Inventory = OwnerActor->FindComponentByClass<UInventoryComponent>())
		{
			Inventory->CopyToSave(SaveObject->OwnedItems, SaveObject->EquippedItems);
		}

		if (const UQuestComponent* Quests = OwnerActor->FindComponentByClass<UQuestComponent>())
		{
			Quests->CopyToSave(
				SaveObject->QuestProgress,
				SaveObject->CompletedQuests,
				SaveObject->DailyDay,
				SaveObject->DailyIds,
				SaveObject->DailyCompleted);
		}

		if (const UEventComponent* Events = OwnerActor->FindComponentByClass<UEventComponent>())
		{
			Events->CopyToSave(
				SaveObject->SeasonIndex,
				SaveObject->SeasonPoints,
				SaveObject->WeekIndex,
				SaveObject->WeeklyProgress,
				SaveObject->bWeeklyDone,
				SaveObject->LastSeasonRewardCoins);
		}
	}

	return SaveObject;
}

bool UPlayerProfileComponent::ApplySaveObject(const UPikeSaveGame& Loaded)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return false;
	}

	if (Loaded.SaveVersion < 1 || Loaded.SaveVersion > UPikeSaveGame::CurrentSaveVersion)
	{
		UE_LOG(LogPikeSave, Warning,
			TEXT("Save: ApplySaveObject unknown SaveVersion %d (current %d); loading known fields"),
			Loaded.SaveVersion,
			UPikeSaveGame::CurrentSaveVersion);
	}

	Money = Loaded.Money;
	Xp = Loaded.Xp;
	TotalCatches = Loaded.TotalCatches;
	BestLengthCm = Loaded.BestLengthCm;
	Trophies = Loaded.Trophies;

	if (Loaded.SaveVersion >= 3)
	{
		CatchCountBySpecies = Loaded.CatchCountBySpecies;
		BestLengthBySpecies = Loaded.BestLengthBySpecies;
	}
	else
	{
		CatchCountBySpecies.Reset();
		BestLengthBySpecies.Reset();
	}
	RebuildSpeciesRecords();

	if (Loaded.SaveVersion >= 4 && !Loaded.LastLakeId.IsNone())
	{
		LastLakeId = Loaded.LastLakeId;
	}
	else
	{
		LastLakeId = FName(TEXT("lake_01"));
	}

	Level = ComputeLevelFromXp(Xp);
	PreviousReplicatedLevel = Level;

	if (UInventoryComponent* Inventory = OwnerActor->FindComponentByClass<UInventoryComponent>())
	{
		if (Loaded.SaveVersion < 2)
		{
			Inventory->ApplyFromSave(TArray<FName>(), TArray<FName>());
		}
		else
		{
			Inventory->ApplyFromSave(Loaded.OwnedItems, Loaded.EquippedItems);
		}
	}

	if (UQuestComponent* Quests = OwnerActor->FindComponentByClass<UQuestComponent>())
	{
		if (Loaded.SaveVersion >= 6)
		{
			Quests->ApplyFromSave(
				Loaded.QuestProgress,
				Loaded.CompletedQuests,
				Loaded.DailyDay,
				Loaded.DailyIds,
				Loaded.DailyCompleted);
		}
		else
		{
			Quests->ApplyFromSave(
				TMap<FName, int32>(),
				TArray<FName>(),
				0,
				TArray<FName>(),
				TArray<FName>());
		}
	}

	if (UEventComponent* Events = OwnerActor->FindComponentByClass<UEventComponent>())
	{
		if (Loaded.SaveVersion >= 8)
		{
			Events->ApplyFromSave(
				Loaded.SeasonIndex,
				Loaded.SeasonPoints,
				Loaded.WeekIndex,
				Loaded.WeeklyProgress,
				Loaded.bWeeklyDone,
				Loaded.LastSeasonRewardCoins);
		}
		else
		{
			// v1–v7: seed week/season to now; clear progress/flags.
			const int64 Now = FEventSchedule::NowUnix();
			const int32 W = FEventSchedule::WeekIndex(Now);
			Events->ApplyFromSave(
				FEventSchedule::SeasonIndex(W),
				0,
				W,
				0,
				false,
				0);
		}
	}

	return true;
}

bool UPlayerProfileComponent::SaveProfile()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return false;
	}

	if (PlayerProfilePrivate::IsRemoteListenServerPawn(this))
	{
		QueueSnapshotToOwningClient();
		OnProfileSaved.Broadcast();
		return true;
	}

	if (!ShouldPersistToDisk())
	{
		return false;
	}

	UPikeSaveGame* SaveObject = BuildSaveObject();
	if (!SaveObject)
	{
		UE_LOG(LogPikeSave, Error, TEXT("Save: failed to create UPikeSaveGame"));
		return false;
	}

	const FString Slot = GetSaveSlotName();
	const bool bOk = UGameplayStatics::SaveGameToSlot(SaveObject, Slot, UPikeSaveGame::UserIndex);

	UE_LOG(LogPikeSave, Log, TEXT("Save: slot '%s' money=%d xp=%d trophies=%d -> %s"),
		*Slot,
		Money,
		Xp,
		Trophies.Num(),
		bOk ? TEXT("ok") : TEXT("FAILED"));

	if (bOk)
	{
		OnProfileSaved.Broadcast();
	}

	return bOk;
}

void UPlayerProfileComponent::SyncLastLakeIdFromWorld()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	const FLakeDef* Current = ULakeCatalog::GetCurrent(GetWorld());
	if (!Current || Current->LakeId.IsNone())
	{
		return;
	}

	if (LastLakeId == Current->LakeId)
	{
		return;
	}

	UE_LOG(LogPikeSave, Log, TEXT("Save: sync LastLakeId %s -> %s (current map)"),
		*LastLakeId.ToString(),
		*Current->LakeId.ToString());
	LastLakeId = Current->LakeId;
	SaveProfile();
}

bool UPlayerProfileComponent::TryStartupLakeTravel()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const ENetMode NetMode = World->GetNetMode();
	if (NetMode == NM_Client || NetMode == NM_DedicatedServer)
	{
		return false;
	}

	if (PlayerProfilePrivate::GetAutoTestMode() > 0
		|| PlayerProfilePrivate::GetNetAutoTestMode() > 0
		|| PlayerProfilePrivate::GetShotsMode() > 0)
	{
		// Autotest / stage-shot runs pin the -Map they launched with; do not redirect.
		return false;
	}

	if (GbStartupLakeTravelDone)
	{
		return false;
	}
	GbStartupLakeTravelDone = true;

	const ULakeCatalog* Lakes = ULakeCatalog::Get();
	const FLakeDef* Target = Lakes ? Lakes->Find(LastLakeId) : nullptr;
	if (!Target)
	{
		UE_LOG(LogPikeSave, Log, TEXT("Startup lake travel: skipped (unknown LastLakeId %s)"),
			*LastLakeId.ToString());
		return false;
	}

	const FLakeDef* Current = ULakeCatalog::GetCurrent(World);
	const FName CurrentId = Current ? Current->LakeId : NAME_None;
	const bool bMapExists = FPackageName::DoesPackageExist(Target->MapPath);
	const ELakeTravelResult Result = ULakeCatalog::ValidateTravel(
		Lakes, LastLakeId, Level, CurrentId, bMapExists);

	if (Result != ELakeTravelResult::Ok)
	{
		UE_LOG(LogPikeSave, Log, TEXT("Startup lake travel: skipped %s (result %d, level=%d mapExists=%d)"),
			*LastLakeId.ToString(),
			static_cast<int32>(Result),
			Level,
			bMapExists ? 1 : 0);
		return false;
	}

	UInventoryComponent* Inventory = OwnerActor->FindComponentByClass<UInventoryComponent>();
	if (!Inventory)
	{
		UE_LOG(LogPikeSave, Warning, TEXT("Startup lake travel: skipped (no inventory)"));
		return false;
	}

	UE_LOG(LogPikeSave, Log, TEXT("Startup lake travel: to %s (%s)"),
		*LastLakeId.ToString(),
		*Target->MapPath);
	Inventory->TravelToLake(LastLakeId);
	return true;
}

bool UPlayerProfileComponent::LoadProfile()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return false;
	}

	if (!ShouldPersistToDisk())
	{
		return false;
	}

	const FString Slot = GetSaveSlotName();

	if (!UGameplayStatics::DoesSaveGameExist(Slot, UPikeSaveGame::UserIndex))
	{
		ResetProfileToDefaults();
		UE_LOG(LogPikeSave, Log, TEXT("Save: no slot '%s', starting fresh"), *Slot);
		return false;
	}

	UPikeSaveGame* Loaded = Cast<UPikeSaveGame>(
		UGameplayStatics::LoadGameFromSlot(Slot, UPikeSaveGame::UserIndex));
	if (!Loaded)
	{
		ResetProfileToDefaults();
		UE_LOG(LogPikeSave, Warning, TEXT("Save: failed to load slot '%s', starting fresh"), *Slot);
		return false;
	}

	ApplySaveObject(*Loaded);

	UE_LOG(LogPikeSave, Log, TEXT("Save: loaded slot '%s' money=%d xp=%d level=%d trophies=%d"),
		*Slot,
		Money,
		Xp,
		Level,
		Trophies.Num());

	return true;
}

bool UPlayerProfileComponent::ValidateUploadedSave(const UPikeSaveGame& SaveObject, FString& OutReason) const
{
	if (SaveObject.SaveVersion < 1 || SaveObject.SaveVersion > UPikeSaveGame::CurrentSaveVersion)
	{
		OutReason = FString::Printf(TEXT("SaveVersion %d"), SaveObject.SaveVersion);
		return false;
	}
	if (SaveObject.Money < 0 || SaveObject.Money > 10000000)
	{
		OutReason = FString::Printf(TEXT("Money %d"), SaveObject.Money);
		return false;
	}
	if (SaveObject.Xp < 0 || SaveObject.Xp > 100000000)
	{
		OutReason = FString::Printf(TEXT("Xp %d"), SaveObject.Xp);
		return false;
	}
	if (SaveObject.TotalCatches < 0 || SaveObject.TotalCatches > 1000000)
	{
		OutReason = FString::Printf(TEXT("TotalCatches %d"), SaveObject.TotalCatches);
		return false;
	}
	if (SaveObject.Trophies.Num() > 500)
	{
		OutReason = FString::Printf(TEXT("Trophies %d"), SaveObject.Trophies.Num());
		return false;
	}

	for (const TPair<FName, int32>& Pair : SaveObject.CatchCountBySpecies)
	{
		if (Pair.Value < 0)
		{
			OutReason = FString::Printf(TEXT("species count %s=%d"), *Pair.Key.ToString(), Pair.Value);
			return false;
		}
	}

	const UEquipmentCatalog* Cat = UEquipmentCatalog::Get();
	if (!Cat)
	{
		OutReason = TEXT("missing equipment catalog");
		return false;
	}

	auto ValidateIds = [Cat, &OutReason](const TArray<FName>& Ids, const TCHAR* Label) -> bool
	{
		for (const FName Id : Ids)
		{
			if (Id.IsNone())
			{
				continue;
			}
			if (!Cat->Find(Id))
			{
				OutReason = FString::Printf(TEXT("%s unknown id %s"), Label, *Id.ToString());
				return false;
			}
		}
		return true;
	};

	if (!ValidateIds(SaveObject.OwnedItems, TEXT("OwnedItems")))
	{
		return false;
	}
	if (!ValidateIds(SaveObject.EquippedItems, TEXT("EquippedItems")))
	{
		return false;
	}

	if (SaveObject.SaveVersion >= 8)
	{
		if (SaveObject.SeasonPoints < 0 || SaveObject.SeasonPoints > 100000)
		{
			OutReason = FString::Printf(TEXT("SeasonPoints %d"), SaveObject.SeasonPoints);
			return false;
		}
		if (SaveObject.WeeklyProgress < 0 || SaveObject.WeeklyProgress > 100000)
		{
			OutReason = FString::Printf(TEXT("WeeklyProgress %d"), SaveObject.WeeklyProgress);
			return false;
		}

		const int64 Now = FEventSchedule::NowUnix();
		const int32 NowWeek = FEventSchedule::WeekIndex(Now);
		const int32 NowSeason = FEventSchedule::SeasonIndex(NowWeek);
		const int32 MaxWeek = NowWeek + 1;
		const int32 MaxSeason = NowSeason + 1;

		if (SaveObject.WeekIndex < 0 || SaveObject.WeekIndex > MaxWeek)
		{
			OutReason = FString::Printf(TEXT("WeekIndex %d"), SaveObject.WeekIndex);
			return false;
		}
		if (SaveObject.SeasonIndex < 0 || SaveObject.SeasonIndex > MaxSeason)
		{
			OutReason = FString::Printf(TEXT("SeasonIndex %d"), SaveObject.SeasonIndex);
			return false;
		}
	}

	OutReason.Reset();
	return true;
}

void UPlayerProfileComponent::TryUploadLocalProfileToHost()
{
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const UWorld* World = GetWorld();
	if (!OwnerPawn || !World || World->GetNetMode() != NM_Client || !OwnerPawn->IsLocallyControlled())
	{
		return;
	}

	const FString Slot = GetSaveSlotName();
	if (!UGameplayStatics::DoesSaveGameExist(Slot, UPikeSaveGame::UserIndex))
	{
		UE_LOG(LogPikeSave, Log, TEXT("Profile sync: no local slot '%s', skip upload"), *Slot);
		return;
	}

	UPikeSaveGame* Loaded = Cast<UPikeSaveGame>(
		UGameplayStatics::LoadGameFromSlot(Slot, UPikeSaveGame::UserIndex));
	if (!Loaded)
	{
		UE_LOG(LogPikeSave, Warning, TEXT("Profile sync: failed to load slot '%s' for upload"), *Slot);
		return;
	}

	TArray<uint8> Bytes;
	if (!UGameplayStatics::SaveGameToMemory(Loaded, Bytes) || Bytes.Num() == 0)
	{
		UE_LOG(LogPikeSave, Warning, TEXT("Profile sync: SaveGameToMemory failed for '%s'"), *Slot);
		return;
	}

	if (Bytes.Num() > ProfileMaxBytes)
	{
		UE_LOG(LogPikeSave, Warning, TEXT("Profile sync: local save too large (%d), skip upload"), Bytes.Num());
		return;
	}

	const int32 UploadId = NextUploadId++;
	const int32 Total = FMath::DivideAndRoundUp(Bytes.Num(), ProfileChunkSizeBytes);
	UE_LOG(LogPikeSave, Log, TEXT("Profile sync: uploading slot '%s' (%d bytes, %d chunks)"),
		*Slot, Bytes.Num(), Total);

	for (int32 Index = 0; Index < Total; ++Index)
	{
		const int32 Offset = Index * ProfileChunkSizeBytes;
		const int32 Count = FMath::Min(ProfileChunkSizeBytes, Bytes.Num() - Offset);
		TArray<uint8> Chunk;
		Chunk.Append(Bytes.GetData() + Offset, Count);
		Server_UploadProfileChunk(UploadId, Index, Total, Chunk);
	}
}

void UPlayerProfileComponent::Server_UploadProfileChunk_Implementation(
	int32 UploadId,
	int32 Index,
	int32 Total,
	const TArray<uint8>& Bytes)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	const FString Who = PlayerProfilePrivate::PlayerLabel(OwnerActor);

	if (!PlayerProfilePrivate::IsRemoteListenServerPawn(this)
		&& GetWorld() && GetWorld()->GetNetMode() != NM_DedicatedServer)
	{
		// Listen-server host must not "upload" to itself via this path.
		if (const APawn* Pawn = Cast<APawn>(OwnerActor); Pawn && Pawn->IsLocallyControlled())
		{
			return;
		}
	}

	if (bUploadConsumed)
	{
		UE_LOG(LogPikeProfile, Warning, TEXT("Profile: rejected upload from %s: already uploaded this session"), *Who);
		return;
	}

	if (UploadId < 0 || Total <= 0 || Index < 0 || Index >= Total
		|| Bytes.Num() <= 0 || Bytes.Num() > ProfileChunkSizeBytes)
	{
		UE_LOG(LogPikeProfile, Warning, TEXT("Profile: rejected upload from %s: bad chunk meta"), *Who);
		return;
	}

	if (IncomingUploadId != UploadId)
	{
		IncomingUploadId = UploadId;
		IncomingUploadTotal = Total;
		IncomingUploadChunks.SetNum(Total);
		IncomingUploadBytes = 0;
		for (TArray<uint8>& Part : IncomingUploadChunks)
		{
			Part.Reset();
		}
	}

	if (Total != IncomingUploadTotal)
	{
		UE_LOG(LogPikeProfile, Warning, TEXT("Profile: rejected upload from %s: total mismatch"), *Who);
		IncomingUploadId = INDEX_NONE;
		return;
	}

	if (IncomingUploadChunks[Index].Num() > 0)
	{
		return; // duplicate chunk
	}

	if (IncomingUploadBytes + Bytes.Num() > ProfileMaxBytes)
	{
		UE_LOG(LogPikeProfile, Warning, TEXT("Profile: rejected upload from %s: exceeds %d bytes"),
			*Who, ProfileMaxBytes);
		IncomingUploadId = INDEX_NONE;
		bUploadConsumed = true;
		return;
	}

	IncomingUploadChunks[Index] = Bytes;
	IncomingUploadBytes += Bytes.Num();

	for (const TArray<uint8>& Part : IncomingUploadChunks)
	{
		if (Part.Num() == 0)
		{
			return; // wait for remaining chunks
		}
	}

	TArray<uint8> Assembled;
	Assembled.Reserve(IncomingUploadBytes);
	for (const TArray<uint8>& Part : IncomingUploadChunks)
	{
		Assembled.Append(Part);
	}

	IncomingUploadId = INDEX_NONE;
	IncomingUploadChunks.Reset();
	IncomingUploadBytes = 0;
	bUploadConsumed = true;

	UPikeSaveGame* Loaded = Cast<UPikeSaveGame>(UGameplayStatics::LoadGameFromMemory(Assembled));
	if (!Loaded)
	{
		UE_LOG(LogPikeProfile, Warning, TEXT("Profile: rejected upload from %s: LoadGameFromMemory failed"), *Who);
		return;
	}

	FString Reason;
	if (!ValidateUploadedSave(*Loaded, Reason))
	{
		UE_LOG(LogPikeProfile, Warning, TEXT("Profile: rejected upload from %s: %s"), *Who, *Reason);
		return;
	}

	ApplySaveObject(*Loaded);
	bProfileReady = true;
	UE_LOG(LogPikeSave, Log, TEXT("Profile: accepted upload from %s money=%d xp=%d"),
		*Who, Money, Xp);
}

void UPlayerProfileComponent::QueueSnapshotToOwningClient()
{
	bSnapshotDirty = true;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FTimerManager& Timers = World->GetTimerManager();
	if (!Timers.IsTimerActive(SnapshotCoalesceTimer))
	{
		Timers.SetTimer(
			SnapshotCoalesceTimer,
			this,
			&UPlayerProfileComponent::FlushQueuedSnapshot,
			1.0f,
			false);
	}
}

void UPlayerProfileComponent::FlushQueuedSnapshot()
{
	if (!bSnapshotDirty)
	{
		return;
	}
	bSnapshotDirty = false;
	SendSnapshotToOwningClient();
}

void UPlayerProfileComponent::SendSnapshotToOwningClient()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}
	if (!PlayerProfilePrivate::IsRemoteListenServerPawn(this))
	{
		return;
	}

	UPikeSaveGame* SaveObject = BuildSaveObject();
	if (!SaveObject)
	{
		return;
	}

	TArray<uint8> Bytes;
	if (!UGameplayStatics::SaveGameToMemory(SaveObject, Bytes) || Bytes.Num() == 0)
	{
		UE_LOG(LogPikeSave, Warning, TEXT("Profile snapshot: SaveGameToMemory failed"));
		return;
	}

	if (Bytes.Num() > ProfileMaxBytes)
	{
		UE_LOG(LogPikeSave, Warning, TEXT("Profile snapshot: too large (%d)"), Bytes.Num());
		return;
	}

	const int32 SnapshotId = NextSnapshotId++;
	const int32 Total = FMath::DivideAndRoundUp(Bytes.Num(), ProfileChunkSizeBytes);
	for (int32 Index = 0; Index < Total; ++Index)
	{
		const int32 Offset = Index * ProfileChunkSizeBytes;
		const int32 Count = FMath::Min(ProfileChunkSizeBytes, Bytes.Num() - Offset);
		TArray<uint8> Chunk;
		Chunk.Append(Bytes.GetData() + Offset, Count);
		Client_StoreProfileChunk(SnapshotId, Index, Total, Chunk);
	}

	UE_LOG(LogPikeSave, Log, TEXT("Profile snapshot: sent %d bytes (%d chunks) money=%d xp=%d"),
		Bytes.Num(), Total, Money, Xp);
}

void UPlayerProfileComponent::Client_StoreProfileChunk_Implementation(
	int32 SnapshotId,
	int32 Index,
	int32 Total,
	const TArray<uint8>& Bytes)
{
	const UWorld* World = GetWorld();
	if (!World || World->GetNetMode() != NM_Client)
	{
		return;
	}

	if (SnapshotId < 0 || Total <= 0 || Index < 0 || Index >= Total
		|| Bytes.Num() <= 0 || Bytes.Num() > ProfileChunkSizeBytes)
	{
		return;
	}

	if (IncomingSnapshotId != SnapshotId)
	{
		IncomingSnapshotId = SnapshotId;
		IncomingSnapshotTotal = Total;
		IncomingSnapshotChunks.SetNum(Total);
		IncomingSnapshotBytes = 0;
		for (TArray<uint8>& Part : IncomingSnapshotChunks)
		{
			Part.Reset();
		}
	}

	if (Total != IncomingSnapshotTotal)
	{
		IncomingSnapshotId = INDEX_NONE;
		return;
	}

	if (IncomingSnapshotChunks[Index].Num() > 0)
	{
		return;
	}

	if (IncomingSnapshotBytes + Bytes.Num() > ProfileMaxBytes)
	{
		IncomingSnapshotId = INDEX_NONE;
		return;
	}

	IncomingSnapshotChunks[Index] = Bytes;
	IncomingSnapshotBytes += Bytes.Num();

	for (const TArray<uint8>& Part : IncomingSnapshotChunks)
	{
		if (Part.Num() == 0)
		{
			return;
		}
	}

	TArray<uint8> Assembled;
	Assembled.Reserve(IncomingSnapshotBytes);
	for (const TArray<uint8>& Part : IncomingSnapshotChunks)
	{
		Assembled.Append(Part);
	}

	IncomingSnapshotId = INDEX_NONE;
	IncomingSnapshotChunks.Reset();
	IncomingSnapshotBytes = 0;

	UPikeSaveGame* Loaded = Cast<UPikeSaveGame>(UGameplayStatics::LoadGameFromMemory(Assembled));
	if (!Loaded)
	{
		UE_LOG(LogPikeSave, Warning, TEXT("Profile snapshot: LoadGameFromMemory failed"));
		return;
	}

	if (Loaded->SaveVersion < 1 || Loaded->SaveVersion > UPikeSaveGame::CurrentSaveVersion)
	{
		UE_LOG(LogPikeSave, Warning, TEXT("Profile snapshot: rejected SaveVersion %d"), Loaded->SaveVersion);
		return;
	}

	const FString Slot = GetSaveSlotName();
	const bool bOk = UGameplayStatics::SaveGameToSlot(Loaded, Slot, UPikeSaveGame::UserIndex);
	UE_LOG(LogPikeSave, Log, TEXT("Profile snapshot: wrote slot '%s' money=%d xp=%d -> %s"),
		*Slot, Loaded->Money, Loaded->Xp, bOk ? TEXT("ok") : TEXT("FAILED"));

	if (bOk)
	{
		OnProfileSaved.Broadcast();
	}
}

int32 UPlayerProfileComponent::ComputeSalePrice(const FCaughtFish& Fish, const UFishData& FishData, float ExtraMult)
{
	const float Mult = PlayerProfilePrivate::RarityMultiplier(FishData.RarityPriceMultiplier, Fish.Rarity, 1.f);
	const float SafeExtra = FMath::Max(0.f, ExtraMult);
	return FMath::RoundToInt(Fish.WeightKg * FishData.PricePerKg * Mult * SafeExtra);
}

float UPlayerProfileComponent::GetFeaturedSellMultiplier(FName SpeciesId) const
{
	if (SpeciesId.IsNone())
	{
		return 1.f;
	}
	const AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return 1.f;
	}
	const UEventComponent* Events = OwnerActor->FindComponentByClass<UEventComponent>();
	if (!Events || !Events->IsFeaturedSellEnabled())
	{
		return 1.f;
	}
	if (Events->GetFeaturedSpeciesId() != SpeciesId)
	{
		return 1.f;
	}
	const UEventCatalog* Cat = Events->ResolveCatalog();
	return Cat ? Cat->FeaturedSellMultiplier : 1.25f;
}

int32 UPlayerProfileComponent::ComputeTrophySalePrice(const FCaughtFish& Fish, const UFishData& FishData)
{
	return FMath::Max(1, FMath::FloorToInt(static_cast<float>(ComputeSalePrice(Fish, FishData)) * 0.6f));
}

void UPlayerProfileComponent::RebuildSpeciesRecords()
{
	SpeciesRecords.Reset();

	const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get();
	if (Catalog)
	{
		for (const TObjectPtr<UFishData>& Entry : Catalog->Species)
		{
			if (!Entry || Entry->SpeciesId.IsNone())
			{
				continue;
			}
			const int32 Count = CatchCountBySpecies.FindRef(Entry->SpeciesId);
			if (Count <= 0)
			{
				continue;
			}

			FSpeciesRecord Rec;
			Rec.SpeciesId = Entry->SpeciesId;
			Rec.Count = Count;
			Rec.BestLengthCm = BestLengthBySpecies.FindRef(Entry->SpeciesId);
			SpeciesRecords.Add(Rec);
		}
		return;
	}

	for (const TPair<FName, int32>& Pair : CatchCountBySpecies)
	{
		if (Pair.Key.IsNone() || Pair.Value <= 0)
		{
			continue;
		}
		FSpeciesRecord Rec;
		Rec.SpeciesId = Pair.Key;
		Rec.Count = Pair.Value;
		Rec.BestLengthCm = BestLengthBySpecies.FindRef(Pair.Key);
		SpeciesRecords.Add(Rec);
	}
}

TArray<int32> UPlayerProfileComponent::GetTrophyIndicesSortedByWeight() const
{
	TArray<int32> Order;
	Order.Reserve(Trophies.Num());
	for (int32 i = 0; i < Trophies.Num(); ++i)
	{
		Order.Add(i);
	}
	Order.Sort([this](const int32 A, const int32 B)
	{
		const float Wa = Trophies[A].WeightKg;
		const float Wb = Trophies[B].WeightKg;
		if (!FMath::IsNearlyEqual(Wa, Wb))
		{
			return Wa > Wb;
		}
		return A < B;
	});
	return Order;
}

int32 UPlayerProfileComponent::ComputeXp(const FCaughtFish& Fish, const UFishData& FishData)
{
	const float Mult = PlayerProfilePrivate::RarityMultiplier(FishData.RarityXpMultiplier, Fish.Rarity, 1.f);
	return FMath::RoundToInt((FishData.BaseXp + Fish.LengthCm * FishData.XpPerCm) * Mult);
}

int32 UPlayerProfileComponent::ComputeLevelFromXp(int32 TotalXp) const
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data)
	{
		return 1;
	}

	int32 ComputedLevel = 1;
	int32 Remaining = FMath::Max(TotalXp, 0);
	while (ComputedLevel < Data->MaxLevel)
	{
		const int32 Need = Data->XpToNextLevel(ComputedLevel);
		if (Remaining < Need)
		{
			break;
		}
		Remaining -= Need;
		++ComputedLevel;
	}
	return ComputedLevel;
}

int32 UPlayerProfileComponent::GetXpToNextLevel() const
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data || Level >= Data->MaxLevel)
	{
		return 0;
	}
	return Data->XpToNextLevel(Level);
}

int32 UPlayerProfileComponent::GetXpIntoCurrentLevel() const
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data)
	{
		return 0;
	}

	int32 Remaining = FMath::Max(Xp, 0);
	for (int32 L = 1; L < Level; ++L)
	{
		Remaining -= Data->XpToNextLevel(L);
	}
	return FMath::Max(Remaining, 0);
}

void UPlayerProfileComponent::RecordCatch(const FCaughtFish& Fish)
{
	TotalCatches += 1;
	BestLengthCm = FMath::Max(BestLengthCm, Fish.LengthCm);

	if (!Fish.SpeciesId.IsNone())
	{
		const int32 PrevCount = CatchCountBySpecies.FindRef(Fish.SpeciesId);
		CatchCountBySpecies.Add(Fish.SpeciesId, PrevCount + 1);

		if (Fish.bVerified)
		{
			const float PrevBest = BestLengthBySpecies.FindRef(Fish.SpeciesId);
			if (Fish.LengthCm > PrevBest)
			{
				BestLengthBySpecies.Add(Fish.SpeciesId, Fish.LengthCm);
			}
		}
		else
		{
			UE_LOG(LogPikeProfile, Log, TEXT("Catch not verified (%s): record skipped"),
				*FCatchValidator::ToString(Fish.ValidationResult));
		}
	}

	RebuildSpeciesRecords();
}

void UPlayerProfileComponent::AddCatchRecord(const FCatchRecord& Rec)
{
	SessionCatchLog.Add(Rec);
	while (SessionCatchLog.Num() > CatchLogCapacity)
	{
		SessionCatchLog.RemoveAt(0, 1, EAllowShrinking::No);
	}
}

const FCatchRecord* UPlayerProfileComponent::GetPreviousCatchRecord() const
{
	if (SessionCatchLog.Num() <= 0)
	{
		return nullptr;
	}
	return &SessionCatchLog.Last();
}

int32 UPlayerProfileComponent::CountCatchesInLastMinute(double Now) const
{
	const double WindowStart = Now - 60.0;
	int32 Count = 0;
	for (const FCatchRecord& Rec : SessionCatchLog)
	{
		if (Rec.ServerTime > WindowStart && Rec.ServerTime <= Now)
		{
			++Count;
		}
	}
	return Count;
}

int32 UPlayerProfileComponent::SellTrophy(int32 SortedIndex)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return 0;
	}

	const TArray<int32> Order = GetTrophyIndicesSortedByWeight();
	if (!Order.IsValidIndex(SortedIndex))
	{
		UE_LOG(LogPikeProfile, Log, TEXT("Profile: sell trophy rejected (invalid index %d, count %d)"),
			SortedIndex,
			Order.Num());
		return 0;
	}

	const int32 RawIndex = Order[SortedIndex];
	if (!Trophies.IsValidIndex(RawIndex))
	{
		return 0;
	}

	const FCaughtFish Fish = Trophies[RawIndex];
	const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get();
	const UFishData* FishData = Catalog ? Catalog->Find(Fish.SpeciesId) : nullptr;
	if (!FishData)
	{
		FishData = GetDefault<UFishData>();
	}
	if (!FishData)
	{
		return 0;
	}

	const int32 Coins = ComputeTrophySalePrice(Fish, *FishData);
	Trophies.RemoveAt(RawIndex);
	Money += Coins;

	UE_LOG(LogPikeProfile, Log,
		TEXT("Profile: sold trophy %s %.0f cm %.2f kg +%d coins (no xp) -> money=%d trophies=%d"),
		*Fish.SpeciesName.ToString(),
		Fish.LengthCm,
		Fish.WeightKg,
		Coins,
		Money,
		Trophies.Num());

	SaveProfile();
	return Coins;
}

void UPlayerProfileComponent::GrantXp(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}

	Xp += Amount;
	const int32 NewLevel = ComputeLevelFromXp(Xp);
	if (NewLevel > Level)
	{
		Level = NewLevel;
		PreviousReplicatedLevel = Level;
		UE_LOG(LogPikeProfile, Log, TEXT("Profile: LEVEL UP -> %d"), Level);
		if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
		{
			if (OwnerPawn->IsLocallyControlled())
			{
				if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
				{
					Audio->Play2D(EPikeSound::LevelUp, 1.f, 1.f);
				}
			}
		}
		OnLevelUp.Broadcast(Level);
	}
}

void UPlayerProfileComponent::ApplySale(const FCaughtFish& Fish, const UFishData& FishData)
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data)
	{
		return;
	}

	const int32 Coins = ComputeSalePrice(Fish, FishData, GetFeaturedSellMultiplier(Fish.SpeciesId));
	const int32 BaseXp = ComputeXp(Fish, FishData);
	const int32 AwardedXp = FMath::RoundToInt(static_cast<float>(BaseXp) * Data->SellXpFactor);

	Money += Coins;
	RecordCatch(Fish);
	GrantXp(AwardedXp);

	if (Coins > 0)
	{
		if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
		{
			if (OwnerPawn->IsLocallyControlled())
			{
				if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
				{
					Audio->Play2D(EPikeSound::Coin, 1.f, 1.f);
				}
			}
		}
	}

	UE_LOG(LogPikeProfile, Log,
		TEXT("Profile: sold %s %.0f cm +%d coins +%d xp -> money=%d xp=%d level=%d species=%s first=%d best=%d"),
		*Fish.SpeciesName.ToString(),
		Fish.LengthCm,
		Coins,
		AwardedXp,
		Money,
		Xp,
		Level,
		*Fish.SpeciesId.ToString(),
		Fish.bFirstOfSpecies ? 1 : 0,
		Fish.bPersonalBest ? 1 : 0);

	if (AActor* OwnerActor = GetOwner())
	{
		if (UQuestComponent* Quests = OwnerActor->FindComponentByClass<UQuestComponent>())
		{
			Quests->OnCatchDecided(Fish, ECatchDecision::Sell, Coins);
		}
	}

	SaveProfile();
}

bool UPlayerProfileComponent::ApplyTrophy(const FCaughtFish& Fish, const UFishData& FishData)
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data)
	{
		return false;
	}

	if (Trophies.Num() >= Data->TrophyCapacity)
	{
		int32 LightestIndex = 0;
		float LightestWeight = Trophies[0].WeightKg;
		for (int32 i = 1; i < Trophies.Num(); ++i)
		{
			if (Trophies[i].WeightKg < LightestWeight)
			{
				LightestWeight = Trophies[i].WeightKg;
				LightestIndex = i;
			}
		}

		if (Fish.WeightKg <= LightestWeight)
		{
			return false;
		}

		Trophies.RemoveAt(LightestIndex);
	}

	Trophies.Add(Fish);

	const int32 BaseXp = ComputeXp(Fish, FishData);
	const int32 AwardedXp = FMath::RoundToInt(static_cast<float>(BaseXp) * Data->TrophyXpFactor);
	RecordCatch(Fish);
	GrantXp(AwardedXp);

	UE_LOG(LogPikeProfile, Log,
		TEXT("Profile: trophy %s %.0f cm +%d xp (%d/%d) -> xp=%d level=%d species=%s first=%d best=%d"),
		*Fish.SpeciesName.ToString(),
		Fish.LengthCm,
		AwardedXp,
		Trophies.Num(),
		Data->TrophyCapacity,
		Xp,
		Level,
		*Fish.SpeciesId.ToString(),
		Fish.bFirstOfSpecies ? 1 : 0,
		Fish.bPersonalBest ? 1 : 0);

	if (AActor* OwnerActor = GetOwner())
	{
		if (UQuestComponent* Quests = OwnerActor->FindComponentByClass<UQuestComponent>())
		{
			Quests->OnCatchDecided(Fish, ECatchDecision::Trophy, 0);
		}
	}

	SaveProfile();
	return true;
}

void UPlayerProfileComponent::ApplyRelease(const FCaughtFish& Fish, const UFishData& FishData)
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data)
	{
		return;
	}

	const int32 BaseXp = ComputeXp(Fish, FishData);
	const int32 AwardedXp = FMath::RoundToInt(static_cast<float>(BaseXp) * Data->ReleaseXpFactor);
	RecordCatch(Fish);
	GrantXp(AwardedXp);

	UE_LOG(LogPikeProfile, Log,
		TEXT("Profile: released %s %.0f cm +%d xp -> xp=%d level=%d species=%s first=%d best=%d"),
		*Fish.SpeciesName.ToString(),
		Fish.LengthCm,
		AwardedXp,
		Xp,
		Level,
		*Fish.SpeciesId.ToString(),
		Fish.bFirstOfSpecies ? 1 : 0,
		Fish.bPersonalBest ? 1 : 0);

	if (AActor* OwnerActor = GetOwner())
	{
		if (UQuestComponent* Quests = OwnerActor->FindComponentByClass<UQuestComponent>())
		{
			Quests->OnCatchDecided(Fish, ECatchDecision::Release, 0);
		}
	}

	SaveProfile();
}

void UPlayerProfileComponent::ApplyQuestReward(int32 RewardMoney, int32 RewardXp)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	if (RewardMoney > 0)
	{
		Money += RewardMoney;
	}
	if (RewardXp > 0)
	{
		GrantXp(RewardXp);
	}
}

void UPlayerProfileComponent::ShowHudMessage(const FText& Message)
{
	if (ProfileHUD)
	{
		ProfileHUD->ShowTransientMessage(Message);
	}
}

void UPlayerProfileComponent::OnRep_Level()
{
	if (Level > PreviousReplicatedLevel)
	{
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->Play2D(EPikeSound::LevelUp, 1.f, 1.f);
		}
		OnLevelUp.Broadcast(Level);
	}
	PreviousReplicatedLevel = Level;
}
