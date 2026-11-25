// Pike Hunter - C++-only always-on profile bar.

#include "Progression/ProfileHUDWidget.h"
#include "Progression/PlayerProfileComponent.h"
#include "Boats/BoatRiderComponent.h"
#include "Competition/TournamentManager.h"
#include "Fishing/FishActivity.h"
#include "Fishing/FishingComponent.h"
#include "Weather/TimeWeatherSubsystem.h"
#include "Weather/WeatherCatalog.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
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
}

void UProfileHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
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
		LevelUpText->SetText(FText::FromString(FString::Printf(TEXT("LEVEL UP! %d"), NewLevel)));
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

TSharedRef<SWidget> UProfileHUDWidget::RebuildWidget()
{
	LevelText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Level 1")))
		.ColorAndOpacity(FSlateColor(FLinearColor::White));
	LevelText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 16));

	XpBar = SNew(SProgressBar)
		.Percent(0.f)
		.FillColorAndOpacity(FSlateColor(FLinearColor(0.35f, 0.75f, 1.f)));

	XpText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("XP 0/100")))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f)));

	CoinsText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Coins: 0")))
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.9f, 0.35f)));

	LevelUpText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("LEVEL UP!")))
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.85f, 0.2f)))
		.Visibility(EVisibility::Collapsed);
	LevelUpText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18));

	SavedText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("Saved")))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.6f, 1.f, 0.6f)))
		.Visibility(EVisibility::Collapsed);
	SavedText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12));

	SyncingText = SNew(STextBlock)
		.Text(NSLOCTEXT("ProfileHUD", "ProfileSyncing", "Profile syncing"))
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.85f, 0.4f)))
		.Visibility(EVisibility::Collapsed);
	SyncingText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12));

	TimeWeatherText = SNew(STextBlock)
		.Text(NSLOCTEXT("ProfileHUD", "TimeWeatherDefault", "Day 1  08:00  Clear"))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.9f, 0.95f, 1.f)));
	TimeWeatherText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 13));

	BoatSpeedText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.9f, 1.f)))
		.Visibility(EVisibility::Collapsed);
	BoatSpeedText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12));

	ZoneText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(0.35f, 0.95f, 0.9f)))
		.Visibility(EVisibility::Collapsed);
	ZoneText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12));

	ActivityText = SNew(STextBlock)
		.Text(NSLOCTEXT("ProfileHUD", "ActivityDefault", "Bite activity: Normal"))
		.ColorAndOpacity(FSlateColor(FLinearColor::White));
	ActivityText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12));

	TransientMessageText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.92f, 0.45f)))
		.Visibility(EVisibility::Collapsed)
		.AutoWrapText(true);
	TransientMessageText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 14));

	TournamentCenterText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Justification(ETextJustify::Center)
		.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.95f, 0.55f)))
		.Visibility(EVisibility::Collapsed)
		.AutoWrapText(true);
	TournamentCenterText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 28));

	TournamentPanelText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.ColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.95f, 0.85f)))
		.Visibility(EVisibility::Collapsed)
		.AutoWrapText(true);
	TournamentPanelText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 13));

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.VAlign(VAlign_Top)
		.HAlign(HAlign_Left)
		.Padding(FMargin(24.f, 24.f, 0.f, 0.f))
		[
			SAssignNew(PanelBox, SBox)
			.WidthOverride(220.f)
			.Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SBorder)
				.Padding(FMargin(12.f))
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.55f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
					[
						LevelText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						SNew(SBox)
						.HeightOverride(10.f)
						[
							XpBar.ToSharedRef()
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
					[
						XpText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						CoinsText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
					[
						LevelUpText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
					[
						SavedText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
					[
						SyncingText.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						TransientMessageText.ToSharedRef()
					]
				]
			]
		]
		+ SOverlay::Slot()
		.VAlign(VAlign_Top)
		.HAlign(HAlign_Right)
		.Padding(FMargin(0.f, 24.f, 24.f, 0.f))
		[
			SNew(SBorder)
			.Padding(FMargin(10.f, 6.f))
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.45f))
			.Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					TimeWeatherText.ToSharedRef()
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					BoatSpeedText.ToSharedRef()
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					ZoneText.ToSharedRef()
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					ActivityText.ToSharedRef()
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
				[
					TournamentPanelText.ToSharedRef()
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

void UProfileHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (LevelUpSecondsRemaining > 0.f)
	{
		LevelUpSecondsRemaining -= InDeltaTime;
		if (LevelUpSecondsRemaining <= 0.f && LevelUpText.IsValid())
		{
			LevelUpText->SetVisibility(EVisibility::Collapsed);
		}
	}

	if (SavedSecondsRemaining > 0.f)
	{
		SavedSecondsRemaining -= InDeltaTime;
		if (SavedSecondsRemaining <= 0.f && SavedText.IsValid())
		{
			SavedText->SetVisibility(EVisibility::Collapsed);
		}
	}

	if (TransientMessageSecondsRemaining > 0.f)
	{
		TransientMessageSecondsRemaining -= InDeltaTime;
		if (TransientMessageSecondsRemaining <= 0.f && TransientMessageText.IsValid())
		{
			TransientMessageText->SetVisibility(EVisibility::Collapsed);
		}
	}

	UPlayerProfileComponent* Profile = ProfileComponent.Get();
	if (!Profile || !PanelBox.IsValid())
	{
		return;
	}

	if (LevelText.IsValid())
	{
		LevelText->SetText(FText::FromString(FString::Printf(TEXT("Level %d"), Profile->Level)));
	}

	const int32 Into = Profile->GetXpIntoCurrentLevel();
	const int32 Need = Profile->GetXpToNextLevel();
	const float Percent = (Need > 0) ? FMath::Clamp(static_cast<float>(Into) / static_cast<float>(Need), 0.f, 1.f) : 1.f;

	if (XpBar.IsValid())
	{
		XpBar->SetPercent(Percent);
	}

	if (XpText.IsValid())
	{
		if (Need > 0)
		{
			XpText->SetText(FText::FromString(FString::Printf(TEXT("XP %d/%d"), Into, Need)));
		}
		else
		{
			XpText->SetText(FText::FromString(FString::Printf(TEXT("XP %d (MAX)"), Into)));
		}
	}

	if (CoinsText.IsValid())
	{
		CoinsText->SetText(FText::FromString(FString::Printf(TEXT("Coins: %d"), Profile->Money)));
	}

	if (SyncingText.IsValid())
	{
		SyncingText->SetVisibility(Profile->bProfileReady ? EVisibility::Collapsed : EVisibility::Visible);
	}

	if (TimeWeatherText.IsValid())
	{
		const UTimeWeatherSubsystem* TimeWeather = UTimeWeatherSubsystem::Get(GetWorld());
		const int32 Day = TimeWeather ? TimeWeather->GetDayNumber() : 1;
		const float Hours = TimeWeather ? TimeWeather->GetGameHours() : 12.f;
		const int32 Hour = FMath::Clamp(FMath::FloorToInt(Hours), 0, 23);
		const int32 Minute = FMath::Clamp(FMath::FloorToInt(FMath::Frac(Hours) * 60.f), 0, 59);

		FString WeatherName = TEXT("Clear");
		if (TimeWeather)
		{
			if (const FWeatherDef* Def = TimeWeather->GetWeatherDef())
			{
				WeatherName = Def->DisplayName.ToString();
			}
		}

		TimeWeatherText->SetText(FText::FromString(FString::Printf(
			TEXT("Day %d  %02d:%02d  %s"), Day, Hour, Minute, *WeatherName)));
	}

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
			BoatSpeedText->SetText(FText::FromString(FString::Printf(TEXT("Boat: %d km/h"), Kmh)));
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
			ZoneText->SetText(FText::Format(
				NSLOCTEXT("ProfileHUD", "ZoneLine", "Zone: {0}"), ZoneName));
			ZoneText->SetVisibility(EVisibility::Visible);
		}
		else
		{
			ZoneText->SetVisibility(EVisibility::Collapsed);
		}
	}

	ActivityRefreshAccumulator += InDeltaTime;
	if (ActivityRefreshAccumulator >= 0.25f && ActivityText.IsValid())
	{
		ActivityRefreshAccumulator = 0.f;

		EActivityRating Rating = EActivityRating::Normal;
		if (AActor* OwnerActor = Profile->GetOwner())
		{
			if (const UFishingComponent* Fishing = OwnerActor->FindComponentByClass<UFishingComponent>())
			{
				Rating = Fishing->GetCurrentActivityRating();
			}
		}

		FText RatingLabel;
		FLinearColor RatingColor = FLinearColor::White;
		switch (Rating)
		{
		case EActivityRating::Poor:
			RatingLabel = NSLOCTEXT("ProfileHUD", "ActivityPoor", "Poor");
			RatingColor = FLinearColor(0.55f, 0.55f, 0.55f);
			break;
		case EActivityRating::Normal:
			RatingLabel = NSLOCTEXT("ProfileHUD", "ActivityNormal", "Normal");
			RatingColor = FLinearColor::White;
			break;
		case EActivityRating::Good:
			RatingLabel = NSLOCTEXT("ProfileHUD", "ActivityGood", "Good");
			RatingColor = FLinearColor(0.45f, 0.95f, 0.45f);
			break;
		case EActivityRating::Excellent:
			RatingLabel = NSLOCTEXT("ProfileHUD", "ActivityExcellent", "Excellent");
			RatingColor = FLinearColor(1.f, 0.84f, 0.2f);
			break;
		}

		ActivityText->SetText(FText::Format(
			NSLOCTEXT("ProfileHUD", "ActivityLine", "Bite activity: {0}"), RatingLabel));
		ActivityText->SetColorAndOpacity(FSlateColor(RatingColor));
	}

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
				NSLOCTEXT("ProfileHUD", "TourneyCountdown", "Tournament starts in {0}"),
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
				NSLOCTEXT("ProfileHUD", "TourneyRunning", "Tournament  {0}:{1}"),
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
				const FTournamentScoreRow& R = Rows[i];
				const FString Line = FString::Printf(TEXT("\n#%d  %s  %.1f cm"),
					i + 1, *R.PlayerName, R.Score);
				Panel += Line;
			}
			if (LocalRank >= 3)
			{
				const FTournamentScoreRow& R = Rows[LocalRank];
				Panel += FString::Printf(TEXT("\n#%d  %s  %.1f cm"),
					LocalRank + 1, *R.PlayerName, R.Score);
			}

			TournamentPanelText->SetText(FText::FromString(Panel));
			if (LocalRank != INDEX_NONE && LocalRank < 3)
			{
				TournamentPanelText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.92f, 0.45f)));
			}
			else
			{
				TournamentPanelText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.95f, 0.85f)));
			}
			TournamentPanelText->SetVisibility(EVisibility::Visible);
		}
		else if (Tourney->State == ETournamentState::Finished)
		{
			const float FinishedElapsed =
				static_cast<float>(ATournamentManager::FinishedDisplaySeconds) - Tourney->GetRemainingSeconds();
			if (FinishedElapsed <= 10.f + KINDA_SMALL_NUMBER)
			{
				FString Center = FText::Format(
					NSLOCTEXT("ProfileHUD", "TourneyWinner", "Winner: {0}  {1} cm"),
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
