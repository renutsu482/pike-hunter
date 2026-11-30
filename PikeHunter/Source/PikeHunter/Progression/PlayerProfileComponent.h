// Pike Hunter - server-authoritative player money, XP, level and trophies.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Competition/CatchValidator.h"
#include "Fishing/FishingTypes.h"
#include "PlayerProfileComponent.generated.h"

class UFishData;
class UPikeSaveGame;
class UProfileHUDWidget;
class UProgressionData;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeProfile, Log, All);
DECLARE_LOG_CATEGORY_EXTERN(LogPikeSave, Log, All);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLevelUp, int32, NewLevel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnProfileSaved);

/** Compact replicated catch record for one discovered species (Journal menu). */
USTRUCT(BlueprintType)
struct FSpeciesRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Progression")
	FName SpeciesId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category="Progression")
	int32 Count = 0;

	UPROPERTY(BlueprintReadOnly, Category="Progression")
	float BestLengthCm = 0.f;
};

/**
 * Replicated player profile. Decisions (sell / trophy / release) are applied on the server only.
 * ProgressionData may be left empty to use UProgressionData CDO defaults.
 * Save / load uses UPikeSaveGame and runs on the server only (solo / host).
 * Multiplayer: each client uploads their disk save to the host; host pushes snapshots back.
 */
UCLASS(ClassGroup=(Progression), meta=(BlueprintSpawnableComponent))
class UPlayerProfileComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UPlayerProfileComponent();

	/** Optional override; empty uses GetDefault<UProgressionData>(). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Progression")
	TObjectPtr<UProgressionData> ProgressionData;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	int32 Money = 0;

	/** Lifetime total XP (not XP within the current level). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	int32 Xp = 0;

	UPROPERTY(ReplicatedUsing=OnRep_Level, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	int32 Level = 1;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	int32 TotalCatches = 0;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	float BestLengthCm = 0.f;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	TArray<FCaughtFish> Trophies;

	/**
	 * Discovered species only (rebuilt from CatchCount/BestLength maps).
	 * Clients use this for the Journal page; TMaps stay server-only.
	 */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	TArray<FSpeciesRecord> SpeciesRecords;

	/**
	 * True when this pawn's profile is ready for play.
	 * Host local pawn is always ready; remote pawns become ready after a validated client upload.
	 */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	bool bProfileReady = false;

	/** Catches per SpeciesId (SaveVersion 3+). Server-only (TMap cannot replicate). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	TMap<FName, int32> CatchCountBySpecies;

	/** Best length (cm) per SpeciesId (SaveVersion 3+). Server-only. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	TMap<FName, float> BestLengthBySpecies;

	/** Last lake the player traveled to (SaveVersion 4+). Not replicated. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Progression")
	FName LastLakeId = FName(TEXT("lake_01"));

	/** Fired locally when Level increases (server Apply* and client OnRep_Level). */
	UPROPERTY(BlueprintAssignable, Category="Progression")
	FOnLevelUp OnLevelUp;

	/** Fired locally after a successful SaveProfile (for a brief "Saved" HUD hint). */
	UPROPERTY(BlueprintAssignable, Category="Progression")
	FOnProfileSaved OnProfileSaved;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category="Progression")
	int32 GetMoney() const { return Money; }

	UFUNCTION(BlueprintPure, Category="Progression")
	int32 GetLevel() const { return Level; }

	/**
	 * Server: spend coins if the balance covers Amount.
	 * On success deducts without saving (caller must SaveProfile). Never goes negative.
	 */
	bool TrySpend(int32 Amount);

#if !UE_BUILD_SHIPPING
	/** Test helper: add coins without saving. */
	void AddMoneyForTest(int32 Amount);

	/** Client (net test): try a second malicious upload after a successful sync. */
	void NetTest_AttemptBadReupload();

	/**
	 * Non-shipping: if -PikeNetSeed=3 or 5, write the per-client AutoTest_Net_Client[_N]
	 * slot with known values before the client uploads (module PostEngineInit).
	 * Client index from -PikeNetClient=N (default 1).
	 */
	static void MaybeSeedNetClientSaveFromCommandLine();
#endif

	/** Server: sell fish for coins + XP. Autosaves on success. */
	void ApplySale(const FCaughtFish& Fish, const UFishData& FishData);

	/**
	 * Server: add fish to the trophy room + XP.
	 * Returns false if the room is full and the new fish is not heavier than the lightest trophy.
	 * Autosaves when true.
	 */
	bool ApplyTrophy(const FCaughtFish& Fish, const UFishData& FishData);

	/** Server: release fish for reduced XP. Autosaves. */
	void ApplyRelease(const FCaughtFish& Fish, const UFishData& FishData);

	/**
	 * Server: sell a trophy by weight-sorted display index (heaviest = 0).
	 * Coins = floor(ComputeSalePrice * 0.6), min 1. No XP, no catch counters, no quests.
	 * Autosaves on success. Returns coins earned, or 0 if rejected.
	 */
	int32 SellTrophy(int32 SortedIndex);

	/**
	 * Server: add quest reward money/XP without recording a catch or re-entering quests.
	 * Does not autosave (caller saves).
	 */
	void ApplyQuestReward(int32 RewardMoney, int32 RewardXp);

	/** Local HUD: show a short transient message (~4 s) on the profile bar. */
	void ShowHudMessage(const FText& Message);

	/**
	 * Sale price in coins (C++ helper; not exposed to Blueprints — UHT disallows USTRUCT refs).
	 * ExtraMult: featured-species bonus (1.25) or 1.0. Rounded with FMath::RoundToInt.
	 */
	static int32 ComputeSalePrice(const FCaughtFish& Fish, const UFishData& FishData, float ExtraMult = 1.f);

	/**
	 * Featured sell multiplier for SpeciesId when events allow it (else 1.0).
	 * Autotest: only modes 49/50 with the test flag.
	 */
	float GetFeaturedSellMultiplier(FName SpeciesId) const;

	/** Trophy-room resale: floor(sale * 0.6), at least 1. (no featured bonus). */
	static int32 ComputeTrophySalePrice(const FCaughtFish& Fish, const UFishData& FishData);

	/** Rebuild SpeciesRecords from CatchCountBySpecies / BestLengthBySpecies (catalog order). */
	void RebuildSpeciesRecords();

	/** Indices into Trophies sorted by WeightKg descending (stable on ties). */
	TArray<int32> GetTrophyIndicesSortedByWeight() const;

	/** Base XP before sell/trophy/release factors. */
	static int32 ComputeXp(const FCaughtFish& Fish, const UFishData& FishData);

	/** Level derived from total XP using the progression curve (capped at MaxLevel). */
	UFUNCTION(BlueprintPure, Category="Progression")
	int32 ComputeLevelFromXp(int32 TotalXp) const;

	/** XP needed to go from Level to Level+1 (0 at MaxLevel). */
	UFUNCTION(BlueprintPure, Category="Progression")
	int32 GetXpToNextLevel() const;

	/** XP earned within the current level (for the HUD bar). */
	UFUNCTION(BlueprintPure, Category="Progression")
	int32 GetXpIntoCurrentLevel() const;

	UFUNCTION(BlueprintPure, Category="Progression")
	const UProgressionData* ResolveProgressionData() const;

	/**
	 * Build a save object from the current in-memory profile (+ inventory + quests).
	 * Does not touch disk. Caller owns the returned object (outer = GetTransientPackage).
	 */
	UPikeSaveGame* BuildSaveObject() const;

	/**
	 * Apply a save object to this component (migration chain included).
	 * Does not touch disk. Returns false if Owner is missing.
	 */
	bool ApplySaveObject(const UPikeSaveGame& SaveObject);

	/**
	 * Server: persist the current profile.
	 * Local/host: write the active save slot.
	 * Remote listen-server pawn: push a snapshot to the owning client (coalesced).
	 */
	bool SaveProfile();

	/**
	 * Server: load from the active slot, or apply starting defaults if missing.
	 * Returns true if a slot was loaded (false when starting fresh).
	 */
	bool LoadProfile();

	/**
	 * Server: if the current map is a known lake and LastLakeId differs, update and save.
	 * No-op when not on a lake map or when the value is already correct.
	 */
	void SyncLastLakeIdFromWorld();

	/**
	 * Server (standalone / listen host only): once per process, ServerTravel to LastLakeId
	 * when its map exists and the player meets MinLevel. Disabled during autotest.
	 * Returns true if a travel was started.
	 */
	bool TryStartupLakeTravel();

	/**
	 * Active slot:
	 * - AutoTest_Net_Host / AutoTest_Net_Client when pike.net.autotest > 0
	 * - AutoTest_Profile when pike.fishing.autotest > 0
	 * - Profile otherwise
	 */
	FString GetSaveSlotName() const;

	/** Delete a save slot (helper around UGameplayStatics::DeleteGameInSlot). */
	static void DeleteSlot(const FString& Slot);

	/** Server: reset money/XP/catches/trophies to StartingMoney defaults (no disk I/O). */
	void ResetProfileToDefaults();

	/** True when this component created a local Profile HUD (never on remote pawns). */
	bool HasLocalProfileHUD() const { return ProfileHUD != nullptr; }
	UProfileHUDWidget* GetLocalProfileHUD() const { return ProfileHUD; }

	/**
	 * True when this pawn should read/write a save slot on this machine.
	 * Listen-server remote pawns never touch the host disk.
	 */
	bool ShouldPersistToDisk() const;

	/**
	 * Session-only ring buffer (last 50). Not replicated, not saved.
	 * Used by catch validation (spacing / rate limits).
	 */
	void AddCatchRecord(const FCatchRecord& Rec);

	/** Most recent catch for this pawn, or nullptr if the log is empty. */
	const FCatchRecord* GetPreviousCatchRecord() const;

	/** How many logged catches have ServerTime in (Now-60, Now]. */
	int32 CountCatchesInLastMinute(double Now) const;

	/**
	 * Host: validate a deserialized upload; OutReason filled on failure.
	 * Also used by headless tests for SaveVersion 8 field bounds.
	 */
	bool ValidateUploadedSave(const UPikeSaveGame& SaveObject, FString& OutReason) const;

protected:

	UFUNCTION()
	void OnRep_Level();

	/** Adds XP, updates Level, broadcasts OnLevelUp when it rises. */
	void GrantXp(int32 Amount);

	/** Updates total + per-species catch stats and rebuilds SpeciesRecords. */
	void RecordCatch(const FCaughtFish& Fish);

	/** Client: load local slot (if any) and upload chunks to the host. */
	void TryUploadLocalProfileToHost();

	/** Host: push BuildSaveObject bytes to the owning client (immediate). */
	void SendSnapshotToOwningClient();

	/** Host: mark dirty and coalesce sends to at most once per second. */
	void QueueSnapshotToOwningClient();

	void FlushQueuedSnapshot();

	UFUNCTION(Server, Reliable)
	void Server_UploadProfileChunk(int32 UploadId, int32 Index, int32 Total, const TArray<uint8>& Bytes);

	UFUNCTION(Client, Reliable)
	void Client_StoreProfileChunk(int32 SnapshotId, int32 Index, int32 Total, const TArray<uint8>& Bytes);

	UPROPERTY()
	TObjectPtr<UProfileHUDWidget> ProfileHUD;

	/** Previous level used to detect increases on OnRep_Level. */
	int32 PreviousReplicatedLevel = 1;

	/** Host: one completed upload (accepted or rejected) per pawn lifetime. */
	bool bUploadConsumed = false;

	/** Host: reassembly for the in-flight client upload. */
	int32 IncomingUploadId = INDEX_NONE;
	int32 IncomingUploadTotal = 0;
	TArray<TArray<uint8>> IncomingUploadChunks;
	int32 IncomingUploadBytes = 0;

	/** Client: reassembly for host snapshots. */
	int32 IncomingSnapshotId = INDEX_NONE;
	int32 IncomingSnapshotTotal = 0;
	TArray<TArray<uint8>> IncomingSnapshotChunks;
	int32 IncomingSnapshotBytes = 0;

	/** Host → client snapshot coalesce. */
	bool bSnapshotDirty = false;
	FTimerHandle SnapshotCoalesceTimer;
	int32 NextSnapshotId = 1;
	int32 NextUploadId = 1;

	static constexpr int32 ProfileChunkSizeBytes = 8 * 1024;
	static constexpr int32 ProfileMaxBytes = 256 * 1024;

	/** In-session catch log for validation (ring of CatchLogCapacity). */
	TArray<FCatchRecord> SessionCatchLog;
	static constexpr int32 CatchLogCapacity = 50;
};
