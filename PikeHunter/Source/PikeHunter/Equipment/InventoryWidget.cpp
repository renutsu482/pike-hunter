// Pike Hunter - C++-only Tab inventory / shop / map screen.

#include "Equipment/InventoryWidget.h"
#include "Equipment/EquipmentCatalog.h"
#include "Equipment/InventoryComponent.h"
#include "Fishing/FishData.h"
#include "Fishing/FishActivity.h"
#include "Fishing/FishData.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Lake/LakeCatalog.h"
#include "Progression/PlayerProfileComponent.h"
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
		default: return TEXT("?");
		}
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
		.Text(FText::FromString(TEXT("Rod | Reel | Line | Lure | Leader")))
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center);
	TabText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 16));

	ItemListBox = SNew(SVerticalBox);
	ItemRowTexts.Reset();
	// Six rows fit the Lure shop list; extras stay empty for Rod/Reel/Line/Map.
	constexpr int32 VisibleItemRows = 6;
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

	int32 Coins = 0;
	int32 Level = 1;
	if (const AActor* Owner = Inv->GetOwner())
	{
		if (const UPlayerProfileComponent* Profile = Owner->FindComponentByClass<UPlayerProfileComponent>())
		{
			Coins = Profile->GetMoney();
			Level = Profile->GetLevel();
		}
	}

	const FLakeDef* CurrentLake = ULakeCatalog::GetCurrent(Inv->GetWorld());
	const FName CurrentLakeId = CurrentLake ? CurrentLake->LakeId : NAME_None;
	const FString CurrentLakeName = CurrentLake
		? CurrentLake->DisplayName.ToString()
		: NSLOCTEXT("Inventory", "UnknownLake", "Unknown").ToString();

	if (PageTitleText.IsValid())
	{
		FString Title;
		if (bMap)
		{
			Title = FString::Printf(TEXT("[MAP]   inventory   shop"));
		}
		else if (bShop)
		{
			Title = TEXT("[SHOP]   inventory   map");
		}
		else
		{
			Title = TEXT("[INVENTORY]   shop   map");
		}
		PageTitleText->SetText(FText::FromString(Title));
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

	if (bMap)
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
				DetailStatsText->SetText(Selected
					? FText::FromString(InventoryWidgetPrivate::FormatNonNeutralStats(Selected->Stats))
					: FText::GetEmpty());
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
		if (bMap)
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
