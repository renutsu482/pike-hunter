// Pike Hunter - C++-only Tab inventory screen.

#include "Equipment/InventoryWidget.h"
#include "Equipment/EquipmentCatalog.h"
#include "Equipment/InventoryComponent.h"
#include "Progression/PlayerProfileComponent.h"
#include "GameFramework/Actor.h"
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

		if (Lines.Num() == 0)
		{
			return TEXT("No special bonuses");
		}
		return FString::Join(Lines, TEXT("\n"));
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
	TabText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Rod | Reel | Line | Lure")))
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center);
	TabText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 16));

	ItemListBox = SNew(SVerticalBox);
	ItemRowTexts.Reset();
	for (int32 i = 0; i < 3; ++i)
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
		.Text(FText::FromString(TEXT("Tab: close   Arrows/D-pad: navigate   Enter/A: equip")))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.75f, 0.75f)))
		.Justification(ETextJustify::Center);

	ProfileText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Coins: 0   Level: 1")))
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.9f, 0.35f)))
		.Justification(ETextJustify::Center);

	TSharedPtr<STextBlock> TitleText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("INVENTORY")))
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center);
	TitleText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22));

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Center)
		[
			SAssignNew(PanelBox, SBox)
			.WidthOverride(640.f)
			.Visibility(EVisibility::Collapsed)
			[
				SNew(SBorder)
				.Padding(FMargin(20.f))
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.72f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						TitleText.ToSharedRef()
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
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						ProfileText.ToSharedRef()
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

	const UEquipmentCatalog* Cat = Inv->ResolveCatalog();
	const int32 CatIndex = Inv->GetSelectedCategoryIndex();
	const int32 ItemIndex = Inv->GetSelectedItemIndex();

	if (TabText.IsValid())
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
	}

	const TArray<const FEquipmentDef*> Items = Cat
		? Cat->GetByCategory(static_cast<EEquipmentCategory>(CatIndex))
		: TArray<const FEquipmentDef*>();

	for (int32 i = 0; i < ItemRowTexts.Num(); ++i)
	{
		if (!ItemRowTexts[i].IsValid())
		{
			continue;
		}

		if (!Items.IsValidIndex(i) || !Items[i])
		{
			ItemRowTexts[i]->SetText(FText::GetEmpty());
			continue;
		}

		const FEquipmentDef& Def = *Items[i];
		const bool bOwned = Inv->OwnsItem(Def.Id);
		const bool bEquipped = Inv->GetEquipped(Def.Category) == Def.Id;
		const bool bSelected = (i == ItemIndex);

		FString Line = Def.DisplayName.ToString();
		if (bEquipped)
		{
			Line += TEXT("  [EQUIPPED]");
		}
		else if (!bOwned)
		{
			Line += FString::Printf(TEXT("  [LOCKED  %d coins / Lv %d]"), Def.Price, Def.RequiredLevel);
		}
		else
		{
			Line += TEXT("  [Owned]");
		}

		if (bSelected)
		{
			Line = FString::Printf(TEXT("> %s"), *Line);
		}

		ItemRowTexts[i]->SetText(FText::FromString(Line));
		ItemRowTexts[i]->SetColorAndOpacity(FSlateColor(
			bSelected ? FLinearColor(1.f, 0.95f, 0.55f)
			: (bOwned ? FLinearColor(0.9f, 0.9f, 0.9f) : FLinearColor(0.55f, 0.55f, 0.55f))));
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

	if (StatusText.IsValid())
	{
		const FString Msg = Inv->GetMenuStatusMessage();
		StatusText->SetText(FText::FromString(Msg));
		StatusText->SetVisibility(Msg.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
	}

	if (ProfileText.IsValid())
	{
		int32 Coins = 0;
		int32 Level = 1;
		if (const AActor* Owner = Inv->GetOwner())
		{
			if (const UPlayerProfileComponent* Profile = Owner->FindComponentByClass<UPlayerProfileComponent>())
			{
				Coins = Profile->Money;
				Level = Profile->Level;
			}
		}
		ProfileText->SetText(FText::FromString(FString::Printf(TEXT("Coins: %d   Level: %d"), Coins, Level)));
	}
}

void UInventoryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshTexts();
}
