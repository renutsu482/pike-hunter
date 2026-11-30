// Pike Hunter - C++-only catch screen.

#include "Fishing/CatchScreenWidget.h"
#include "Fishing/FishData.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Progression/PlayerProfileComponent.h"
#include "Progression/ProgressionData.h"
#include "GameFramework/Actor.h"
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
	// CAUGHT! lives on the fight HUD banner above this panel — avoid duplicate titles.
	TitleText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center)
		.Visibility(EVisibility::Collapsed);
	TitleText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 28));

	SpeciesText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center);
	SpeciesText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22));

	NewSpeciesText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("NEW SPECIES!")))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.35f, 1.f, 0.55f)))
		.Justification(ETextJustify::Center);
	NewSpeciesText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 16));

	PersonalBestText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("PERSONAL BEST!")))
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.85f, 0.25f)))
		.Justification(ETextJustify::Center);
	PersonalBestText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 16));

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

	SellText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.9f, 0.35f)))
		.Justification(ETextJustify::Center);

	TrophyText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.85f, 1.f)))
		.Justification(ETextJustify::Center);

	ReleaseText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.95f, 0.75f)))
		.Justification(ETextJustify::Center);

	HintText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Sell: F / Y     Trophy: T / X     Release: G / B")))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f)))
		.Justification(ETextJustify::Center);

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Center)
		[
			SAssignNew(PanelBox, SBox)
			.WidthOverride(460.f)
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
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
					[
						NewSpeciesText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
					[
						PersonalBestText.ToSharedRef()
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
						SellText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						TrophyText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						ReleaseText.ToSharedRef()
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

	if (NewSpeciesText.IsValid())
	{
		NewSpeciesText->SetVisibility(Catch.bFirstOfSpecies ? EVisibility::Visible : EVisibility::Collapsed);
	}

	if (PersonalBestText.IsValid())
	{
		PersonalBestText->SetVisibility(Catch.bPersonalBest ? EVisibility::Visible : EVisibility::Collapsed);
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

	const UFishData* FishData = nullptr;
	if (const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get())
	{
		FishData = Catalog->Find(Catch.SpeciesId);
	}
	if (!FishData)
	{
		FishData = Comp->FishData ? Comp->FishData.Get() : GetDefault<UFishData>();
	}
	UPlayerProfileComponent* Profile = nullptr;
	if (AActor* Owner = Comp->GetOwner())
	{
		Profile = Owner->FindComponentByClass<UPlayerProfileComponent>();
	}

	const UProgressionData* Prog = Profile
		? Profile->ResolveProgressionData()
		: GetDefault<UProgressionData>();

	const int32 BaseXp = (FishData) ? UPlayerProfileComponent::ComputeXp(Catch, *FishData) : 0;
	const float FeaturedMult = Profile ? Profile->GetFeaturedSellMultiplier(Catch.SpeciesId) : 1.f;
	const int32 SellCoins = (FishData)
		? UPlayerProfileComponent::ComputeSalePrice(Catch, *FishData, FeaturedMult)
		: 0;
	const int32 SellXp = Prog ? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->SellXpFactor) : BaseXp;
	const int32 TrophyXp = Prog ? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->TrophyXpFactor) : BaseXp;
	const int32 ReleaseXp = Prog ? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->ReleaseXpFactor) : BaseXp;
	const int32 TrophyCount = Profile ? Profile->Trophies.Num() : 0;
	const int32 TrophyCap = Prog ? Prog->TrophyCapacity : 0;

	if (SellText.IsValid())
	{
		if (FeaturedMult > 1.f + KINDA_SMALL_NUMBER)
		{
			SellText->SetText(FText::Format(
				NSLOCTEXT("CatchScreen", "SellFeatured", "Sell: {0} coins  (+{1} XP)  Featured +25%"),
				FText::AsNumber(SellCoins),
				FText::AsNumber(SellXp)));
		}
		else
		{
			SellText->SetText(FText::FromString(FString::Printf(
				TEXT("Sell: %d coins  (+%d XP)"), SellCoins, SellXp)));
		}
	}

	if (TrophyText.IsValid())
	{
		TrophyText->SetText(FText::FromString(FString::Printf(
			TEXT("Trophy: +%d XP  (%d/%d)"), TrophyXp, TrophyCount, TrophyCap)));
	}

	if (ReleaseText.IsValid())
	{
		ReleaseText->SetText(FText::FromString(FString::Printf(
			TEXT("Release: +%d XP"), ReleaseXp)));
	}
}
