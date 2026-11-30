// Pike Hunter - C++-only fight HUD.

#include "Fishing/FishingHUDWidget.h"
#include "Fishing/CatchEffects.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "PikeHunterCharacter.h"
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

	CastPowerBar = SNew(SProgressBar)
		.Percent(0.f)
		.FillColorAndOpacity(FSlateColor(FLinearColor(0.3f, 0.9f, 0.4f)));

	DragText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Drag: auto")))
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 16))
		.Justification(ETextJustify::Center);

	DirectionText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.95f, 0.4f)))
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22))
		.Justification(ETextJustify::Center);

	HintText = SNew(STextBlock)
		.Text(NSLOCTEXT("FishingHUD", "ModernHint", "Hold LMB: reel   RMB: pay out   A/D: counter"))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.9f, 0.9f, 0.9f)))
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 14))
		.Justification(ETextJustify::Center);

	CastPowerText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Cast power: 0%")))
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18))
		.Justification(ETextJustify::Center);

	ResultText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Justification(ETextJustify::Center)
		.Visibility(EVisibility::Collapsed);

	ResultText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 28));

	BiteHintText = SNew(STextBlock)
		.Text(NSLOCTEXT("FishingHUD", "HookNow", "! Hook now! (Left click)"))
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.15f, 0.1f)))
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 26))
		.Justification(ETextJustify::Center);

	BiteHintBox = SNew(SBox)
		.Visibility(EVisibility::Collapsed)
		[
			BiteHintText.ToSharedRef()
		];

	CatchBannerTitle = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 42))
		.Justification(ETextJustify::Center);

	CatchBannerDetail = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22))
		.Justification(ETextJustify::Center);

	CatchBannerBox = SNew(SBox)
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
			[
				CatchBannerTitle.ToSharedRef()
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
			[
				CatchBannerDetail.ToSharedRef()
			]
		];

	const auto MakeLabeledBar = [](const FString& Label, const TSharedPtr<SProgressBar>& Bar) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 14))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SBox)
				.HeightOverride(16.f)
				[
					Bar.ToSharedRef()
				]
			];
	};

	FightBarsBox = SNew(SBox)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeLabeledBar(TEXT("Tension  [====safe====]"), TensionBar)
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
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
			[
				DirectionText.ToSharedRef()
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
			[
				HintText.ToSharedRef()
			]
		];

	CastPowerBox = SNew(SBox)
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
			[
				CastPowerText.ToSharedRef()
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox)
				.HeightOverride(18.f)
				[
					CastPowerBar.ToSharedRef()
				]
			]
		];

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, 0.f, 0.f, 160.f))
		[
			CatchBannerBox.ToSharedRef()
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, 0.f, 0.f, 40.f))
		[
			BiteHintBox.ToSharedRef()
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Bottom)
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, 0.f, 0.f, 48.f))
		[
			SAssignNew(PanelBox, SBox)
			.WidthOverride(460.f)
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
						CastPowerBox.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						FightBarsBox.ToSharedRef()
					]
				]
			]
		];
}

void UFishingHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	UFishingComponent* Comp = FishingComponent.Get();
	UCatchEffectsComponent* Fx = nullptr;
	if (Comp)
	{
		if (APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(Comp->GetOwner()))
		{
			Fx = Char->GetCatchEffects();
		}
	}

	if (BiteHintBox.IsValid() && BiteHintText.IsValid())
	{
		const bool bShowBite = Fx && Fx->IsBiteHintVisible();
		BiteHintBox->SetVisibility(bShowBite ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}

	if (CatchBannerBox.IsValid() && CatchBannerTitle.IsValid() && CatchBannerDetail.IsValid())
	{
		if (Fx && Fx->GetBanner().bVisible)
		{
			const FCatchBannerState& Banner = Fx->GetBanner();
			CatchBannerTitle->SetText(Banner.Title);
			CatchBannerTitle->SetColorAndOpacity(FSlateColor(Banner.Color));
			CatchBannerDetail->SetText(Banner.Detail);
			CatchBannerDetail->SetColorAndOpacity(FSlateColor(Banner.Color));
			CatchBannerBox->SetVisibility(EVisibility::HitTestInvisible);
		}
		else
		{
			CatchBannerBox->SetVisibility(EVisibility::Collapsed);
		}
	}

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
	const bool bCharging = State == EFishingState::Charging;
	const bool bResult =
		State == EFishingState::LineBroken
		|| State == EFishingState::FishLost;

	if (!bFighting && !bResult && !bCharging)
	{
		PanelBox->SetVisibility(EVisibility::Collapsed);
		return;
	}

	PanelBox->SetVisibility(EVisibility::HitTestInvisible);

	if (CastPowerBox.IsValid())
	{
		CastPowerBox->SetVisibility(bCharging ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
	if (FightBarsBox.IsValid())
	{
		FightBarsBox->SetVisibility((bFighting || bResult) ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}

	if (bCharging && CastPowerBar.IsValid() && CastPowerText.IsValid())
	{
		const float Power = Comp->GetCastPower01();
		CastPowerBar->SetPercent(FMath::Clamp(Power, 0.f, 1.f));
		CastPowerText->SetText(FText::Format(
			NSLOCTEXT("FishingHUD", "CastPowerFmt", "Cast power: {0}%"),
			FText::AsNumber(FMath::RoundToInt(Power * 100.f))));
	}

	if (!bFighting && !bResult)
	{
		if (ResultText.IsValid())
		{
			ResultText->SetVisibility(EVisibility::Collapsed);
		}
		return;
	}

	const float Tension = Comp->FightTension;
	TensionBar->SetPercent(FMath::Clamp(Tension, 0.f, 1.f));
	FLinearColor TensionColor = FLinearColor::Green;
	if (Comp->bFightWarning || Tension > 0.9f)
	{
		TensionColor = FLinearColor::Red;
	}
	else if (Comp->bFightInSafeZone)
	{
		TensionColor = FLinearColor(0.25f, 0.95f, 0.35f);
	}
	else if (Tension > 0.75f || Tension < 0.30f)
	{
		TensionColor = FLinearColor(1.f, 0.85f, 0.1f);
	}
	TensionBar->SetFillColorAndOpacity(FSlateColor(TensionColor));

	StaminaBar->SetPercent(FMath::Clamp(Comp->FightStamina, 0.f, 1.f));
	DistanceBar->SetPercent(FMath::Clamp(1.f - Comp->FightDistanceAlpha, 0.f, 1.f));

	if (DragText.IsValid())
	{
		if (Comp->bFightModern)
		{
			FString Status = TEXT("Drag: auto");
			if (Comp->bLineOutHeld)
			{
				Status = TEXT("Paying out line");
			}
			else if (Comp->bReelHeld)
			{
				Status = TEXT("Reeling");
			}
			if (Comp->bFightInSafeZone)
			{
				Status += TEXT("  |  SAFE ZONE");
			}
			DragText->SetText(FText::FromString(Status));
		}
		else
		{
			DragText->SetText(FText::FromString(FString::Printf(TEXT("Drag: %.0f%%"), Comp->DragSetting * 100.f)));
		}
	}

	if (DirectionText.IsValid())
	{
		if (Comp->bFightModern && bFighting)
		{
			const TCHAR* Arrow = (Comp->FightFishSide < 0.f) ? TEXT("<  FISH  <") : TEXT(">  FISH  >");
			DirectionText->SetText(FText::FromString(Arrow));
			DirectionText->SetVisibility(EVisibility::Visible);
		}
		else
		{
			DirectionText->SetVisibility(EVisibility::Collapsed);
		}
	}

	if (HintText.IsValid())
	{
		if (Comp->bFightModern)
		{
			HintText->SetText(NSLOCTEXT("FishingHUD", "ModernHint", "Hold LMB: reel   RMB: pay out   A/D: counter"));
		}
		else
		{
			HintText->SetText(FText::FromString(TEXT("Reel: hold R   Drag: E/Q or Mouse Wheel / D-pad")));
		}
	}

	if (ResultText.IsValid())
	{
		// Large catch/loss banners live in CatchBannerBox; keep fight ResultText collapsed.
		ResultText->SetText(FText::GetEmpty());
		ResultText->SetVisibility(EVisibility::Collapsed);
	}
}
