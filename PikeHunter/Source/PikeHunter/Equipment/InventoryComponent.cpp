// Pike Hunter - replicated owned/equipped gear and local Tab inventory/shop menu.

#include "Equipment/InventoryComponent.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Boats/BoatCatalog.h"
#include "Boats/BoatRiderComponent.h"
#include "Competition/LeaderboardSubsystem.h"
#include "Competition/TournamentManager.h"
#include "Equipment/EquipmentCatalog.h"
#include "Equipment/InventoryWidget.h"
#include "Engine/GameInstance.h"
#include "Fishing/FishActivity.h"
#include "Fishing/FishData.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Fishing/FishingComponent.h"
#include "Lake/LakeCatalog.h"
#include "Net/PikeSessionSubsystem.h"
#include "Progression/PlayerProfileComponent.h"
#include "Quests/QuestComponent.h"
#include "PikeHunterCharacter.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY(LogPikeInventory);

namespace InventoryPrivate
{
	const TCHAR* ShopResultReason(EShopResult Result)
	{
		switch (Result)
		{
		case EShopResult::Bought: return TEXT("bought");
		case EShopResult::UnknownItem: return TEXT("unknown item");
		case EShopResult::AlreadyOwned: return TEXT("already owned");
		case EShopResult::LevelTooLow: return TEXT("level too low");
		case EShopResult::NotEnoughCoins: return TEXT("not enough coins");
		case EShopResult::Busy: return TEXT("busy");
		default: return TEXT("unknown");
		}
	}
}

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

void UInventoryComponent::SetMenuMessage(const FText& Message)
{
	LastMenuMessage = Message;
	MenuStatusMessage = Message.ToString();
	if (const UWorld* World = GetWorld())
	{
		LastMenuMessageTime = World->GetTimeSeconds();
	}
	else
	{
		LastMenuMessageTime = 0.0;
	}
}

void UInventoryComponent::ClearPendingTrophySell()
{
	PendingSellTrophyIndex = INDEX_NONE;
	PendingSellConfirmUntil = 0.0;
}

bool UInventoryComponent::IsPendingTrophySellActive() const
{
	if (PendingSellTrophyIndex == INDEX_NONE)
	{
		return false;
	}
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	return World->GetTimeSeconds() <= PendingSellConfirmUntil;
}

FString UInventoryComponent::FormatJournalDiscoveredHeader(int32 Discovered, int32 Total)
{
	return FText::Format(
		NSLOCTEXT("Inventory", "JournalDiscoveredFmt", "Discovered {0}/{1}"),
		FText::AsNumber(Discovered),
		FText::AsNumber(Total)).ToString();
}

FString UInventoryComponent::FormatJournalSpeciesRow(const UFishData* Fish, const FSpeciesRecord* Record)
{
	if (!Record || Record->Count <= 0)
	{
		return NSLOCTEXT("Inventory", "JournalNotCaught", "???    Not caught yet").ToString();
	}

	const FString Name = Fish
		? Fish->SpeciesName.ToString()
		: (Record->SpeciesId.IsNone() ? TEXT("???") : Record->SpeciesId.ToString());
	return FText::Format(
		NSLOCTEXT("Inventory", "JournalCaughtFmt", "{0}    Caught {1}   Best {2} cm"),
		FText::FromString(Name),
		FText::AsNumber(Record->Count),
		FText::AsNumber(FMath::RoundToInt(Record->BestLengthCm))).ToString();
}

FString UInventoryComponent::FormatLakesForSpecies(FName SpeciesId)
{
	const ULakeCatalog* Lakes = ULakeCatalog::Get();
	if (!Lakes || SpeciesId.IsNone())
	{
		return FString();
	}

	TArray<FString> Names;
	for (const FLakeDef& Lake : Lakes->Lakes)
	{
		if (ULakeCatalog::GetSpeciesWeight(Lake, SpeciesId) > 0.f)
		{
			Names.Add(Lake.DisplayName.ToString());
		}
	}
	return FString::Join(Names, TEXT(", "));
}

FText UInventoryComponent::FormatJournalActivityLabel(const UFishData& Fish, bool bDiscovered)
{
	if (!bDiscovered)
	{
		return NSLOCTEXT("Inventory", "JournalActivityUnknown", "???");
	}
	return FFishActivity::BestPeriodLabel(Fish);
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

	// Ensure every category has a valid equipped item
	// (v4→v5 pads Leader; v6→v7 pads Boat; unknown id → starter).
	const UEquipmentCatalog* Cat = ResolveCatalog();
	if (Cat)
	{
		for (int32 i = 0; i < EquipmentCategoryCount; ++i)
		{
			const EEquipmentCategory Category = static_cast<EEquipmentCategory>(i);
			const FEquipmentDef* Def = Cat->Find(EquippedItems[i]);
			const bool bValid = Def && Def->Category == Category;
			if (!bValid)
			{
				const FName StarterId = Cat->GetStarterId(Category);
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

FName UInventoryComponent::GetEquippedBoatId() const
{
	FName Id = GetEquipped(EEquipmentCategory::Boat);
	if (Id.IsNone())
	{
		if (const UEquipmentCatalog* Cat = ResolveCatalog())
		{
			Id = Cat->GetStarterId(EEquipmentCategory::Boat);
		}
	}
	return Id;
}

const FBoatDef* UInventoryComponent::GetEquippedBoatDef() const
{
	const UBoatCatalog* Boats = UBoatCatalog::Get();
	if (!Boats)
	{
		return nullptr;
	}
	return Boats->Find(GetEquippedBoatId());
}

FEffectiveTackle UInventoryComponent::MergeStats(
	const UEquipmentCatalog* InCatalog,
	FName RodId,
	FName ReelId,
	FName LineId,
	FName LureId,
	FName LeaderId)
{
	FEffectiveTackle Result;
	if (!InCatalog)
	{
		return Result;
	}

	auto ResolveDef = [InCatalog](FName Id, EEquipmentCategory Category) -> const FEquipmentDef*
	{
		const FEquipmentDef* Def = InCatalog->Find(Id);
		if (!Def || Def->Category != Category)
		{
			Def = InCatalog->Find(InCatalog->GetStarterId(Category));
		}
		return Def;
	};

	// Tackle only — Boat never contributes to fight/cast stats.
	constexpr int32 TackleCategoryCount = 5;
	const FEquipmentDef* Defs[TackleCategoryCount] = {
		ResolveDef(RodId, EEquipmentCategory::Rod),
		ResolveDef(ReelId, EEquipmentCategory::Reel),
		ResolveDef(LineId, EEquipmentCategory::Line),
		ResolveDef(LureId, EEquipmentCategory::Lure),
		ResolveDef(LeaderId, EEquipmentCategory::Leader)
	};

	for (const FEquipmentDef* Def : Defs)
	{
		if (!Def)
		{
			continue;
		}

		const FEquipmentStats& S = Def->Stats;
		Result.CastSpeedMultiplier *= S.CastSpeedMultiplier;
		Result.BiteWindowBonusSeconds += S.BiteWindowBonusSeconds;
		Result.MaxDragMultiplier *= S.MaxDragMultiplier;
		Result.ReelPowerMultiplier *= S.ReelPowerMultiplier;
		Result.ReelSpeedMultiplier *= S.ReelSpeedMultiplier;
		Result.BiteWaitMultiplier *= S.BiteWaitMultiplier;
		Result.SizeBias = FMath::Clamp(Result.SizeBias + S.SizeBias, 0.f, 1.f);

		if (Def->Category == EEquipmentCategory::Line)
		{
			if (S.LineBreakKg > 0.f)
			{
				Result.LineBreakKg = S.LineBreakKg;
			}
			if (S.MaxLineLengthCm > 0.f)
			{
				Result.MaxLineLengthCm = S.MaxLineLengthCm;
			}
		}

		if (Def->Category == EEquipmentCategory::Lure)
		{
			Result.SpeciesAttraction = S.SpeciesAttraction;
		}

		if (Def->Category == EEquipmentCategory::Leader)
		{
			Result.ToothProof = FMath::Clamp(S.ToothProof, 0.f, 1.f);
		}
	}

	return Result;
}

FEffectiveTackle UInventoryComponent::GetEffectiveStats() const
{
	const UEquipmentCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return FEffectiveTackle();
	}

	auto ResolveId = [this, Cat](EEquipmentCategory Category) -> FName
	{
		FName Id = GetEquipped(Category);
		if (Id.IsNone())
		{
			Id = Cat->GetStarterId(Category);
		}
		return Id;
	};

	return MergeStats(
		Cat,
		ResolveId(EEquipmentCategory::Rod),
		ResolveId(EEquipmentCategory::Reel),
		ResolveId(EEquipmentCategory::Line),
		ResolveId(EEquipmentCategory::Lure),
		ResolveId(EEquipmentCategory::Leader));
}

bool UInventoryComponent::GrantItem(FName ItemId, bool bAutosave)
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
	if (bAutosave)
	{
		RequestSave();
	}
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

void UInventoryComponent::BuyItem(FName ItemId)
{
	if (ItemId.IsNone())
	{
		return;
	}

	if (OwnsItem(ItemId))
	{
		SetMenuMessage(NSLOCTEXT("Inventory", "AlreadyOwned", "Already owned"));
		return;
	}

	Server_BuyItem(ItemId);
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

void UInventoryComponent::Server_BuyItem_Implementation(FName ItemId)
{
	auto Reject = [this, ItemId](EShopResult Result, const FString& Reason)
	{
		UE_LOG(LogPikeInventory, Log, TEXT("Shop: buy rejected %s (reason: %s)"),
			*ItemId.ToString(),
			*Reason);
		Client_ShopResult(Result, ItemId);
	};

	const UFishingComponent* Fishing = ResolveFishing();
	if (Fishing && Fishing->GetState() != EFishingState::Idle)
	{
		Reject(EShopResult::Busy, TEXT("busy"));
		return;
	}

	const UEquipmentCatalog* Cat = ResolveCatalog();
	const FEquipmentDef* Def = Cat ? Cat->Find(ItemId) : nullptr;
	if (!Def)
	{
		Reject(EShopResult::UnknownItem, TEXT("unknown item"));
		return;
	}

	if (OwnsItem(ItemId))
	{
		Reject(EShopResult::AlreadyOwned, TEXT("already owned"));
		return;
	}

	UPlayerProfileComponent* Profile = ResolveProfile();
	if (!Profile)
	{
		Reject(EShopResult::Busy, TEXT("busy"));
		return;
	}

	if (Profile->GetLevel() < Def->RequiredLevel)
	{
		Reject(EShopResult::LevelTooLow,
			FString::Printf(TEXT("level too low (need %d)"), Def->RequiredLevel));
		return;
	}

	const int32 Have = Profile->GetMoney();
	if (!Profile->TrySpend(Def->Price))
	{
		Reject(EShopResult::NotEnoughCoins,
			FString::Printf(TEXT("not enough coins (need %d, have %d)"), Def->Price, Have));
		return;
	}

	// Grant without autosave so this purchase writes the profile once.
	if (!GrantItem(ItemId, false))
	{
		// Unreachable after the ownership check; refund coins defensively.
		Profile->Money += Def->Price;
		Reject(EShopResult::AlreadyOwned, TEXT("already owned"));
		return;
	}

	// Boats: auto-equip when none equipped, or when the new boat is faster.
	if (Def->Category == EEquipmentCategory::Boat && ItemId != FName(TEXT("boat_none")))
	{
		bool bShouldEquip = GetEquippedBoatDef() == nullptr;
		if (!bShouldEquip)
		{
			const UBoatCatalog* Boats = UBoatCatalog::Get();
			const FBoatDef* NewDef = Boats ? Boats->Find(ItemId) : nullptr;
			const FBoatDef* CurDef = GetEquippedBoatDef();
			if (NewDef && CurDef
				&& NewDef->MaxSpeedCmPerSec > CurDef->MaxSpeedCmPerSec + KINDA_SMALL_NUMBER)
			{
				bShouldEquip = true;
			}
		}
		if (bShouldEquip)
		{
			EquipItem(ItemId);
		}
	}

	RequestSave();

	UE_LOG(LogPikeInventory, Log, TEXT("Shop: bought %s for %d coins -> money=%d"),
		*ItemId.ToString(),
		Def->Price,
		Profile->GetMoney());

	Client_ShopResult(EShopResult::Bought, ItemId);
}

void UInventoryComponent::Client_ShopResult_Implementation(EShopResult Result, FName ItemId)
{
	const UEquipmentCatalog* Cat = ResolveCatalog();
	const FEquipmentDef* Def = Cat ? Cat->Find(ItemId) : nullptr;
	const FString DisplayName = Def ? Def->DisplayName.ToString() : ItemId.ToString();

	FText Message;
	switch (Result)
	{
	case EShopResult::Bought:
		Message = FText::Format(
			NSLOCTEXT("Inventory", "ShopBoughtFmt", "Bought {0}!"),
			FText::FromString(DisplayName));
		break;
	case EShopResult::UnknownItem:
		Message = NSLOCTEXT("Inventory", "ShopUnknownItem", "Unknown item");
		break;
	case EShopResult::AlreadyOwned:
		Message = NSLOCTEXT("Inventory", "AlreadyOwned", "Already owned");
		break;
	case EShopResult::LevelTooLow:
		Message = NSLOCTEXT("Inventory", "ShopLevelTooLow", "Level too low");
		break;
	case EShopResult::NotEnoughCoins:
		Message = NSLOCTEXT("Inventory", "ShopNotEnoughCoins", "Not enough coins");
		break;
	case EShopResult::Busy:
		Message = NSLOCTEXT("Inventory", "ShopBusy", "Busy");
		break;
	default:
		Message = FText::FromString(InventoryPrivate::ShopResultReason(Result));
		break;
	}

	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		if (Result == EShopResult::Bought)
		{
			Audio->Play2D(EPikeSound::UiConfirm, 1.f, 1.f);
		}
		else
		{
			Audio->Play2D(EPikeSound::UiError, 1.f, 1.f);
		}
	}

	const bool bBoughtBoat = Result == EShopResult::Bought
		&& Def && Def->Category == EEquipmentCategory::Boat
		&& ItemId != FName(TEXT("boat_none"));
	if (bBoughtBoat)
	{
		const FText BoatToast = NSLOCTEXT("Boat", "BoatEquippedToast",
			"Boat equipped — go to the dock and press E");
		SetMenuMessage(BoatToast);
		if (UPlayerProfileComponent* Profile = ResolveProfile())
		{
			Profile->ShowHudMessage(BoatToast);
		}
	}
	else
	{
		SetMenuMessage(Message);
	}
}

void UInventoryComponent::ToggleMenu()
{
	if (bMenuOpen)
	{
		MenuClose();
		return;
	}

	UFishingComponent* Fishing = ResolveFishing();
	if (Fishing)
	{
		const EFishingState FishState = Fishing->GetState();
		// Charging: cancel charge then open (release can be swallowed by UI/focus).
		if (FishState == EFishingState::Charging)
		{
			Fishing->CancelCharge();
		}
		else if (FishState != EFishingState::Idle)
		{
			if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
			{
				Audio->Play2D(EPikeSound::UiError, 1.f, 1.f);
			}
			SetMenuMessage(NSLOCTEXT("Inventory", "LockedFishing", "Inventory locked while fishing"));
			return;
		}
	}

	bMenuOpen = true;
	MenuPage = EMenuPage::Inventory;
	SelectedCategoryIndex = 0;
	SelectedItemIndex = 0;
	MenuStatusMessage.Reset();
	LastMenuMessage = FText::GetEmpty();
	ClearPendingTrophySell();
	ClampSelection();
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Audio->SetMenuOpen(true);
		Audio->Play2D(EPikeSound::UiOpen, 1.f, 1.f);
	}
	if (APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner()))
	{
		Char->SetFishingVisualsHiddenForMenu(true);
	}

	// Show the mouse cursor so the menu can be clicked (keyboard/gamepad still work).
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (APlayerController* PC = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr)
	{
		if (PC->IsLocalController())
		{
			bPrevShowMouseCursor = PC->bShowMouseCursor;
			PC->bShowMouseCursor = true;
			FInputModeGameAndUI InputMode;
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			InputMode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(InputMode);
		}
	}
}

void UInventoryComponent::CycleMenuPage(int32 Delta)
{
	if (!bMenuOpen || Delta == 0)
	{
		return;
	}

	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Audio->Play2D(EPikeSound::UiClick, 1.f, 1.f);
	}

	int32 Page = static_cast<int32>(MenuPage);
	Page = (Page + Delta) % MenuPageCount;
	if (Page < 0)
	{
		Page += MenuPageCount;
	}
	MenuPage = static_cast<EMenuPage>(Page);
	SelectedItemIndex = 0;
	MenuStatusMessage.Reset();
	LastMenuMessage = FText::GetEmpty();
	ClearPendingTrophySell();
	ClampSelection();
	if (MenuPage == EMenuPage::Boards)
	{
		RequestCurrentLeaderboard();
	}
}

void UInventoryComponent::ToggleMenuPage()
{
	CycleMenuPage(+1);
}

void UInventoryComponent::MenuBack()
{
	if (bMenuOpen && MenuPage == EMenuPage::Online)
	{
		UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;
		if (Sess)
		{
			const EPikeSessionState St = Sess->GetState();
			if (St == EPikeSessionState::Hosting || St == EPikeSessionState::InSession
				|| St == EPikeSessionState::Joining)
			{
				Sess->LeaveSession();
				SetMenuMessage(NSLOCTEXT("Inventory", "OnlineLeft", "Left room"));
				SelectedItemIndex = 0;
				return;
			}
		}
	}
	MenuClose();
}

void UInventoryComponent::MenuClose()
{
	const bool bWasOpen = bMenuOpen;
	bMenuOpen = false;
	MenuStatusMessage.Reset();
	LastMenuMessage = FText::GetEmpty();
	ClearPendingTrophySell();
	if (bWasOpen)
	{
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->SetMenuOpen(false);
			Audio->Play2D(EPikeSound::UiClose, 1.f, 1.f);
		}
	}
	if (APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner()))
	{
		Char->SetFishingVisualsHiddenForMenu(false);
	}

	// Restore the cursor flag and game-only input (only if we changed it on open).
	if (bWasOpen)
	{
		const APawn* OwnerPawn = Cast<APawn>(GetOwner());
		if (APlayerController* PC = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr)
		{
			if (PC->IsLocalController())
			{
				PC->bShowMouseCursor = bPrevShowMouseCursor;
				PC->SetInputMode(FInputModeGameOnly());
			}
		}
	}
}

TArray<const FEquipmentDef*> UInventoryComponent::GetMenuItems() const
{
	if (MenuPage == EMenuPage::Map
		|| MenuPage == EMenuPage::Quests
		|| MenuPage == EMenuPage::Journal
		|| MenuPage == EMenuPage::Trophies
		|| MenuPage == EMenuPage::Online
		|| MenuPage == EMenuPage::Boards
		|| MenuPage == EMenuPage::Events)
	{
		return TArray<const FEquipmentDef*>();
	}

	const UEquipmentCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return TArray<const FEquipmentDef*>();
	}

	const EEquipmentCategory Category = static_cast<EEquipmentCategory>(SelectedCategoryIndex);
	TArray<const FEquipmentDef*> Items = Cat->GetByCategory(Category);

	if (MenuPage == EMenuPage::Inventory)
	{
		Items.RemoveAll([this](const FEquipmentDef* Def)
		{
			return !Def || !OwnsItem(Def->Id);
		});
	}

	return Items;
}

TArray<const FLakeDef*> UInventoryComponent::GetMenuLakes() const
{
	TArray<const FLakeDef*> Result;
	const ULakeCatalog* Cat = ULakeCatalog::Get();
	if (!Cat)
	{
		return Result;
	}

	Result.Reserve(Cat->Lakes.Num());
	for (const FLakeDef& Lake : Cat->Lakes)
	{
		Result.Add(&Lake);
	}
	return Result;
}

TArray<FQuestProgressEntry> UInventoryComponent::GetMenuQuests() const
{
	if (const AActor* OwnerActor = GetOwner())
	{
		if (const UQuestComponent* Quests = OwnerActor->FindComponentByClass<UQuestComponent>())
		{
			return Quests->GetSelectableMenuEntries();
		}
	}
	return TArray<FQuestProgressEntry>();
}

TArray<const UFishData*> UInventoryComponent::GetMenuSpecies() const
{
	TArray<const UFishData*> Result;
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
	if (!SpeciesCat)
	{
		return Result;
	}

	Result.Reserve(SpeciesCat->Species.Num());
	for (const TObjectPtr<UFishData>& Entry : SpeciesCat->Species)
	{
		if (Entry)
		{
			Result.Add(Entry.Get());
		}
	}
	return Result;
}

TArray<FCaughtFish> UInventoryComponent::GetMenuTrophiesSorted() const
{
	TArray<FCaughtFish> Result;
	const UPlayerProfileComponent* Profile = ResolveProfile();
	if (!Profile)
	{
		return Result;
	}

	const TArray<int32> Order = Profile->GetTrophyIndicesSortedByWeight();
	Result.Reserve(Order.Num());
	for (const int32 Index : Order)
	{
		if (Profile->Trophies.IsValidIndex(Index))
		{
			Result.Add(Profile->Trophies[Index]);
		}
	}
	return Result;
}

FText UInventoryComponent::GetLastMenuMessage() const
{
	if (LastMenuMessage.IsEmpty())
	{
		return FText::GetEmpty();
	}

	const UWorld* World = GetWorld();
	if (!World || (World->GetTimeSeconds() - LastMenuMessageTime) > 3.0)
	{
		return FText::GetEmpty();
	}

	return LastMenuMessage;
}

FString UInventoryComponent::GetMenuStatusMessage() const
{
	const FText Timed = GetLastMenuMessage();
	if (!Timed.IsEmpty())
	{
		return Timed.ToString();
	}
	return MenuStatusMessage;
}

void UInventoryComponent::ClampSelection()
{
	SelectedCategoryIndex = FMath::Clamp(SelectedCategoryIndex, 0, EquipmentCategoryCount - 1);

	if (MenuPage == EMenuPage::Map)
	{
		const TArray<const FLakeDef*> Lakes = GetMenuLakes();
		const int32 MaxIndex = FMath::Max(Lakes.Num() - 1, 0);
		SelectedItemIndex = FMath::Clamp(SelectedItemIndex, 0, MaxIndex);
		return;
	}

	if (MenuPage == EMenuPage::Quests)
	{
		const TArray<FQuestProgressEntry> Quests = GetMenuQuests();
		const int32 MaxIndex = FMath::Max(Quests.Num() - 1, 0);
		SelectedItemIndex = FMath::Clamp(SelectedItemIndex, 0, MaxIndex);
		return;
	}

	if (MenuPage == EMenuPage::Journal)
	{
		const TArray<const UFishData*> Species = GetMenuSpecies();
		const int32 MaxIndex = FMath::Max(Species.Num() - 1, 0);
		SelectedItemIndex = FMath::Clamp(SelectedItemIndex, 0, MaxIndex);
		return;
	}

	if (MenuPage == EMenuPage::Trophies)
	{
		const TArray<FCaughtFish> Trophies = GetMenuTrophiesSorted();
		const int32 MaxIndex = FMath::Max(Trophies.Num() - 1, 0);
		SelectedItemIndex = FMath::Clamp(SelectedItemIndex, 0, MaxIndex);
		return;
	}

	if (MenuPage == EMenuPage::Online)
	{
		int32 RowCount = 3; // Host + Find + Tournament when offline
		UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		if (const UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr)
		{
			const EPikeSessionState St = Sess->GetState();
			if (St == EPikeSessionState::Hosting || St == EPikeSessionState::InSession
				|| St == EPikeSessionState::Joining)
			{
				RowCount = 2; // Leave + Tournament
			}
			else
			{
				RowCount = 3 + Sess->GetFoundSessions().Num(); // Host + Find + sessions + Tournament
			}
		}
		const int32 MaxIndex = FMath::Max(RowCount - 1, 0);
		SelectedItemIndex = FMath::Clamp(SelectedItemIndex, 0, MaxIndex);
		TournamentDurationChoiceIndex = ATournamentManager::ClampDurationChoiceIndex(TournamentDurationChoiceIndex);
		return;
	}

	if (MenuPage == EMenuPage::Boards)
	{
		const int32 SpeciesCount = ULeaderboardSubsystem::GetSpeciesOrder().Num();
		BoardsSpeciesIndex = FMath::Clamp(BoardsSpeciesIndex, 0, FMath::Max(SpeciesCount - 1, 0));
		SelectedItemIndex = 0;
		return;
	}

	const TArray<const FEquipmentDef*> Items = GetMenuItems();
	const int32 MaxIndex = FMath::Max(Items.Num() - 1, 0);
	SelectedItemIndex = FMath::Clamp(SelectedItemIndex, 0, MaxIndex);
}

void UInventoryComponent::MenuMove(int32 DeltaCategory, int32 DeltaItem)
{
	if (!bMenuOpen)
	{
		return;
	}

	if (DeltaCategory != 0 || DeltaItem != 0)
	{
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->Play2D(EPikeSound::UiClick, 1.f, 1.f);
		}
	}

	if (MenuPage == EMenuPage::Map)
	{
		// Map has no category tabs; up/down select lakes.
		if (DeltaItem != 0)
		{
			const TArray<const FLakeDef*> Lakes = GetMenuLakes();
			const int32 Count = FMath::Max(Lakes.Num(), 1);
			SelectedItemIndex = (SelectedItemIndex + DeltaItem + Count) % Count;
		}
		MenuStatusMessage.Reset();
		LastMenuMessage = FText::GetEmpty();
		ClearPendingTrophySell();
		ClampSelection();
		return;
	}

	if (MenuPage == EMenuPage::Quests)
	{
		if (DeltaItem != 0)
		{
			const TArray<FQuestProgressEntry> Quests = GetMenuQuests();
			const int32 Count = FMath::Max(Quests.Num(), 1);
			SelectedItemIndex = (SelectedItemIndex + DeltaItem + Count) % Count;
		}
		MenuStatusMessage.Reset();
		LastMenuMessage = FText::GetEmpty();
		ClearPendingTrophySell();
		ClampSelection();
		return;
	}

	if (MenuPage == EMenuPage::Journal)
	{
		if (DeltaItem != 0)
		{
			const TArray<const UFishData*> Species = GetMenuSpecies();
			const int32 Count = FMath::Max(Species.Num(), 1);
			SelectedItemIndex = (SelectedItemIndex + DeltaItem + Count) % Count;
		}
		MenuStatusMessage.Reset();
		LastMenuMessage = FText::GetEmpty();
		ClearPendingTrophySell();
		ClampSelection();
		return;
	}

	if (MenuPage == EMenuPage::Trophies)
	{
		if (DeltaItem != 0)
		{
			const TArray<FCaughtFish> Trophies = GetMenuTrophiesSorted();
			const int32 Count = FMath::Max(Trophies.Num(), 1);
			SelectedItemIndex = (SelectedItemIndex + DeltaItem + Count) % Count;
		}
		MenuStatusMessage.Reset();
		LastMenuMessage = FText::GetEmpty();
		ClearPendingTrophySell();
		ClampSelection();
		return;
	}

	if (MenuPage == EMenuPage::Online)
	{
		int32 Count = 3;
		int32 TournamentRow = 2;
		UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		if (const UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr)
		{
			const EPikeSessionState St = Sess->GetState();
			if (St == EPikeSessionState::Hosting || St == EPikeSessionState::InSession
				|| St == EPikeSessionState::Joining)
			{
				Count = 2;
				TournamentRow = 1;
			}
			else
			{
				Count = 3 + Sess->GetFoundSessions().Num();
				TournamentRow = Count - 1;
			}
		}
		Count = FMath::Max(Count, 1);

		// Left/Right on the tournament row cycles duration; otherwise up/down moves rows.
		if (DeltaCategory != 0 && SelectedItemIndex == TournamentRow)
		{
			TournamentDurationChoiceIndex = ATournamentManager::ClampDurationChoiceIndex(
				TournamentDurationChoiceIndex + DeltaCategory);
		}
		else if (DeltaItem != 0)
		{
			SelectedItemIndex = (SelectedItemIndex + DeltaItem + Count) % Count;
		}
		MenuStatusMessage.Reset();
		LastMenuMessage = FText::GetEmpty();
		ClearPendingTrophySell();
		ClampSelection();
		return;
	}

	if (MenuPage == EMenuPage::Boards)
	{
		// Left/Right (category) cycles species tabs; up/down unused.
		const int32 Delta = (DeltaCategory != 0) ? DeltaCategory : DeltaItem;
		if (Delta != 0)
		{
			const int32 Count = FMath::Max(ULeaderboardSubsystem::GetSpeciesOrder().Num(), 1);
			BoardsSpeciesIndex = (BoardsSpeciesIndex + Delta + Count) % Count;
			RequestCurrentLeaderboard();
		}
		MenuStatusMessage.Reset();
		LastMenuMessage = FText::GetEmpty();
		ClearPendingTrophySell();
		ClampSelection();
		return;
	}

	if (DeltaCategory != 0)
	{
		SelectedCategoryIndex = (SelectedCategoryIndex + DeltaCategory + EquipmentCategoryCount) % EquipmentCategoryCount;
		SelectedItemIndex = 0;
	}

	if (DeltaItem != 0)
	{
		const TArray<const FEquipmentDef*> Items = GetMenuItems();
		const int32 Count = FMath::Max(Items.Num(), 1);
		SelectedItemIndex = (SelectedItemIndex + DeltaItem + Count) % Count;
	}

	MenuStatusMessage.Reset();
	LastMenuMessage = FText::GetEmpty();
	ClearPendingTrophySell();
	ClampSelection();
}

void UInventoryComponent::MenuConfirm()
{
	if (!bMenuOpen)
	{
		return;
	}

	// Quests / Journal / Boards / Events: Enter does nothing (browse only).
	if (MenuPage == EMenuPage::Quests || MenuPage == EMenuPage::Journal
		|| MenuPage == EMenuPage::Boards || MenuPage == EMenuPage::Events)
	{
		return;
	}

	if (MenuPage == EMenuPage::Trophies)
	{
		const TArray<FCaughtFish> Trophies = GetMenuTrophiesSorted();
		if (Trophies.Num() == 0 || !Trophies.IsValidIndex(SelectedItemIndex))
		{
			if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
			{
				Audio->Play2D(EPikeSound::UiError, 1.f, 1.f);
			}
			SetMenuMessage(NSLOCTEXT("Inventory", "TrophyNothing", "Nothing to sell"));
			ClearPendingTrophySell();
			return;
		}

		const UPlayerProfileComponent* Profile = ResolveProfile();
		const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
		const FCaughtFish& Fish = Trophies[SelectedItemIndex];
		const UFishData* FishData = SpeciesCat ? SpeciesCat->Find(Fish.SpeciesId) : nullptr;
		if (!FishData)
		{
			FishData = GetDefault<UFishData>();
		}
		const int32 Coins = (Profile && FishData)
			? UPlayerProfileComponent::ComputeTrophySalePrice(Fish, *FishData)
			: 1;

		if (IsPendingTrophySellActive() && PendingSellTrophyIndex == SelectedItemIndex)
		{
			ClearPendingTrophySell();
			SellTrophyAt(SelectedItemIndex);
			return;
		}

		PendingSellTrophyIndex = SelectedItemIndex;
		if (const UWorld* World = GetWorld())
		{
			PendingSellConfirmUntil = World->GetTimeSeconds() + 3.0;
		}
		else
		{
			PendingSellConfirmUntil = 3.0;
		}
		SetMenuMessage(FText::Format(
			NSLOCTEXT("Inventory", "TrophySellConfirm",
				"Press Enter again to sell for {0} coins (Backspace cancels)"),
			FText::AsNumber(Coins)));
		return;
	}

	if (MenuPage == EMenuPage::Map)
	{
		const TArray<const FLakeDef*> Lakes = GetMenuLakes();
		if (!Lakes.IsValidIndex(SelectedItemIndex) || !Lakes[SelectedItemIndex])
		{
			return;
		}

		const FLakeDef& Lake = *Lakes[SelectedItemIndex];
		const ULakeCatalog* LakeCat = ULakeCatalog::Get();
		const FLakeDef* Current = ULakeCatalog::GetCurrent(GetWorld());
		const FName CurrentId = Current ? Current->LakeId : NAME_None;

		int32 Level = 1;
		if (const UPlayerProfileComponent* Profile = ResolveProfile())
		{
			Level = Profile->GetLevel();
		}

		const bool bMapExists = FPackageName::DoesPackageExist(Lake.MapPath);
		const ELakeTravelResult Preview = ULakeCatalog::ValidateTravel(
			LakeCat, Lake.LakeId, Level, CurrentId, bMapExists);

		if (Preview == ELakeTravelResult::SameLake)
		{
			return;
		}

		if (Preview == ELakeTravelResult::LevelTooLow)
		{
			SetMenuMessage(FText::Format(
				NSLOCTEXT("Inventory", "LakeLevelTooLow", "Level {0} required"),
				FText::AsNumber(Lake.MinLevel)));
			return;
		}

		TravelToLake(Lake.LakeId);
		return;
	}

	if (MenuPage == EMenuPage::Online)
	{
		UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;
		if (!Sess)
		{
			SetMenuMessage(NSLOCTEXT("Inventory", "OnlineNoSess", "Online unavailable"));
			return;
		}

		const EPikeSessionState St = Sess->GetState();
		const bool bInRoom = (St == EPikeSessionState::Hosting || St == EPikeSessionState::InSession
			|| St == EPikeSessionState::Joining);
		const int32 TournamentRow = bInRoom
			? 1
			: (2 + Sess->GetFoundSessions().Num());

		if (SelectedItemIndex == TournamentRow)
		{
			const ATournamentManager* Tourney = ATournamentManager::Get(GetWorld());
			if (Tourney && Tourney->State != ETournamentState::Idle)
			{
				SetMenuMessage(NSLOCTEXT("Inventory", "TourneyBusy", "Tournament in progress"));
				return;
			}

			APlayerController* PC = nullptr;
			if (APawn* Pawn = Cast<APawn>(GetOwner()))
			{
				PC = Cast<APlayerController>(Pawn->GetController());
			}
			if (!ATournamentManager::IsCallerHost(GetWorld(), PC))
			{
				SetMenuMessage(NSLOCTEXT("Inventory", "TourneyHostOnly", "Host only"));
				return;
			}

			const int32 Seconds = ATournamentManager::SecondsForChoiceIndex(TournamentDurationChoiceIndex);
			RequestStartTournament(Seconds);
			SetMenuMessage(FText::Format(
				NSLOCTEXT("Inventory", "TourneyStarting", "Starting {0} min tournament..."),
				FText::AsNumber(ATournamentManager::MinutesForChoiceIndex(TournamentDurationChoiceIndex))));
			return;
		}

		if (bInRoom)
		{
			Sess->LeaveSession();
			SetMenuMessage(NSLOCTEXT("Inventory", "OnlineLeft", "Left room"));
			SelectedItemIndex = 0;
			return;
		}

		if (SelectedItemIndex == 0)
		{
			Sess->HostSession(TEXT("Room"), 4, true);
			SetMenuMessage(NSLOCTEXT("Inventory", "OnlineHosting", "Hosting room..."));
			return;
		}
		if (SelectedItemIndex == 1)
		{
			Sess->FindSessions(true);
			SetMenuMessage(NSLOCTEXT("Inventory", "OnlineFinding", "Searching..."));
			return;
		}

		const int32 SessionIndex = SelectedItemIndex - 2;
		if (!Sess->JoinSession(SessionIndex))
		{
			SetMenuMessage(NSLOCTEXT("Inventory", "OnlineJoinFail", "Cannot join (version or full)"));
			return;
		}
		SetMenuMessage(NSLOCTEXT("Inventory", "OnlineJoining", "Joining..."));
		return;
	}

	const TArray<const FEquipmentDef*> Items = GetMenuItems();
	if (!Items.IsValidIndex(SelectedItemIndex) || !Items[SelectedItemIndex])
	{
		return;
	}

	const FEquipmentDef& Def = *Items[SelectedItemIndex];

	if (MenuPage == EMenuPage::Inventory)
	{
		MenuStatusMessage.Reset();
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->Play2D(EPikeSound::UiConfirm, 1.f, 1.f);
		}
		Server_EquipItem(Def.Id);
		return;
	}

	// Shop page
	if (OwnsItem(Def.Id))
	{
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->Play2D(EPikeSound::UiError, 1.f, 1.f);
		}
		SetMenuMessage(NSLOCTEXT("Inventory", "AlreadyOwned", "Already owned"));
		return;
	}

	BuyItem(Def.Id);
}

void UInventoryComponent::TravelToLake(FName LakeId)
{
	if (LakeId.IsNone())
	{
		return;
	}
	Server_TravelToLake(LakeId);
}

void UInventoryComponent::SellTrophyAt(int32 SortedIndex)
{
	Server_SellTrophy(SortedIndex);
}

void UInventoryComponent::Server_SellTrophy_Implementation(int32 SortedIndex)
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	if (!Profile)
	{
		Client_SellTrophyResult(false, 0);
		return;
	}

	const UFishingComponent* Fishing = ResolveFishing();
	if (Fishing && Fishing->GetState() != EFishingState::Idle)
	{
		UE_LOG(LogPikeInventory, Log, TEXT("Trophy: sell rejected index %d (busy)"), SortedIndex);
		Client_SellTrophyResult(false, 0);
		return;
	}

	const int32 Coins = Profile->SellTrophy(SortedIndex);
	if (Coins <= 0)
	{
		Client_SellTrophyResult(false, 0);
		return;
	}

	UE_LOG(LogPikeInventory, Log, TEXT("Trophy: sold index %d for %d coins -> money=%d"),
		SortedIndex,
		Coins,
		Profile->GetMoney());
	Client_SellTrophyResult(true, Coins);
}

void UInventoryComponent::Client_SellTrophyResult_Implementation(bool bSold, int32 Coins)
{
	if (bSold)
	{
		SetMenuMessage(FText::Format(
			NSLOCTEXT("Inventory", "TrophySold", "Sold trophy for {0} coins"),
			FText::AsNumber(Coins)));
	}
	else
	{
		SetMenuMessage(NSLOCTEXT("Inventory", "TrophyNothing", "Nothing to sell"));
	}
}

void UInventoryComponent::RequestCurrentLeaderboard()
{
	const TArray<FName>& Species = ULeaderboardSubsystem::GetSpeciesOrder();
	if (!Species.IsValidIndex(BoardsSpeciesIndex))
	{
		return;
	}
	RequestLeaderboard(ULeaderboardSubsystem::BoardIdForSpecies(Species[BoardsSpeciesIndex]));
}

void UInventoryComponent::RequestLeaderboard(FName BoardId)
{
	if (BoardId.IsNone())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const ENetMode NetMode = World->GetNetMode();
	if (NetMode == NM_Client)
	{
		const double Now = World->GetTimeSeconds();
		if (Now - LastLeaderboardRequestTime < 1.0)
		{
			return;
		}
		LastLeaderboardRequestTime = Now;
		Server_RequestLeaderboard(BoardId);
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	ULeaderboardSubsystem* Boards = GI ? GI->GetSubsystem<ULeaderboardSubsystem>() : nullptr;
	if (!Boards)
	{
		return;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	Boards->SetLocalPlayerName(ULeaderboardSubsystem::ResolvePlayerNameForLeaderboard(OwnerPawn));
	CachedLeaderboardBoardId = BoardId;
	CachedLeaderboard = Boards->GetTop(BoardId, 10);
}

void UInventoryComponent::Server_RequestLeaderboard_Implementation(FName BoardId)
{
	if (BoardId.IsNone())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World)
	{
		const double Now = World->GetTimeSeconds();
		if (Now - LastLeaderboardRequestTime < 1.0)
		{
			return;
		}
		LastLeaderboardRequestTime = Now;
	}

	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	ULeaderboardSubsystem* Boards = GI ? GI->GetSubsystem<ULeaderboardSubsystem>() : nullptr;
	if (!Boards)
	{
		return;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const FString RequesterName = ULeaderboardSubsystem::ResolvePlayerNameForLeaderboard(OwnerPawn);
	Boards->SetLocalPlayerName(RequesterName);
	const TArray<FLeaderboardEntry> Top = Boards->GetTop(BoardId, 10);
	Client_ReceiveLeaderboard(BoardId, Top);
}

void UInventoryComponent::Client_ReceiveLeaderboard_Implementation(
	FName BoardId,
	const TArray<FLeaderboardEntry>& Entries)
{
	CachedLeaderboardBoardId = BoardId;
	CachedLeaderboard = Entries;
}

void UInventoryComponent::Server_TravelToLake_Implementation(FName LakeId)
{
	auto Reject = [this, LakeId](ELakeTravelResult Result, const FString& Reason)
	{
		UE_LOG(LogPikeInventory, Log, TEXT("Travel: rejected %s (reason: %s)"),
			*LakeId.ToString(),
			*Reason);
		Client_TravelResult(Result, LakeId);
	};

	const UFishingComponent* Fishing = ResolveFishing();
	if (Fishing && Fishing->GetState() != EFishingState::Idle)
	{
		Reject(ELakeTravelResult::Busy, TEXT("busy"));
		return;
	}

	if (const AActor* OwnerActor = GetOwner())
	{
		if (const UBoatRiderComponent* Rider = OwnerActor->FindComponentByClass<UBoatRiderComponent>())
		{
			if (Rider->IsOnBoat())
			{
				Reject(ELakeTravelResult::Busy, TEXT("busy"));
				return;
			}
		}
	}

	const ULakeCatalog* LakeCat = ULakeCatalog::Get();
	const FLakeDef* Target = LakeCat ? LakeCat->Find(LakeId) : nullptr;
	if (!Target)
	{
		Reject(ELakeTravelResult::UnknownLake, TEXT("unknown lake"));
		return;
	}

	UPlayerProfileComponent* Profile = ResolveProfile();
	if (!Profile)
	{
		Reject(ELakeTravelResult::Busy, TEXT("busy"));
		return;
	}

	const FLakeDef* Current = ULakeCatalog::GetCurrent(GetWorld());
	const FName CurrentId = Current ? Current->LakeId : NAME_None;
	const bool bMapExists = FPackageName::DoesPackageExist(Target->MapPath);
	const ELakeTravelResult Result = ULakeCatalog::ValidateTravel(
		LakeCat, LakeId, Profile->GetLevel(), CurrentId, bMapExists);

	if (Result != ELakeTravelResult::Ok)
	{
		Reject(Result, TEXT("validate failed"));
		return;
	}

	Profile->LastLakeId = LakeId;
	Profile->SaveProfile();

	UE_LOG(LogPikeInventory, Log, TEXT("Travel: to %s (%s)"),
		*LakeId.ToString(),
		*Target->MapPath);

	Client_TravelResult(ELakeTravelResult::Ok, LakeId);

	if (UWorld* World = GetWorld())
	{
		// Listen server must re-advertise ?listen after ServerTravel or clients time out
		// and the host falls back to Standalone (netMode 0).
		FString TravelURL = Target->MapPath;
		if (World->GetNetMode() == NM_ListenServer && !TravelURL.Contains(TEXT("listen")))
		{
			TravelURL += TEXT("?listen");
		}
		World->ServerTravel(TravelURL, true);
	}
}

void UInventoryComponent::Client_TravelResult_Implementation(ELakeTravelResult Result, FName LakeId)
{
	const ULakeCatalog* LakeCat = ULakeCatalog::Get();
	const FLakeDef* Def = LakeCat ? LakeCat->Find(LakeId) : nullptr;
	const FString DisplayName = Def ? Def->DisplayName.ToString() : LakeId.ToString();

	FText Message;
	switch (Result)
	{
	case ELakeTravelResult::Ok:
		Message = FText::Format(
			NSLOCTEXT("Inventory", "TravelOk", "Traveling to {0}..."),
			FText::FromString(DisplayName));
		break;
	case ELakeTravelResult::UnknownLake:
		Message = NSLOCTEXT("Inventory", "TravelUnknown", "Unknown lake");
		break;
	case ELakeTravelResult::LevelTooLow:
		Message = Def
			? FText::Format(
				NSLOCTEXT("Inventory", "LakeLevelTooLow", "Level {0} required"),
				FText::AsNumber(Def->MinLevel))
			: NSLOCTEXT("Inventory", "TravelLevel", "Level too low");
		break;
	case ELakeTravelResult::MapMissing:
		Message = NSLOCTEXT("Inventory", "TravelMapMissing", "Map coming soon");
		break;
	case ELakeTravelResult::SameLake:
		Message = FText::GetEmpty();
		break;
	case ELakeTravelResult::Busy:
		Message = NSLOCTEXT("Inventory", "TravelBusy", "Busy");
		break;
	default:
		Message = NSLOCTEXT("Inventory", "TravelFail", "Cannot travel");
		break;
	}

	if (!Message.IsEmpty())
	{
		SetMenuMessage(Message);
	}
}

void UInventoryComponent::RequestStartTournament(int32 DurationSeconds)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (World->GetNetMode() == NM_Client)
	{
		Server_StartTournament(DurationSeconds);
		return;
	}

	APlayerController* PC = nullptr;
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		PC = Cast<APlayerController>(Pawn->GetController());
	}
	if (ATournamentManager* Tourney = ATournamentManager::GetOrSpawn(World))
	{
		Tourney->TryStartTournament(PC, DurationSeconds);
	}
}

void UInventoryComponent::Server_StartTournament_Implementation(int32 DurationSeconds)
{
	APlayerController* PC = nullptr;
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		PC = Cast<APlayerController>(Pawn->GetController());
	}
	if (ATournamentManager* Tourney = ATournamentManager::GetOrSpawn(GetWorld()))
	{
		Tourney->TryStartTournament(PC, DurationSeconds);
	}
}
