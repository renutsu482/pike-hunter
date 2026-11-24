// Pike Hunter - C++-only fight HUD.

#include "Fishing/FishingHUDWidget.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"

void UFishingHUDWidget::SetFishingComponent(UFishingComponent* InComponent)
{
	FishingComponent = InComponent;
}

void UFishingHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// Never collapse the UUserWidget itself — Collapsed/Hidden stops NativeTick.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

TSharedRef<SWidget> UFishingHUDWidget::RebuildWidget()
{
	TensionBar = SNew(SProgressBar)
		.Percent(0.f)
		.FillColorAndOpacity(FSlateColor(FLinearColor::Green));

	StaminaBar = SNew(SProgressBar)
		.Percent(1.f)
		.FillColorAndOpacity(FSlateColor(FLinearColor(0.2f, 0.6f, 1.f)));

	DistanceBar = SNew(SProgressBar)
		.Percent(0.f)
		.FillColorAndOpacity(FSlateColor(FLinearColor(0.9f, 0.85f, 0.2f)));

	DragText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Drag: 55%")))
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center);

	HintText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Reel: hold R / Face Button Left   Drag: E/Q or Mouse Wheel / D-pad")))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f)))
		.Justification(ETextJustify::Center);

	ResultText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center)
		.Visibility(EVisibility::Collapsed);

	ResultText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 28));

	const auto MakeLabeledBar = [](const FString& Label, const TSharedPtr<SProgressBar>& Bar) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SBox)
				.HeightOverride(14.f)
				[
					Bar.ToSharedRef()
				]
			];
	};

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.VAlign(VAlign_Bottom)
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, 0.f, 0.f, 48.f))
		[
			SAssignNew(PanelBox, SBox)
			.WidthOverride(420.f)
			.Visibility(EVisibility::Collapsed)
			[
				SNew(SBorder)
				.Padding(FMargin(16.f))
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.55f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						ResultText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeLabeledBar(TEXT("Tension"), TensionBar)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeLabeledBar(TEXT("Stamina"), StaminaBar)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeLabeledBar(TEXT("Distance (closer = fuller)"), DistanceBar)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
					[
						DragText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						HintText.ToSharedRef()
					]
				]
			]
		];
}

void UFishingHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	UFishingComponent* Comp = FishingComponent.Get();
	if (!Comp || !TensionBar.IsValid() || !PanelBox.IsValid())
	{
		if (PanelBox.IsValid())
		{
			PanelBox->SetVisibility(EVisibility::Collapsed);
		}
		return;
	}

	const EFishingState State = Comp->GetState();
	const bool bFighting = State == EFishingState::Fighting;
	const bool bResult =
		State == EFishingState::LineBroken
		|| State == EFishingState::FishLost;

	// CatchScreen has its own widget; hide fight bars there.
	if (!bFighting && !bResult)
	{
		PanelBox->SetVisibility(EVisibility::Collapsed);
		return;
	}

	PanelBox->SetVisibility(EVisibility::HitTestInvisible);

	const float Tension = Comp->FightTension;
	TensionBar->SetPercent(FMath::Clamp(Tension, 0.f, 1.f));
	FLinearColor TensionColor = FLinearColor::Green;
	if (Tension > 0.9f)
	{
		TensionColor = FLinearColor::Red;
	}
	else if (Tension > 0.6f)
	{
		TensionColor = FLinearColor(1.f, 0.85f, 0.1f);
	}
	TensionBar->SetFillColorAndOpacity(FSlateColor(TensionColor));

	StaminaBar->SetPercent(FMath::Clamp(Comp->FightStamina, 0.f, 1.f));
	DistanceBar->SetPercent(FMath::Clamp(1.f - Comp->FightDistanceAlpha, 0.f, 1.f));

	if (DragText.IsValid())
	{
		DragText->SetText(FText::FromString(FString::Printf(TEXT("Drag: %.0f%%"), Comp->DragSetting * 100.f)));
	}

	if (ResultText.IsValid())
	{
		if (bResult)
		{
			FText Banner = Comp->LastFightResultBanner;
			if (Banner.IsEmpty())
			{
				switch (State)
				{
				case EFishingState::LineBroken:
					Banner = NSLOCTEXT("FishingHUD", "LineBroke", "LINE BROKE!");
					break;
				case EFishingState::FishLost:
					Banner = NSLOCTEXT("FishingHUD", "FishLost", "FISH LOST!");
					break;
				default:
					break;
				}
			}
			ResultText->SetText(Banner);
			ResultText->SetVisibility(EVisibility::Visible);
		}
		else
		{
			ResultText->SetText(FText::GetEmpty());
			ResultText->SetVisibility(EVisibility::Collapsed);
		}
	}
}
