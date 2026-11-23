// Pike Hunter - C++-only catch screen.

#include "Fishing/CatchScreenWidget.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace CatchScreenWidgetPrivate
{
	FLinearColor RarityColor(EFishRarity Rarity)
	{
		switch (Rarity)
		{
		case EFishRarity::Uncommon:
			return FLinearColor(0.2f, 0.85f, 0.25f);
		case EFishRarity::Rare:
			return FLinearColor(0.25f, 0.45f, 1.f);
		case EFishRarity::Legendary:
			return FLinearColor(1.f, 0.82f, 0.2f);
		case EFishRarity::Common:
		default:
			return FLinearColor::White;
		}
	}

	FString RarityName(EFishRarity Rarity)
	{
		switch (Rarity)
		{
		case EFishRarity::Uncommon:
			return TEXT("Uncommon");
		case EFishRarity::Rare:
			return TEXT("Rare");
		case EFishRarity::Legendary:
			return TEXT("Legendary");
		case EFishRarity::Common:
		default:
			return TEXT("Common");
		}
	}
}

void UCatchScreenWidget::SetFishingComponent(UFishingComponent* InComponent)
{
	FishingComponent = InComponent;
}

void UCatchScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// Never collapse the UUserWidget itself — Collapsed/Hidden stops NativeTick.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

TSharedRef<SWidget> UCatchScreenWidget::RebuildWidget()
{
	TitleText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("FISH LANDED!")))
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center);
	TitleText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 28));

	SpeciesText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center);
	SpeciesText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22));

	LengthText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(0.9f, 0.9f, 0.9f)))
		.Justification(ETextJustify::Center);

	WeightText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(0.9f, 0.9f, 0.9f)))
		.Justification(ETextJustify::Center);

	RarityText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center);
	RarityText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18));

	StatsText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(0.8f, 0.8f, 0.8f)))
		.Justification(ETextJustify::Center);

	HintText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Keep: F / Y button     Release: G / B button")))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f)))
		.Justification(ETextJustify::Center);

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Center)
		[
			SAssignNew(PanelBox, SBox)
			.WidthOverride(420.f)
			.Visibility(EVisibility::Collapsed)
			[
				SNew(SBorder)
				.Padding(FMargin(24.f))
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.7f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						TitleText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
					[
						SpeciesText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						LengthText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						WeightText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
					[
						RarityText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
					[
						StatsText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f)
					[
						HintText.ToSharedRef()
					]
				]
			]
		];
}

void UCatchScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	UFishingComponent* Comp = FishingComponent.Get();
	if (!Comp || !PanelBox.IsValid())
	{
		if (PanelBox.IsValid())
		{
			PanelBox->SetVisibility(EVisibility::Collapsed);
		}
		return;
	}

	if (Comp->GetState() != EFishingState::CatchScreen)
	{
		PanelBox->SetVisibility(EVisibility::Collapsed);
		return;
	}

	PanelBox->SetVisibility(EVisibility::HitTestInvisible);

	const FCaughtFish& Catch = Comp->LastCatch;

	if (SpeciesText.IsValid())
	{
		SpeciesText->SetText(Catch.SpeciesName);
	}

	if (LengthText.IsValid())
	{
		LengthText->SetText(FText::FromString(FString::Printf(TEXT("Length: %.0f cm"), Catch.LengthCm)));
	}

	if (WeightText.IsValid())
	{
		WeightText->SetText(FText::FromString(FString::Printf(TEXT("Weight: %.2f kg"), Catch.WeightKg)));
	}

	if (RarityText.IsValid())
	{
		RarityText->SetText(FText::FromString(CatchScreenWidgetPrivate::RarityName(Catch.Rarity)));
		RarityText->SetColorAndOpacity(FSlateColor(CatchScreenWidgetPrivate::RarityColor(Catch.Rarity)));
	}

	if (StatsText.IsValid())
	{
		StatsText->SetText(FText::FromString(FString::Printf(
			TEXT("Kept: %d   Best: %.0f cm"),
			Comp->KeptCount,
			Comp->BestLengthCm)));
	}
}
