// Pike Hunter - C++-only Tab inventory / shop / map screen.

#include "Equipment/InventoryWidget.h"
#include "Boats/BoatCatalog.h"
#include "Competition/EventCatalog.h"
#include "Competition/EventComponent.h"
#include "Competition/EventSchedule.h"
#include "Competition/LeaderboardSubsystem.h"
#include "Competition/TournamentManager.h"
#include "Engine/GameInstance.h"
#include "Equipment/EquipmentCatalog.h"
#include "Equipment/InventoryComponent.h"
#include "Fishing/FishData.h"
#include "Fishing/FishActivity.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Lake/LakeCatalog.h"
#include "Net/PikeSessionSubsystem.h"
#include "Progression/PlayerProfileComponent.h"
#include "Progression/ProgressionData.h"
#include "Quests/QuestCatalog.h"
#include "Quests/QuestComponent.h"
#include "GameFramework/Actor.h"
#include "Misc/PackageName.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace InventoryWidgetPrivate
{
	const TCHAR* CategoryLabel(EEquipmentCategory Category)
	{
		switch (Category)
		{
		case EEquipmentCategory::Rod: return TEXT("Rod");
		case EEquipmentCategory::Reel: return TEXT("Reel");
		case EEquipmentCategory::Line: return TEXT("Line");
		case EEquipmentCategory::Lure: return TEXT("Lure");
		case EEquipmentCategory::Leader: return TEXT("Leader");
		case EEquipmentCategory::Boat: return TEXT("Boat");
		default: return TEXT("?");
		}
	}

	FString FormatBoatDetail(FName BoatId)
	{
		const UBoatCatalog* Boats = UBoatCatalog::Get();
		const FBoatDef* Def = Boats ? Boats->Find(BoatId) : nullptr;
		if (!Def)
		{
			return TEXT("No special bonuses");
		}

		const float KmH = Def->MaxSpeedCmPerSec * 0.036f;
		return FString::Printf(
			TEXT("Top speed: %.0f km/h\nMotor: %s"),
			KmH,
			Def->bMotorized ? TEXT("yes") : TEXT("no"));
	}

	FString FormatNonNeutralStats(const FEquipmentStats& Stats)
	{
		TArray<FString> Lines;
		if (!FMath::IsNearlyEqual(Stats.CastSpeedMultiplier, 1.f))
		{
			Lines.Add(FString::Printf(TEXT("Cast speed x%.2f"), Stats.CastSpeedMultiplier));
		}
		if (!FMath::IsNearlyZero(Stats.BiteWindowBonusSeconds))
		{
			Lines.Add(FString::Printf(TEXT("Bite window +%.1f s"), Stats.BiteWindowBonusSeconds));
		}
		if (!FMath::IsNearlyEqual(Stats.MaxDragMultiplier, 1.f))
		{
			Lines.Add(FString::Printf(TEXT("Max drag x%.2f"), Stats.MaxDragMultiplier));
		}
		if (!FMath::IsNearlyEqual(Stats.ReelPowerMultiplier, 1.f))
		{
			Lines.Add(FString::Printf(TEXT("Reel power x%.2f"), Stats.ReelPowerMultiplier));
		}
		if (!FMath::IsNearlyEqual(Stats.ReelSpeedMultiplier, 1.f))
		{
			Lines.Add(FString::Printf(TEXT("Reel speed x%.2f"), Stats.ReelSpeedMultiplier));
		}
		if (!FMath::IsNearlyZero(Stats.LineBreakKg))
		{
			Lines.Add(FString::Printf(TEXT("Line break %.0f kg"), Stats.LineBreakKg));
		}
		if (!FMath::IsNearlyZero(Stats.MaxLineLengthCm))
		{
			Lines.Add(FString::Printf(TEXT("Max line %.0f cm"), Stats.MaxLineLengthCm));
		}
		if (!FMath::IsNearlyEqual(Stats.BiteWaitMultiplier, 1.f))
		{
			Lines.Add(FString::Printf(TEXT("Bite wait x%.2f"), Stats.BiteWaitMultiplier));
		}
		if (!FMath::IsNearlyZero(Stats.SizeBias))
		{
			Lines.Add(FString::Printf(TEXT("Size bias %+.2f"), Stats.SizeBias));
		}
		if (!FMath::IsNearlyZero(Stats.ToothProof))
		{
			Lines.Add(FString::Printf(TEXT("Tooth proof: %.0f%%"), Stats.ToothProof * 100.f));
		}

		if (Lines.Num() == 0)
		{
			return TEXT("No special bonuses");
		}
		return FString::Join(Lines, TEXT("\n"));
	}

	FString FormatLakeSpeciesPercents(const FLakeDef& Lake)
	{
		const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
		if (!SpeciesCat)
		{
			return TEXT("");
		}

		float Total = 0.f;
		TArray<TPair<FName, float>> Weights;
		for (const FLakeSpeciesEntry& Entry : Lake.Species)
		{
			if (Entry.WeightMultiplier <= 0.f)
			{
				continue;
			}
			const UFishData* Fish = SpeciesCat->Find(Entry.SpeciesId);
			const float Base = Fish ? Fish->BaseSpawnWeight : 1.f;
			const float W = Base * Entry.WeightMultiplier;
			Weights.Add({Entry.SpeciesId, W});
			Total += W;
		}

		if (Total <= KINDA_SMALL_NUMBER)
		{
			return NSLOCTEXT("Inventory", "LakeNoSpecies", "No species listed").ToString();
		}

		TArray<FString> Lines;
		for (const TPair<FName, float>& Pair : Weights)
		{
			const UFishData* Fish = SpeciesCat->Find(Pair.Key);
			const FString Name = Fish ? Fish->SpeciesName.ToString() : Pair.Key.ToString();
			const int32 Pct = FMath::RoundToInt(100.f * Pair.Value / Total);
			FString Line = FString::Printf(TEXT("%s  %d%%"), *Name, Pct);
			if (Fish)
			{
				const FText Best = FFishActivity::BestPeriodLabel(*Fish);
				if (!Best.IsEmpty())
				{
					Line += FString::Printf(TEXT("  (%s)"), *Best.ToString());
				}
			}
			Lines.Add(Line);
		}
		return FString::Join(Lines, TEXT("\n"));
	}

	FString LakeStatusLabel(const FLakeDef& Lake, FName CurrentLakeId, int32 PlayerLevel)
	{
		if (Lake.LakeId == CurrentLakeId)
		{
			return NSLOCTEXT("Inventory", "LakeCurrent", "CURRENT").ToString();
		}
		if (PlayerLevel < Lake.MinLevel)
		{
			return FString::Printf(TEXT("Lv %d required"), Lake.MinLevel);
		}
		if (!FPackageName::DoesPackageExist(Lake.MapPath))
		{
			return NSLOCTEXT("Inventory", "LakeMapSoon", "Map coming soon").ToString();
		}
		return NSLOCTEXT("Inventory", "LakeTravel", "Travel").ToString();
	}

	const TCHAR* RarityLabel(EFishRarity Rarity)
	{
		switch (Rarity)
		{
		case EFishRarity::Legendary: return TEXT("Legendary");
		case EFishRarity::Rare: return TEXT("Rare");
		case EFishRarity::Uncommon: return TEXT("Uncommon");
		case EFishRarity::Common:
		default: return TEXT("Common");
		}
	}

	const FSpeciesRecord* FindSpeciesRecord(const UPlayerProfileComponent* Profile, FName SpeciesId)
	{
		if (!Profile || SpeciesId.IsNone())
		{
			return nullptr;
		}
		for (const FSpeciesRecord& Rec : Profile->SpeciesRecords)
		{
			if (Rec.SpeciesId == SpeciesId && Rec.Count > 0)
			{
				return &Rec;
			}
		}
		return nullptr;
	}

	FString PageTitleLine(EMenuPage Page)
	{
		auto Mark = [Page](EMenuPage Want, const TCHAR* Label) -> FString
		{
			return Page == Want
				? FString::Printf(TEXT("[%s]"), Label)
				: FString(Label);
		};
		return FString::Printf(TEXT("%s  %s  %s  %s  %s  %s  %s  %s  %s"),
			*Mark(EMenuPage::Inventory, TEXT("inv")),
			*Mark(EMenuPage::Shop, TEXT("shop")),
			*Mark(EMenuPage::Map, TEXT("map")),
			*Mark(EMenuPage::Quests, TEXT("quests")),
			*Mark(EMenuPage::Journal, TEXT("journal")),
			*Mark(EMenuPage::Trophies, TEXT("trophies")),
			*Mark(EMenuPage::Online, TEXT("online")),
			*Mark(EMenuPage::Boards, TEXT("boards")),
			*Mark(EMenuPage::Events, TEXT("events")));
	}

	FString FormatDurationCompact(int64 TotalSeconds)
	{
		const int64 Sec = FMath::Max<int64>(0, TotalSeconds);
		const int64 Days = Sec / 86400;
		const int64 Hours = (Sec % 86400) / 3600;
		if (Days > 0)
		{
			return FString::Printf(TEXT("%lld d %lld h"), Days, Hours);
		}
		const int64 Mins = (Sec % 3600) / 60;
		if (Hours > 0)
		{
			return FString::Printf(TEXT("%lld h %lld m"), Hours, Mins);
		}
		return FString::Printf(TEXT("%lld m"), Mins);
	}

	ESeasonTier InferTierFromRewardCoins(int32 Coins)
	{
		if (Coins >= 1500) return ESeasonTier::Legend;
		if (Coins >= 700) return ESeasonTier::Gold;
		if (Coins >= 300) return ESeasonTier::Silver;
		if (Coins >= 100) return ESeasonTier::Bronze;
		return ESeasonTier::None;
	}

	FText BoardsSpeciesTitle(FName SpeciesId)
	{
		if (SpeciesId == FName(TEXT("pike")))
		{
			return NSLOCTEXT("Inventory", "BoardPike", "Northern Pike");
		}
		if (SpeciesId == FName(TEXT("perch")))
		{
			return NSLOCTEXT("Inventory", "BoardPerch", "European Perch");
		}
		if (SpeciesId == FName(TEXT("zander")))
		{
			return NSLOCTEXT("Inventory", "BoardZander", "Zander");
		}
		if (SpeciesId == FName(TEXT("carp")))
		{
			return NSLOCTEXT("Inventory", "BoardCarp", "Common Carp");
		}
		if (SpeciesId == FName(TEXT("catfish")))
		{
			return NSLOCTEXT("Inventory", "BoardCatfish", "Wels Catfish");
		}
		return FText::FromName(SpeciesId);
	}

	FString LakeShortName(FName LakeId)
	{
		if (const ULakeCatalog* Lakes = ULakeCatalog::Get())
		{
			if (const FLakeDef* Def = Lakes->Find(LakeId))
			{
				return Def->DisplayName.ToString();
			}
		}
		return LakeId.IsNone() ? TEXT("-") : LakeId.ToString();
	}

	FLinearColor BoardRowColor(int32 Rank1Based, bool bLocal)
	{
		if (bLocal)
		{
			return FLinearColor(0.35f, 0.75f, 1.f);
		}
		if (Rank1Based == 1)
		{
			return FLinearColor(1.f, 0.84f, 0.2f); // gold
		}
		if (Rank1Based == 2)
		{
			return FLinearColor(0.75f, 0.75f, 0.8f); // silver
		}
		if (Rank1Based == 3)
		{
			return FLinearColor(0.8f, 0.5f, 0.25f); // bronze
		}
		return FLinearColor::White;
	}

	FText OnlineStatusLine(const UPikeSessionSubsystem* Sess, UWorld* World)
	{
		if (!Sess)
		{
			return NSLOCTEXT("Inventory", "OnlineStatusOff", "Offline");
		}
		const EPikeSessionState St = Sess->GetState();
		int32 Cur = 1;
		int32 MaxP = Sess->GetMaxPlayers();
		if (World)
		{
			if (AGameModeBase* GM = World->GetAuthGameMode())
			{
				Cur = GM->GetNumPlayers();
			}
		}
		if (St == EPikeSessionState::Hosting)
		{
			return FText::Format(
				NSLOCTEXT("Inventory", "OnlineStatusHost", "Hosting: {0} ({1}/{2})"),
				FText::FromString(Sess->GetRoomName()),
				FText::AsNumber(Cur),
				FText::AsNumber(MaxP));
		}
		if (St == EPikeSessionState::InSession || St == EPikeSessionState::Joining)
		{
			return FText::Format(
				NSLOCTEXT("Inventory", "OnlineStatusIn", "In room: {0} ({1}/{2})"),
				FText::FromString(Sess->GetRoomName()),
				FText::AsNumber(Cur),
				FText::AsNumber(MaxP));
		}
		return NSLOCTEXT("Inventory", "OnlineStatusOff", "Offline");
	}
}

void UInventoryWidget::SetInventoryComponent(UInventoryComponent* InComponent)
{
	InventoryComponent = InComponent;
}

void UInventoryWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

TSharedRef<SWidget> UInventoryWidget::RebuildWidget()
{
	PageTitleText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("INVENTORY")))
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center);
	PageTitleText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22));

	PageHintText = SNew(STextBlock)
		.Text(NSLOCTEXT("Inventory", "PageHint", "Q/E or LB/RB: switch page"))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.75f, 0.75f)))
		.Justification(ETextJustify::Center);

	ProfileText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Coins: 0   Level 1")))
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.9f, 0.35f)))
		.Justification(ETextJustify::Center);
	ProfileText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18));

	TabText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Rod | Reel | Line | Lure | Leader | Boat")))
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center);
	TabText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 16));

	ItemListBox = SNew(SVerticalBox);
	ItemRowTexts.Reset();
	// Twelve rows: shop lure list + Quests (Daily/Milestones headers + entries).
	constexpr int32 VisibleItemRows = 12;
	for (int32 i = 0; i < VisibleItemRows; ++i)
	{
		TSharedPtr<STextBlock> Row = SNew(STextBlock)
			.Text(FText::GetEmpty())
			.ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f)));
		ItemRowTexts.Add(Row);
		ItemListBox->AddSlot()
			.AutoHeight()
			.Padding(0.f, 4.f)
			[
				Row.ToSharedRef()
			];
	}

	DetailTitleText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor::White));
	DetailTitleText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18));

	DetailDescText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f)))
		.AutoWrapText(true);

	DetailStatsText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.9f, 1.f)));

	StatusText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.7f, 0.3f)))
		.Justification(ETextJustify::Center);

	HintText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Enter/A: equip")))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.75f, 0.75f)))
		.Justification(ETextJustify::Center);

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Center)
		[
			SAssignNew(PanelBox, SBox)
			.WidthOverride(680.f)
			.Visibility(EVisibility::Collapsed)
			[
				SNew(SBorder)
				.Padding(FMargin(20.f))
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.72f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
					[
						PageTitleText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
					[
						PageHintText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
					[
						ProfileText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
					[
						TabText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.55f).Padding(4.f)
						[
							SNew(SBorder)
							.Padding(FMargin(10.f))
							.BorderBackgroundColor(FLinearColor(0.05f, 0.05f, 0.05f, 0.5f))
							[
								ItemListBox.ToSharedRef()
							]
						]
						+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(4.f)
						[
							SNew(SBorder)
							.Padding(FMargin(10.f))
							.BorderBackgroundColor(FLinearColor(0.05f, 0.05f, 0.08f, 0.5f))
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
								[
									DetailTitleText.ToSharedRef()
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
								[
									DetailDescText.ToSharedRef()
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
								[
									DetailStatsText.ToSharedRef()
								]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
					[
						StatusText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						HintText.ToSharedRef()
					]
				]
			]
		];
}

void UInventoryWidget::RefreshTexts()
{
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (!Inv || !PanelBox.IsValid())
	{
		return;
	}

	PanelBox->SetVisibility(Inv->IsMenuOpen() ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (!Inv->IsMenuOpen())
	{
		return;
	}

	const EMenuPage Page = Inv->GetMenuPage();
	const bool bShop = Page == EMenuPage::Shop;
	const bool bMap = Page == EMenuPage::Map;
	const bool bQuests = Page == EMenuPage::Quests;
	const bool bJournal = Page == EMenuPage::Journal;
	const bool bTrophies = Page == EMenuPage::Trophies;
	const bool bOnline = Page == EMenuPage::Online;
	const bool bBoards = Page == EMenuPage::Boards;
	const bool bEvents = Page == EMenuPage::Events;

	int32 Coins = 0;
	int32 Level = 1;
	const UPlayerProfileComponent* ProfileComp = nullptr;
	if (const AActor* Owner = Inv->GetOwner())
	{
		ProfileComp = Owner->FindComponentByClass<UPlayerProfileComponent>();
		if (ProfileComp)
		{
			Coins = ProfileComp->GetMoney();
			Level = ProfileComp->GetLevel();
		}
	}

	const FLakeDef* CurrentLake = ULakeCatalog::GetCurrent(Inv->GetWorld());
	const FName CurrentLakeId = CurrentLake ? CurrentLake->LakeId : NAME_None;
	const FString CurrentLakeName = CurrentLake
		? CurrentLake->DisplayName.ToString()
		: NSLOCTEXT("Inventory", "UnknownLake", "Unknown").ToString();

	if (PageTitleText.IsValid())
	{
		PageTitleText->SetText(FText::FromString(InventoryWidgetPrivate::PageTitleLine(Page)));
	}

	if (ProfileText.IsValid())
	{
		ProfileText->SetText(FText::FromString(FString::Printf(
			TEXT("Coins: %d   Level %d   |   %s"),
			Coins,
			Level,
			*CurrentLakeName)));
	}

	const int32 CatIndex = Inv->GetSelectedCategoryIndex();
	const int32 ItemIndex = Inv->GetSelectedItemIndex();

	if (TabText.IsValid())
	{
		if (bMap)
		{
			TabText->SetText(NSLOCTEXT("Inventory", "MapTabs", "Select a lake"));
			TabText->SetVisibility(EVisibility::Visible);
		}
		else if (bQuests)
		{
			TabText->SetText(NSLOCTEXT("Inventory", "QuestTabs", "Daily and milestones"));
			TabText->SetVisibility(EVisibility::Visible);
		}
		else if (bJournal)
		{
			int32 Discovered = 0;
			const TArray<const UFishData*> AllSpecies = Inv->GetMenuSpecies();
			if (ProfileComp)
			{
				for (const UFishData* Fish : AllSpecies)
				{
					if (Fish && InventoryWidgetPrivate::FindSpeciesRecord(ProfileComp, Fish->SpeciesId))
					{
						++Discovered;
					}
				}
			}
			TabText->SetText(FText::FromString(
				UInventoryComponent::FormatJournalDiscoveredHeader(Discovered, AllSpecies.Num())));
			TabText->SetVisibility(EVisibility::Visible);
		}
		else if (bTrophies)
		{
			const int32 Count = ProfileComp ? ProfileComp->Trophies.Num() : 0;
			int32 Cap = 10;
			if (ProfileComp)
			{
				if (const UProgressionData* Prog = ProfileComp->ResolveProgressionData())
				{
					Cap = Prog->TrophyCapacity;
				}
			}
			TabText->SetText(FText::FromString(FString::Printf(TEXT("Trophy room %d/%d"), Count, Cap)));
			TabText->SetVisibility(EVisibility::Visible);
		}
		else if (bOnline)
		{
			UGameInstance* GI = Inv->GetWorld() ? Inv->GetWorld()->GetGameInstance() : nullptr;
			const UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;
			TabText->SetText(InventoryWidgetPrivate::OnlineStatusLine(Sess, Inv->GetWorld()));
			TabText->SetVisibility(EVisibility::Visible);
		}
		else if (bBoards)
		{
			const TArray<FName>& SpeciesOrder = ULeaderboardSubsystem::GetSpeciesOrder();
			const int32 Si = Inv->GetBoardsSpeciesIndex();
			const FName SpeciesId = SpeciesOrder.IsValidIndex(Si) ? SpeciesOrder[Si] : NAME_None;
			TabText->SetText(FText::Format(
				NSLOCTEXT("Inventory", "BoardSpeciesTab", "< {0} >"),
				InventoryWidgetPrivate::BoardsSpeciesTitle(SpeciesId)));
			TabText->SetVisibility(EVisibility::Visible);
		}
		else if (bEvents)
		{
			TabText->SetText(NSLOCTEXT("Inventory", "EventsTabs", "Weekly challenge and season"));
			TabText->SetVisibility(EVisibility::Visible);
		}
		else
		{
			FString Tabs;
			for (int32 i = 0; i < EquipmentCategoryCount; ++i)
			{
				const EEquipmentCategory Category = static_cast<EEquipmentCategory>(i);
				const FString Label = InventoryWidgetPrivate::CategoryLabel(Category);
				if (i == CatIndex)
				{
					Tabs += FString::Printf(TEXT("[%s]"), *Label);
				}
				else
				{
					Tabs += Label;
				}
				if (i + 1 < EquipmentCategoryCount)
				{
					Tabs += TEXT("  |  ");
				}
			}
			TabText->SetText(FText::FromString(Tabs));
			TabText->SetVisibility(EVisibility::Visible);
		}
	}

	if (bJournal)
	{
		const TArray<const UFishData*> Species = Inv->GetMenuSpecies();
		for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
		{
			if (!ItemRowTexts[i].IsValid())
			{
				continue;
			}
			if (!Species.IsValidIndex(i) || !Species[i])
			{
				ItemRowTexts[i]->SetText(FText::GetEmpty());
				continue;
			}

			const UFishData* Fish = Species[i];
			const FSpeciesRecord* Rec = InventoryWidgetPrivate::FindSpeciesRecord(ProfileComp, Fish->SpeciesId);
			FString Line = UInventoryComponent::FormatJournalSpeciesRow(Fish, Rec);
			FLinearColor Color = Rec
				? FLinearColor(0.9f, 0.9f, 0.9f)
				: FLinearColor(0.55f, 0.55f, 0.55f);
			if (i == ItemIndex)
			{
				Line = FString::Printf(TEXT("> %s"), *Line);
				Color = FLinearColor(1.f, 0.95f, 0.55f);
			}
			ItemRowTexts[i]->SetText(FText::FromString(Line));
			ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(Color));
		}

		const UFishData* Selected = Species.IsValidIndex(ItemIndex) ? Species[ItemIndex] : nullptr;
		const FSpeciesRecord* SelRec = Selected
			? InventoryWidgetPrivate::FindSpeciesRecord(ProfileComp, Selected->SpeciesId)
			: nullptr;
		const bool bDiscovered = SelRec != nullptr;

		if (DetailTitleText.IsValid())
		{
			if (!Selected)
			{
				DetailTitleText->SetText(FText::GetEmpty());
			}
			else if (bDiscovered)
			{
				DetailTitleText->SetText(Selected->SpeciesName);
			}
			else
			{
				DetailTitleText->SetText(NSLOCTEXT("Inventory", "JournalUnknown", "???"));
			}
		}
		if (DetailDescText.IsValid())
		{
			if (Selected)
			{
				const FString Lakes = UInventoryComponent::FormatLakesForSpecies(Selected->SpeciesId);
				DetailDescText->SetText(FText::Format(
					NSLOCTEXT("Inventory", "JournalLakes", "Lakes: {0}"),
					FText::FromString(Lakes.IsEmpty() ? TEXT("-") : Lakes)));
			}
			else
			{
				DetailDescText->SetText(FText::GetEmpty());
			}
		}
		if (DetailStatsText.IsValid())
		{
			if (Selected)
			{
				const FText Activity = UInventoryComponent::FormatJournalActivityLabel(*Selected, bDiscovered);
				if (bDiscovered && SelRec)
				{
					DetailStatsText->SetText(FText::Format(
						NSLOCTEXT("Inventory", "JournalDetail", "Caught: {0}\nBest: {1} cm\n{2}"),
						FText::AsNumber(SelRec->Count),
						FText::AsNumber(FMath::RoundToInt(SelRec->BestLengthCm)),
						Activity));
				}
				else
				{
					DetailStatsText->SetText(FText::Format(
						NSLOCTEXT("Inventory", "JournalHint", "Activity: {0}"),
						Activity));
				}
			}
			else
			{
				DetailStatsText->SetText(FText::GetEmpty());
			}
		}
	}
	else if (bTrophies)
	{
		const TArray<FCaughtFish> Trophies = Inv->GetMenuTrophiesSorted();
		if (Trophies.Num() == 0)
		{
			for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
			{
				if (!ItemRowTexts[i].IsValid())
				{
					continue;
				}
				if (i == 0)
				{
					ItemRowTexts[i]->SetText(NSLOCTEXT("Inventory", "TrophyEmpty",
						"No trophies yet. Press T on the catch screen to keep a fish."));
					ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.7f, 0.7f)));
				}
				else
				{
					ItemRowTexts[i]->SetText(FText::GetEmpty());
				}
			}
			if (DetailTitleText.IsValid())
			{
				DetailTitleText->SetText(FText::GetEmpty());
			}
			if (DetailDescText.IsValid())
			{
				DetailDescText->SetText(FText::GetEmpty());
			}
			if (DetailStatsText.IsValid())
			{
				DetailStatsText->SetText(FText::GetEmpty());
			}
		}
		else
		{
			const int32 VisibleCount = ItemRowTexts.Num();
			int32 FirstVisible = 0;
			if (Trophies.Num() > VisibleCount)
			{
				FirstVisible = FMath::Clamp(ItemIndex - VisibleCount + 1, 0, Trophies.Num() - VisibleCount);
			}

			for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
			{
				if (!ItemRowTexts[i].IsValid())
				{
					continue;
				}
				const int32 Ti = FirstVisible + i;
				if (!Trophies.IsValidIndex(Ti))
				{
					ItemRowTexts[i]->SetText(FText::GetEmpty());
					continue;
				}

				const FCaughtFish& Fish = Trophies[Ti];
				FString Line = FString::Printf(TEXT("%s   %.0f cm   %.1f kg   %s"),
					*Fish.SpeciesName.ToString(),
					Fish.LengthCm,
					Fish.WeightKg,
					InventoryWidgetPrivate::RarityLabel(Fish.Rarity));
				FLinearColor Color = FLinearColor(0.9f, 0.9f, 0.9f);
				if (Ti == ItemIndex)
				{
					Line = FString::Printf(TEXT("> %s"), *Line);
					Color = FLinearColor(1.f, 0.95f, 0.55f);
				}
				ItemRowTexts[i]->SetText(FText::FromString(Line));
				ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(Color));
			}

			const FCaughtFish* Selected = Trophies.IsValidIndex(ItemIndex) ? &Trophies[ItemIndex] : nullptr;
			if (DetailTitleText.IsValid())
			{
				DetailTitleText->SetText(Selected ? Selected->SpeciesName : FText::GetEmpty());
			}
			if (DetailDescText.IsValid())
			{
				if (Selected)
				{
					DetailDescText->SetText(FText::Format(
						NSLOCTEXT("Inventory", "TrophyDetail", "{0} cm  |  {1} kg  |  {2}"),
						FText::AsNumber(FMath::RoundToInt(Selected->LengthCm)),
						FText::FromString(FString::Printf(TEXT("%.1f"), Selected->WeightKg)),
						FText::FromString(InventoryWidgetPrivate::RarityLabel(Selected->Rarity))));
				}
				else
				{
					DetailDescText->SetText(FText::GetEmpty());
				}
			}
			if (DetailStatsText.IsValid())
			{
				if (Selected)
				{
					const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
					const UFishData* FishData = SpeciesCat ? SpeciesCat->Find(Selected->SpeciesId) : nullptr;
					if (!FishData)
					{
						FishData = GetDefault<UFishData>();
					}
					const int32 Sale = FishData
						? UPlayerProfileComponent::ComputeTrophySalePrice(*Selected, *FishData)
						: 1;
					DetailStatsText->SetText(FText::Format(
						NSLOCTEXT("Inventory", "TrophyStats", "Fight: {0} s\nSell value: {1} coins"),
						FText::FromString(FString::Printf(TEXT("%.1f"), Selected->FightSeconds)),
						FText::AsNumber(Sale)));
				}
				else
				{
					DetailStatsText->SetText(FText::GetEmpty());
				}
			}
		}
	}
	else if (bQuests)
	{
		const UQuestComponent* QuestComp = nullptr;
		if (const AActor* Owner = Inv->GetOwner())
		{
			QuestComp = Owner->FindComponentByClass<UQuestComponent>();
		}
		const UQuestCatalog* QuestCat = QuestComp ? QuestComp->ResolveCatalog() : UQuestCatalog::Get();
		const TArray<FQuestProgressEntry> Dailies = QuestComp
			? QuestComp->GetDailyMenuEntries()
			: TArray<FQuestProgressEntry>();
		const TArray<FQuestProgressEntry> Milestones = QuestComp
			? QuestComp->GetMilestoneMenuEntries(10)
			: TArray<FQuestProgressEntry>();
		const TArray<FQuestProgressEntry> Selectable = Inv->GetMenuQuests();

		struct FQuestDisplayRow
		{
			bool bHeader = false;
			FString Text;
			int32 SelectableIndex = INDEX_NONE;
			FName QuestId = NAME_None;
		};

		TArray<FQuestDisplayRow> Display;
		{
			FQuestDisplayRow Header;
			Header.bHeader = true;
			Header.Text = TEXT("--- Daily ---");
			Display.Add(Header);
		}
		for (int32 i = 0; i < Dailies.Num(); ++i)
		{
			const FQuestProgressEntry& E = Dailies[i];
			const FQuestDef* Def = QuestCat ? QuestCat->Find(E.QuestId) : nullptr;
			FQuestDisplayRow Row;
			Row.SelectableIndex = Selectable.IndexOfByPredicate([&E](const FQuestProgressEntry& S)
			{
				return S.QuestId == E.QuestId;
			});
			Row.QuestId = E.QuestId;
			const FString Title = Def ? Def->Title.ToString() : E.QuestId.ToString();
			if (E.bCompleted)
			{
				Row.Text = FString::Printf(TEXT("%s  Done"), *Title);
			}
			else
			{
				Row.Text = FString::Printf(TEXT("%s  %d/%d"), *Title, E.Progress, E.Target);
			}
			Display.Add(Row);
		}
		{
			FQuestDisplayRow Header;
			Header.bHeader = true;
			Header.Text = TEXT("--- Milestones ---");
			Display.Add(Header);
		}
		for (const FQuestProgressEntry& E : Milestones)
		{
			const FQuestDef* Def = QuestCat ? QuestCat->Find(E.QuestId) : nullptr;
			FQuestDisplayRow Row;
			Row.SelectableIndex = Selectable.IndexOfByPredicate([&E](const FQuestProgressEntry& S)
			{
				return S.QuestId == E.QuestId;
			});
			Row.QuestId = E.QuestId;
			const FString Title = Def ? Def->Title.ToString() : E.QuestId.ToString();
			if (E.bCompleted)
			{
				Row.Text = FString::Printf(TEXT("%s  Done"), *Title);
			}
			else
			{
				Row.Text = FString::Printf(TEXT("%s  %d/%d"), *Title, E.Progress, E.Target);
			}
			Display.Add(Row);
		}

		int32 SelectedDisplay = 0;
		for (int32 i = 0; i < Display.Num(); ++i)
		{
			if (Display[i].SelectableIndex == ItemIndex)
			{
				SelectedDisplay = i;
				break;
			}
		}

		const int32 VisibleCount = ItemRowTexts.Num();
		int32 FirstVisible = 0;
		if (Display.Num() > VisibleCount)
		{
			FirstVisible = FMath::Clamp(SelectedDisplay - VisibleCount + 1, 0, Display.Num() - VisibleCount);
		}

		for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
		{
			if (!ItemRowTexts[i].IsValid())
			{
				continue;
			}
			const int32 Di = FirstVisible + i;
			if (!Display.IsValidIndex(Di))
			{
				ItemRowTexts[i]->SetText(FText::GetEmpty());
				continue;
			}

			const FQuestDisplayRow& Row = Display[Di];
			FString Line = Row.Text;
			FLinearColor Color = Row.bHeader
				? FLinearColor(0.7f, 0.85f, 1.f)
				: FLinearColor(0.9f, 0.9f, 0.9f);

			if (!Row.bHeader && Row.SelectableIndex == ItemIndex)
			{
				Line = FString::Printf(TEXT("> %s"), *Line);
				Color = FLinearColor(1.f, 0.95f, 0.55f);
			}
			else if (!Row.bHeader)
			{
				const FQuestProgressEntry* Sel = Selectable.IsValidIndex(Row.SelectableIndex)
					? &Selectable[Row.SelectableIndex]
					: nullptr;
				if (Sel && Sel->bCompleted)
				{
					Color = FLinearColor(0.55f, 0.85f, 0.55f);
				}
			}

			ItemRowTexts[i]->SetText(FText::FromString(Line));
			ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(Color));
		}

		const FQuestProgressEntry* Selected = Selectable.IsValidIndex(ItemIndex)
			? &Selectable[ItemIndex]
			: nullptr;
		const FQuestDef* SelectedDef = (Selected && QuestCat) ? QuestCat->Find(Selected->QuestId) : nullptr;

		if (DetailTitleText.IsValid())
		{
			DetailTitleText->SetText(SelectedDef ? SelectedDef->Title : FText::GetEmpty());
		}
		if (DetailDescText.IsValid())
		{
			DetailDescText->SetText(SelectedDef ? SelectedDef->Description : FText::GetEmpty());
		}
		if (DetailStatsText.IsValid())
		{
			if (SelectedDef)
			{
				DetailStatsText->SetText(FText::Format(
					NSLOCTEXT("Inventory", "QuestDetail", "Reward: {0} coins, {1} xp\nRequired level: {2}"),
					FText::AsNumber(SelectedDef->RewardMoney),
					FText::AsNumber(SelectedDef->RewardXp),
					FText::AsNumber(SelectedDef->MinLevel)));
			}
			else
			{
				DetailStatsText->SetText(FText::GetEmpty());
			}
		}
	}
	else if (bMap)
	{
		const TArray<const FLakeDef*> Lakes = Inv->GetMenuLakes();
		for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
		{
			if (!ItemRowTexts[i].IsValid())
			{
				continue;
			}

			if (!Lakes.IsValidIndex(i) || !Lakes[i])
			{
				ItemRowTexts[i]->SetText(FText::GetEmpty());
				continue;
			}

			const FLakeDef& Lake = *Lakes[i];
			const bool bSelected = (i == ItemIndex);
			const FString Status = InventoryWidgetPrivate::LakeStatusLabel(Lake, CurrentLakeId, Level);
			FString Line = FString::Printf(TEXT("%s  [%s]"), *Lake.DisplayName.ToString(), *Status);
			FLinearColor Color = FLinearColor(0.9f, 0.9f, 0.9f);

			if (Lake.LakeId == CurrentLakeId)
			{
				Color = FLinearColor(0.65f, 0.85f, 0.65f);
			}
			else if (Level < Lake.MinLevel)
			{
				Color = FLinearColor(0.95f, 0.35f, 0.35f);
			}
			else if (!FPackageName::DoesPackageExist(Lake.MapPath))
			{
				Color = FLinearColor(0.55f, 0.55f, 0.55f);
			}
			else
			{
				Color = FLinearColor(0.45f, 0.9f, 0.45f);
			}

			if (bSelected)
			{
				Line = FString::Printf(TEXT("> %s"), *Line);
				Color = FLinearColor(1.f, 0.95f, 0.55f);
			}

			ItemRowTexts[i]->SetText(FText::FromString(Line));
			ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(Color));
		}

		const FLakeDef* Selected = Lakes.IsValidIndex(ItemIndex) ? Lakes[ItemIndex] : nullptr;
		if (DetailTitleText.IsValid())
		{
			DetailTitleText->SetText(Selected ? Selected->DisplayName : FText::GetEmpty());
		}
		if (DetailDescText.IsValid())
		{
			if (Selected)
			{
				DetailDescText->SetText(FText::Format(
					NSLOCTEXT("Inventory", "LakeDetailDesc", "{0}\nRequired level: {1}"),
					Selected->Description,
					FText::AsNumber(Selected->MinLevel)));
			}
			else
			{
				DetailDescText->SetText(FText::GetEmpty());
			}
		}
		if (DetailStatsText.IsValid())
		{
			DetailStatsText->SetText(Selected
				? FText::FromString(InventoryWidgetPrivate::FormatLakeSpeciesPercents(*Selected))
				: FText::GetEmpty());
		}
	}
	else if (bOnline)
	{
		UGameInstance* GI = Inv->GetWorld() ? Inv->GetWorld()->GetGameInstance() : nullptr;
		UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;
		TArray<FString> Rows;
		TArray<FString> Details;
		TArray<FLinearColor> RowColors;
		if (Sess)
		{
			const EPikeSessionState St = Sess->GetState();
			if (St == EPikeSessionState::Hosting || St == EPikeSessionState::InSession
				|| St == EPikeSessionState::Joining)
			{
				Rows.Add(NSLOCTEXT("Inventory", "OnlineLeave", "Leave room").ToString());
				Details.Add(NSLOCTEXT("Inventory", "OnlineLeaveDetail",
					"Backspace or Enter leaves the room.").ToString());
				RowColors.Add(FLinearColor(0.9f, 0.9f, 0.9f));
			}
			else
			{
				Rows.Add(NSLOCTEXT("Inventory", "OnlineHost", "Host room").ToString());
				Details.Add(NSLOCTEXT("Inventory", "OnlineHostDetail",
					"Create a LAN room on this lake (max 4).").ToString());
				RowColors.Add(FLinearColor(0.9f, 0.9f, 0.9f));
				Rows.Add(NSLOCTEXT("Inventory", "OnlineFind", "Find rooms").ToString());
				Details.Add(NSLOCTEXT("Inventory", "OnlineFindDetail",
					"Search LAN for open rooms.").ToString());
				RowColors.Add(FLinearColor(0.9f, 0.9f, 0.9f));
				const TArray<FPikeSessionInfo>& Found = Sess->GetFoundSessions();
				for (const FPikeSessionInfo& Info : Found)
				{
					Rows.Add(FString::Printf(TEXT("%s  %d/%d  %s  ping %d%s"),
						*Info.RoomName,
						Info.CurPlayers,
						Info.MaxPlayers,
						*Info.LakeId,
						Info.PingMs,
						Info.bVersionOk ? TEXT("") : TEXT("  [ver!]")));
					Details.Add(FString::Printf(TEXT("Host: %s\nLake: %s\nVersion ok: %s"),
						*Info.HostName,
						*Info.LakeId,
						Info.bVersionOk ? TEXT("yes") : TEXT("no")));
					RowColors.Add(FLinearColor(0.9f, 0.9f, 0.9f));
				}
			}

			const ATournamentManager* Tourney = ATournamentManager::Get(Inv->GetWorld());
			APlayerController* PC = nullptr;
			if (APawn* Pawn = Cast<APawn>(Inv->GetOwner()))
			{
				PC = Cast<APlayerController>(Pawn->GetController());
			}
			const bool bHost = ATournamentManager::IsCallerHost(Inv->GetWorld(), PC);
			const bool bBusy = Tourney && Tourney->State != ETournamentState::Idle;
			const int32 Mins = ATournamentManager::MinutesForChoiceIndex(Inv->GetTournamentDurationChoiceIndex());
			if (bBusy)
			{
				Rows.Add(NSLOCTEXT("Inventory", "TourneyProgress", "Tournament in progress").ToString());
				Details.Add(NSLOCTEXT("Inventory", "TourneyProgressDetail",
					"Wait for the current tournament to finish.").ToString());
				RowColors.Add(FLinearColor(0.55f, 0.55f, 0.55f));
			}
			else if (!bHost)
			{
				Rows.Add(NSLOCTEXT("Inventory", "TourneyHostOnlyRow", "Start tournament (Host only)").ToString());
				Details.Add(NSLOCTEXT("Inventory", "TourneyHostOnlyDetail",
					"Only the room host can start a tournament.").ToString());
				RowColors.Add(FLinearColor(0.55f, 0.55f, 0.55f));
			}
			else
			{
				Rows.Add(FText::Format(
					NSLOCTEXT("Inventory", "TourneyStart", "Start tournament  Duration: {0} min"),
					FText::AsNumber(Mins)).ToString());
				Details.Add(NSLOCTEXT("Inventory", "TourneyStartDetail",
					"Enter starts. Left/Right: 5 / 10 / 15 min.").ToString());
				RowColors.Add(FLinearColor(0.9f, 0.9f, 0.9f));
			}
		}
		else
		{
			Rows.Add(NSLOCTEXT("Inventory", "OnlineUnavailable", "Online unavailable").ToString());
			Details.Add(TEXT(""));
			RowColors.Add(FLinearColor(0.9f, 0.9f, 0.9f));
		}

		for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
		{
			if (!ItemRowTexts[i].IsValid())
			{
				continue;
			}
			if (!Rows.IsValidIndex(i))
			{
				ItemRowTexts[i]->SetText(FText::GetEmpty());
				continue;
			}
			FString Line = Rows[i];
			FLinearColor Color = RowColors.IsValidIndex(i) ? RowColors[i] : FLinearColor(0.9f, 0.9f, 0.9f);
			if (i == ItemIndex)
			{
				Line = FString::Printf(TEXT("> %s"), *Line);
				Color = FLinearColor(1.f, 0.95f, 0.55f);
			}
			ItemRowTexts[i]->SetText(FText::FromString(Line));
			ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(Color));
		}

		if (DetailTitleText.IsValid())
		{
			DetailTitleText->SetText(Rows.IsValidIndex(ItemIndex)
				? FText::FromString(Rows[ItemIndex])
				: FText::GetEmpty());
		}
		if (DetailDescText.IsValid())
		{
			DetailDescText->SetText(Details.IsValidIndex(ItemIndex)
				? FText::FromString(Details[ItemIndex])
				: FText::GetEmpty());
		}
		if (DetailStatsText.IsValid())
		{
			DetailStatsText->SetText(InventoryWidgetPrivate::OnlineStatusLine(Sess, Inv->GetWorld()));
		}
	}
	else if (bBoards)
	{
		const TArray<FLeaderboardEntry>& Rows = Inv->GetCachedLeaderboard();
		if (Rows.Num() == 0)
		{
			for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
			{
				if (!ItemRowTexts[i].IsValid())
				{
					continue;
				}
				if (i == 0)
				{
					ItemRowTexts[i]->SetText(NSLOCTEXT("Inventory", "BoardEmpty", "No records yet."));
					ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.7f, 0.7f)));
				}
				else
				{
					ItemRowTexts[i]->SetText(FText::GetEmpty());
				}
			}
			if (DetailTitleText.IsValid())
			{
				DetailTitleText->SetText(NSLOCTEXT("Inventory", "BoardTitle", "Leaderboards"));
			}
			if (DetailDescText.IsValid())
			{
				DetailDescText->SetText(NSLOCTEXT("Inventory", "BoardEmptyDetail",
					"Verified catches appear here (best length per species)."));
			}
			if (DetailStatsText.IsValid())
			{
				DetailStatsText->SetText(FText::GetEmpty());
			}
		}
		else
		{
			for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
			{
				if (!ItemRowTexts[i].IsValid())
				{
					continue;
				}
				if (!Rows.IsValidIndex(i))
				{
					ItemRowTexts[i]->SetText(FText::GetEmpty());
					continue;
				}
				const FLeaderboardEntry& E = Rows[i];
				const int32 Rank = i + 1;
				const FString Line = FString::Printf(TEXT("%d. %s  %.1f cm  %s"),
					Rank,
					*E.PlayerName,
					E.Value,
					*InventoryWidgetPrivate::LakeShortName(E.LakeId));
				ItemRowTexts[i]->SetText(FText::FromString(Line));
				ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(
					InventoryWidgetPrivate::BoardRowColor(Rank, E.bIsLocalPlayer)));
			}

			if (DetailTitleText.IsValid())
			{
				const TArray<FName>& SpeciesOrder = ULeaderboardSubsystem::GetSpeciesOrder();
				const int32 Si = Inv->GetBoardsSpeciesIndex();
				const FName SpeciesId = SpeciesOrder.IsValidIndex(Si) ? SpeciesOrder[Si] : NAME_None;
				DetailTitleText->SetText(InventoryWidgetPrivate::BoardsSpeciesTitle(SpeciesId));
			}
			if (DetailDescText.IsValid())
			{
				DetailDescText->SetText(NSLOCTEXT("Inventory", "BoardDetail",
					"Best verified length (cm). Your row is highlighted."));
			}
			if (DetailStatsText.IsValid())
			{
				DetailStatsText->SetText(FText::GetEmpty());
			}
		}
	}
	else if (bEvents)
	{
		UEventComponent* Events = Inv->GetOwner()
			? Inv->GetOwner()->FindComponentByClass<UEventComponent>()
			: nullptr;
		const UEventCatalog* EventCat = Events ? Events->ResolveCatalog() : UEventCatalog::Get();
		const int64 Now = FEventSchedule::NowUnix();
		const int32 W = Events ? Events->WeekIndex : FEventSchedule::WeekIndex(Now);
		const int32 S = Events ? Events->SeasonIndex : FEventSchedule::SeasonIndex(W);
		const int32 Wis = FEventSchedule::WeekInSeason(W) + 1;
		const int64 Left = FEventSchedule::SecondsUntilWeekEnd(Now);

		TArray<FString> Rows;
		Rows.Add(FString::Printf(TEXT("Season %d  ·  Week %d/4  ·  %s left"),
			S + 1, Wis, *InventoryWidgetPrivate::FormatDurationCompact(Left)));

		const FWeeklyChallengeDef* Challenge = EventCat ? EventCat->ChallengeForWeek(W) : nullptr;
		if (Challenge)
		{
			const int32 Progress = Events ? Events->WeeklyProgress : 0;
			const bool bDone = Events && Events->bWeeklyDone;
			if (bDone)
			{
				Rows.Add(FString::Printf(TEXT("%s   Completed"), *Challenge->Description.ToString()));
			}
			else
			{
				Rows.Add(FString::Printf(TEXT("%s   %d/%d   +%d pts"),
					*Challenge->Description.ToString(),
					Progress,
					Challenge->Target,
					Challenge->SeasonPoints));
			}
		}

		const FName FeaturedId = EventCat ? EventCat->FeaturedSpeciesForWeek(W) : NAME_None;
		Rows.Add(FString::Printf(TEXT("Featured: %s  +25%% sell price"),
			*InventoryWidgetPrivate::BoardsSpeciesTitle(FeaturedId).ToString()));

		const int32 Pts = Events ? Events->SeasonPoints : 0;
		const ESeasonTier Tier = EventCat
			? UEventCatalog::TierForPoints(EventCat->SeasonTiers, Pts)
			: ESeasonTier::None;
		const int32 NextThresh = Events ? Events->GetNextTierThreshold() : 100;
		ESeasonTier NextTier = ESeasonTier::Bronze;
		if (Tier == ESeasonTier::Bronze) NextTier = ESeasonTier::Silver;
		else if (Tier == ESeasonTier::Silver) NextTier = ESeasonTier::Gold;
		else if (Tier == ESeasonTier::Gold || Tier == ESeasonTier::Legend) NextTier = ESeasonTier::Legend;

		if (Tier == ESeasonTier::None)
		{
			Rows.Add(FString::Printf(TEXT("%d / %d  (%s)"),
				Pts, NextThresh, *UEventCatalog::TierDisplayName(NextTier).ToString()));
		}
		else if (Tier == ESeasonTier::Legend)
		{
			Rows.Add(FString::Printf(TEXT("%s  %d"),
				*UEventCatalog::TierDisplayName(Tier).ToString(), Pts));
		}
		else
		{
			Rows.Add(FString::Printf(TEXT("%s  %d / %d  (%s)"),
				*UEventCatalog::TierDisplayName(Tier).ToString(),
				Pts,
				NextThresh,
				*UEventCatalog::TierDisplayName(NextTier).ToString()));
		}

		const int32 LastCoins = Events ? Events->LastSeasonRewardCoins : 0;
		if (LastCoins > 0)
		{
			const ESeasonTier LastTier = Events && Events->LastSeasonRewardTier != ESeasonTier::None
				? Events->LastSeasonRewardTier
				: InventoryWidgetPrivate::InferTierFromRewardCoins(LastCoins);
			Rows.Add(FString::Printf(TEXT("Last season: %s, +%d coins"),
				*UEventCatalog::TierDisplayName(LastTier).ToString(), LastCoins));
		}
		else
		{
			Rows.Add(NSLOCTEXT("Inventory", "EventsNoLastSeason", "Last season: none").ToString());
		}

		for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
		{
			if (!ItemRowTexts[i].IsValid())
			{
				continue;
			}
			if (Rows.IsValidIndex(i))
			{
				ItemRowTexts[i]->SetText(FText::FromString(Rows[i]));
				ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(FLinearColor::White));
			}
			else
			{
				ItemRowTexts[i]->SetText(FText::GetEmpty());
			}
		}

		if (DetailTitleText.IsValid())
		{
			DetailTitleText->SetText(NSLOCTEXT("Inventory", "EventsTitle", "Events"));
		}
		if (DetailDescText.IsValid())
		{
			DetailDescText->SetText(NSLOCTEXT("Inventory", "EventsDetail",
				"Weekly challenges award season points. Seasons last 4 weeks."));
		}
		if (DetailStatsText.IsValid())
		{
			DetailStatsText->SetText(FText::GetEmpty());
		}
	}
	else
	{
		const TArray<const FEquipmentDef*> Items = Inv->GetMenuItems();

		if (!bShop && Items.Num() == 0)
		{
			for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
			{
				if (!ItemRowTexts[i].IsValid())
				{
					continue;
				}
				if (i == 0)
				{
					ItemRowTexts[i]->SetText(NSLOCTEXT("Inventory", "EmptyInv", "Nothing here yet. Visit the Shop."));
					ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.7f, 0.7f)));
				}
				else
				{
					ItemRowTexts[i]->SetText(FText::GetEmpty());
				}
			}

			if (DetailTitleText.IsValid())
			{
				DetailTitleText->SetText(FText::GetEmpty());
			}
			if (DetailDescText.IsValid())
			{
				DetailDescText->SetText(FText::GetEmpty());
			}
			if (DetailStatsText.IsValid())
			{
				DetailStatsText->SetText(FText::GetEmpty());
			}
		}
		else
		{
			const int32 VisibleCount = ItemRowTexts.Num();
			int32 FirstVisible = 0;
			if (Items.Num() > VisibleCount)
			{
				// Keep the selected row inside the visible window.
				FirstVisible = FMath::Clamp(ItemIndex - VisibleCount + 1, 0, Items.Num() - VisibleCount);
			}

			for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
			{
				if (!ItemRowTexts[i].IsValid())
				{
					continue;
				}

				const int32 ItemListIndex = FirstVisible + i;
				if (!Items.IsValidIndex(ItemListIndex) || !Items[ItemListIndex])
				{
					ItemRowTexts[i]->SetText(FText::GetEmpty());
					continue;
				}

				const FEquipmentDef& Def = *Items[ItemListIndex];
				const bool bOwned = Inv->OwnsItem(Def.Id);
				const bool bEquipped = Inv->GetEquipped(Def.Category) == Def.Id;
				const bool bSelected = (ItemListIndex == ItemIndex);

				FString Line = Def.DisplayName.ToString();
				FLinearColor Color = FLinearColor(0.9f, 0.9f, 0.9f);

				if (bShop)
				{
					if (bOwned)
					{
						Line += TEXT("  [OWNED]");
						Color = FLinearColor(0.65f, 0.85f, 0.65f);
					}
					else if (Level < Def.RequiredLevel)
					{
						Line += FString::Printf(TEXT("  [Lvl %d needed]"), Def.RequiredLevel);
						Color = FLinearColor(0.95f, 0.35f, 0.35f);
					}
					else
					{
						Line += FString::Printf(TEXT("  [Price %d coins]"), Def.Price);
						Color = (Coins >= Def.Price)
							? FLinearColor(0.45f, 0.9f, 0.45f)
							: FLinearColor(0.55f, 0.55f, 0.55f);
					}
				}
				else
				{
					if (bEquipped)
					{
						Line += TEXT("  [EQUIPPED]");
					}
				}

				if (bSelected)
				{
					Line = FString::Printf(TEXT("> %s"), *Line);
					Color = FLinearColor(1.f, 0.95f, 0.55f);
				}

				ItemRowTexts[i]->SetText(FText::FromString(Line));
				ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(Color));
			}

			const FEquipmentDef* Selected = Items.IsValidIndex(ItemIndex) ? Items[ItemIndex] : nullptr;
			if (DetailTitleText.IsValid())
			{
				DetailTitleText->SetText(Selected ? Selected->DisplayName : FText::GetEmpty());
			}
			if (DetailDescText.IsValid())
			{
				DetailDescText->SetText(Selected ? Selected->Description : FText::GetEmpty());
			}
			if (DetailStatsText.IsValid())
			{
				if (!Selected)
				{
					DetailStatsText->SetText(FText::GetEmpty());
				}
				else if (Selected->Category == EEquipmentCategory::Boat)
				{
					DetailStatsText->SetText(FText::FromString(
						InventoryWidgetPrivate::FormatBoatDetail(Selected->Id)));
				}
				else
				{
					DetailStatsText->SetText(FText::FromString(
						InventoryWidgetPrivate::FormatNonNeutralStats(Selected->Stats)));
				}
			}
		}
	}

	if (StatusText.IsValid())
	{
		const FString Msg = Inv->GetMenuStatusMessage();
		StatusText->SetText(FText::FromString(Msg));
		StatusText->SetVisibility(Msg.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
	}

	if (HintText.IsValid())
	{
		if (bQuests)
		{
			HintText->SetText(NSLOCTEXT("Inventory", "QuestHint", "Rewards are automatic"));
		}
		else if (bJournal)
		{
			HintText->SetText(NSLOCTEXT("Inventory", "JournalHintKey", "Browse species records"));
		}
		else if (bTrophies)
		{
			HintText->SetText(NSLOCTEXT("Inventory", "TrophyHint", "Enter/A: sell trophy"));
		}
		else if (bOnline)
		{
			HintText->SetText(NSLOCTEXT("Inventory", "OnlineHint",
				"Enter/A: host / find / join / leave   Backspace: leave or close"));
		}
		else if (bBoards)
		{
			HintText->SetText(NSLOCTEXT("Inventory", "BoardHint",
				"Left/Right: species   Top 10 best verified length"));
		}
		else if (bMap)
		{
			HintText->SetText(NSLOCTEXT("Inventory", "MapHint", "Enter/A: travel"));
		}
		else if (bShop)
		{
			HintText->SetText(NSLOCTEXT("Inventory", "ShopHint", "Enter/A: buy"));
		}
		else
		{
			HintText->SetText(NSLOCTEXT("Inventory", "InvHint", "Enter/A: equip"));
		}
	}
}

void UInventoryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshTexts();
}
