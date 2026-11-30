// Pike Hunter - Nordic-dusk profile / world HUD.

#include "Progression/ProfileHUDWidget.h"
#include "Progression/PlayerProfileComponent.h"
#include "Boats/BoatRiderComponent.h"
#include "Competition/TournamentManager.h"
#include "Fishing/FishActivity.h"
#include "Fishing/FishingComponent.h"
#include "UI/PikeUITheme.h"
#include "UI/PikeWidgets.h"
#include "Weather/TimeWeatherSubsystem.h"
#include "Weather/WeatherCatalog.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

void UProfileHUDWidget::BindDelegates()
{
	if (bBoundDelegates || !ProfileComponent.IsValid())
	{
		return;
	}
	ProfileComponent->OnLevelUp.AddDynamic(this, &UProfileHUDWidget::HandleLevelUp);
	ProfileComponent->OnProfileSaved.AddDynamic(this, &UProfileHUDWidget::HandleProfileSaved);
	bBoundDelegates = true;
}

void UProfileHUDWidget::UnbindDelegates()
{
	if (!bBoundDelegates || !ProfileComponent.IsValid())
	{
		bBoundDelegates = false;
		return;
	}
	ProfileComponent->OnLevelUp.RemoveDynamic(this, &UProfileHUDWidget::HandleLevelUp);
	ProfileComponent->OnProfileSaved.RemoveDynamic(this, &UProfileHUDWidget::HandleProfileSaved);
	bBoundDelegates = false;
}

void UProfileHUDWidget::SetProfileComponent(UPlayerProfileComponent* InComponent)
{
	UnbindDelegates();
	ProfileComponent = InComponent;
	BindDelegates();
	LastSeenMoney = -1;
	LastSeenXp = -1;
}

void UProfileHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	FPikeUITheme::EnsureInitialized();
	BindDelegates();
}

void UProfileHUDWidget::NativeDestruct()
{
	UnbindDelegates();
	Super::NativeDestruct();
}

void UProfileHUDWidget::HandleLevelUp(int32 NewLevel)
{
	LevelUpSecondsRemaining = 3.f;
	if (LevelUpText.IsValid())
	{
		LevelUpText->SetText(FText::Format(
			NSLOCTEXT("PikeUI", "LevelUpFmt", "LEVEL UP! {0}"),
			FText::AsNumber(NewLevel)));
		LevelUpText->SetVisibility(EVisibility::Visible);
	}
}

void UProfileHUDWidget::HandleProfileSaved()
{
	SavedSecondsRemaining = 1.5f;
	if (SavedText.IsValid())
	{
		SavedText->SetVisibility(EVisibility::Visible);
	}
}

void UProfileHUDWidget::ShowTransientMessage(const FText& Message)
{
	TransientMessageSecondsRemaining = 4.f;
	if (TransientMessageText.IsValid())
	{
		TransientMessageText->SetText(Message);
		TransientMessageText->SetVisibility(EVisibility::Visible);
	}
}

void UProfileHUDWidget::DebugTriggerCoinGain(int32 Delta)
{
	// Visual-only: animate the counter and +N flyout without desyncing from Profile->Money.
	const int32 From = (LastSeenMoney >= 0) ? LastSeenMoney : 0;
	CoinCount.Kick(From, From + FMath::Max(0, Delta), 0.6f);
	CoinDeltaSeconds = 0.9f;
	CoinDeltaOffsetY = 0.f;
	if (CoinDeltaText.IsValid())
	{
		CoinDeltaText->SetText(FText::FromString(FString::Printf(TEXT("+%d"), Delta)));
		CoinDeltaText->SetVisibility(EVisibility::HitTestInvisible);
	}
}

void UProfileHUDWidget::ReportHudBounds() const
{
	if (PanelBox.IsValid())
	{
		FPikeUITheme::ReportPaintedBounds(PanelBox->GetCachedGeometry());
	}
}

TSharedRef<SWidget> UProfileHUDWidget::RebuildWidget()
{
	FPikeUITheme::EnsureInitialized();

	LevelChip = SNew(SPikeChip)
		.Icon(NAME_None)
		.Label(NSLOCTEXT("PikeUI", "LvDefault", "Lv 1"))
		.Color(FPikeUITheme::TextPrimary());

	XpBar = SNew(SPikeBar)
		.Value(0.f)
		.FillColor(FPikeUITheme::Success())
		.Thickness(6.f)
		.bVertical(false);

	CoinsIcon = SNew(SPikeIcon)
		.Icon(FName(TEXT("savings")))
		.Size1080(FPikeUITheme::EmphasisPx)
		.Color(FPikeUITheme::Accent());

	CoinsText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("0")))
		.Font(FPikeUITheme::FontHeading(FPikeUITheme::EmphasisPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Accent()));

	CoinDeltaText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Success()))
		.Visibility(EVisibility::Collapsed);

	LevelUpText = SNew(STextBlock)
		.Text(NSLOCTEXT("PikeUI", "LevelUp", "LEVEL UP!"))
		.Font(FPikeUITheme::FontHeading(FPikeUITheme::EmphasisPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Warning()))
		.Visibility(EVisibility::Collapsed);

	SavedText = SNew(STextBlock)
		.Text(NSLOCTEXT("PikeUI", "Saved", "Saved"))
		.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Success()))
		.Visibility(EVisibility::Collapsed);

	SyncingText = SNew(STextBlock)
		.Text(NSLOCTEXT("PikeUI", "ProfileSyncing", "Profile syncing"))
		.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Warning()))
		.Visibility(EVisibility::Collapsed);

	TransientMessageText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Warning()))
		.Visibility(EVisibility::Collapsed)
		.AutoWrapText(true);

	TimeChip = SNew(SPikeChip)
		.Icon(FName(TEXT("schedule")))
		.Label(FText::FromString(TEXT("08:00")))
		.Color(FPikeUITheme::TextPrimary());

	WeatherIcon = SNew(SPikeIcon)
		.Icon(FName(TEXT("wb_sunny")))
		.Size1080(FPikeUITheme::BodyPx)
		.Color(FPikeUITheme::TextPrimary());

	WeatherWord = SNew(STextBlock)
		.Text(NSLOCTEXT("PikeUI", "WeatherClear", "Clear"))
		.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()));

	// Signal bars as unicode block chars (1/2/3).
	BiteSignalText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("▮▮▯")))
		.Font(FPikeUITheme::FontHeading(FPikeUITheme::SecondaryPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Accent()));

	BoatSpeedText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
		.Visibility(EVisibility::Collapsed);

	ZoneText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Accent()))
		.Visibility(EVisibility::Collapsed);

	TournamentCenterText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Justification(ETextJustify::Center)
		.Font(FPikeUITheme::FontHeading(FPikeUITheme::TitlePx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Warning()))
		.Visibility(EVisibility::Collapsed)
		.AutoWrapText(true);

	TournamentPanelText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
		.Visibility(EVisibility::Collapsed)
		.AutoWrapText(true);

	const float Margin = FPikeUITheme::Scaled(24.f);

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.VAlign(VAlign_Top)
		.HAlign(HAlign_Left)
		.Padding(FMargin(Margin))
		[
			SAssignNew(PanelBox, SBox)
			.Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SPikePanel)
				.Padding(FMargin(12.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							LevelChip.ToSharedRef()
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FPikeUITheme::Scaled(10.f), 0.f, 0.f, 0.f)
						[
							SNew(SBox)
							.HeightOverride(FPikeUITheme::Scaled(6.f))
							.MinDesiredWidth(FPikeUITheme::Scaled(120.f))
							[
								XpBar.ToSharedRef()
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(8.f), 0.f, 0.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(6.f), 0.f)
							[
								CoinsIcon.ToSharedRef()
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								CoinsText.ToSharedRef()
							]
						]
						+ SOverlay::Slot()
						.HAlign(HAlign_Left)
						.VAlign(VAlign_Top)
						.Padding(FMargin(FPikeUITheme::Scaled(28.f), 0.f, 0.f, 0.f))
						[
							CoinDeltaText.ToSharedRef()
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(6.f), 0.f, 0.f)
					[
						LevelUpText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SavedText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SyncingText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(4.f), 0.f, 0.f)
					[
						TransientMessageText.ToSharedRef()
					]
				]
			]
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Top)
		.HAlign(HAlign_Right)
		.Padding(FMargin(Margin))
		[
			SNew(SPikePanel)
			.Padding(FMargin(10.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					TimeChip.ToSharedRef()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FPikeUITheme::Scaled(10.f), 0.f, 0.f, 0.f)
				[
					WeatherIcon.ToSharedRef()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FPikeUITheme::Scaled(4.f), 0.f, 0.f, 0.f)
				[
					WeatherWord.ToSharedRef()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FPikeUITheme::Scaled(10.f), 0.f, 0.f, 0.f)
				[
					BiteSignalText.ToSharedRef()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FPikeUITheme::Scaled(10.f), 0.f, 0.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						BoatSpeedText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						ZoneText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						TournamentPanelText.ToSharedRef()
					]
				]
			]
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Center)
		[
			TournamentCenterText.ToSharedRef()
		];
}

void UProfileHUDWidget::RefreshActivitySignal(float DeltaTime)
{
	ActivityRefreshAccumulator += DeltaTime;
	if (ActivityRefreshAccumulator < 0.25f || !BiteSignalText.IsValid())
	{
		return;
	}
	ActivityRefreshAccumulator = 0.f;

	EActivityRating Rating = EActivityRating::Normal;
	if (UPlayerProfileComponent* Profile = ProfileComponent.Get())
	{
		if (AActor* OwnerActor = Profile->GetOwner())
		{
			if (const UFishingComponent* Fishing = OwnerActor->FindComponentByClass<UFishingComponent>())
			{
				Rating = Fishing->GetCurrentActivityRating();
			}
		}
	}

	FString Bars = TEXT("▮▯▯");
	FLinearColor Col = FPikeUITheme::Accent();
	switch (Rating)
	{
	case EActivityRating::Poor:
		Bars = TEXT("▮▯▯");
		Col = FPikeUITheme::TextSecondary();
		break;
	case EActivityRating::Normal:
		Bars = TEXT("▮▮▯");
		Col = FPikeUITheme::Accent();
		break;
	case EActivityRating::Good:
	case EActivityRating::Excellent:
		Bars = TEXT("▮▮▮");
		Col = FPikeUITheme::Warning();
		break;
	}
	BiteSignalText->SetText(FText::FromString(Bars));
	BiteSignalText->SetColorAndOpacity(FSlateColor(Col));
}

void UProfileHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	FPikeUITheme::EnsureInitialized();

	if (APlayerController* PC = GetOwningPlayer())
	{
		FPikeUITheme::UpdateInputDeviceFromController(PC);
	}

	auto TickFade = [&](float& Remain, const TSharedPtr<STextBlock>& Text)
	{
		if (Remain > 0.f)
		{
			Remain -= InDeltaTime;
			if (Remain <= 0.f && Text.IsValid())
			{
				Text->SetVisibility(EVisibility::Collapsed);
			}
		}
	};
	TickFade(LevelUpSecondsRemaining, LevelUpText);
	TickFade(SavedSecondsRemaining, SavedText);
	TickFade(TransientMessageSecondsRemaining, TransientMessageText);

	if (CoinDeltaSeconds > 0.f)
	{
		CoinDeltaSeconds -= InDeltaTime;
		CoinDeltaOffsetY += InDeltaTime * FPikeUITheme::Scaled(40.f);
		if (CoinDeltaText.IsValid())
		{
			const float Alpha = FMath::Clamp(CoinDeltaSeconds / 0.9f, 0.f, 1.f);
			FLinearColor C = FPikeUITheme::Success();
			C.A = Alpha;
			CoinDeltaText->SetColorAndOpacity(FSlateColor(C));
			if (CoinDeltaSeconds <= 0.f)
			{
				CoinDeltaText->SetVisibility(EVisibility::Collapsed);
			}
		}
	}

	UPlayerProfileComponent* Profile = ProfileComponent.Get();
	if (!Profile || !PanelBox.IsValid())
	{
		return;
	}

	if (LastSeenMoney < 0)
	{
		LastSeenMoney = Profile->Money;
		CoinCount.Kick(Profile->Money, Profile->Money, 0.01f);
	}
	else if (Profile->Money != LastSeenMoney)
	{
		const int32 Delta = Profile->Money - LastSeenMoney;
		CoinCount.Kick(LastSeenMoney, Profile->Money, 0.6f);
		if (Delta > 0)
		{
			CoinDeltaSeconds = 0.9f;
			CoinDeltaOffsetY = 0.f;
			if (CoinDeltaText.IsValid())
			{
				CoinDeltaText->SetText(FText::FromString(FString::Printf(TEXT("+%d"), Delta)));
				CoinDeltaText->SetVisibility(EVisibility::HitTestInvisible);
			}
		}
		LastSeenMoney = Profile->Money;
	}

	const int32 ShownCoins = CoinCount.Tick(InDeltaTime);
	if (CoinsText.IsValid())
	{
		CoinsText->SetText(FText::AsNumber(ShownCoins));
	}

	const int32 Into = Profile->GetXpIntoCurrentLevel();
	const int32 Need = Profile->GetXpToNextLevel();
	const float Percent = (Need > 0) ? FMath::Clamp(static_cast<float>(Into) / static_cast<float>(Need), 0.f, 1.f) : 1.f;
	if (LastSeenXp < 0)
	{
		LastSeenXp = Profile->Xp;
	}
	else if (Profile->Xp > LastSeenXp)
	{
		XpFlashSeconds = 0.7f;
		LastSeenXp = Profile->Xp;
	}
	else
	{
		LastSeenXp = Profile->Xp;
	}

	if (XpBar.IsValid())
	{
		XpBar->SetValue(Percent);
		if (XpFlashSeconds > 0.f)
		{
			XpFlashSeconds -= InDeltaTime;
			const float Pulse = XpFlash.Tick(InDeltaTime);
			FLinearColor C = FMath::Lerp(FPikeUITheme::Success(), FLinearColor::White, Pulse * 0.5f);
			XpBar->SetFillColor(C);
		}
		else
		{
			XpBar->SetFillColor(FPikeUITheme::Success());
		}
	}

	if (LevelChip.IsValid())
	{
		LevelChip->SetLabel(FText::Format(
			NSLOCTEXT("PikeUI", "LvFmt", "Lv {0}"),
			FText::AsNumber(Profile->Level)));
	}

	if (SyncingText.IsValid())
	{
		SyncingText->SetVisibility(Profile->bProfileReady ? EVisibility::Collapsed : EVisibility::Visible);
	}

	if (TimeChip.IsValid() && WeatherIcon.IsValid() && WeatherWord.IsValid())
	{
		const UTimeWeatherSubsystem* TimeWeather = UTimeWeatherSubsystem::Get(GetWorld());
		const float Hours = TimeWeather ? TimeWeather->GetGameHours() : 12.f;
		const int32 Hour = FMath::Clamp(FMath::FloorToInt(Hours), 0, 23);
		const int32 Minute = FMath::Clamp(FMath::FloorToInt(FMath::Frac(Hours) * 60.f), 0, 59);
		TimeChip->SetLabel(FText::FromString(FString::Printf(TEXT("%02d:%02d"), Hour, Minute)));

		FName WeatherIconName = FName(TEXT("wb_sunny"));
		FString WeatherName = TEXT("Clear");
		if (TimeWeather)
		{
			if (const FWeatherDef* Def = TimeWeather->GetWeatherDef())
			{
				WeatherName = Def->DisplayName.ToString();
				const FString Id = Def->WeatherId.ToString().ToLower();
				if (Id.Contains(TEXT("rain")))
				{
					WeatherIconName = FName(TEXT("water_drop"));
				}
				else if (Id.Contains(TEXT("cloud")))
				{
					WeatherIconName = FName(TEXT("cloud"));
				}
				else if (Id.Contains(TEXT("fog")))
				{
					WeatherIconName = FName(TEXT("cloud"));
				}
				else if (Id.Contains(TEXT("wind")) || Id.Contains(TEXT("air")))
				{
					WeatherIconName = FName(TEXT("air"));
				}
			}
		}
		WeatherIcon->SetIcon(WeatherIconName);
		WeatherWord->SetText(FText::FromString(WeatherName));
	}

	RefreshActivitySignal(InDeltaTime);

	if (BoatSpeedText.IsValid())
	{
		bool bShowBoat = false;
		float SpeedCmPerSec = 0.f;
		if (AActor* OwnerActor = Profile->GetOwner())
		{
			if (const UBoatRiderComponent* Rider = OwnerActor->FindComponentByClass<UBoatRiderComponent>())
			{
				if (Rider->IsOnBoat())
				{
					bShowBoat = true;
					SpeedCmPerSec = Rider->GetBoatAbsSpeed();
				}
			}
		}
		if (bShowBoat)
		{
			const int32 Kmh = FMath::RoundToInt(SpeedCmPerSec * 0.036f);
			BoatSpeedText->SetText(FText::Format(
				NSLOCTEXT("PikeUI", "BoatSpeedFmt", "{0} km/h"),
				FText::AsNumber(Kmh)));
			BoatSpeedText->SetVisibility(EVisibility::Visible);
		}
		else
		{
			BoatSpeedText->SetVisibility(EVisibility::Collapsed);
		}
	}

	if (ZoneText.IsValid())
	{
		FText ZoneName = FText::GetEmpty();
		if (AActor* OwnerActor = Profile->GetOwner())
		{
			if (const UFishingComponent* Fishing = OwnerActor->FindComponentByClass<UFishingComponent>())
			{
				ZoneName = Fishing->GetActiveZoneDisplayName();
			}
		}
		if (!ZoneName.IsEmpty())
		{
			ZoneText->SetText(ZoneName);
			ZoneText->SetVisibility(EVisibility::Visible);
		}
		else
		{
			ZoneText->SetVisibility(EVisibility::Collapsed);
		}
	}

	// Tournament block (same rules as before).
	if (TournamentCenterText.IsValid() && TournamentPanelText.IsValid())
	{
		const ATournamentManager* Tourney = ATournamentManager::Get(GetWorld());
		if (!Tourney || Tourney->State == ETournamentState::Idle)
		{
			TournamentCenterText->SetVisibility(EVisibility::Collapsed);
			TournamentPanelText->SetVisibility(EVisibility::Collapsed);
		}
		else if (Tourney->State == ETournamentState::Countdown)
		{
			const int32 Sec = FMath::CeilToInt(Tourney->GetRemainingSeconds());
			TournamentCenterText->SetText(FText::Format(
				NSLOCTEXT("PikeUI", "TourneyCountdown", "Tournament starts in {0}"),
				FText::AsNumber(Sec)));
			TournamentCenterText->SetVisibility(EVisibility::Visible);
			TournamentPanelText->SetVisibility(EVisibility::Collapsed);
		}
		else if (Tourney->State == ETournamentState::Running)
		{
			TournamentCenterText->SetVisibility(EVisibility::Collapsed);
			const int32 Remain = FMath::Max(0, FMath::CeilToInt(Tourney->GetRemainingSeconds()));
			const int32 Mins = Remain / 60;
			const int32 Secs = Remain % 60;
			FString Panel = FText::Format(
				NSLOCTEXT("PikeUI", "TourneyRunning", "Tournament  {0}:{1}"),
				FText::AsNumber(Mins),
				FText::FromString(FString::Printf(TEXT("%02d"), Secs))).ToString();

			const TArray<FTournamentScoreRow>& Rows = Tourney->Scores;
			int32 LocalRank = INDEX_NONE;
			for (int32 i = 0; i < Rows.Num(); ++i)
			{
				if (Rows[i].bIsLocal)
				{
					LocalRank = i;
					break;
				}
			}
			const int32 ShowCount = FMath::Min(3, Rows.Num());
			for (int32 i = 0; i < ShowCount; ++i)
			{
				Panel += FString::Printf(TEXT("\n#%d  %s  %.1f cm"),
					i + 1, *Rows[i].PlayerName, Rows[i].Score);
			}
			if (LocalRank >= 3)
			{
				Panel += FString::Printf(TEXT("\n#%d  %s  %.1f cm"),
					LocalRank + 1, *Rows[LocalRank].PlayerName, Rows[LocalRank].Score);
			}
			TournamentPanelText->SetText(FText::FromString(Panel));
			TournamentPanelText->SetVisibility(EVisibility::Visible);
		}
		else if (Tourney->State == ETournamentState::Finished)
		{
			const float FinishedElapsed =
				static_cast<float>(ATournamentManager::FinishedDisplaySeconds) - Tourney->GetRemainingSeconds();
			if (FinishedElapsed <= 10.f + KINDA_SMALL_NUMBER)
			{
				FString Center = FText::Format(
					NSLOCTEXT("PikeUI", "TourneyWinner", "Winner: {0}  {1} cm"),
					FText::FromString(Tourney->WinnerName.IsEmpty() ? TEXT("-") : Tourney->WinnerName),
					FText::AsNumber(Tourney->WinnerScore)).ToString();
				const ETournamentRewardKind Kind = Tourney->GetLocalRewardKind();
				if (Kind == ETournamentRewardKind::Winner)
				{
					Center += TEXT("\n");
					Center += NSLOCTEXT("Tournament", "RewardWinner", "You won +500 coins +300 XP").ToString();
				}
				else if (Kind == ETournamentRewardKind::Participant)
				{
					Center += TEXT("\n");
					Center += NSLOCTEXT("Tournament", "RewardPart", "+50 coins participation").ToString();
				}
				TournamentCenterText->SetText(FText::FromString(Center));
				TournamentCenterText->SetVisibility(EVisibility::Visible);
			}
			else
			{
				TournamentCenterText->SetVisibility(EVisibility::Collapsed);
			}
			TournamentPanelText->SetVisibility(EVisibility::Collapsed);
		}
	}
}
