// Pike Hunter - replicated owned/equipped gear and local Tab inventory menu.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Equipment/EquipmentTypes.h"
#include "InventoryComponent.generated.h"

class UEquipmentCatalog;
class UFishingComponent;
class UInventoryWidget;
class UPlayerProfileComponent;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeInventory, Log, All);

/**
 * Server-authoritative ownership and loadout. Local menu state is not replicated.
 * Equipment stats are stored but not applied to fishing until step 2.5.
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

	/** One slot per category (Rod, Reel, Line, Lure). NAME_None = empty. */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Equipment")
	TArray<FName> EquippedItems;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	const UEquipmentCatalog* ResolveCatalog() const;

	/** Server: grant an item if it exists in the catalog and is not already owned. Autosaves. */
	bool GrantItem(FName ItemId);

	/** Server: equip an owned item into its category slot. Autosaves. */
	bool EquipItem(FName ItemId);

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

	// ----- Local inventory menu (not replicated) -----

	UFUNCTION(BlueprintPure, Category="InventoryMenu")
	bool IsMenuOpen() const { return bMenuOpen; }

	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void ToggleMenu();

	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void MenuMove(int32 DeltaCategory, int32 DeltaItem);

	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void MenuConfirm();

	UFUNCTION(BlueprintCallable, Category="InventoryMenu")
	void MenuClose();

	UFUNCTION(BlueprintPure, Category="InventoryMenu")
	int32 GetSelectedCategoryIndex() const { return SelectedCategoryIndex; }

	UFUNCTION(BlueprintPure, Category="InventoryMenu")
	int32 GetSelectedItemIndex() const { return SelectedItemIndex; }

	UFUNCTION(BlueprintPure, Category="InventoryMenu")
	FString GetMenuStatusMessage() const { return MenuStatusMessage; }

protected:

	UFUNCTION(Server, Reliable)
	void Server_EquipItem(FName ItemId);

	UPlayerProfileComponent* ResolveProfile() const;
	UFishingComponent* ResolveFishing() const;

	void RequestSave() const;
	void ClampSelection();
	int32 CategoryIndex(EEquipmentCategory Category) const;

	/** Local only. */
	bool bMenuOpen = false;
	int32 SelectedCategoryIndex = 0;
	int32 SelectedItemIndex = 0;
	FString MenuStatusMessage;

	UPROPERTY()
	TObjectPtr<UInventoryWidget> InventoryHUD;
};
