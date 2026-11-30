// Pike Hunter - replicated owned/equipped gear and local Tab inventory/shop menu.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Competition/LeaderboardTypes.h"
#include "Equipment/EquipmentTypes.h"
#include "Fishing/FishingTypes.h"
#include "Lake/LakeCatalog.h"
#include "Progression/PlayerProfileComponent.h"
#include "Quests/QuestComponent.h"
#include "InventoryComponent.generated.h"

class UEquipmentCatalog;
class UFishData;
class UFishingComponent;
class UInventoryWidget;
class UPlayerProfileComponent;
struct FBoatDef;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeInventory, Log, All);

/**
 * Server-authoritative ownership and loadout. Local menu state is not replicated.
 * Equipped stats are merged via GetEffectiveStats() and applied by FishingComponent.
 */
UCLASS(ClassGroup=(Equipment), meta=(BlueprintSpawnableComponent))
class UInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UInventoryComponent();

	/** Optional override; empty uses UEquipmentCatalog CDO. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment")
	TObjectPtr<UEquipmentCatalog> Catalog;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Equipment")
	TArray<FName> OwnedItems;

	/** One slot per category (Rod, Reel, Line, Lure, Leader, Boat). NAME_None = empty. */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Equipment")
	TArray<FName> EquippedItems;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** True when this component created a local inventory/shop widget (never on remote pawns). */
	bool HasLocalInventoryHUD() const { return InventoryHUD != nullptr; }
	UInventoryWidget* GetLocalInventoryHUD() const { return InventoryHUD; }

	const UEquipmentCatalog* ResolveCatalog() const;

	/**
	 * Merge tackle catalog items into one effective loadout (Boat is ignored).
	 * Missing / unknown ids fall back to that category's starter. Null catalog → neutral.
	 * ToothProof is taken only from the Leader item.
	 */
	static FEffectiveTackle MergeStats(
		const UEquipmentCatalog* InCatalog,
		FName RodId,
		FName ReelId,
		FName LineId,
		FName LureId,
		FName LeaderId = NAME_None);

	/** Equipped (or starter fallback) merged stats. Neutral if catalog missing. */
	UFUNCTION(BlueprintPure, Category="Equipment")
	FEffectiveTackle GetEffectiveStats() const;

	/** Equipped boat id (boat_none when on foot). */
	UFUNCTION(BlueprintPure, Category="Equipment")
	FName GetEquippedBoatId() const;

	/** Movement def for the equipped boat, or nullptr for boat_none / unknown. */
	const FBoatDef* GetEquippedBoatDef() const;

	/**
	 * Server: grant an item if it exists in the catalog and is not already owned.
	 * When bAutosave is true, writes the profile after granting.
	 */
	bool GrantItem(FName ItemId, bool bAutosave = true);

	/** Server: equip an owned item into its category slot. Autosaves. */
	bool EquipItem(FName ItemId);

	/** Local: request a server-validated purchase (no-op if already owned client-side). */
	void BuyItem(FName ItemId);

	/** Server: validate and purchase (also used by headless tests). */
	UFUNCTION(Server, Reliable)
	void Server_BuyItem(FName ItemId);

	UFUNCTION(BlueprintPure, Category="Equipment")
	bool OwnsItem(FName ItemId) const;

	UFUNCTION(BlueprintPure, Category="Equipment")
	FName GetEquipped(EEquipmentCategory Category) const;

	const FEquipmentDef* GetEquippedDef(EEquipmentCategory Category) const;

	/** Server: fill starters when inventory is empty (new game / v1 migration). */
	void EnsureStarters();

	/** Server: replace owned/equipped from a save (empty arrays → starters). */
	void ApplyFromSave(const TArray<FName>& InOwned, const TArray<FName>& InEquipped);

	/** Copy current arrays for SaveProfile. */
	void CopyToSave(TArray<FName>& OutOwned, TArray<FName>& OutEquipped) const;

	// ----- Local inventory / shop menu (not replicated) -----

	UFUNCTION(BlueprintPure, Category="InventoryMenu")
	bool IsMenuOpen() const { return bMenuOpen; }

	UFUNCTION(BlueprintPure, Category="InventoryMenu")
	EMenuPage GetMenuPage() const { return MenuPage; }

	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void ToggleMenu();

	/** Cycle pages: +1 = next (Inventory→…→Trophies→…), -1 = previous. */
	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void CycleMenuPage(int32 Delta);

	/** Forward cycle (kept for older call sites). */
	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void ToggleMenuPage();

	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void MenuMove(int32 DeltaCategory, int32 DeltaItem);

	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void MenuConfirm();

	/**
	 * Back / cancel: on Online page while hosting or in a room, leaves the session;
	 * otherwise closes the menu.
	 */
	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void MenuBack();

	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void MenuClose();

	UFUNCTION(BlueprintPure, Category="InventoryMenu")
	int32 GetSelectedCategoryIndex() const { return SelectedCategoryIndex; }

	UFUNCTION(BlueprintPure, Category="InventoryMenu")
	int32 GetSelectedItemIndex() const { return SelectedItemIndex; }

	/** Items shown for the current page + category (owned-only on Inventory). */
	TArray<const FEquipmentDef*> GetMenuItems() const;

	/** Lakes listed on the Map page (catalog order). */
	TArray<const FLakeDef*> GetMenuLakes() const;

	/** Selectable quest rows on the Quests page (dailies then milestones). */
	TArray<FQuestProgressEntry> GetMenuQuests() const;

	/** All catalog species (Journal page order). */
	TArray<const UFishData*> GetMenuSpecies() const;

	/** Trophies sorted by weight descending (Trophies page / SellTrophy index). */
	TArray<FCaughtFish> GetMenuTrophiesSorted() const;

	/** Short-lived local status line (empty when expired). */
	FText GetLastMenuMessage() const;

	UFUNCTION(BlueprintPure, Category="InventoryMenu")
	FString GetMenuStatusMessage() const;

	/** Local: request server-validated travel to a lake. */
	void TravelToLake(FName LakeId);

	/** Local: request server-validated trophy sale by sorted index. */
	void SellTrophyAt(int32 SortedIndex);

	/** Pure helpers for Journal rows / lake lists (also used by headless tests). */
	static FString FormatJournalDiscoveredHeader(int32 Discovered, int32 Total);
	static FString FormatJournalSpeciesRow(const UFishData* Fish, const FSpeciesRecord* Record);
	static FString FormatLakesForSpecies(FName SpeciesId);
	static FText FormatJournalActivityLabel(const UFishData& Fish, bool bDiscovered);

	/** Boards page: selected species index into ULeaderboardSubsystem::GetSpeciesOrder(). */
	int32 GetBoardsSpeciesIndex() const { return BoardsSpeciesIndex; }

	/** Cached top rows from last Client_ReceiveLeaderboard / host local read. */
	const TArray<FLeaderboardEntry>& GetCachedLeaderboard() const { return CachedLeaderboard; }
	FName GetCachedLeaderboardBoardId() const { return CachedLeaderboardBoardId; }

	/** Request top-10 for the current Boards species (host: local; client: RPC, ≤1/s). */
	void RequestCurrentLeaderboard();

	/** Local entry for tests / net: request a specific board. */
	void RequestLeaderboard(FName BoardId);

	/** Online page: 0=5min, 1=10min, 2=15min duration choice. */
	int32 GetTournamentDurationChoiceIndex() const { return TournamentDurationChoiceIndex; }

	/** Local / tests: request host to start a tournament (rejected if not host). */
	void RequestStartTournament(int32 DurationSeconds);

	UFUNCTION(Server, Reliable)
	void Server_StartTournament(int32 DurationSeconds);

protected:

	UFUNCTION(Server, Reliable)
	void Server_EquipItem(FName ItemId);

	UFUNCTION(Server, Reliable)
	void Server_TravelToLake(FName LakeId);

	UFUNCTION(Server, Reliable)
	void Server_SellTrophy(int32 SortedIndex);

	UFUNCTION(Server, Reliable)
	void Server_RequestLeaderboard(FName BoardId);

	UFUNCTION(Client, Reliable)
	void Client_ShopResult(EShopResult Result, FName ItemId);

	UFUNCTION(Client, Reliable)
	void Client_TravelResult(ELakeTravelResult Result, FName LakeId);

	UFUNCTION(Client, Reliable)
	void Client_SellTrophyResult(bool bSold, int32 Coins);

	UFUNCTION(Client, Reliable)
	void Client_ReceiveLeaderboard(FName BoardId, const TArray<FLeaderboardEntry>& Entries);

	UPlayerProfileComponent* ResolveProfile() const;
	UFishingComponent* ResolveFishing() const;

	void RequestSave() const;
	void ClampSelection();
	int32 CategoryIndex(EEquipmentCategory Category) const;
	void SetMenuMessage(const FText& Message);
	void ClearPendingTrophySell();
	bool IsPendingTrophySellActive() const;

	/** Local only. */
	bool bMenuOpen = false;
	/** Cursor visibility before the menu opened (restored on close). */
	bool bPrevShowMouseCursor = false;
	EMenuPage MenuPage = EMenuPage::Inventory;
	int32 SelectedCategoryIndex = 0;
	int32 SelectedItemIndex = 0;
	FString MenuStatusMessage;
	FText LastMenuMessage;
	double LastMenuMessageTime = 0.0;

	/** Two-step trophy sell confirm (local). INDEX_NONE = none. */
	int32 PendingSellTrophyIndex = INDEX_NONE;
	double PendingSellConfirmUntil = 0.0;

	/** Boards page species tab (0..4). */
	int32 BoardsSpeciesIndex = 0;

	/** Online page tournament duration: 0=5, 1=10, 2=15 minutes. */
	int32 TournamentDurationChoiceIndex = 1;

	/** Last leaderboard payload for Boards UI / net tests. */
	FName CachedLeaderboardBoardId = NAME_None;
	TArray<FLeaderboardEntry> CachedLeaderboard;
	double LastLeaderboardRequestTime = -1000.0;

	UPROPERTY()
	TObjectPtr<UInventoryWidget> InventoryHUD;
};
