// Pike Hunter - Nordic-dusk fight / cast / command HUD.

#include "Fishing/FishingHUDWidget.h"
#include "Fishing/CatchEffects.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Boats/BoatDock.h"
#include "Boats/BoatRiderComponent.h"
#include "Equipment/EquipmentTypes.h"
#include "Equipment/InventoryComponent.h"
#include "PikeHunterCharacter.h"
#include "UI/PikeUITheme.h"
#include "UI/PikeWidgets.h"
#include "EngineUtils.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

void UFishingHUDWidget::SetFishingComponent(UFishingComponent* InComponent)
{
	FishingComponent = InComponent;
}

void UFishingHUDWidget::TickForTest(float DeltaTime)
{
	NativeTick(FGeometry(), DeltaTime);
}

void UFishingHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	FPikeUITheme::EnsureInitialized();
}

bool UFishingHUDWidget::IsFightHudVisible() const
{
	return FightAppear.IsVisible();
}

void UFishingHUDWidget::ReportHudBounds() const
{
	if (CommandBarBox.IsValid())
	{
		FPikeUITheme::ReportPaintedBounds(CommandBarBox->GetCachedGeometry());
	}
	if (FightRoot.IsValid() && FightAppear.IsVisible())
	{
		FPikeUITheme::ReportPaintedBounds(FightRoot->GetCachedGeometry());
	}
	if (CastPowerBox.IsValid() && CastAppear.IsVisible())
	{
		FPikeUITheme::ReportPaintedBounds(CastPowerBox->GetCachedGeometry());
	}
}

TSharedRef<SWidget> UFishingHUDWidget::RebuildWidget()
{
	FPikeUITheme::EnsureInitialized();

	Key0 = SNew(SPikeKeyCap).Action(SPikeKeyCap::EAction::CastHold);
	Key1 = SNew(SPikeKeyCap).Action(SPikeKeyCap::EAction::Reel);
	Key2 = SNew(SPikeKeyCap).Action(SPikeKeyCap::EAction::PayOut);

	CommandRow = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, FPikeUITheme::Scaled(16.f), 0.f)
		[
			Key0.ToSharedRef()
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, FPikeUITheme::Scaled(16.f), 0.f)
		[
			Key1.ToSharedRef()
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			Key2.ToSharedRef()
		];

	CommandBarBox = SNew(SBox)
		.Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SPikePanel)
			.Padding(FMargin(14.f, 10.f))
			[
				CommandRow.ToSharedRef()
			]
		];

	BoatHintText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
		.Justification(ETextJustify::Center);

	BoatHintBox = SNew(SBox)
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SPikePanel)
			.Padding(FMargin(12.f, 6.f))
			[
				BoatHintText.ToSharedRef()
			]
		];

	CastPowerBar = SNew(SPikeBar)
		.Value(0.f)
		.FillColor(FPikeUITheme::Accent())
		.bGradient(true)
		.GradientEnd(FPikeUITheme::Warning())
		.Thickness(14.f);

	CastPowerText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("0%")))
		.Font(FPikeUITheme::FontNumber(FPikeUITheme::TitlePx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()));

	CastPowerBox = SNew(SBox)
		.WidthOverride(FPikeUITheme::Scaled(360.f))
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SBox).HeightOverride(FPikeUITheme::Scaled(14.f))
				[
					CastPowerBar.ToSharedRef()
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FPikeUITheme::Scaled(12.f), 0.f, 0.f, 0.f)
			[
				CastPowerText.ToSharedRef()
			]
		];

	TensionLabel = SNew(STextBlock)
		.Text(NSLOCTEXT("PikeUI", "Tension", "TENSION"))
		.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
		.Justification(ETextJustify::Center);

	TArray<SPikeBar::FZone> TensionZones;
	TensionZones.Add({0.f, 0.30f, FPikeUITheme::TensionLoose()});
	TensionZones.Add({0.30f, 0.75f, FPikeUITheme::TensionSafe()});
	TensionZones.Add({0.75f, 0.90f, FPikeUITheme::TensionHot()});
	TensionZones.Add({0.90f, 1.0f, FPikeUITheme::TensionCritical()});

	TensionBar = SNew(SPikeBar)
		.Value(0.5f)
		.FillColor(FLinearColor(1.f, 1.f, 1.f, 0.35f))
		.bVertical(true)
		.Thickness(26.f)
		.Zones(TensionZones)
		.bShowMarker(true);

	TensionWarnIcon = SNew(SPikeIcon)
		.Icon(FName(TEXT("bolt")))
		.Size1080(FPikeUITheme::EmphasisPx)
		.Color(FPikeUITheme::Danger())
		;

	LineOutKey = SNew(SPikeKeyCap)
		.Action(SPikeKeyCap::EAction::PayOut)
		.AccentColor(FPikeUITheme::Warning())
		.bPulse(true);

	StaminaIcon = SNew(SPikeIcon)
		.Icon(FName(TEXT("set_meal")))
		.Size1080(FPikeUITheme::BodyPx)
		.Color(FPikeUITheme::Accent());

	StaminaBar = SNew(SPikeBar)
		.Value(1.f)
		.FillColor(FPikeUITheme::Accent())
		.Thickness(10.f);

	DistanceIcon = SNew(SPikeIcon)
		.Icon(FName(TEXT("phishing")))
		.Size1080(FPikeUITheme::EmphasisPx)
		.Color(FPikeUITheme::TextPrimary());

	DistanceText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("0.0 m")))
		.Font(FPikeUITheme::FontNumber(FPikeUITheme::DistancePx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()));

	DistanceBar = SNew(SPikeBar)
		.Value(0.f)
		.FillColor(FPikeUITheme::TextSecondary())
		.Thickness(3.f);

	LeftArrow = SNew(STextBlock)
		.Text(FPikeUITheme::IconGlyph(FName(TEXT("chevron_left"))))
		.Font(FPikeUITheme::FontIcon(64.f))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Warning()))
		.Visibility(EVisibility::Collapsed);

	RightArrow = SNew(STextBlock)
		.Text(FPikeUITheme::IconGlyph(FName(TEXT("chevron_right"))))
		.Font(FPikeUITheme::FontIcon(64.f))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Warning()))
		.Visibility(EVisibility::Collapsed);

	BiteHintText = SNew(STextBlock)
		.Text(NSLOCTEXT("PikeUI", "FishOn", "FISH ON!"))
		.Font(FPikeUITheme::FontHeading(FPikeUITheme::BannerPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Warning()))
		.Justification(ETextJustify::Center);

	BiteHintBox = SNew(SBox)
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(12.f), 0.f)
			[
				SNew(SPikeIcon)
				.Icon(FName(TEXT("phishing")))
				.Size1080(FPikeUITheme::BannerPx)
				.Color(FPikeUITheme::Warning())
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				BiteHintText.ToSharedRef()
			]
		];

	BannerIcon = SNew(SPikeIcon)
		.Icon(FName(TEXT("set_meal")))
		.Size1080(FPikeUITheme::BannerPx)
		.Color(FPikeUITheme::TextPrimary());

	CatchBannerTitle = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontHeading(FPikeUITheme::BannerPx))
		.Justification(ETextJustify::Center)
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()));

	CatchBannerDetail = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontBody(FPikeUITheme::EmphasisPx))
		.Justification(ETextJustify::Center)
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()));

	CatchBannerBox = SNew(SBox)
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(12.f), 0.f)
			[
				BannerIcon.ToSharedRef()
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					CatchBannerTitle.ToSharedRef()
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(4.f), 0.f, 0.f)
				[
					CatchBannerDetail.ToSharedRef()
				]
			]
		];

	const float BottomPad = FPikeUITheme::Scaled(40.f);

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.VAlign(VAlign_Top)
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, FPikeUITheme::Scaled(72.f), 0.f, 0.f))
		[
			CatchBannerBox.ToSharedRef()
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, 0.f, 0.f, FPikeUITheme::Scaled(40.f)))
		[
			BiteHintBox.ToSharedRef()
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Left)
		.Padding(FMargin(FPikeUITheme::Scaled(8.f), 0.f, 0.f, 0.f))
		[
			LeftArrow.ToSharedRef()
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Right)
		.Padding(FMargin(0.f, 0.f, FPikeUITheme::Scaled(8.f), 0.f))
		[
			RightArrow.ToSharedRef()
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Right)
		.Padding(FMargin(0.f, 0.f, FPikeUITheme::Scaled(36.f), 0.f))
		[
			SAssignNew(FightRoot, SBox)
			.Visibility(EVisibility::Collapsed)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					TensionLabel.ToSharedRef()
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, FPikeUITheme::Scaled(6.f), 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(FPikeUITheme::Scaled(26.f))
						.HeightOverride(FPikeUITheme::Scaled(300.f))
						[
							TensionBar.ToSharedRef()
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(FPikeUITheme::Scaled(6.f), 0.f, 0.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							TensionWarnIcon.ToSharedRef()
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(8.f), 0.f, 0.f)
						[
							LineOutKey.ToSharedRef()
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(12.f), 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(8.f), 0.f)
					[
						StaminaIcon.ToSharedRef()
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox)
						.WidthOverride(FPikeUITheme::Scaled(220.f))
						.HeightOverride(FPikeUITheme::Scaled(10.f))
						[
							StaminaBar.ToSharedRef()
						]
					]
				]
			]
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Bottom)
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, 0.f, 0.f, BottomPad + FPikeUITheme::Scaled(70.f)))
		[
			SAssignNew(DistanceBox, SBox)
			.Visibility(EVisibility::Collapsed)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(8.f), 0.f)
					[
						DistanceIcon.ToSharedRef()
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						DistanceText.ToSharedRef()
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, FPikeUITheme::Scaled(4.f), 0.f, 0.f)
				[
					SNew(SBox)
					.WidthOverride(FPikeUITheme::Scaled(180.f))
					.HeightOverride(FPikeUITheme::Scaled(3.f))
					[
						DistanceBar.ToSharedRef()
					]
				]
			]
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Bottom)
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, 0.f, 0.f, BottomPad + FPikeUITheme::Scaled(56.f)))
		[
			CastPowerBox.ToSharedRef()
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Bottom)
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, 0.f, 0.f, BottomPad + FPikeUITheme::Scaled(52.f)))
		[
			BoatHintBox.ToSharedRef()
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Bottom)
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, 0.f, 0.f, BottomPad))
		[
			CommandBarBox.ToSharedRef()
		];
}

void UFishingHUDWidget::RebuildCommandPrompts(UFishingComponent* Comp)
{
	if (!Key0.IsValid() || !Key1.IsValid() || !Key2.IsValid() || !CommandBarBox.IsValid())
	{
		return;
	}

	APikeHunterCharacter* Char = Comp ? Cast<APikeHunterCharacter>(Comp->GetOwner()) : nullptr;
	UInventoryComponent* Inv = Char ? Char->FindComponentByClass<UInventoryComponent>() : nullptr;
	UBoatRiderComponent* Rider = Char ? Char->FindComponentByClass<UBoatRiderComponent>() : nullptr;

	if (Inv && Inv->IsMenuOpen())
	{
		CommandBarBox->SetVisibility(EVisibility::Collapsed);
		LastPromptSignature = -1;
		return;
	}

	const EFishingState State = Comp ? Comp->GetState() : EFishingState::Idle;
	bool bOnBoat = Rider && Rider->IsOnBoat();
	bool bNearDock = Rider && Rider->IsNearDock();
	bool bHasBoat = false;
	if (Char && Inv && !bOnBoat)
	{
		bHasBoat = Inv->GetEquippedBoatDef() != nullptr;
	}

	enum class EPromptSet : uint8 { Idle, IdleBoat, Bite, Fight, BoatLeave, None };
	EPromptSet Set = EPromptSet::Idle;
	if (State == EFishingState::FishBiting)
	{
		Set = EPromptSet::Bite;
	}
	else if (State == EFishingState::Fighting)
	{
		Set = EPromptSet::Fight;
	}
	else if (State == EFishingState::CatchScreen)
	{
		// Decisions live on the catch card — hide command bar.
		Set = EPromptSet::None;
	}
	else if (bOnBoat)
	{
		Set = EPromptSet::BoatLeave;
	}
	else if (State == EFishingState::Charging)
	{
		Set = EPromptSet::None; // cast power bar replaces prompt
	}
	else if (State == EFishingState::Idle || State == EFishingState::LureLanded)
	{
		Set = (bNearDock && bHasBoat) ? EPromptSet::IdleBoat : EPromptSet::Idle;
	}
	else if (State == EFishingState::LureInWater || State == EFishingState::LureInFlight)
	{
		Set = EPromptSet::None;
	}
	else
	{
		Set = EPromptSet::None;
	}

	const int32 Sig = static_cast<int32>(Set) * 10
		+ (bNearDock ? 2 : 0)
		+ (FPikeUITheme::PrefersGamepad() ? 1 : 0);
	if (Sig == LastPromptSignature && Set != EPromptSet::Fight)
	{
		Key0->TickLocal(0.f);
		Key1->TickLocal(0.f);
		Key2->TickLocal(0.f);
		return;
	}
	LastPromptSignature = Sig;

	auto ShowN = [&](int32 N)
	{
		Key0->SetVisibility(N > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		Key1->SetVisibility(N > 1 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		Key2->SetVisibility(N > 2 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		CommandBarBox->SetVisibility(N > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	};

	switch (Set)
	{
	case EPromptSet::Idle:
		Key0->SetAction(SPikeKeyCap::EAction::CastHold);
		Key0->SetAccent(FPikeUITheme::TextPrimary());
		Key0->SetPulse(false);
		Key1->SetCustom(
			NSLOCTEXT("PikeUI", "Key_Tab", "Tab"),
			NSLOCTEXT("PikeUI", "Act_Menu", "Menu"));
		Key1->SetAccent(FPikeUITheme::TextSecondary());
		Key1->SetPulse(false);
		ShowN(2);
		break;
	case EPromptSet::IdleBoat:
		Key0->SetAction(SPikeKeyCap::EAction::CastHold);
		Key0->SetAccent(FPikeUITheme::TextPrimary());
		Key0->SetPulse(false);
		Key1->SetCustom(
			NSLOCTEXT("PikeUI", "Key_Tab", "Tab"),
			NSLOCTEXT("PikeUI", "Act_Menu", "Menu"));
		Key1->SetAccent(FPikeUITheme::TextSecondary());
		Key1->SetPulse(false);
		Key2->SetAction(SPikeKeyCap::EAction::BoardBoat);
		Key2->SetAccent(FPikeUITheme::TextPrimary());
		Key2->SetPulse(false);
		ShowN(3);
		break;
	case EPromptSet::Bite:
		Key0->SetAction(SPikeKeyCap::EAction::Hook);
		Key0->SetAccent(FPikeUITheme::Warning());
		Key0->SetPulse(true);
		ShowN(1);
		break;
	case EPromptSet::Fight:
		Key0->SetAction(SPikeKeyCap::EAction::Reel);
		Key0->SetAccent(FPikeUITheme::TextPrimary());
		Key0->SetPulse(false);
		Key1->SetAction(SPikeKeyCap::EAction::PayOut);
		Key1->SetAccent(FPikeUITheme::TextPrimary());
		Key1->SetPulse(false);
		Key2->SetAction(SPikeKeyCap::EAction::Counter);
		Key2->SetAccent(FPikeUITheme::TextPrimary());
		Key2->SetPulse(false);
		ShowN(3);
		break;
	case EPromptSet::BoatLeave:
		Key0->SetAction(SPikeKeyCap::EAction::LeaveBoat);
		Key0->SetAccent(FPikeUITheme::TextPrimary());
		Key0->SetPulse(false);
		ShowN(1);
		break;
	default:
		ShowN(0);
		break;
	}

	Key0->TickLocal(0.f);
	Key1->TickLocal(0.f);
	Key2->TickLocal(0.f);
}

void UFishingHUDWidget::UpdateBoatHint(UFishingComponent* Comp)
{
	if (!BoatHintBox.IsValid() || !BoatHintText.IsValid())
	{
		return;
	}

	APikeHunterCharacter* Char = Comp ? Cast<APikeHunterCharacter>(Comp->GetOwner()) : nullptr;
	UBoatRiderComponent* Rider = Char ? Char->FindComponentByClass<UBoatRiderComponent>() : nullptr;
	const FText Hint = Rider ? Rider->GetBoatUxHintText() : FText::GetEmpty();
	if (Hint.IsEmpty())
	{
		BoatHintBox->SetVisibility(EVisibility::Collapsed);
		return;
	}

	BoatHintText->SetText(Hint);
	BoatHintBox->SetVisibility(EVisibility::HitTestInvisible);
}

void UFishingHUDWidget::UpdateCastPower(UFishingComponent* Comp, float DeltaTime)
{
	if (!CastPowerBox.IsValid() || !CastPowerBar.IsValid() || !CastPowerText.IsValid())
	{
		return;
	}

	const bool bCharging = Comp && Comp->GetState() == EFishingState::Charging;
	if (bCharging)
	{
		CastAppear.Show();
		CastFadeOut = 0.f;
		LastCastPower = Comp->GetCastPower01();
	}
	else if (CastAppear.IsVisible() || CastAppear.Target > 0.f)
	{
		if (CastFadeOut <= 0.f)
		{
			CastFadeOut = 0.2f;
		}
		CastFadeOut -= DeltaTime;
		if (CastFadeOut <= 0.f)
		{
			CastAppear.Hide();
		}
	}

	const float A = CastAppear.Tick(DeltaTime);
	if (A <= 0.01f)
	{
		CastPowerBox->SetVisibility(EVisibility::Collapsed);
		return;
	}
	CastPowerBox->SetVisibility(EVisibility::HitTestInvisible);
	CastPowerBox->SetRenderOpacity(A);

	const float Power = bCharging ? Comp->GetCastPower01() : LastCastPower;
	CastPowerBar->SetValue(Power);
	CastPowerText->SetText(FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Power * 100.f))));
}

void UFishingHUDWidget::UpdateFightVisuals(UFishingComponent* Comp, float DeltaTime)
{
	const bool bFighting = Comp && Comp->GetState() == EFishingState::Fighting;
	if (bFighting)
	{
		FightAppear.Show();
		FightHideElapsed = 0.f;
		bFightWasVisible = true;
	}
	else if (bFightWasVisible)
	{
		FightAppear.Hide();
		FightHideElapsed += DeltaTime;
		if (!FightAppear.IsVisible())
		{
			bFightWasVisible = false;
		}
	}

	const float A = FightAppear.Tick(DeltaTime);
	const bool bShow = A > 0.01f;

	if (FightRoot.IsValid())
	{
		FightRoot->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		FightRoot->SetRenderOpacity(A);
	}

	if (DistanceBox.IsValid())
	{
		DistanceBox->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		DistanceBox->SetRenderOpacity(A);
	}
	if (!bShow || !Comp)
	{
		if (LeftArrow.IsValid())
		{
			LeftArrow->SetVisibility(EVisibility::Collapsed);
		}
		if (RightArrow.IsValid())
		{
			RightArrow->SetVisibility(EVisibility::Collapsed);
		}
		return;
	}

	const float Tension = FMath::Clamp(Comp->FightTension, 0.f, 1.f);
	if (TensionBar.IsValid())
	{
		TensionBar->SetValue(Tension);
	}

	const bool bWarn = Comp->bFightWarning || Tension > 0.85f;
	if (TensionWarnIcon.IsValid())
	{
		if (bWarn)
		{
			const float Pulse = TensionPulse.Tick(DeltaTime);
			FLinearColor C = FPikeUITheme::Danger();
			C.A = 0.45f + 0.55f * Pulse;
			TensionWarnIcon->SetColor(C);
			TensionWarnIcon->SetVisibility(EVisibility::HitTestInvisible);
		}
		else
		{
			TensionWarnIcon->SetVisibility(EVisibility::Collapsed);
		}
	}

	if (LineOutKey.IsValid())
	{
		const bool bLineOut = Comp->bLineOutHeld;
		LineOutKey->SetVisibility(bLineOut ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		LineOutKey->SetPulse(bLineOut);
		LineOutKey->TickLocal(DeltaTime);
	}

	if (StaminaBar.IsValid())
	{
		StaminaBar->SetValue(FMath::Clamp(Comp->FightStamina, 0.f, 1.f));
	}

	const float DistM = Comp->GetFightDistanceCm() / 100.f;
	if (DistanceText.IsValid())
	{
		DistanceText->SetText(FText::FromString(FString::Printf(TEXT("%.1f m"), DistM)));
	}
	if (DistanceBar.IsValid())
	{
		// Closer to shore = fuller
		DistanceBar->SetValue(FMath::Clamp(1.f - Comp->FightDistanceAlpha, 0.f, 1.f));
	}

	// Side arrows
	const bool bModern = Comp->bFightModern;
	if (bModern && LeftArrow.IsValid() && RightArrow.IsValid())
	{
		const bool bLeft = Comp->FightFishSide < 0.f;
		const float Side = Comp->GetSidePressureAxis();
		const bool bCorrect = (Side * Comp->FightFishSide) < -0.15f;
		FLinearColor Col = bCorrect ? FPikeUITheme::Accent() : FPikeUITheme::Warning();
		const float Pulse = TensionPulse.Peek();
		Col.A = bCorrect ? 0.55f : (0.55f + 0.45f * Pulse);
		const float Scale = bCorrect ? 0.7f : 1.f;

		LeftArrow->SetVisibility(bLeft ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		RightArrow->SetVisibility(bLeft ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
		LeftArrow->SetColorAndOpacity(FSlateColor(Col));
		RightArrow->SetColorAndOpacity(FSlateColor(Col));
		LeftArrow->SetRenderTransform(FSlateRenderTransform(Scale));
		RightArrow->SetRenderTransform(FSlateRenderTransform(Scale));
		LeftArrow->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		RightArrow->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	}
	else
	{
		LeftArrow->SetVisibility(EVisibility::Collapsed);
		RightArrow->SetVisibility(EVisibility::Collapsed);
	}
}

void UFishingHUDWidget::UpdateBanners(float DeltaTime)
{
	UFishingComponent* Comp = FishingComponent.Get();
	UCatchEffectsComponent* Fx = nullptr;
	if (Comp)
	{
		if (APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(Comp->GetOwner()))
		{
			Fx = Char->GetCatchEffects();
		}
	}

	// Bite / FISH ON uses CatchEffects bite hint, but command bar already shows Hook!.
	// Keep a soft centered FISH ON while biting.
	const bool bBite = Fx && Fx->IsBiteHintVisible();
	if (BiteHintBox.IsValid())
	{
		BiteHintBox->SetVisibility(bBite ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		if (bBite && BiteHintText.IsValid())
		{
			const float Pulse = BitePulse.Tick(DeltaTime);
			FLinearColor C = FPikeUITheme::Warning();
			C.A = 0.65f + 0.35f * Pulse;
			BiteHintText->SetColorAndOpacity(FSlateColor(C));
		}
	}

	const bool bBanner = Fx && Fx->GetBanner().bVisible;
	if (bBanner && !bBannerWasVisible)
	{
		BannerAppear.HideImmediate();
		BannerAppear.Show();
	}
	bBannerWasVisible = bBanner;
	if (!bBanner)
	{
		BannerAppear.Hide();
	}

	const float A = BannerAppear.Tick(DeltaTime);
	if (CatchBannerBox.IsValid())
	{
		if (A <= 0.01f || !bBanner)
		{
			CatchBannerBox->SetVisibility(EVisibility::Collapsed);
		}
		else
		{
			const FCatchBannerState& Banner = Fx->GetBanner();
			CatchBannerTitle->SetText(Banner.Title);
			CatchBannerTitle->SetColorAndOpacity(FSlateColor(Banner.Color));
			CatchBannerDetail->SetText(Banner.Detail);
			CatchBannerDetail->SetColorAndOpacity(FSlateColor(Banner.Color));

			FName Icon = FName(TEXT("set_meal"));
			if (Banner.Title.EqualTo(NSLOCTEXT("FishingHUD", "FishEscaped", "Fish escaped")))
			{
				Icon = FName(TEXT("phishing"));
			}
			else if (Banner.Title.EqualTo(NSLOCTEXT("FishingHUD", "LineSnapped", "Line snapped")))
			{
				Icon = FName(TEXT("bolt"));
			}
			else if (Banner.Title.EqualTo(NSLOCTEXT("FishingHUD", "CaughtTitle", "CAUGHT!")))
			{
				Icon = FName(TEXT("set_meal"));
			}
			if (BannerIcon.IsValid())
			{
				BannerIcon->SetIcon(Icon);
				BannerIcon->SetColor(Banner.Color);
			}

			CatchBannerBox->SetVisibility(EVisibility::HitTestInvisible);
			CatchBannerBox->SetRenderOpacity(A);
			CatchBannerBox->SetRenderTransform(FSlateRenderTransform(BannerAppear.Scale()));
			CatchBannerBox->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		}
	}
}

void UFishingHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	FPikeUITheme::EnsureInitialized();

	if (APlayerController* PC = GetOwningPlayer())
	{
		FPikeUITheme::UpdateInputDeviceFromController(PC);
	}

	UFishingComponent* Comp = FishingComponent.Get();
	RebuildCommandPrompts(Comp);
	UpdateBoatHint(Comp);
	UpdateCastPower(Comp, InDeltaTime);
	UpdateFightVisuals(Comp, InDeltaTime);
	UpdateBanners(InDeltaTime);

	if (Key0.IsValid())
	{
		Key0->TickLocal(InDeltaTime);
	}
	if (Key1.IsValid())
	{
		Key1->TickLocal(InDeltaTime);
	}
	if (Key2.IsValid())
	{
		Key2->TickLocal(InDeltaTime);
	}
}
