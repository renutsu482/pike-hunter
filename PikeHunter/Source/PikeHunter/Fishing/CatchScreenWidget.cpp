// Pike Hunter - catch decision card.

#include "Fishing/CatchScreenWidget.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Equipment/EquipmentCatalog.h"
#include "Fishing/FishData.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Lake/LakeCatalog.h"
#include "Progression/PlayerProfileComponent.h"
#include "Progression/ProgressionData.h"
#include "UI/PikeUITheme.h"
#include "UI/PikeWidgets.h"
#include "Weather/TimeWeatherSubsystem.h"
#include "GameFramework/Actor.h"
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
		case EFishRarity::Uncommon: return FPikeUITheme::RarityUncommon();
		case EFishRarity::Rare: return FPikeUITheme::RarityRare();
		case EFishRarity::Legendary: return FPikeUITheme::RarityLegendary();
		case EFishRarity::Common:
		default: return FPikeUITheme::RarityCommon();
		}
	}

	FText RarityName(EFishRarity Rarity)
	{
		switch (Rarity)
		{
		case EFishRarity::Uncommon: return NSLOCTEXT("PikeUI", "RarityUncommon", "Uncommon");
		case EFishRarity::Rare: return NSLOCTEXT("PikeUI", "RarityRare", "Rare");
		case EFishRarity::Legendary: return NSLOCTEXT("PikeUI", "RarityLegendary", "Legendary");
		case EFishRarity::Common:
		default: return NSLOCTEXT("PikeUI", "RarityCommon", "Common");
		}
	}

	float EaseOutCubic(float T)
	{
		const float U = 1.f - T;
		return 1.f - U * U * U;
	}
}

void UCatchScreenWidget::CollectUnlocksAtLevel(int32 Level, TArray<FText>& OutNames)
{
	OutNames.Reset();
	if (const UEquipmentCatalog* Equip = UEquipmentCatalog::Get())
	{
		for (const FEquipmentDef& Def : Equip->Items)
		{
			if (Def.RequiredLevel == Level && Def.Id != FName(TEXT("boat_none")))
			{
				OutNames.Add(Def.DisplayName);
			}
		}
	}
	if (const ULakeCatalog* Lakes = ULakeCatalog::Get())
	{
		for (const FLakeDef& Lake : Lakes->Lakes)
		{
			if (Lake.MinLevel == Level)
			{
				OutNames.Add(Lake.DisplayName);
			}
		}
	}
}

void UCatchScreenWidget::SetFishingComponent(UFishingComponent* InComponent)
{
	FishingComponent = InComponent;
}

void UCatchScreenWidget::TickForTest(float DeltaTime)
{
	TickCard(DeltaTime);
}

void UCatchScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// SelfHitTestInvisible so decision rows receive mouse clicks.
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	FPikeUITheme::EnsureInitialized();
}

TSharedRef<SWidget> UCatchScreenWidget::RebuildWidget()
{
	FPikeUITheme::EnsureInitialized();

	RarityStripe = SNew(SBorder)
		.BorderImage(&FPikeUITheme::WhiteBrush())
		.BorderBackgroundColor(FSlateColor(FPikeUITheme::RarityCommon()))
		[
			SNew(SBox).HeightOverride(FPikeUITheme::Scaled(4.f))
		];

	SpeciesText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontHeading(FPikeUITheme::TitlePx))
		.ColorAndOpacity(FSlateColor(FLinearColor::White))
		.AutoWrapText(true);

	BadgeChip = SNew(SPikeChip)
		.Icon(NAME_None)
		.Label(FText::GetEmpty())
		.Color(FPikeUITheme::Accent());

	MetaText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()));

	LengthText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontNumber(FPikeUITheme::EmphasisPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()));

	WeightText = SNew(STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontNumber(FPikeUITheme::EmphasisPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()));

	RarityChip = SNew(SPikeChip)
		.Icon(NAME_None)
		.Label(NSLOCTEXT("PikeUI", "RarityCommon", "Common"))
		.Color(FPikeUITheme::RarityCommon());

	SellRow = SNew(SPikeCatchDecisionRow)
		.KeyLabel(NSLOCTEXT("PikeUI", "Key_F", "F"))
		.Title(NSLOCTEXT("PikeUI", "Act_Sell", "Sell"))
		.Reward(FText::GetEmpty())
		.Detail(NSLOCTEXT("PikeUI", "SellDetail", "Sold for coins and XP"))
		.bEnabled(true)
		.OnChosen(SPikeCatchDecisionRow::FOnChosen::CreateUObject(this, &UCatchScreenWidget::ChooseSell));

	TrophyRow = SNew(SPikeCatchDecisionRow)
		.KeyLabel(NSLOCTEXT("PikeUI", "Key_T", "T"))
		.Title(NSLOCTEXT("PikeUI", "Act_Trophy", "Trophy"))
		.Reward(FText::GetEmpty())
		.Detail(NSLOCTEXT("PikeUI", "TrophyDetail", "Keep as a trophy"))
		.bEnabled(true)
		.OnChosen(SPikeCatchDecisionRow::FOnChosen::CreateUObject(this, &UCatchScreenWidget::ChooseTrophy));

	ReleaseRow = SNew(SPikeCatchDecisionRow)
		.KeyLabel(NSLOCTEXT("PikeUI", "Key_G", "G"))
		.Title(NSLOCTEXT("PikeUI", "Act_Release", "Release"))
		.Reward(FText::GetEmpty())
		.Detail(NSLOCTEXT("PikeUI", "ReleaseDetail", "Back to the water for bonus XP"))
		.bEnabled(true)
		.OnChosen(SPikeCatchDecisionRow::FOnChosen::CreateUObject(this, &UCatchScreenWidget::ChooseRelease));

	const float CardW = FPikeUITheme::Scaled(440.f);
	const float Margin = FPikeUITheme::Scaled(28.f);

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Right)
		.Padding(FMargin(0.f, 0.f, Margin, 0.f))
		[
			SAssignNew(PanelBox, SBox)
			.WidthOverride(CardW)
			.Visibility(EVisibility::Collapsed)
			[
				SNew(SPikePanel)
				.Padding(FMargin(0.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						RarityStripe.ToSharedRef()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FPikeUITheme::Scaled(18.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SpeciesText.ToSharedRef()
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(6.f), 0.f, 0.f)
						[
							BadgeChip.ToSharedRef()
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(4.f), 0.f, 0.f)
						[
							MetaText.ToSharedRef()
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(14.f), 0.f, 0.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(16.f), 0.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(6.f), 0.f)
								[
									SNew(SPikeIcon)
									.Icon(FName(TEXT("straighten")))
									.Size1080(FPikeUITheme::EmphasisPx)
									.Color(FPikeUITheme::TextSecondary())
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									LengthText.ToSharedRef()
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(16.f), 0.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(6.f), 0.f)
								[
									SNew(SPikeIcon)
									.Icon(FName(TEXT("scale")))
									.Size1080(FPikeUITheme::EmphasisPx)
									.Color(FPikeUITheme::TextSecondary())
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									WeightText.ToSharedRef()
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(8.f), 0.f, 0.f)
						[
							RarityChip.ToSharedRef()
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(16.f), 0.f, 0.f)
						[
							SellRow.ToSharedRef()
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(8.f), 0.f, 0.f)
						[
							TrophyRow.ToSharedRef()
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(8.f), 0.f, 0.f)
						[
							ReleaseRow.ToSharedRef()
						]
					]
				]
			]
		];
}

void UCatchScreenWidget::ApplySlide(float Alpha01)
{
	if (!PanelBox.IsValid())
	{
		return;
	}
	const float Slide = FPikeUITheme::Scaled(480.f) * (1.f - Alpha01);
	PanelBox->SetRenderTransform(FSlateRenderTransform(FVector2D(Slide, 0.f)));
	PanelBox->SetRenderOpacity(FMath::Clamp(Alpha01, 0.f, 1.f));
}

void UCatchScreenWidget::UpdateRowSelectionVisuals()
{
	if (SellRow.IsValid())
	{
		SellRow->SetSelected(SelectedRow == 0);
	}
	if (TrophyRow.IsValid())
	{
		TrophyRow->SetSelected(SelectedRow == 1);
	}
	if (ReleaseRow.IsValid())
	{
		ReleaseRow->SetSelected(SelectedRow == 2);
	}
}

void UCatchScreenWidget::NavigateRows(int32 Delta)
{
	if (Phase != ECatchCardPhase::Open || Delta == 0)
	{
		return;
	}
	int32 Next = SelectedRow;
	for (int32 Guard = 0; Guard < 3; ++Guard)
	{
		Next = (Next + Delta + 3) % 3;
		const bool bOk = (Next == 0) || (Next == 2) || (Next == 1 && bTrophyEnabled);
		if (bOk)
		{
			SelectedRow = Next;
			UpdateRowSelectionVisuals();
			return;
		}
	}
}

void UCatchScreenWidget::ConfirmSelectedRow()
{
	if (Phase != ECatchCardPhase::Open)
	{
		return;
	}
	switch (SelectedRow)
	{
	case 1: ChooseTrophy(); break;
	case 2: ChooseRelease(); break;
	default: ChooseSell(); break;
	}
}

void UCatchScreenWidget::ChooseSell()
{
	if (Phase != ECatchCardPhase::Open)
	{
		return;
	}
	if (UFishingComponent* Comp = FishingComponent.Get())
	{
		Comp->SellFish();
	}
}

void UCatchScreenWidget::ChooseTrophy()
{
	if (Phase != ECatchCardPhase::Open || !bTrophyEnabled)
	{
		return;
	}
	if (UFishingComponent* Comp = FishingComponent.Get())
	{
		Comp->TrophyFish();
	}
}

void UCatchScreenWidget::ChooseRelease()
{
	if (Phase != ECatchCardPhase::Open)
	{
		return;
	}
	if (UFishingComponent* Comp = FishingComponent.Get())
	{
		Comp->ReleaseFish();
	}
}

void UCatchScreenWidget::RefreshContent(UFishingComponent* Comp)
{
	if (!Comp || !PanelBox.IsValid())
	{
		return;
	}

	const FCaughtFish& Catch = Comp->LastCatch;

	if (SpeciesText.IsValid())
	{
		SpeciesText->SetText(Catch.SpeciesName);
	}

	if (RarityStripe.IsValid())
	{
		RarityStripe->SetBorderBackgroundColor(FSlateColor(CatchScreenWidgetPrivate::RarityColor(Catch.Rarity)));
	}

	if (BadgeChip.IsValid())
	{
		if (Catch.bFirstOfSpecies)
		{
			BadgeChip->SetLabel(NSLOCTEXT("PikeUI", "NewSpeciesBadge", "NEW SPECIES!"));
			BadgeChip->SetColor(FPikeUITheme::Accent());
			BadgeChip->SetVisibility(EVisibility::HitTestInvisible);
		}
		else if (Catch.bPersonalBest)
		{
			BadgeChip->SetLabel(NSLOCTEXT("PikeUI", "PersonalBestBadge", "PERSONAL BEST"));
			BadgeChip->SetColor(FPikeUITheme::Warning());
			BadgeChip->SetVisibility(EVisibility::HitTestInvisible);
		}
		else
		{
			BadgeChip->SetVisibility(EVisibility::Collapsed);
		}
	}

	FText LakeName = NSLOCTEXT("PikeUI", "UnknownLake", "Lake");
	if (const FLakeDef* Lake = ULakeCatalog::GetCurrent(GetWorld()))
	{
		LakeName = Lake->DisplayName;
	}
	FString Clock = TEXT("08:00");
	if (const UTimeWeatherSubsystem* TW = UTimeWeatherSubsystem::Get(GetWorld()))
	{
		const float Hours = TW->GetGameHours();
		const int32 Hour = FMath::Clamp(FMath::FloorToInt(Hours), 0, 23);
		const int32 Minute = FMath::Clamp(FMath::FloorToInt(FMath::Frac(Hours) * 60.f), 0, 59);
		Clock = FString::Printf(TEXT("%02d:%02d"), Hour, Minute);
	}
	if (MetaText.IsValid())
	{
		MetaText->SetText(FText::FromString(FString::Printf(TEXT("%s · %s"), *LakeName.ToString(), *Clock)));
	}

	if (RarityChip.IsValid())
	{
		RarityChip->SetLabel(CatchScreenWidgetPrivate::RarityName(Catch.Rarity));
		RarityChip->SetColor(CatchScreenWidgetPrivate::RarityColor(Catch.Rarity));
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

	const int32 BaseXp = FishData ? UPlayerProfileComponent::ComputeXp(Catch, *FishData) : 0;
	const float FeaturedMult = Profile ? Profile->GetFeaturedSellMultiplier(Catch.SpeciesId) : 1.f;
	CachedSellCoins = FishData ? UPlayerProfileComponent::ComputeSalePrice(Catch, *FishData, FeaturedMult) : 0;
	CachedSellXp = Prog ? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->SellXpFactor) : BaseXp;
	CachedTrophyXp = Prog ? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->TrophyXpFactor) : BaseXp;
	CachedReleaseXp = Prog ? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->ReleaseXpFactor) : BaseXp;

	const int32 TrophyCount = Profile ? Profile->Trophies.Num() : 0;
	const int32 TrophyCap = Prog ? Prog->TrophyCapacity : 0;

	bTrophyEnabled = true;
	FText TrophyDetail = FText::Format(
		NSLOCTEXT("PikeUI", "TrophyDetailSlots", "Keep as a trophy · slot {0}/{1}"),
		FText::AsNumber(FMath::Min(TrophyCount + 1, TrophyCap)),
		FText::AsNumber(TrophyCap));
	bool bTrophyError = false;
	if (TrophyCap > 0 && TrophyCount >= TrophyCap)
	{
		float Lightest = Profile && Profile->Trophies.Num() > 0 ? Profile->Trophies[0].WeightKg : 0.f;
		for (const FCaughtFish& T : Profile->Trophies)
		{
			Lightest = FMath::Min(Lightest, T.WeightKg);
		}
		if (Catch.WeightKg <= Lightest)
		{
			bTrophyEnabled = false;
			bTrophyError = true;
			TrophyDetail = NSLOCTEXT("PikeUI", "TrophyFull", "Trophy room is full");
		}
	}

	const bool bPad = FPikeUITheme::PrefersGamepad();
	if (SellRow.IsValid())
	{
		SellRow->SetKeyLabel(bPad ? NSLOCTEXT("PikeUI", "Pad_Y", "Y") : NSLOCTEXT("PikeUI", "Key_F", "F"));
		SellRow->SetReward(FText::FromString(FString::Printf(TEXT("+%d"), CachedSellCoins)), FName(TEXT("savings")));
		SellRow->SetDetail(NSLOCTEXT("PikeUI", "SellDetail", "Sold for coins and XP"), false);
		SellRow->SetEnabled(true);
	}
	if (TrophyRow.IsValid())
	{
		TrophyRow->SetKeyLabel(bPad ? NSLOCTEXT("PikeUI", "Pad_X", "X") : NSLOCTEXT("PikeUI", "Key_T", "T"));
		TrophyRow->SetReward(FText::FromString(FString::Printf(TEXT("+%d XP"), CachedTrophyXp)), NAME_None);
		TrophyRow->SetDetail(TrophyDetail, bTrophyError);
		TrophyRow->SetEnabled(bTrophyEnabled);
	}
	if (ReleaseRow.IsValid())
	{
		ReleaseRow->SetKeyLabel(bPad ? NSLOCTEXT("PikeUI", "Pad_B", "B") : NSLOCTEXT("PikeUI", "Key_G", "G"));
		ReleaseRow->SetReward(FText::FromString(FString::Printf(TEXT("+%d XP"), CachedReleaseXp)), NAME_None);
		ReleaseRow->SetDetail(NSLOCTEXT("PikeUI", "ReleaseDetail", "Back to the water for bonus XP"), false);
		ReleaseRow->SetEnabled(true);
	}

	if (!bContentBound)
	{
		LengthCount.Kick(0, FMath::RoundToInt(Catch.LengthCm), 0.5f);
		WeightCount.Kick(0, FMath::RoundToInt(Catch.WeightKg * 100.f), 0.5f);
		StatAnimElapsed = 0.f;
		bContentBound = true;
		SelectedRow = 0;
	}

	UpdateRowSelectionVisuals();
}

void UCatchScreenWidget::TickCard(float DeltaTime)
{
	UFishingComponent* Comp = FishingComponent.Get();
	const bool bCatch = Comp && Comp->GetState() == EFishingState::CatchScreen;

	if (bCatch && !bWasCatchScreen)
	{
		Phase = ECatchCardPhase::Entering;
		PhaseElapsed = 0.f;
		bContentBound = false;
		SelectedRow = 0;
		// catch_fanfare is played from Multicast LandSplash (works under -nullrhi).
	}
	else if (!bCatch && bWasCatchScreen
		&& (Phase == ECatchCardPhase::Open || Phase == ECatchCardPhase::Entering))
	{
		Phase = ECatchCardPhase::Exiting;
		PhaseElapsed = 0.f;
	}
	bWasCatchScreen = bCatch;

	PhaseElapsed += DeltaTime;

	switch (Phase)
	{
	case ECatchCardPhase::Entering:
	{
		const float T = FMath::Clamp(PhaseElapsed / 0.35f, 0.f, 1.f);
		ApplySlide(CatchScreenWidgetPrivate::EaseOutCubic(T));
		if (PanelBox.IsValid())
		{
			PanelBox->SetVisibility(EVisibility::SelfHitTestInvisible);
		}
		if (bCatch)
		{
			RefreshContent(Comp);
		}
		if (T >= 1.f)
		{
			Phase = ECatchCardPhase::Open;
			PhaseElapsed = 0.f;
			ApplySlide(1.f);
		}
		break;
	}
	case ECatchCardPhase::Open:
		ApplySlide(1.f);
		if (PanelBox.IsValid())
		{
			PanelBox->SetVisibility(EVisibility::SelfHitTestInvisible);
		}
		if (bCatch)
		{
			RefreshContent(Comp);
		}
		break;
	case ECatchCardPhase::Exiting:
	{
		const float T = FMath::Clamp(PhaseElapsed / 0.25f, 0.f, 1.f);
		ApplySlide(1.f - T);
		if (PanelBox.IsValid())
		{
			PanelBox->SetVisibility(EVisibility::HitTestInvisible);
		}
		if (T >= 1.f)
		{
			Phase = ECatchCardPhase::Hidden;
			PhaseElapsed = 0.f;
			bContentBound = false;
			if (PanelBox.IsValid())
			{
				PanelBox->SetVisibility(EVisibility::Collapsed);
			}
		}
		break;
	}
	case ECatchCardPhase::Hidden:
	default:
		if (PanelBox.IsValid())
		{
			PanelBox->SetVisibility(EVisibility::Collapsed);
		}
		break;
	}

	if (Phase == ECatchCardPhase::Entering || Phase == ECatchCardPhase::Open)
	{
		const int32 Len = LengthCount.Tick(DeltaTime);
		const int32 Wgt = WeightCount.Tick(DeltaTime);
		if (LengthText.IsValid())
		{
			LengthText->SetText(FText::FromString(FString::Printf(TEXT("%d cm"), Len)));
		}
		if (WeightText.IsValid())
		{
			WeightText->SetText(FText::FromString(FString::Printf(TEXT("%.2f kg"), Wgt / 100.f)));
		}
	}
}

void UCatchScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	FPikeUITheme::EnsureInitialized();
	if (APlayerController* PC = GetOwningPlayer())
	{
		FPikeUITheme::UpdateInputDeviceFromController(PC);
	}
	TickCard(InDeltaTime);
}
