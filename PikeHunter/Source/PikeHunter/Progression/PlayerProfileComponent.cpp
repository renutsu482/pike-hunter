// Pike Hunter - server-authoritative player money, XP, level and trophies.

#include "Progression/PlayerProfileComponent.h"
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
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY(LogPikeProfile);
DEFINE_LOG_CATEGORY(LogPikeSave);

/** Process-lifetime guard so startup lake travel runs at most once. */
static bool GbStartupLakeTravelDone = false;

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
				DeleteSlot(GetSaveSlotName());
			}
			else if (AutoTestMode > 0
				&& AutoTestMode != 10
				&& AutoTestMode != 12
				&& AutoTestMode != 15
				&& AutoTestMode != 21
				&& AutoTestMode != 23
				&& AutoTestMode != 33
				&& AutoTestMode != 35
				&& AutoTestMode != 41)
			{
				DeleteSlot(GetSaveSlotName());
			}
#endif
			LoadProfile();

			// Prefer traveling to the saved lake before syncing LastLakeId to the current map.
			if (!TryStartupLakeTravel())
			{
#if !UE_BUILD_SHIPPING
				// Autotest needs the raw saved LastLakeId (e.g. mode 23). Syncing from the
				// current map would overwrite lake_02 with lake_01. Mode 37 calls Sync explicitly.
				if (PlayerProfilePrivate::GetAutoTestMode() <= 0
					&& PlayerProfilePrivate::GetNetAutoTestMode() <= 0)
#endif
				{
					SyncLastLakeIdFromWorld();
				}
			}
		}
		else
		{
			// Remote listen-server pawn: default profile only (sync comes in step 5.2).
			ResetProfileToDefaults();
		}
	}

	PreviousReplicatedLevel = Level;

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
	if (ShouldPersistToDisk())
	{
		SaveProfile();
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
			return UPikeSaveGame::AutoTestNetClientSlotName;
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
	LastLakeId = FName(TEXT("lake_01"));
	PreviousReplicatedLevel = 1;

	if (AActor* OwnerActor = GetOwner())
	{
		if (UQuestComponent* Quests = OwnerActor->FindComponentByClass<UQuestComponent>())
		{
			Quests->ResetQuests();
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
#endif

bool UPlayerProfileComponent::SaveProfile()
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

	UPikeSaveGame* SaveObject = Cast<UPikeSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
	if (!SaveObject)
	{
		UE_LOG(LogPikeSave, Error, TEXT("Save: failed to create UPikeSaveGame"));
		return false;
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

	if (UInventoryComponent* Inventory = OwnerActor->FindComponentByClass<UInventoryComponent>())
	{
		Inventory->CopyToSave(SaveObject->OwnedItems, SaveObject->EquippedItems);
	}

	if (UQuestComponent* Quests = OwnerActor->FindComponentByClass<UQuestComponent>())
	{
		Quests->CopyToSave(
			SaveObject->QuestProgress,
			SaveObject->CompletedQuests,
			SaveObject->DailyDay,
			SaveObject->DailyIds,
			SaveObject->DailyCompleted);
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
		|| PlayerProfilePrivate::GetNetAutoTestMode() > 0)
	{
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

	if (Loaded->SaveVersion < 1 || Loaded->SaveVersion > UPikeSaveGame::CurrentSaveVersion)
	{
		UE_LOG(LogPikeSave, Warning,
			TEXT("Save: slot '%s' has unknown SaveVersion %d (current %d); loading known fields"),
			*Slot,
			Loaded->SaveVersion,
			UPikeSaveGame::CurrentSaveVersion);
	}

	Money = Loaded->Money;
	Xp = Loaded->Xp;
	TotalCatches = Loaded->TotalCatches;
	BestLengthCm = Loaded->BestLengthCm;
	Trophies = Loaded->Trophies;
	// v2 and older have no per-species maps → leave empty (no error).
	if (Loaded->SaveVersion >= 3)
	{
		CatchCountBySpecies = Loaded->CatchCountBySpecies;
		BestLengthBySpecies = Loaded->BestLengthBySpecies;
	}
	else
	{
		CatchCountBySpecies.Reset();
		BestLengthBySpecies.Reset();
	}
	RebuildSpeciesRecords();

	// v3 and older have no LastLakeId → default Green Lake.
	if (Loaded->SaveVersion >= 4 && !Loaded->LastLakeId.IsNone())
	{
		LastLakeId = Loaded->LastLakeId;
	}
	else
	{
		LastLakeId = FName(TEXT("lake_01"));
	}

	Level = ComputeLevelFromXp(Xp);
	PreviousReplicatedLevel = Level;

	// v1 saves have no inventory fields (empty arrays) → starters via ApplyFromSave.
	if (UInventoryComponent* Inventory = OwnerActor->FindComponentByClass<UInventoryComponent>())
	{
		if (Loaded->SaveVersion < 2)
		{
			Inventory->ApplyFromSave(TArray<FName>(), TArray<FName>());
		}
		else
		{
			Inventory->ApplyFromSave(Loaded->OwnedItems, Loaded->EquippedItems);
		}
	}

	// v5 and older have no quest fields → empty progress; EnsureDaily picks today's set.
	if (UQuestComponent* Quests = OwnerActor->FindComponentByClass<UQuestComponent>())
	{
		if (Loaded->SaveVersion >= 6)
		{
			Quests->ApplyFromSave(
				Loaded->QuestProgress,
				Loaded->CompletedQuests,
				Loaded->DailyDay,
				Loaded->DailyIds,
				Loaded->DailyCompleted);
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

	UE_LOG(LogPikeSave, Log, TEXT("Save: loaded slot '%s' money=%d xp=%d level=%d trophies=%d"),
		*Slot,
		Money,
		Xp,
		Level,
		Trophies.Num());

	return true;
}

int32 UPlayerProfileComponent::ComputeSalePrice(const FCaughtFish& Fish, const UFishData& FishData)
{
	const float Mult = PlayerProfilePrivate::RarityMultiplier(FishData.RarityPriceMultiplier, Fish.Rarity, 1.f);
	return FMath::RoundToInt(Fish.WeightKg * FishData.PricePerKg * Mult);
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

		const float PrevBest = BestLengthBySpecies.FindRef(Fish.SpeciesId);
		if (Fish.LengthCm > PrevBest)
		{
			BestLengthBySpecies.Add(Fish.SpeciesId, Fish.LengthCm);
		}
	}

	RebuildSpeciesRecords();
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

	const int32 Coins = ComputeSalePrice(Fish, FishData);
	const int32 BaseXp = ComputeXp(Fish, FishData);
	const int32 AwardedXp = FMath::RoundToInt(static_cast<float>(BaseXp) * Data->SellXpFactor);

	Money += Coins;
	RecordCatch(Fish);
	GrantXp(AwardedXp);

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
		OnLevelUp.Broadcast(Level);
	}
	PreviousReplicatedLevel = Level;
}
