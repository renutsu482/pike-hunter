// Pike Hunter - replicated owned/equipped gear and local Tab inventory menu.

#include "Equipment/InventoryComponent.h"
#include "Equipment/EquipmentCatalog.h"
#include "Equipment/InventoryWidget.h"
#include "Fishing/FishingComponent.h"
#include "Progression/PlayerProfileComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY(LogPikeInventory);

UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);

	EquippedItems.SetNum(EquipmentCategoryCount);
	for (int32 i = 0; i < EquipmentCategoryCount; ++i)
	{
		EquippedItems[i] = NAME_None;
	}
}

void UInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UInventoryComponent, OwnedItems);
	DOREPLIFETIME(UInventoryComponent, EquippedItems);
}

void UInventoryComponent::BeginPlay()
{
	Super::BeginPlay();

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const bool bServerPlayer = OwnerPawn
		&& OwnerPawn->HasAuthority()
		&& OwnerPawn->IsPlayerControlled();

	if (bServerPlayer && OwnedItems.Num() == 0)
	{
		// Profile LoadProfile may have already filled us; only seed if still empty.
		EnsureStarters();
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

	InventoryHUD = CreateWidget<UInventoryWidget>(PC);
	if (InventoryHUD)
	{
		InventoryHUD->SetInventoryComponent(this);
		InventoryHUD->AddToViewport(20);
	}
}

void UInventoryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (InventoryHUD)
	{
		InventoryHUD->RemoveFromParent();
		InventoryHUD = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

const UEquipmentCatalog* UInventoryComponent::ResolveCatalog() const
{
	return Catalog ? Catalog.Get() : UEquipmentCatalog::Get();
}

UPlayerProfileComponent* UInventoryComponent::ResolveProfile() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor ? OwnerActor->FindComponentByClass<UPlayerProfileComponent>() : nullptr;
}

UFishingComponent* UInventoryComponent::ResolveFishing() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor ? OwnerActor->FindComponentByClass<UFishingComponent>() : nullptr;
}

void UInventoryComponent::RequestSave() const
{
	if (UPlayerProfileComponent* Profile = ResolveProfile())
	{
		Profile->SaveProfile();
	}
}

int32 UInventoryComponent::CategoryIndex(EEquipmentCategory Category) const
{
	return static_cast<int32>(Category);
}

void UInventoryComponent::EnsureStarters()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	const UEquipmentCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return;
	}

	OwnedItems.Reset();
	EquippedItems.SetNum(EquipmentCategoryCount);

	for (int32 i = 0; i < EquipmentCategoryCount; ++i)
	{
		const EEquipmentCategory Category = static_cast<EEquipmentCategory>(i);
		const FName StarterId = Cat->GetStarterId(Category);
		EquippedItems[i] = StarterId;
		if (!StarterId.IsNone())
		{
			OwnedItems.AddUnique(StarterId);
			UE_LOG(LogPikeInventory, Log, TEXT("Inventory: equipped %s (%s)"),
				*StarterId.ToString(),
				*UEnum::GetValueAsString(Category));
		}
	}
}

void UInventoryComponent::ApplyFromSave(const TArray<FName>& InOwned, const TArray<FName>& InEquipped)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	if (InOwned.Num() == 0)
	{
		EnsureStarters();
		return;
	}

	OwnedItems = InOwned;
	EquippedItems.SetNum(EquipmentCategoryCount);
	for (int32 i = 0; i < EquipmentCategoryCount; ++i)
	{
		EquippedItems[i] = InEquipped.IsValidIndex(i) ? InEquipped[i] : NAME_None;
	}

	// Ensure every category has something equipped when possible.
	const UEquipmentCatalog* Cat = ResolveCatalog();
	if (Cat)
	{
		for (int32 i = 0; i < EquipmentCategoryCount; ++i)
		{
			if (EquippedItems[i].IsNone())
			{
				const FName StarterId = Cat->GetStarterId(static_cast<EEquipmentCategory>(i));
				if (!StarterId.IsNone())
				{
					OwnedItems.AddUnique(StarterId);
					EquippedItems[i] = StarterId;
				}
			}
		}
	}
}

void UInventoryComponent::CopyToSave(TArray<FName>& OutOwned, TArray<FName>& OutEquipped) const
{
	OutOwned = OwnedItems;
	OutEquipped = EquippedItems;
}

bool UInventoryComponent::OwnsItem(FName ItemId) const
{
	return !ItemId.IsNone() && OwnedItems.Contains(ItemId);
}

FName UInventoryComponent::GetEquipped(EEquipmentCategory Category) const
{
	const int32 Index = CategoryIndex(Category);
	return EquippedItems.IsValidIndex(Index) ? EquippedItems[Index] : NAME_None;
}

const FEquipmentDef* UInventoryComponent::GetEquippedDef(EEquipmentCategory Category) const
{
	const UEquipmentCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return nullptr;
	}
	return Cat->Find(GetEquipped(Category));
}

bool UInventoryComponent::GrantItem(FName ItemId)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return false;
	}

	const UEquipmentCatalog* Cat = ResolveCatalog();
	if (!Cat || !Cat->Find(ItemId))
	{
		UE_LOG(LogPikeInventory, Log, TEXT("Inventory: equip rejected %s (reason unknown item)"),
			*ItemId.ToString());
		return false;
	}

	if (OwnsItem(ItemId))
	{
		return false;
	}

	OwnedItems.Add(ItemId);
	UE_LOG(LogPikeInventory, Log, TEXT("Inventory: granted %s"), *ItemId.ToString());
	RequestSave();
	return true;
}

bool UInventoryComponent::EquipItem(FName ItemId)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return false;
	}

	const UEquipmentCatalog* Cat = ResolveCatalog();
	const FEquipmentDef* Def = Cat ? Cat->Find(ItemId) : nullptr;
	if (!Def)
	{
		UE_LOG(LogPikeInventory, Log, TEXT("Inventory: equip rejected %s (reason unknown item)"),
			*ItemId.ToString());
		return false;
	}

	if (!OwnsItem(ItemId))
	{
		UE_LOG(LogPikeInventory, Log, TEXT("Inventory: equip rejected %s (reason not owned)"),
			*ItemId.ToString());
		return false;
	}

	const int32 Index = CategoryIndex(Def->Category);
	if (!EquippedItems.IsValidIndex(Index))
	{
		EquippedItems.SetNum(EquipmentCategoryCount);
	}

	EquippedItems[Index] = ItemId;
	UE_LOG(LogPikeInventory, Log, TEXT("Inventory: equipped %s (%s)"),
		*ItemId.ToString(),
		*UEnum::GetValueAsString(Def->Category));
	RequestSave();
	return true;
}

void UInventoryComponent::Server_EquipItem_Implementation(FName ItemId)
{
	const UFishingComponent* Fishing = ResolveFishing();
	if (Fishing && Fishing->GetState() != EFishingState::Idle)
	{
		UE_LOG(LogPikeInventory, Log, TEXT("Inventory: equip rejected %s (reason not idle)"),
			*ItemId.ToString());
		return;
	}

	EquipItem(ItemId);
}

void UInventoryComponent::ToggleMenu()
{
	if (bMenuOpen)
	{
		MenuClose();
		return;
	}

	const UFishingComponent* Fishing = ResolveFishing();
	if (Fishing && Fishing->GetState() != EFishingState::Idle)
	{
		MenuStatusMessage = TEXT("Inventory locked while fishing");
		return;
	}

	bMenuOpen = true;
	SelectedCategoryIndex = 0;
	SelectedItemIndex = 0;
	MenuStatusMessage.Reset();
	ClampSelection();
}

void UInventoryComponent::MenuClose()
{
	bMenuOpen = false;
	MenuStatusMessage.Reset();
}

void UInventoryComponent::ClampSelection()
{
	SelectedCategoryIndex = FMath::Clamp(SelectedCategoryIndex, 0, EquipmentCategoryCount - 1);

	const UEquipmentCatalog* Cat = ResolveCatalog();
	const TArray<const FEquipmentDef*> Items = Cat
		? Cat->GetByCategory(static_cast<EEquipmentCategory>(SelectedCategoryIndex))
		: TArray<const FEquipmentDef*>();

	const int32 MaxIndex = FMath::Max(Items.Num() - 1, 0);
	SelectedItemIndex = FMath::Clamp(SelectedItemIndex, 0, MaxIndex);
}

void UInventoryComponent::MenuMove(int32 DeltaCategory, int32 DeltaItem)
{
	if (!bMenuOpen)
	{
		return;
	}

	if (DeltaCategory != 0)
	{
		SelectedCategoryIndex = (SelectedCategoryIndex + DeltaCategory + EquipmentCategoryCount) % EquipmentCategoryCount;
		SelectedItemIndex = 0;
	}

	if (DeltaItem != 0)
	{
		const UEquipmentCatalog* Cat = ResolveCatalog();
		const TArray<const FEquipmentDef*> Items = Cat
			? Cat->GetByCategory(static_cast<EEquipmentCategory>(SelectedCategoryIndex))
			: TArray<const FEquipmentDef*>();
		const int32 Count = FMath::Max(Items.Num(), 1);
		SelectedItemIndex = (SelectedItemIndex + DeltaItem + Count) % Count;
	}

	MenuStatusMessage.Reset();
	ClampSelection();
}

void UInventoryComponent::MenuConfirm()
{
	if (!bMenuOpen)
	{
		return;
	}

	const UEquipmentCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return;
	}

	const TArray<const FEquipmentDef*> Items =
		Cat->GetByCategory(static_cast<EEquipmentCategory>(SelectedCategoryIndex));
	if (!Items.IsValidIndex(SelectedItemIndex) || !Items[SelectedItemIndex])
	{
		return;
	}

	const FEquipmentDef& Def = *Items[SelectedItemIndex];
	if (OwnsItem(Def.Id))
	{
		MenuStatusMessage.Reset();
		Server_EquipItem(Def.Id);
		return;
	}

	MenuStatusMessage = FString::Printf(
		TEXT("Locked: needs level %d and %d coins"),
		Def.RequiredLevel,
		Def.Price);
}
