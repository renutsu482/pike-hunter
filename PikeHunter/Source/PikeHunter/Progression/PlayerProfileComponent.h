// Pike Hunter - server-authoritative player money, XP, level and trophies.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Fishing/FishingTypes.h"
#include "PlayerProfileComponent.generated.h"

class UFishData;
class UProfileHUDWidget;
class UProgressionData;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeProfile, Log, All);
DECLARE_LOG_CATEGORY_EXTERN(LogPikeSave, Log, All);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLevelUp, int32, NewLevel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnProfileSaved);

/**
 * Replicated player profile. Decisions (sell / trophy / release) are applied on the server only.
 * ProgressionData may be left empty to use UProgressionData CDO defaults.
 * Save / load uses UPikeSaveGame and runs on the server only.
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
	 * Server: add quest reward money/XP without recording a catch or re-entering quests.
	 * Does not autosave (caller saves).
	 */
	void ApplyQuestReward(int32 RewardMoney, int32 RewardXp);

	/** Local HUD: show a short transient message (~4 s) on the profile bar. */
	void ShowHudMessage(const FText& Message);

	/** Sale price in coins (C++ helper; not exposed to Blueprints — UHT disallows USTRUCT refs). */
	static int32 ComputeSalePrice(const FCaughtFish& Fish, const UFishData& FishData);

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
	 * Server: write the current profile to the active save slot.
	 * Returns true if SaveGameToSlot succeeded.
	 */
	bool SaveProfile();

	/**
	 * Server: load from the active slot, or apply starting defaults if missing.
	 * Returns true if a slot was loaded (false when starting fresh).
	 */
	bool LoadProfile();

	/** Active slot: AutoTest_Profile when pike.fishing.autotest > 0, else Profile. */
	FString GetSaveSlotName() const;

	/** Delete a save slot (helper around UGameplayStatics::DeleteGameInSlot). */
	static void DeleteSlot(const FString& Slot);

	/** Server: reset money/XP/catches/trophies to StartingMoney defaults (no disk I/O). */
	void ResetProfileToDefaults();

protected:

	UFUNCTION()
	void OnRep_Level();

	/** Adds XP, updates Level, broadcasts OnLevelUp when it rises. */
	void GrantXp(int32 Amount);

	/** Updates total + per-species catch stats. */
	void RecordCatch(const FCaughtFish& Fish);

	UPROPERTY()
	TObjectPtr<UProfileHUDWidget> ProfileHUD;

	/** Previous level used to detect increases on OnRep_Level. */
	int32 PreviousReplicatedLevel = 1;
};
