// Pike Hunter - C++-only Tab menu (nav rail + 9 pages) built from the Nordic-dusk UI kit.

#include "Equipment/InventoryWidget.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Boats/BoatCatalog.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Competition/EventCatalog.h"
#include "Competition/EventComponent.h"
#include "Competition/EventSchedule.h"
#include "Competition/LeaderboardSubsystem.h"
#include "Competition/TournamentManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Equipment/EquipmentCatalog.h"
#include "Equipment/InventoryComponent.h"
#include "Fishing/FishActivity.h"
#include "Fishing/FishData.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Lake/LakeCatalog.h"
#include "Misc/PackageName.h"
#include "Net/PikeSessionSubsystem.h"
#include "Progression/PlayerProfileComponent.h"
#include "Progression/ProgressionData.h"
#include "Quests/QuestCatalog.h"
#include "Quests/QuestComponent.h"
#include "Styling/StyleDefaults.h"
#include "UI/PikeUITheme.h"
#include "UI/PikeWidgets.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

/** Snapshot of everything the builders need (gathered once per tick). */
struct FInventoryMenuCtx
{
	UInventoryComponent* Inv = nullptr;
	const UPlayerProfileComponent* Profile = nullptr;
	EMenuPage Page = EMenuPage::Inventory;
	int32 Cat = 0;
	int32 Item = 0;
	int32 Coins = 0;
	int32 Level = 1;
	FName CurrentLakeId = NAME_None;
	FString CurrentLakeName;
};

// ============================================================================
// SInventoryClickable
// ============================================================================

void SInventoryClickable::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	Accent = InArgs._Accent.A > 0.f ? InArgs._Accent : FPikeUITheme::Accent();
	bButton = InArgs._bButton;
	bSelected = InArgs._bSelected;
	bDimmed = InArgs._bDimmed;
	OnClicked = InArgs._OnClicked;
	OnDoubleClicked = InArgs._OnDoubleClicked;

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SAssignNew(Root, SBorder)
			.BorderImage(&FPikeUITheme::PanelFillBrush())
			.Padding(InArgs._Padding)
			[
				InArgs._Content.Widget
			]
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Fill)
		.Padding(FMargin(0.f, FPikeUITheme::Scaled(8.f)))
		[
			SAssignNew(SelectBar, SBorder)
			.BorderImage(&FPikeUITheme::WhiteBrush())
			.BorderBackgroundColor(FSlateColor(Accent))
			.Visibility(EVisibility::Collapsed)
			[
				SNew(SBox).WidthOverride(FPikeUITheme::Scaled(4.f))
			]
		]
	];
	RefreshChrome();
}

void SInventoryClickable::SetSelected(bool bInSelected)
{
	if (bSelected != bInSelected)
	{
		bSelected = bInSelected;
		RefreshChrome();
	}
}

void SInventoryClickable::SetDimmed(bool bInDimmed)
{
	if (bDimmed != bInDimmed)
	{
		bDimmed = bInDimmed;
		RefreshChrome();
	}
}

void SInventoryClickable::RefreshChrome()
{
	if (!Root.IsValid())
	{
		return;
	}
	FLinearColor Bg(1.f, 1.f, 1.f, 0.06f);
	if (bButton)
	{
		if (bDimmed)
		{
			Bg = FLinearColor(1.f, 1.f, 1.f, bHovered ? 0.16f : 0.10f);
		}
		else
		{
			Bg = FLinearColor(Accent.R, Accent.G, Accent.B, bHovered ? 1.0f : 0.88f);
		}
	}
	else
	{
		if (bHovered)
		{
			Bg = FLinearColor(1.f, 1.f, 1.f, 0.12f);
		}
		if (bSelected)
		{
			Bg = FLinearColor(Accent.R, Accent.G, Accent.B, 0.22f);
		}
	}
	Root->SetBorderBackgroundColor(FSlateColor(Bg));
	if (SelectBar.IsValid())
	{
		SelectBar->SetVisibility((!bButton && bSelected) ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
}

FReply SInventoryClickable::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		OnClicked.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SInventoryClickable::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (OnDoubleClicked.IsBound())
		{
			OnDoubleClicked.Execute();
		}
		else
		{
			OnClicked.ExecuteIfBound();
		}
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SInventoryClickable::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
	bHovered = true;
	RefreshChrome();
}

void SInventoryClickable::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	bHovered = false;
	RefreshChrome();
}

// ============================================================================
// Private helpers (data + small widget factories)
// ============================================================================

namespace InventoryWidgetPrivate
{
	constexpr float PanelW1080 = 1560.f;
	constexpr float PanelH1080 = 860.f;
	constexpr float RailW1080 = 320.f;
	constexpr float HeaderH1080 = 80.f;
	constexpr float FooterH1080 = 56.f;
	constexpr float DetailW1080 = 440.f;
	// Tall enough for a 2-line title + status badge without clipping/overlap.
	constexpr float CardW1080 = 232.f;
	constexpr float CardH1080 = 168.f;
	constexpr int32 GridColumns = 3;

	inline float S(float Px1080)
	{
		return FPikeUITheme::Scaled(Px1080);
	}

	inline FMargin M(float L, float T, float R, float B)
	{
		return FMargin(S(L), S(T), S(R), S(B));
	}

	inline FMargin M(float All)
	{
		return FMargin(S(All));
	}

	inline FLinearColor DarkText()
	{
		return FLinearColor(0.05f, 0.08f, 0.10f, 1.f);
	}

	inline FLinearColor DimColor()
	{
		return FLinearColor(0.55f, 0.60f, 0.64f, 1.f);
	}

	// ---- Text / icon factories ----

	TSharedRef<STextBlock> MakeText(const FText& Text, float Px1080, const FLinearColor& Color,
		bool bWrap = false, ETextJustify::Type Justify = ETextJustify::Left)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(FPikeUITheme::FontBody(Px1080))
			.ColorAndOpacity(FSlateColor(Color))
			.AutoWrapText(bWrap)
			.Justification(Justify);
	}

	TSharedRef<STextBlock> MakeNumText(const FText& Text, float Px1080, const FLinearColor& Color,
		ETextJustify::Type Justify = ETextJustify::Left)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(FPikeUITheme::FontNumber(Px1080))
			.ColorAndOpacity(FSlateColor(Color))
			.Justification(Justify);
	}

	TSharedRef<STextBlock> MakeHeadText(const FText& Text, float Px1080, const FLinearColor& Color, bool bWrap = false)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(FPikeUITheme::FontHeading(Px1080))
			.ColorAndOpacity(FSlateColor(Color))
			.AutoWrapText(bWrap);
	}

	TSharedRef<SWidget> MakeIcon(FName Icon, float Px1080, const FLinearColor& Color)
	{
		return SNew(SPikeIcon)
			.Icon(Icon)
			.Size1080(Px1080)
			.Color(Color);
	}

	/** Small rounded chip: optional icon + label. */
	TSharedRef<SWidget> MakeChip(FName Icon, const FText& Label, const FLinearColor& Color, bool bNumber = false)
	{
		return SNew(SBorder)
			.BorderImage(&FPikeUITheme::ChipFillBrush())
			.BorderBackgroundColor(FSlateColor(FLinearColor(Color.R, Color.G, Color.B, 0.16f)))
			.Padding(M(10.f, 4.f, 10.f, 4.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, S(6.f), 0.f)
				[
					SNew(SPikeIcon).Icon(Icon).Size1080(FPikeUITheme::SecondaryPx).Color(Color)
					.Visibility(Icon.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					bNumber
						? MakeNumText(Label, FPikeUITheme::SecondaryPx, Color)
						: MakeText(Label, FPikeUITheme::SecondaryPx, Color)
				]
			];
	}

	/** Header chip with a text block the caller keeps to update later. */
	TSharedRef<SWidget> MakeValueChip(FName Icon, TSharedPtr<STextBlock>& OutText, const FLinearColor& Color,
		bool bNumber, const FText& InitialText)
	{
		return SNew(SBorder)
			.BorderImage(&FPikeUITheme::ChipFillBrush())
			.BorderBackgroundColor(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.10f)))
			.Padding(M(12.f, 5.f, 12.f, 5.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, S(6.f), 0.f)
				[
					SNew(SPikeIcon).Icon(Icon).Size1080(FPikeUITheme::EmphasisPx).Color(Color)
					.Visibility(Icon.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(OutText, STextBlock)
					.Text(InitialText)
					.Font(bNumber ? FPikeUITheme::FontNumber(FPikeUITheme::EmphasisPx) : FPikeUITheme::FontBody(FPikeUITheme::EmphasisPx))
					.ColorAndOpacity(FSlateColor(Color))
				]
			];
	}

	/** Dark inset panel used by the detail column and cards. */
	TSharedRef<SWidget> MakeInsetPanel(const TSharedRef<SWidget>& Inner, float Pad1080 = 16.f, float Alpha = 0.28f)
	{
		return SNew(SBorder)
			.BorderImage(&FPikeUITheme::PanelFillBrush())
			.BorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, Alpha)))
			.Padding(M(Pad1080))
			[
				Inner
			];
	}

	TSharedRef<SWidget> MakeEmptyState(FName Icon, const FText& Message)
	{
		return SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					MakeIcon(Icon, 64.f, FLinearColor(1.f, 1.f, 1.f, 0.25f))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, S(12.f), 0.f, 0.f)
				[
					SNew(SBox)
					.MaxDesiredWidth(S(560.f))
					[
						MakeText(Message, FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary(), true, ETextJustify::Center)
					]
				]
			];
	}

	/** Label (left, secondary) + value (right, number font). */
	TSharedRef<SWidget> MakeInfoRow(const FText& Label, const FText& Value, const FLinearColor& ValueColor)
	{
		return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			MakeText(Label, FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary())
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeNumText(Value, FPikeUITheme::BodyPx, ValueColor)
		];
	}

	FText SectionLabel(const FText& Text)
	{
		// Culture-aware uppercasing (Turkish i/İ).
		return Text.ToUpper();
	}

	// ---- Labels / icons ----

	FText CategoryText(EEquipmentCategory Category)
	{
		switch (Category)
		{
		case EEquipmentCategory::Rod: return NSLOCTEXT("PikeUI", "Menu_CatRod", "Rod");
		case EEquipmentCategory::Reel: return NSLOCTEXT("PikeUI", "Menu_CatReel", "Reel");
		case EEquipmentCategory::Line: return NSLOCTEXT("PikeUI", "Menu_CatLine", "Line");
		case EEquipmentCategory::Lure: return NSLOCTEXT("PikeUI", "Menu_CatLure", "Lure");
		case EEquipmentCategory::Leader: return NSLOCTEXT("PikeUI", "Menu_CatLeader", "Leader");
		case EEquipmentCategory::Boat: return NSLOCTEXT("PikeUI", "Menu_CatBoat", "Boat");
		default: return NSLOCTEXT("PikeUI", "Menu_CatUnknown", "?");
		}
	}

	FName CategoryIcon(EEquipmentCategory Category)
	{
		switch (Category)
		{
		case EEquipmentCategory::Rod: return FName(TEXT("phishing"));
		case EEquipmentCategory::Reel: return FName(TEXT("album"));
		case EEquipmentCategory::Line: return FName(TEXT("timeline"));
		case EEquipmentCategory::Lure: return FName(TEXT("set_meal"));
		case EEquipmentCategory::Leader: return FName(TEXT("link"));
		case EEquipmentCategory::Boat: return FName(TEXT("sailing"));
		default: return FName(TEXT("help"));
		}
	}

	FText PageLabel(EMenuPage Page)
	{
		switch (Page)
		{
		case EMenuPage::Inventory: return NSLOCTEXT("PikeUI", "Menu_PageInventory", "Inventory");
		case EMenuPage::Shop: return NSLOCTEXT("PikeUI", "Menu_PageShop", "Shop");
		case EMenuPage::Map: return NSLOCTEXT("PikeUI", "Menu_PageMap", "Map");
		case EMenuPage::Quests: return NSLOCTEXT("PikeUI", "Menu_PageQuests", "Quests");
		case EMenuPage::Journal: return NSLOCTEXT("PikeUI", "Menu_PageJournal", "Journal");
		case EMenuPage::Trophies: return NSLOCTEXT("PikeUI", "Menu_PageTrophies", "Trophies");
		case EMenuPage::Online: return NSLOCTEXT("PikeUI", "Menu_PageOnline", "Online");
		case EMenuPage::Boards: return NSLOCTEXT("PikeUI", "Menu_PageBoards", "Boards");
		case EMenuPage::Events: return NSLOCTEXT("PikeUI", "Menu_PageEvents", "Events");
		default: return FText::GetEmpty();
		}
	}

	FName PageIcon(EMenuPage Page)
	{
		switch (Page)
		{
		case EMenuPage::Inventory: return FName(TEXT("backpack"));
		case EMenuPage::Shop: return FName(TEXT("storefront"));
		case EMenuPage::Map: return FName(TEXT("map"));
		case EMenuPage::Quests: return FName(TEXT("assignment"));
		case EMenuPage::Journal: return FName(TEXT("menu_book"));
		case EMenuPage::Trophies: return FName(TEXT("emoji_events"));
		case EMenuPage::Online: return FName(TEXT("public"));
		case EMenuPage::Boards: return FName(TEXT("leaderboard"));
		case EMenuPage::Events: return FName(TEXT("event"));
		default: return NAME_None;
		}
	}

	const TCHAR* RarityLabel(EFishRarity Rarity)
	{
		switch (Rarity)
		{
		case EFishRarity::Legendary: return TEXT("Legendary");
		case EFishRarity::Rare: return TEXT("Rare");
		case EFishRarity::Uncommon: return TEXT("Uncommon");
		case EFishRarity::Common:
		default: return TEXT("Common");
		}
	}

	FLinearColor RarityColor(EFishRarity Rarity)
	{
		switch (Rarity)
		{
		case EFishRarity::Legendary: return FPikeUITheme::RarityLegendary();
		case EFishRarity::Rare: return FPikeUITheme::RarityRare();
		case EFishRarity::Uncommon: return FPikeUITheme::RarityUncommon();
		case EFishRarity::Common:
		default: return FPikeUITheme::RarityCommon();
		}
	}

	const FSpeciesRecord* FindSpeciesRecord(const UPlayerProfileComponent* Profile, FName SpeciesId)
	{
		if (!Profile || SpeciesId.IsNone())
		{
			return nullptr;
		}
		for (const FSpeciesRecord& Rec : Profile->SpeciesRecords)
		{
			if (Rec.SpeciesId == SpeciesId && Rec.Count > 0)
			{
				return &Rec;
			}
		}
		return nullptr;
	}

	FString FormatDurationCompact(int64 TotalSeconds)
	{
		const int64 Sec = FMath::Max<int64>(0, TotalSeconds);
		const int64 Days = Sec / 86400;
		const int64 Hours = (Sec % 86400) / 3600;
		if (Days > 0)
		{
			return FString::Printf(TEXT("%lld d %lld h"), Days, Hours);
		}
		const int64 Mins = (Sec % 3600) / 60;
		if (Hours > 0)
		{
			return FString::Printf(TEXT("%lld h %lld m"), Hours, Mins);
		}
		return FString::Printf(TEXT("%lld m"), Mins);
	}

	ESeasonTier InferTierFromRewardCoins(int32 Coins)
	{
		if (Coins >= 1500) return ESeasonTier::Legend;
		if (Coins >= 700) return ESeasonTier::Gold;
		if (Coins >= 300) return ESeasonTier::Silver;
		if (Coins >= 100) return ESeasonTier::Bronze;
		return ESeasonTier::None;
	}

	FText BoardsSpeciesTitle(FName SpeciesId)
	{
		if (SpeciesId == FName(TEXT("pike")))
		{
			return NSLOCTEXT("Inventory", "BoardPike", "Northern Pike");
		}
		if (SpeciesId == FName(TEXT("perch")))
		{
			return NSLOCTEXT("Inventory", "BoardPerch", "European Perch");
		}
		if (SpeciesId == FName(TEXT("zander")))
		{
			return NSLOCTEXT("Inventory", "BoardZander", "Zander");
		}
		if (SpeciesId == FName(TEXT("carp")))
		{
			return NSLOCTEXT("Inventory", "BoardCarp", "Common Carp");
		}
		if (SpeciesId == FName(TEXT("catfish")))
		{
			return NSLOCTEXT("Inventory", "BoardCatfish", "Wels Catfish");
		}
		return FText::FromName(SpeciesId);
	}

	FString LakeShortName(FName LakeId)
	{
		if (const ULakeCatalog* Lakes = ULakeCatalog::Get())
		{
			if (const FLakeDef* Def = Lakes->Find(LakeId))
			{
				return Def->DisplayName.ToString();
			}
		}
		return LakeId.IsNone() ? TEXT("-") : LakeId.ToString();
	}

	FLinearColor BoardRowColor(int32 Rank1Based, bool bLocal)
	{
		if (bLocal)
		{
			return FLinearColor(0.35f, 0.75f, 1.f);
		}
		if (Rank1Based == 1)
		{
			return FLinearColor(1.f, 0.84f, 0.2f); // gold
		}
		if (Rank1Based == 2)
		{
			return FLinearColor(0.75f, 0.75f, 0.8f); // silver
		}
		if (Rank1Based == 3)
		{
			return FLinearColor(0.8f, 0.5f, 0.25f); // bronze
		}
		return FPikeUITheme::TextPrimary();
	}

	FText OnlineStatusLine(const UPikeSessionSubsystem* Sess, UWorld* World)
	{
		if (!Sess)
		{
			return NSLOCTEXT("Inventory", "OnlineStatusOff", "Offline");
		}

		const EPikeSessionState St = Sess->GetState();
		int32 Cur = 1;
		int32 MaxP = Sess->GetMaxPlayers();
		if (World)
		{
			if (AGameModeBase* GM = World->GetAuthGameMode())
			{
				Cur = GM->GetNumPlayers();
			}
		}
		if (St == EPikeSessionState::Hosting)
		{
			return FText::Format(
				NSLOCTEXT("Inventory", "OnlineStatusHost", "Hosting: {0} ({1}/{2})"),
				FText::FromString(Sess->GetRoomName()),
				FText::AsNumber(Cur),
				FText::AsNumber(MaxP));
		}
		if (St == EPikeSessionState::InSession || St == EPikeSessionState::Joining)
		{
			return FText::Format(
				NSLOCTEXT("Inventory", "OnlineStatusIn", "In room: {0} ({1}/{2})"),
				FText::FromString(Sess->GetRoomName()),
				FText::AsNumber(Cur),
				FText::AsNumber(MaxP));
		}
		return NSLOCTEXT("Inventory", "OnlineStatusOff", "Offline");
	}

	FInventoryMenuCtx GatherCtx(UInventoryComponent* Inv)
	{
		FInventoryMenuCtx C;
		C.Inv = Inv;
		C.Page = Inv->GetMenuPage();
		C.Cat = Inv->GetSelectedCategoryIndex();
		C.Item = Inv->GetSelectedItemIndex();
		if (const AActor* Owner = Inv->GetOwner())
		{
			C.Profile = Owner->FindComponentByClass<UPlayerProfileComponent>();
			if (C.Profile)
			{
				C.Coins = C.Profile->GetMoney();
				C.Level = C.Profile->GetLevel();
			}
		}
		const FLakeDef* CurrentLake = ULakeCatalog::GetCurrent(Inv->GetWorld());
		C.CurrentLakeId = CurrentLake ? CurrentLake->LakeId : NAME_None;
		C.CurrentLakeName = CurrentLake
			? CurrentLake->DisplayName.ToString()
			: NSLOCTEXT("PikeUI", "Menu_UnknownLake", "Unknown").ToString();
		return C;
	}

	UInventoryWidget::EMenuItemBadge ComputeItemBadge(
		EMenuPage Page, const UInventoryComponent& Inv, const FEquipmentDef& Def, int32 Level)
	{
		const bool bOwned = Inv.OwnsItem(Def.Id);
		if (Page == EMenuPage::Shop)
		{
			if (bOwned)
			{
				return UInventoryWidget::EMenuItemBadge::Owned;
			}
			if (Level < Def.RequiredLevel)
			{
				return UInventoryWidget::EMenuItemBadge::Locked;
			}
			return UInventoryWidget::EMenuItemBadge::Price;
		}
		return Inv.GetEquipped(Def.Category) == Def.Id
			? UInventoryWidget::EMenuItemBadge::Equipped
			: UInventoryWidget::EMenuItemBadge::Owned;
	}

	// ---- Stat compare model ----

	enum class EStatFmt : uint8
	{
		Mult,
		Seconds,
		Kg,
		Cm,
		Signed,
		Percent
	};

	struct FStatSpec
	{
		FText Label;
		float FEquipmentStats::* Member = nullptr;
		float Neutral = 0.f;
		float BarMax = 1.f;
		bool bLowerBetter = false;
		EStatFmt Fmt = EStatFmt::Mult;
	};

	TArray<FStatSpec> MakeStatSpecs()
	{
		TArray<FStatSpec> Specs;
		auto Add = [&Specs](const FText& Label, float FEquipmentStats::* Member, float Neutral,
			float BarMax, bool bLowerBetter, EStatFmt Fmt)
		{
			FStatSpec Spec;
			Spec.Label = Label;
			Spec.Member = Member;
			Spec.Neutral = Neutral;
			Spec.BarMax = BarMax;
			Spec.bLowerBetter = bLowerBetter;
			Spec.Fmt = Fmt;
			Specs.Add(Spec);
		};
		Add(NSLOCTEXT("PikeUI", "Stat_CastSpeed", "Cast speed"), &FEquipmentStats::CastSpeedMultiplier, 1.f, 2.f, false, EStatFmt::Mult);
		Add(NSLOCTEXT("PikeUI", "Stat_BiteWindow", "Bite window"), &FEquipmentStats::BiteWindowBonusSeconds, 0.f, 1.f, false, EStatFmt::Seconds);
		Add(NSLOCTEXT("PikeUI", "Stat_MaxDrag", "Max drag"), &FEquipmentStats::MaxDragMultiplier, 1.f, 2.f, false, EStatFmt::Mult);
		Add(NSLOCTEXT("PikeUI", "Stat_ReelPower", "Reel power"), &FEquipmentStats::ReelPowerMultiplier, 1.f, 2.f, false, EStatFmt::Mult);
		Add(NSLOCTEXT("PikeUI", "Stat_ReelSpeed", "Reel speed"), &FEquipmentStats::ReelSpeedMultiplier, 1.f, 2.f, false, EStatFmt::Mult);
		Add(NSLOCTEXT("PikeUI", "Stat_LineBreak", "Line break"), &FEquipmentStats::LineBreakKg, 0.f, 30.f, false, EStatFmt::Kg);
		Add(NSLOCTEXT("PikeUI", "Stat_MaxLine", "Max line"), &FEquipmentStats::MaxLineLengthCm, 0.f, 13000.f, false, EStatFmt::Cm);
		Add(NSLOCTEXT("PikeUI", "Stat_BiteWait", "Bite wait"), &FEquipmentStats::BiteWaitMultiplier, 1.f, 1.5f, true, EStatFmt::Mult);
		Add(NSLOCTEXT("PikeUI", "Stat_SizeBias", "Size bias"), &FEquipmentStats::SizeBias, 0.f, 1.f, false, EStatFmt::Signed);
		Add(NSLOCTEXT("PikeUI", "Stat_ToothProof", "Tooth proof"), &FEquipmentStats::ToothProof, 0.f, 1.f, false, EStatFmt::Percent);
		return Specs;
	}

	FString FormatStat(EStatFmt Fmt, float Value)
	{
		switch (Fmt)
		{
		case EStatFmt::Seconds: return FString::Printf(TEXT("+%.1f s"), Value);
		case EStatFmt::Kg: return FString::Printf(TEXT("%.0f kg"), Value);
		case EStatFmt::Cm: return FString::Printf(TEXT("%.0f cm"), Value);
		case EStatFmt::Signed: return FString::Printf(TEXT("%+.2f"), Value);
		case EStatFmt::Percent: return FString::Printf(TEXT("%.0f%%"), Value * 100.f);
		case EStatFmt::Mult:
		default: return FString::Printf(TEXT("x%.2f"), Value);
		}
	}

	// ---- Lake data ----

	struct FLakeSpeciesRow
	{
		FString Name;
		FString BestPeriod;
		int32 Pct = 0;
	};

	/** Same weighting as the old text list: base weight * lake multiplier, as a share of the total. */
	void GatherLakeSpecies(const FLakeDef& Lake, TArray<FLakeSpeciesRow>& OutRows)
	{
		OutRows.Reset();
		const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
		if (!SpeciesCat)
		{
			return;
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
			return;
		}

		for (const TPair<FName, float>& Pair : Weights)
		{
			const UFishData* Fish = SpeciesCat->Find(Pair.Key);
			FLakeSpeciesRow Row;
			Row.Name = Fish ? Fish->SpeciesName.ToString() : Pair.Key.ToString();
			Row.Pct = FMath::RoundToInt(100.f * Pair.Value / Total);
			if (Fish)
			{
				const FText Best = FFishActivity::BestPeriodLabel(*Fish);
				if (!Best.IsEmpty())
				{
					Row.BestPeriod = Best.ToString();
				}
			}
			OutRows.Add(Row);
		}
	}

	// ---- Online model ----

	struct FOnlineRowModel
	{
		FString Title;
		FString Detail;
		FString Action;
		FName Icon = NAME_None;
		bool bActive = true;
		bool bTournament = false;
	};

	struct FOnlineModel
	{
		TArray<FOnlineRowModel> Rows;
		FText Status;
		int32 TournamentRow = INDEX_NONE;
		bool bTournamentAdjustable = false;
		int32 DurationChoice = 0;
	};

	void GatherOnlineModel(const FInventoryMenuCtx& C, FOnlineModel& Out)
	{
		UWorld* World = C.Inv->GetWorld();
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		UPikeSessionSubsystem* Sess = GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;
		Out.Status = OnlineStatusLine(Sess, World);
		Out.DurationChoice = C.Inv->GetTournamentDurationChoiceIndex();

		auto AddRow = [&Out](const FString& Title, const FString& Detail, const FString& Action,
			FName Icon, bool bActive, bool bTournament)
		{
			FOnlineRowModel Row;
			Row.Title = Title;
			Row.Detail = Detail;
			Row.Action = Action;
			Row.Icon = Icon;
			Row.bActive = bActive;
			Row.bTournament = bTournament;
			Out.Rows.Add(Row);
		};

		if (!Sess)
		{
			AddRow(NSLOCTEXT("Inventory", "OnlineUnavailable", "Online unavailable").ToString(),
				FString(), FString(), FName(TEXT("info")), false, false);
			return;
		}

		const EPikeSessionState St = Sess->GetState();
		if (St == EPikeSessionState::Hosting || St == EPikeSessionState::InSession
			|| St == EPikeSessionState::Joining)
		{
			AddRow(NSLOCTEXT("Inventory", "OnlineLeave", "Leave room").ToString(),
				NSLOCTEXT("Inventory", "OnlineLeaveDetail", "Backspace or Enter leaves the room.").ToString(),
				NSLOCTEXT("PikeUI", "Menu_ActLeave", "Leave room").ToString(),
				FName(TEXT("logout")), true, false);
		}
		else
		{
			AddRow(NSLOCTEXT("Inventory", "OnlineHost", "Host room").ToString(),
				NSLOCTEXT("Inventory", "OnlineHostDetail", "Create a LAN room on this lake (max 4).").ToString(),
				NSLOCTEXT("PikeUI", "Menu_ActHost", "Host room").ToString(),
				FName(TEXT("add_circle")), true, false);
			AddRow(NSLOCTEXT("Inventory", "OnlineFind", "Find rooms").ToString(),
				NSLOCTEXT("Inventory", "OnlineFindDetail", "Search LAN for open rooms.").ToString(),
				NSLOCTEXT("PikeUI", "Menu_ActFind", "Find rooms").ToString(),
				FName(TEXT("search")), true, false);
			const TArray<FPikeSessionInfo>& Found = Sess->GetFoundSessions();
			for (const FPikeSessionInfo& Info : Found)
			{
				AddRow(
					FString::Printf(TEXT("%s  %d/%d  %s  ping %d%s"),
						*Info.RoomName,
						Info.CurPlayers,
						Info.MaxPlayers,
						*Info.LakeId,
						Info.PingMs,
						Info.bVersionOk ? TEXT("") : TEXT("  [ver!]")),
					FString::Printf(TEXT("Host: %s\nLake: %s\nVersion ok: %s"),
						*Info.HostName,
						*Info.LakeId,
						Info.bVersionOk ? TEXT("yes") : TEXT("no")),
					NSLOCTEXT("PikeUI", "Menu_ActJoin", "Join room").ToString(),
					FName(TEXT("groups")), true, false);
			}
		}

		const ATournamentManager* Tourney = ATournamentManager::Get(World);
		APlayerController* PC = nullptr;
		if (APawn* Pawn = Cast<APawn>(C.Inv->GetOwner()))
		{
			PC = Cast<APlayerController>(Pawn->GetController());
		}
		const bool bHost = ATournamentManager::IsCallerHost(World, PC);
		const bool bBusy = Tourney && Tourney->State != ETournamentState::Idle;
		const int32 Mins = ATournamentManager::MinutesForChoiceIndex(C.Inv->GetTournamentDurationChoiceIndex());
		if (bBusy)
		{
			AddRow(NSLOCTEXT("Inventory", "TourneyProgress", "Tournament in progress").ToString(),
				NSLOCTEXT("Inventory", "TourneyProgressDetail", "Wait for the current tournament to finish.").ToString(),
				FString(), FName(TEXT("hourglass_empty")), false, true);
		}
		else if (!bHost)
		{
			AddRow(NSLOCTEXT("Inventory", "TourneyHostOnlyRow", "Start tournament (Host only)").ToString(),
				NSLOCTEXT("Inventory", "TourneyHostOnlyDetail", "Only the room host can start a tournament.").ToString(),
				FString(), FName(TEXT("emoji_events")), false, true);
		}
		else
		{
			AddRow(FText::Format(
					NSLOCTEXT("Inventory", "TourneyStart", "Start tournament  Duration: {0} min"),
					FText::AsNumber(Mins)).ToString(),
				NSLOCTEXT("Inventory", "TourneyStartDetail", "Enter starts. Left/Right: 5 / 10 / 15 min.").ToString(),
				NSLOCTEXT("PikeUI", "Menu_ActStart", "Start tournament").ToString(),
				FName(TEXT("emoji_events")), true, true);
			Out.bTournamentAdjustable = true;
		}
		Out.TournamentRow = Out.Rows.Num() - 1;
	}

	// ---- Events model ----

	struct FEventsModel
	{
		FString SeasonLine;
		bool bHasChallenge = false;
		FString ChallengeLine;
		bool bChallengeDone = false;
		int32 ChallengeProgress = 0;
		int32 ChallengeTarget = 1;
		FString FeaturedLine;
		FString TierLine;
		float TierBar = 0.f;
		FString LastSeasonLine;
		bool bLastSeasonReward = false;

		FString Key() const
		{
			return FString::Printf(TEXT("%s|%s|%d|%s|%s|%s"),
				*SeasonLine, *ChallengeLine, bChallengeDone ? 1 : 0, *FeaturedLine, *TierLine, *LastSeasonLine);
		}
	};

	void GatherEventsModel(const FInventoryMenuCtx& C, FEventsModel& Out)
	{
		UEventComponent* Events = C.Inv->GetOwner()
			? C.Inv->GetOwner()->FindComponentByClass<UEventComponent>()
			: nullptr;
		const UEventCatalog* EventCat = Events ? Events->ResolveCatalog() : UEventCatalog::Get();
		const int64 Now = FEventSchedule::NowUnix();
		const int32 W = Events ? Events->WeekIndex : FEventSchedule::WeekIndex(Now);
		const int32 S = Events ? Events->SeasonIndex : FEventSchedule::SeasonIndex(W);
		const int32 Wis = FEventSchedule::WeekInSeason(W) + 1;
		const int64 Left = FEventSchedule::SecondsUntilWeekEnd(Now);

		Out.SeasonLine = FString::Printf(TEXT("Season %d  ·  Week %d/4  ·  %s left"),
			S + 1, Wis, *FormatDurationCompact(Left));

		const FWeeklyChallengeDef* Challenge = EventCat ? EventCat->ChallengeForWeek(W) : nullptr;
		if (Challenge)
		{
			Out.bHasChallenge = true;
			const int32 Progress = Events ? Events->WeeklyProgress : 0;
			const bool bDone = Events && Events->bWeeklyDone;
			Out.bChallengeDone = bDone;
			Out.ChallengeProgress = Progress;
			Out.ChallengeTarget = FMath::Max(1, Challenge->Target);
			if (bDone)
			{
				Out.ChallengeLine = FString::Printf(TEXT("%s   Completed"), *Challenge->Description.ToString());
			}
			else
			{
				Out.ChallengeLine = FString::Printf(TEXT("%s   %d/%d   +%d pts"),
					*Challenge->Description.ToString(),
					Progress,
					Challenge->Target,
					Challenge->SeasonPoints);
			}
		}

		const FName FeaturedId = EventCat ? EventCat->FeaturedSpeciesForWeek(W) : NAME_None;
		Out.FeaturedLine = FString::Printf(TEXT("Featured: %s  +25%% sell price"),
			*BoardsSpeciesTitle(FeaturedId).ToString());

		const int32 Pts = Events ? Events->SeasonPoints : 0;
		const ESeasonTier Tier = EventCat
			? UEventCatalog::TierForPoints(EventCat->SeasonTiers, Pts)
			: ESeasonTier::None;
		const int32 NextThresh = Events ? Events->GetNextTierThreshold() : 100;
		ESeasonTier NextTier = ESeasonTier::Bronze;
		if (Tier == ESeasonTier::Bronze) NextTier = ESeasonTier::Silver;
		else if (Tier == ESeasonTier::Silver) NextTier = ESeasonTier::Gold;
		else if (Tier == ESeasonTier::Gold || Tier == ESeasonTier::Legend) NextTier = ESeasonTier::Legend;

		if (Tier == ESeasonTier::None)
		{
			Out.TierLine = FString::Printf(TEXT("%d / %d  (%s)"),
				Pts, NextThresh, *UEventCatalog::TierDisplayName(NextTier).ToString());
		}
		else if (Tier == ESeasonTier::Legend)
		{
			Out.TierLine = FString::Printf(TEXT("%s  %d"),
				*UEventCatalog::TierDisplayName(Tier).ToString(), Pts);
		}
		else
		{
			Out.TierLine = FString::Printf(TEXT("%s  %d / %d  (%s)"),
				*UEventCatalog::TierDisplayName(Tier).ToString(),
				Pts,
				NextThresh,
				*UEventCatalog::TierDisplayName(NextTier).ToString());
		}
		Out.TierBar = (Tier == ESeasonTier::Legend)
			? 1.f
			: FMath::Clamp(NextThresh > 0 ? static_cast<float>(Pts) / static_cast<float>(NextThresh) : 1.f, 0.f, 1.f);

		const int32 LastCoins = Events ? Events->LastSeasonRewardCoins : 0;
		if (LastCoins > 0)
		{
			const ESeasonTier LastTier = Events && Events->LastSeasonRewardTier != ESeasonTier::None
				? Events->LastSeasonRewardTier
				: InferTierFromRewardCoins(LastCoins);
			Out.bLastSeasonReward = true;
			Out.LastSeasonLine = FString::Printf(TEXT("Last season: %s, +%d coins"),
				*UEventCatalog::TierDisplayName(LastTier).ToString(), LastCoins);
		}
		else
		{
			Out.LastSeasonLine = NSLOCTEXT("Inventory", "EventsNoLastSeason", "Last season: none").ToString();
		}
	}

	// ---- Quests model ----

	struct FQuestRowModel
	{
		FQuestProgressEntry Entry;
		const FQuestDef* Def = nullptr;
		int32 SelectableIndex = INDEX_NONE;
	};

	struct FQuestsModel
	{
		TArray<FQuestRowModel> Dailies;
		TArray<FQuestRowModel> Milestones;
		TArray<FQuestProgressEntry> Selectable;
		const UQuestCatalog* Catalog = nullptr;

		FString Key() const
		{
			FString K;
			for (const FQuestRowModel& R : Dailies)
			{
				K += FString::Printf(TEXT("d%s:%d/%d:%d;"), *R.Entry.QuestId.ToString(), R.Entry.Progress, R.Entry.Target, R.Entry.bCompleted ? 1 : 0);
			}
			for (const FQuestRowModel& R : Milestones)
			{
				K += FString::Printf(TEXT("m%s:%d/%d:%d;"), *R.Entry.QuestId.ToString(), R.Entry.Progress, R.Entry.Target, R.Entry.bCompleted ? 1 : 0);
			}
			K += FString::Printf(TEXT("s%d"), Selectable.Num());
			return K;
		}
	};

	void GatherQuestsModel(const FInventoryMenuCtx& C, FQuestsModel& Out)
	{
		const UQuestComponent* QuestComp = nullptr;
		if (const AActor* Owner = C.Inv->GetOwner())
		{
			QuestComp = Owner->FindComponentByClass<UQuestComponent>();
		}
		Out.Catalog = QuestComp ? QuestComp->ResolveCatalog() : UQuestCatalog::Get();
		const TArray<FQuestProgressEntry> Dailies = QuestComp
			? QuestComp->GetDailyMenuEntries()
			: TArray<FQuestProgressEntry>();
		const TArray<FQuestProgressEntry> Milestones = QuestComp
			? QuestComp->GetMilestoneMenuEntries(10)
			: TArray<FQuestProgressEntry>();
		Out.Selectable = C.Inv->GetMenuQuests();

		auto Fill = [&Out](const TArray<FQuestProgressEntry>& Src, TArray<FQuestRowModel>& Dst)
		{
			for (const FQuestProgressEntry& E : Src)
			{
				FQuestRowModel Row;
				Row.Entry = E;
				Row.Def = Out.Catalog ? Out.Catalog->Find(E.QuestId) : nullptr;
				Row.SelectableIndex = Out.Selectable.IndexOfByPredicate([&E](const FQuestProgressEntry& S)
				{
					return S.QuestId == E.QuestId;
				});
				Dst.Add(Row);
			}
		};
		Fill(Dailies, Out.Dailies);
		Fill(Milestones, Out.Milestones);
	}
}

// ============================================================================
// UInventoryWidget - small public helpers
// ============================================================================

void UInventoryWidget::SetInventoryComponent(UInventoryComponent* InComponent)
{
	InventoryComponent = InComponent;
}

float UInventoryWidget::StatComparePercent(float EquippedValue, float CandidateValue)
{
	if (FMath::IsNearlyZero(EquippedValue, KINDA_SMALL_NUMBER))
	{
		return CandidateValue > 0.f ? 100.f : 0.f;
	}
	return ((CandidateValue - EquippedValue) / FMath::Abs(EquippedValue)) * 100.f;
}

UInventoryWidget::EMenuItemBadge UInventoryWidget::GetSelectedItemBadge() const
{
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (!Inv)
	{
		return EMenuItemBadge::None;
	}
	const EMenuPage Page = Inv->GetMenuPage();
	if (Page != EMenuPage::Inventory && Page != EMenuPage::Shop)
	{
		return EMenuItemBadge::None;
	}
	const TArray<const FEquipmentDef*> Items = Inv->GetMenuItems();
	const int32 Index = Inv->GetSelectedItemIndex();
	if (!Items.IsValidIndex(Index) || !Items[Index])
	{
		return EMenuItemBadge::None;
	}
	int32 Level = 1;
	if (const AActor* Owner = Inv->GetOwner())
	{
		if (const UPlayerProfileComponent* Profile = Owner->FindComponentByClass<UPlayerProfileComponent>())
		{
			Level = Profile->GetLevel();
		}
	}
	return InventoryWidgetPrivate::ComputeItemBadge(Page, *Inv, *Items[Index], Level);
}

UInventoryWidget::EMenuItemBadge UInventoryWidget::ComputeItemBadgeFor(
	EMenuPage Page, const UInventoryComponent& Inv, const FEquipmentDef& Def, int32 Level)
{
	return InventoryWidgetPrivate::ComputeItemBadge(Page, Inv, Def, Level);
}

float UInventoryWidget::GetSelectedCastSpeedComparePercent() const
{
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (!Inv)
	{
		return 0.f;
	}
	const TArray<const FEquipmentDef*> Items = Inv->GetMenuItems();
	const int32 Index = Inv->GetSelectedItemIndex();
	if (!Items.IsValidIndex(Index) || !Items[Index])
	{
		return 0.f;
	}
	const FEquipmentDef& Selected = *Items[Index];
	const FEquipmentDef* Equipped = Inv->GetEquippedDef(Selected.Category);
	const float EquippedValue = Equipped ? Equipped->Stats.CastSpeedMultiplier : 1.f;
	return StatComparePercent(EquippedValue, Selected.Stats.CastSpeedMultiplier);
}

void UInventoryWidget::ReportMenuPaintBounds() const
{
	if (MainPanelBox.IsValid())
	{
		FPikeUITheme::ReportPaintedBounds(MainPanelBox->GetCachedGeometry());
	}
}

void UInventoryWidget::TickForTest(float Dt)
{
	if (!PanelBox.IsValid() && FSlateApplication::IsInitialized())
	{
		TakeWidget();
	}
	NativeTick(FGeometry(), Dt);
}

void UInventoryWidget::NativeConstruct()
{
	Super::NativeConstruct();
	FPikeUITheme::EnsureInitialized();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UInventoryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (APlayerController* PC = GetOwningPlayer())
	{
		FPikeUITheme::UpdateInputDeviceFromController(PC);
	}
	RefreshMenu(InDeltaTime);
}

// ============================================================================
// Shell
// ============================================================================

TSharedRef<SWidget> UInventoryWidget::RebuildWidget()
{
	using namespace InventoryWidgetPrivate;
	FPikeUITheme::EnsureInitialized();

	// Reset all cached state: widgets are about to be recreated.
	RailPills.Reset();
	CategoryPills.Reset();
	BoardPills.Reset();
	Cards.Reset();
	Selectables.Reset();
	PageScrolls.Reset();
	DurationPills.Reset();
	DetailHost.Reset();
	ContentKey.Reset();
	DetailKey.Reset();
	LastStatus.Reset();
	LastLakeName.Reset();
	LastCoins = INDEX_NONE;
	LastLevel = INDEX_NONE;
	AppliedPage = INDEX_NONE;
	AppliedCategory = INDEX_NONE;
	AppliedItem = INDEX_NONE;
	AppliedBoardSpecies = INDEX_NONE;
	FooterPage = INDEX_NONE;
	TournamentRowIndex = INDEX_NONE;
	bWasOpen = false;
	Appear.HideImmediate();
	Appear.Speed = 22.f; // ~0.2 s to settle

	FadeAlpha = MakeShared<float>(0.f);
	const TSharedRef<float> FadeRef = FadeAlpha.ToSharedRef();

	MainPanelBrush = MakeShared<FSlateBrush>();
	*MainPanelBrush = FSlateRoundedBoxBrush(
		FLinearColor(12.f / 255.f, 20.f / 255.f, 26.f / 255.f, 0.92f),
		S(14.f),
		FLinearColor(1.f, 1.f, 1.f, 0.10f),
		1.f);

	// Swallow clicks on the veil / panel chrome so they never reach the game.
	auto SwallowMouse = [](const FGeometry&, const FPointerEvent&) -> FReply
	{
		return FReply::Handled();
	};

	// ----- Nav rail -----
	TSharedRef<SVerticalBox> RailPillBox = SNew(SVerticalBox);
	for (int32 i = 0; i < MenuPageCount; ++i)
	{
		const EMenuPage Page = static_cast<EMenuPage>(i);
		TSharedRef<SPikeTabPill> Pill = SNew(SPikeTabPill)
			.Icon(PageIcon(Page))
			.Label(PageLabel(Page))
			.bRailStyle(true)
			.bSelected(i == 0)
			.OnClicked(SPikeTabPill::FOnClicked::CreateUObject(this, &UInventoryWidget::HandleRailClicked, i));
		RailPills.Add(Pill);
		RailPillBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, S(4.f))
		[
			Pill
		];
	}

	SAssignNew(RailKeyCap, SPikeKeyCap)
		.KeyLabel(NSLOCTEXT("PikeUI", "Menu_PageKeysKb", "Q / E"))
		.ActionLabel(NSLOCTEXT("PikeUI", "Menu_SwitchPage", "Switch page"));

	TSharedRef<SWidget> Rail =
		SNew(SBorder)
		.BorderImage(&FPikeUITheme::PanelFillBrush())
		.BorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.28f)))
		.Padding(M(12.f, 16.f, 12.f, 16.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(S(8.f), 0.f, 0.f, S(14.f))
			[
				MakeHeadText(NSLOCTEXT("PikeUI", "Menu_Brand", "PIKE HUNTER"), FPikeUITheme::EmphasisPx, FPikeUITheme::Accent())
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				RailPillBox
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNullWidget::NullWidget
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(S(4.f), 0.f, 0.f, 0.f)
			[
				RailKeyCap.ToSharedRef()
			]
		];

	// ----- Header -----
	SAssignNew(TitleText, STextBlock)
		.Text(PageLabel(EMenuPage::Inventory))
		.Font(FPikeUITheme::FontDisplay(FPikeUITheme::TitlePx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()));

	TSharedRef<SWidget> CoinsChip = MakeValueChip(FName(TEXT("savings")), CoinsText, FPikeUITheme::Accent(), true,
		FText::AsNumber(0));
	TSharedRef<SWidget> LevelChip = MakeValueChip(NAME_None, LevelText, FPikeUITheme::TextPrimary(), true,
		FText::Format(NSLOCTEXT("PikeUI", "Menu_LvFmt", "Lv {0}"), FText::AsNumber(1)));
	TSharedRef<SWidget> LakeChip = MakeValueChip(FName(TEXT("public")), LakeText, FPikeUITheme::TextSecondary(), false,
		FText::GetEmpty());

	TSharedRef<SWidget> Header =
		SNew(SBox)
		.HeightOverride(S(HeaderH1080))
		.Padding(M(14.f, 0.f, 6.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				TitleText.ToSharedRef()
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S(8.f), 0.f, 0.f, 0.f)
			[
				CoinsChip
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S(8.f), 0.f, 0.f, 0.f)
			[
				LevelChip
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S(8.f), 0.f, 0.f, 0.f)
			[
				LakeChip
			]
		];

	// ----- Footer -----
	SAssignNew(StatusText, STextBlock)
		.Text(FText::GetEmpty())
		.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
		.ColorAndOpacity(FSlateColor(FPikeUITheme::Warning()))
		.Justification(ETextJustify::Right)
		.Visibility(EVisibility::Collapsed);

	TSharedRef<SWidget> Footer =
		SNew(SBox)
		.HeightOverride(S(FooterH1080))
		[
			SNew(SBorder)
			.BorderImage(&FPikeUITheme::PanelFillBrush())
			.BorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.28f)))
			.Padding(M(16.f, 6.f, 16.f, 6.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SAssignNew(FooterHost, SBox)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S(16.f), 0.f, 0.f, 0.f)
				[
					StatusText.ToSharedRef()
				]
			]
		];

	SAssignNew(PageHost, SBox);

	TSharedRef<SWidget> MainPanel =
		SNew(SBorder)
		.BorderImage(MainPanelBrush.Get())
		.Padding(M(10.f))
		.OnMouseButtonDown_Lambda(SwallowMouse)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(S(RailW1080))
				[
					Rail
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(S(10.f), 0.f, 0.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					Header
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					PageHost.ToSharedRef()
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Footer
				]
			]
		];

	// ----- Veil + blur + animated panel -----
	TSharedRef<SWidget> Veil =
		SNew(SBackgroundBlur)
		.BlurStrength(6.f)
		.bApplyAlphaToBlur(true)
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SBorder)
			.BorderImage(&FPikeUITheme::WhiteBrush())
			.BorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.55f)))
			.OnMouseButtonDown_Lambda(SwallowMouse)
		];

	TSharedRef<SWidget> Root = SAssignNew(PanelBox, SBox)
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SBorder)
			.BorderImage(FStyleDefaults::GetNoBrush())
			.Padding(FMargin(0.f))
			.ColorAndOpacity_Lambda([FadeRef]() -> FLinearColor
			{
				return FLinearColor(1.f, 1.f, 1.f, FadeRef.Get());
			})
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					Veil
				]
				+ SOverlay::Slot()
				[
					SAssignNew(AnimBox, SBox)
					.Padding(M(24.f))
					[
						SNew(SScaleBox)
						.Stretch(EStretch::ScaleToFit)
						.StretchDirection(EStretchDirection::DownOnly)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						[
							SAssignNew(MainPanelBox, SBox)
							.WidthOverride(S(PanelW1080))
							.HeightOverride(S(PanelH1080))
							[
								MainPanel
							]
						]
					]
				]
			]
		];

	// Pivot is constant, so set it once here instead of every tick.
	if (AnimBox.IsValid())
	{
		AnimBox->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	}
	return Root;
}

// ============================================================================
// Per-frame driver
// ============================================================================

void UInventoryWidget::RefreshMenu(float DeltaTime)
{
	using namespace InventoryWidgetPrivate;
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (!Inv || !PanelBox.IsValid() || !PageHost.IsValid())
	{
		return;
	}

	const bool bOpen = Inv->IsMenuOpen();
	if (bOpen != bWasOpen)
	{
		bWasOpen = bOpen;
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->SetMenuOpen(bOpen);
		}
		if (bOpen)
		{
			// Fresh open: replay the fade/scale intro and rebuild everything.
			Appear.HideImmediate();
			Appear.Show();
			bAnimSettled = false;
			ContentKey.Reset();
			DetailKey.Reset();
			LakeMapExistsCache.Reset();
			AppliedPage = INDEX_NONE;
			AppliedCategory = INDEX_NONE;
			AppliedItem = INDEX_NONE;
			AppliedBoardSpecies = INDEX_NONE;
			FooterPage = INDEX_NONE;
			SetVisibility(ESlateVisibility::Visible);
		}
		else
		{
			Appear.HideImmediate();
			SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}

	PanelBox->SetVisibility(bOpen ? EVisibility::Visible : EVisibility::Collapsed);
	if (!bOpen)
	{
		return;
	}

	// Fade + scale intro (0.97 -> 1.0).
	const float Alpha = Appear.Tick(DeltaTime);
	if (FadeAlpha.IsValid())
	{
		*FadeAlpha = Alpha;
	}
	if (AnimBox.IsValid() && !bAnimSettled)
	{
		const bool bDone = Alpha > 0.999f;
		const float Scale = bDone ? 1.f : FMath::Lerp(0.97f, 1.f, FMath::Clamp(Alpha, 0.f, 1.f));
		AnimBox->SetRenderTransform(FSlateRenderTransform(Scale));
		if (bDone)
		{
			bAnimSettled = true;
			if (FadeAlpha.IsValid())
			{
				*FadeAlpha = 1.f;
			}
		}
	}

	const FInventoryMenuCtx C = GatherCtx(Inv);

	// Header chips.
	if (CoinsText.IsValid() && C.Coins != LastCoins)
	{
		LastCoins = C.Coins;
		CoinsText->SetText(FText::AsNumber(C.Coins));
	}
	if (LevelText.IsValid() && C.Level != LastLevel)
	{
		LastLevel = C.Level;
		LevelText->SetText(FText::Format(NSLOCTEXT("PikeUI", "Menu_LvFmt", "Lv {0}"), FText::AsNumber(C.Level)));
	}
	if (LakeText.IsValid() && C.CurrentLakeName != LastLakeName)
	{
		LastLakeName = C.CurrentLakeName;
		LakeText->SetText(FText::FromString(C.CurrentLakeName));
	}

	// Footer hints depend on page + input device.
	const bool bPad = FPikeUITheme::PrefersGamepad();
	if (FooterPage != static_cast<int32>(C.Page) || bFooterGamepad != bPad)
	{
		bFooterGamepad = bPad;
		RebuildFooter(C.Page);
	}

	// Page content (cards / rows) rebuild only when the underlying data changes.
	const FString NewKey = MakeContentKey(C);
	if (NewKey != ContentKey)
	{
		ContentKey = NewKey;
		RebuildPage(C);
		AppliedCategory = INDEX_NONE;
		AppliedItem = INDEX_NONE;
		AppliedBoardSpecies = INDEX_NONE;
		DetailKey.Reset();
	}

	// Detail column rebuilds when selection or data changes.
	const FString NewDetailKey = FString::Printf(TEXT("%s|%d|%d|%d"),
		*ContentKey, C.Item, C.Cat, Inv->GetTournamentDurationChoiceIndex());
	if (NewDetailKey != DetailKey)
	{
		DetailKey = NewDetailKey;
		RebuildDetail(C);
	}

	ApplySelectionChrome(C);

	// Status line (shop result, travel result, trophy confirm...).
	if (StatusText.IsValid())
	{
		const FString Msg = Inv->GetMenuStatusMessage();
		if (Msg != LastStatus)
		{
			LastStatus = Msg;
			StatusText->SetText(FText::FromString(Msg));
			StatusText->SetVisibility(Msg.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
		}
	}
}

bool UInventoryWidget::DoesLakeMapExist(const FLakeDef& Lake)
{
	if (const bool* Found = LakeMapExistsCache.Find(Lake.LakeId))
	{
		return *Found;
	}
	const bool bExists = FPackageName::DoesPackageExist(Lake.MapPath);
	LakeMapExistsCache.Add(Lake.LakeId, bExists);
	return bExists;
}

FString UInventoryWidget::MakeContentKey(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	FString Key = FString::Printf(TEXT("P%d|"), static_cast<int32>(C.Page));

	switch (C.Page)
	{
	case EMenuPage::Map:
	{
		Key += FString::Printf(TEXT("L%d|%s|"), C.Level, *C.CurrentLakeId.ToString());
		for (const FLakeDef* Lake : C.Inv->GetMenuLakes())
		{
			if (Lake)
			{
				Key += FString::Printf(TEXT("%s:%d;"), *Lake->LakeId.ToString(), DoesLakeMapExist(*Lake) ? 1 : 0);
			}
		}
		break;
	}
	case EMenuPage::Quests:
	{
		FQuestsModel Model;
		GatherQuestsModel(C, Model);
		Key += Model.Key();
		break;
	}
	case EMenuPage::Journal:
	{
		for (const UFishData* Fish : C.Inv->GetMenuSpecies())
		{
			if (!Fish)
			{
				continue;
			}
			const FSpeciesRecord* Rec = FindSpeciesRecord(C.Profile, Fish->SpeciesId);
			Key += FString::Printf(TEXT("%s:%d:%d;"), *Fish->SpeciesId.ToString(),
				Rec ? Rec->Count : 0, Rec ? FMath::RoundToInt(Rec->BestLengthCm * 10.f) : 0);
		}
		break;
	}
	case EMenuPage::Trophies:
	{
		for (const FCaughtFish& F : C.Inv->GetMenuTrophiesSorted())
		{
			Key += FString::Printf(TEXT("%s:%.1f:%.2f;"), *F.SpeciesId.ToString(), F.LengthCm, F.WeightKg);
		}
		break;
	}
	case EMenuPage::Online:
	{
		FOnlineModel Model;
		GatherOnlineModel(C, Model);
		Key += Model.Status.ToString();
		for (const FOnlineRowModel& Row : Model.Rows)
		{
			Key += FString::Printf(TEXT("|%s|%d"), *Row.Title, Row.bActive ? 1 : 0);
		}
		break;
	}
	case EMenuPage::Boards:
	{
		Key += FString::Printf(TEXT("S%d|%s|"), C.Inv->GetBoardsSpeciesIndex(), *C.Inv->GetCachedLeaderboardBoardId().ToString());
		for (const FLeaderboardEntry& E : C.Inv->GetCachedLeaderboard())
		{
			Key += FString::Printf(TEXT("%s:%.1f:%s:%d;"), *E.PlayerName, E.Value, *E.LakeId.ToString(), E.bIsLocalPlayer ? 1 : 0);
		}
		break;
	}
	case EMenuPage::Events:
	{
		FEventsModel Model;
		GatherEventsModel(C, Model);
		Key += Model.Key();
		break;
	}
	case EMenuPage::Inventory:
	case EMenuPage::Shop:
	default:
	{
		Key += FString::Printf(TEXT("C%d|L%d|"), C.Cat, C.Level);
		for (const FEquipmentDef* Def : C.Inv->GetMenuItems())
		{
			if (!Def)
			{
				continue;
			}
			Key += FString::Printf(TEXT("%s:%d:%d:%d;"),
				*Def->Id.ToString(),
				C.Inv->OwnsItem(Def->Id) ? 1 : 0,
				C.Inv->GetEquipped(Def->Category) == Def->Id ? 1 : 0,
				C.Coins >= Def->Price ? 1 : 0);
		}
		break;
	}
	}
	return Key;
}

void UInventoryWidget::ApplySelectionChrome(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;

	if (AppliedPage != static_cast<int32>(C.Page))
	{
		AppliedPage = static_cast<int32>(C.Page);
		for (int32 i = 0; i < RailPills.Num(); ++i)
		{
			if (RailPills[i].IsValid())
			{
				RailPills[i]->SetSelected(i == AppliedPage);
			}
		}
		if (TitleText.IsValid())
		{
			TitleText->SetText(PageLabel(C.Page));
		}
	}

	if (AppliedCategory != C.Cat)
	{
		AppliedCategory = C.Cat;
		for (int32 i = 0; i < CategoryPills.Num(); ++i)
		{
			if (CategoryPills[i].IsValid())
			{
				CategoryPills[i]->SetSelected(i == C.Cat);
			}
		}
	}

	const int32 BoardSpecies = C.Inv->GetBoardsSpeciesIndex();
	if (AppliedBoardSpecies != BoardSpecies)
	{
		AppliedBoardSpecies = BoardSpecies;
		for (int32 i = 0; i < BoardPills.Num(); ++i)
		{
			if (BoardPills[i].IsValid())
			{
				BoardPills[i]->SetSelected(i == BoardSpecies);
			}
		}
	}

	if (AppliedItem != C.Item)
	{
		AppliedItem = C.Item;
		TSharedPtr<SWidget> Focus;
		for (int32 i = 0; i < Cards.Num(); ++i)
		{
			if (Cards[i].IsValid())
			{
				Cards[i]->SetSelected(i == C.Item);
				if (i == C.Item)
				{
					Focus = Cards[i];
				}
			}
		}
		for (int32 i = 0; i < Selectables.Num(); ++i)
		{
			if (Selectables[i].IsValid())
			{
				Selectables[i]->SetSelected(i == C.Item);
				if (i == C.Item)
				{
					Focus = Selectables[i];
				}
			}
		}
		if (Focus.IsValid())
		{
			for (const TSharedPtr<SScrollBox>& Scroll : PageScrolls)
			{
				if (Scroll.IsValid())
				{
					Scroll->ScrollDescendantIntoView(Focus, true);
				}
			}
		}
	}
}

void UInventoryWidget::RebuildFooter(EMenuPage Page)
{
	using namespace InventoryWidgetPrivate;
	if (!FooterHost.IsValid())
	{
		return;
	}
	FooterPage = static_cast<int32>(Page);
	const bool bPad = bFooterGamepad;

	if (RailKeyCap.IsValid())
	{
		RailKeyCap->SetCustom(
			bPad ? NSLOCTEXT("PikeUI", "Menu_PageKeysPad", "LB / RB") : NSLOCTEXT("PikeUI", "Menu_PageKeysKb", "Q / E"),
			NSLOCTEXT("PikeUI", "Menu_SwitchPage", "Switch page"));
	}

	TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
	auto AddCap = [&Box](const FText& Key, const FText& Action)
	{
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(26.f), 0.f)
		[
			SNew(SPikeKeyCap).KeyLabel(Key).ActionLabel(Action)
		];
	};
	auto AddNote = [&Box](const FText& Note)
	{
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(26.f), 0.f)
		[
			MakeText(Note, FPikeUITheme::SecondaryPx, FPikeUITheme::TextSecondary())
		];
	};

	const FText MoveKey = bPad ? NSLOCTEXT("PikeUI", "Menu_KeyMovePad", "D-Pad") : NSLOCTEXT("PikeUI", "Menu_KeyMoveKb", "Arrows");
	const FText ConfirmKey = bPad ? NSLOCTEXT("PikeUI", "Menu_KeyConfirmPad", "A") : NSLOCTEXT("PikeUI", "Menu_KeyConfirmKb", "Enter");
	const FText CloseKey = bPad ? NSLOCTEXT("PikeUI", "Menu_KeyClosePad", "B") : NSLOCTEXT("PikeUI", "Menu_KeyCloseKb", "Tab");
	const FText BackKey = bPad ? NSLOCTEXT("PikeUI", "Menu_KeyBackPad", "B") : NSLOCTEXT("PikeUI", "Menu_KeyBackKb", "Backspace");
	const FText CloseAction = NSLOCTEXT("PikeUI", "Menu_ActClose", "Close");

	switch (Page)
	{
	case EMenuPage::Inventory:
		AddCap(MoveKey, NSLOCTEXT("PikeUI", "Menu_ActBrowse", "Browse"));
		AddCap(ConfirmKey, NSLOCTEXT("PikeUI", "Menu_ActEquip", "Equip"));
		AddCap(CloseKey, CloseAction);
		break;
	case EMenuPage::Shop:
		AddCap(MoveKey, NSLOCTEXT("PikeUI", "Menu_ActBrowse", "Browse"));
		AddCap(ConfirmKey, NSLOCTEXT("PikeUI", "Menu_ActBuy", "Buy"));
		AddCap(CloseKey, CloseAction);
		break;
	case EMenuPage::Map:
		AddCap(MoveKey, NSLOCTEXT("PikeUI", "Menu_ActSelect", "Select"));
		AddCap(ConfirmKey, NSLOCTEXT("PikeUI", "Menu_ActTravel", "Travel"));
		AddCap(CloseKey, CloseAction);
		break;
	case EMenuPage::Quests:
		AddCap(MoveKey, NSLOCTEXT("PikeUI", "Menu_ActSelect", "Select"));
		AddNote(NSLOCTEXT("PikeUI", "Menu_QuestNote", "Rewards are automatic"));
		AddCap(CloseKey, CloseAction);
		break;
	case EMenuPage::Journal:
		AddCap(MoveKey, NSLOCTEXT("PikeUI", "Menu_ActBrowse", "Browse"));
		AddNote(NSLOCTEXT("PikeUI", "Menu_JournalNote", "Browse species records"));
		AddCap(CloseKey, CloseAction);
		break;
	case EMenuPage::Trophies:
		AddCap(MoveKey, NSLOCTEXT("PikeUI", "Menu_ActSelect", "Select"));
		AddCap(ConfirmKey, NSLOCTEXT("PikeUI", "Menu_ActSellTrophy", "Sell trophy"));
		AddCap(CloseKey, CloseAction);
		break;
	case EMenuPage::Online:
		AddCap(MoveKey, NSLOCTEXT("PikeUI", "Menu_ActSelect", "Select"));
		AddCap(ConfirmKey, NSLOCTEXT("PikeUI", "Menu_ActOnline", "Host / find / join / leave"));
		AddCap(BackKey, NSLOCTEXT("PikeUI", "Menu_ActLeaveOrClose", "Leave or close"));
		break;
	case EMenuPage::Boards:
		AddCap(bPad ? NSLOCTEXT("PikeUI", "Menu_KeyLRPad", "D-Pad") : NSLOCTEXT("PikeUI", "Menu_KeyLRKb", "Left / Right"),
			NSLOCTEXT("PikeUI", "Menu_ActSpecies", "Species"));
		AddNote(NSLOCTEXT("PikeUI", "Menu_BoardsNote", "Top 10 best verified length"));
		AddCap(CloseKey, CloseAction);
		break;
	case EMenuPage::Events:
	default:
		AddCap(CloseKey, CloseAction);
		break;
	}

	FooterHost->SetContent(Box);
}

void UInventoryWidget::RebuildPage(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	Cards.Reset();
	Selectables.Reset();
	CategoryPills.Reset();
	BoardPills.Reset();
	PageScrolls.Reset();
	DurationPills.Reset();
	DetailHost.Reset();
	TournamentRowIndex = INDEX_NONE;

	TSharedRef<SWidget> Page = SNullWidget::NullWidget;
	switch (C.Page)
	{
	case EMenuPage::Map: Page = BuildMapPage(C); break;
	case EMenuPage::Quests: Page = BuildQuestsPage(C); break;
	case EMenuPage::Journal: Page = BuildJournalPage(C); break;
	case EMenuPage::Trophies: Page = BuildTrophiesPage(C); break;
	case EMenuPage::Online: Page = BuildOnlinePage(C); break;
	case EMenuPage::Boards: Page = BuildBoardsPage(C); break;
	case EMenuPage::Events: Page = BuildEventsPage(C); break;
	case EMenuPage::Inventory:
	case EMenuPage::Shop:
	default: Page = BuildEquipPage(C); break;
	}

	PageHost->SetContent(
		SNew(SBox)
		.Padding(M(12.f))
		[
			Page
		]);
}

void UInventoryWidget::RebuildDetail(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	if (!DetailHost.IsValid())
	{
		return;
	}

	TSharedPtr<SWidget> Inner;
	switch (C.Page)
	{
	case EMenuPage::Inventory:
	case EMenuPage::Shop: Inner = BuildEquipDetail(C); break;
	case EMenuPage::Journal: Inner = BuildJournalDetail(C); break;
	case EMenuPage::Trophies: Inner = BuildTrophyDetail(C); break;
	case EMenuPage::Online: Inner = BuildOnlineDetail(C); break;
	case EMenuPage::Quests: Inner = BuildQuestDetail(C); break;
	default: break;
	}

	if (Inner.IsValid())
	{
		DetailHost->SetVisibility(EVisibility::Visible);
		DetailHost->SetContent(MakeInsetPanel(Inner.ToSharedRef(), 18.f));
	}
	else
	{
		DetailHost->SetVisibility(EVisibility::Collapsed);
		DetailHost->SetContent(SNullWidget::NullWidget);
	}
}

// ============================================================================
// Shared factories (members because they touch widget arrays / handlers)
// ============================================================================

TSharedRef<SWidget> UInventoryWidget::MakeCardGrid(const TArray<TSharedRef<SWidget>>& CardWidgets)
{
	using namespace InventoryWidgetPrivate;
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Row;
	for (int32 i = 0; i < CardWidgets.Num(); ++i)
	{
		if (i % GridColumns == 0)
		{
			Row = SNew(SHorizontalBox);
			Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, S(8.f))
			[
				Row.ToSharedRef()
			];
		}
		Row->AddSlot().AutoWidth().Padding(0.f, 0.f, S(8.f), 0.f)
		[
			CardWidgets[i]
		];
	}

	TSharedPtr<SScrollBox> Scroll;
	TSharedRef<SWidget> Result =
		SAssignNew(Scroll, SScrollBox)
		.ScrollBarVisibility(EVisibility::Collapsed)
		+ SScrollBox::Slot()
		[
			SNew(SBox).Padding(M(6.f))
			[
				Rows
			]
		];
	PageScrolls.Add(Scroll);
	return Result;
}

TSharedRef<SWidget> UInventoryWidget::MakeActionButton(const FText& Label, FName Icon, bool bActive)
{
	using namespace InventoryWidgetPrivate;
	const FLinearColor TextColor = bActive ? DarkText() : FPikeUITheme::TextSecondary();
	return SNew(SInventoryClickable)
		.bButton(true)
		.bDimmed(!bActive)
		.Padding(M(16.f, 12.f, 16.f, 12.f))
		.OnClicked(SInventoryClickable::FOnActivate::CreateUObject(this, &UInventoryWidget::HandleActionClicked))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNullWidget::NullWidget
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, S(8.f), 0.f)
			[
				SNew(SPikeIcon).Icon(Icon).Size1080(FPikeUITheme::EmphasisPx).Color(TextColor)
				.Visibility(Icon.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(FPikeUITheme::FontNumber(FPikeUITheme::EmphasisPx))
				.ColorAndOpacity(FSlateColor(TextColor))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNullWidget::NullWidget
			]
		];
}

// ============================================================================
// Mouse handlers
// ============================================================================

void UInventoryWidget::SelectItemIndex(int32 Index)
{
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (!Inv || !Inv->IsMenuOpen() || Index < 0)
	{
		return;
	}
	const int32 Current = Inv->GetSelectedItemIndex();
	if (Index != Current)
	{
		// MenuMove wraps modulo the item count, so Delta = target - current lands exactly on target.
		Inv->MenuMove(0, Index - Current);
	}
}

void UInventoryWidget::HandleRailClicked(int32 PageIndex)
{
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (!Inv || !Inv->IsMenuOpen())
	{
		return;
	}
	const int32 Current = static_cast<int32>(Inv->GetMenuPage());
	if (PageIndex != Current)
	{
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->Play2D(EPikeSound::UiClick, 1.f, 1.f);
		}
		Inv->CycleMenuPage(PageIndex - Current);
	}
}

void UInventoryWidget::HandleCategoryClicked(int32 CategoryIndex)
{
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (!Inv || !Inv->IsMenuOpen())
	{
		return;
	}
	const EMenuPage Page = Inv->GetMenuPage();
	if (Page != EMenuPage::Inventory && Page != EMenuPage::Shop)
	{
		return;
	}
	const int32 Current = Inv->GetSelectedCategoryIndex();
	if (CategoryIndex != Current)
	{
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->Play2D(EPikeSound::UiClick, 1.f, 1.f);
		}
		Inv->MenuMove(CategoryIndex - Current, 0);
	}
}

void UInventoryWidget::HandleItemClicked(int32 Index)
{
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Audio->Play2D(EPikeSound::UiClick, 1.f, 1.f);
	}
	SelectItemIndex(Index);
}

void UInventoryWidget::HandleItemDoubleClicked(int32 Index)
{
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (!Inv || !Inv->IsMenuOpen())
	{
		return;
	}
	SelectItemIndex(Index);
	Inv->MenuConfirm();
}

void UInventoryWidget::HandleActionClicked()
{
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (Inv && Inv->IsMenuOpen())
	{
		Inv->MenuConfirm();
	}
}

void UInventoryWidget::HandleBoardsSpeciesClicked(int32 SpeciesIndex)
{
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (!Inv || !Inv->IsMenuOpen() || Inv->GetMenuPage() != EMenuPage::Boards)
	{
		return;
	}
	const int32 Current = Inv->GetBoardsSpeciesIndex();
	if (SpeciesIndex != Current)
	{
		Inv->MenuMove(SpeciesIndex - Current, 0);
	}
}

void UInventoryWidget::HandleDurationClicked(int32 ChoiceIndex)
{
	UInventoryComponent* Inv = InventoryComponent.Get();
	if (!Inv || !Inv->IsMenuOpen() || Inv->GetMenuPage() != EMenuPage::Online || TournamentRowIndex == INDEX_NONE)
	{
		return;
	}
	// Left/Right only changes the duration while the tournament row is selected.
	SelectItemIndex(TournamentRowIndex);
	const int32 Delta = ChoiceIndex - Inv->GetTournamentDurationChoiceIndex();
	if (Delta != 0)
	{
		Inv->MenuMove(Delta, 0);
	}
}

// ============================================================================
// Inventory / Shop
// ============================================================================

TSharedRef<SWidget> UInventoryWidget::BuildEquipPage(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	const bool bShop = C.Page == EMenuPage::Shop;
	const TArray<const FEquipmentDef*> Items = C.Inv->GetMenuItems();

	// Category pills.
	TSharedRef<SHorizontalBox> Pills = SNew(SHorizontalBox);
	for (int32 i = 0; i < EquipmentCategoryCount; ++i)
	{
		const EEquipmentCategory Category = static_cast<EEquipmentCategory>(i);
		TSharedRef<SPikeTabPill> Pill = SNew(SPikeTabPill)
			.Icon(CategoryIcon(Category))
			.Label(CategoryText(Category))
			.bSelected(i == C.Cat)
			.OnClicked(SPikeTabPill::FOnClicked::CreateUObject(this, &UInventoryWidget::HandleCategoryClicked, i));
		CategoryPills.Add(Pill);
		Pills->AddSlot().AutoWidth().Padding(0.f, 0.f, S(8.f), 0.f)
		[
			Pill
		];
	}

	// Card grid.
	TArray<TSharedRef<SWidget>> CardWidgets;
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const FEquipmentDef* Def = Items[i];
		if (!Def)
		{
			continue;
		}
		const UInventoryWidget::EMenuItemBadge Badge = ComputeItemBadge(C.Page, *C.Inv, *Def, C.Level);

		SPikeMenuCard::EBadge KitBadge = SPikeMenuCard::EBadge::None;
		FText BadgeLabel;
		bool bDim = false;
		bool bUnaffordable = false;
		switch (Badge)
		{
		case UInventoryWidget::EMenuItemBadge::Equipped:
			KitBadge = SPikeMenuCard::EBadge::Equipped;
			BadgeLabel = NSLOCTEXT("PikeUI", "Menu_BadgeEquipped", "EQUIPPED");
			break;
		case UInventoryWidget::EMenuItemBadge::Owned:
			KitBadge = SPikeMenuCard::EBadge::Owned;
			BadgeLabel = NSLOCTEXT("PikeUI", "Menu_BadgeOwned", "OWNED");
			break;
		case UInventoryWidget::EMenuItemBadge::Locked:
			KitBadge = SPikeMenuCard::EBadge::Locked;
			BadgeLabel = FText::Format(NSLOCTEXT("PikeUI", "Menu_BadgeLv", "Lv {0}"), FText::AsNumber(Def->RequiredLevel));
			bDim = true;
			break;
		case UInventoryWidget::EMenuItemBadge::Price:
			bUnaffordable = C.Coins < Def->Price;
			KitBadge = bUnaffordable ? SPikeMenuCard::EBadge::None : SPikeMenuCard::EBadge::Price;
			BadgeLabel = FText::AsNumber(Def->Price);
			break;
		default:
			break;
		}

		TSharedRef<SPikeMenuCard> Card = SNew(SPikeMenuCard)
			.Title(Def->DisplayName)
			.Icon(CategoryIcon(Def->Category))
			.Badge(KitBadge)
			.BadgeLabel(BadgeLabel)
			.bSelected(i == C.Item)
			.bDimmed(bDim)
			.CardWidth1080(CardW1080)
			.CardHeight1080(CardH1080)
			.OnClicked(SPikeMenuCard::FOnClicked::CreateUObject(this, &UInventoryWidget::HandleItemClicked, i))
			.OnDoubleClicked(SPikeMenuCard::FOnDoubleClicked::CreateUObject(this, &UInventoryWidget::HandleItemDoubleClicked, i));
		Cards.Add(Card);

		if (bUnaffordable)
		{
			// Kit price badge is fixed teal; draw our own reddish chip in the same corner.
			CardWidgets.Add(
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					Card
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
				.Padding(M(12.f, 0.f, 0.f, 12.f))
				[
					SNew(SBorder)
					.Visibility(EVisibility::HitTestInvisible)
					.BorderImage(&FPikeUITheme::ChipFillBrush())
					.BorderBackgroundColor(FSlateColor(FLinearColor(
						FPikeUITheme::Danger().R, FPikeUITheme::Danger().G, FPikeUITheme::Danger().B, 0.28f)))
					.Padding(M(8.f, 3.f, 8.f, 3.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, S(4.f), 0.f)
						[
							MakeIcon(FName(TEXT("savings")), FPikeUITheme::SecondaryPx, FPikeUITheme::Danger())
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							MakeNumText(BadgeLabel, FPikeUITheme::SecondaryPx, FPikeUITheme::Danger())
						]
					]
				]);
		}
		else
		{
			CardWidgets.Add(Card);
		}
	}

	TSharedRef<SWidget> Grid = SNullWidget::NullWidget;
	if (CardWidgets.Num() > 0)
	{
		Grid = MakeCardGrid(CardWidgets);
	}
	else
	{
		Grid = MakeEmptyState(
			FName(TEXT("backpack")),
			bShop
				? NSLOCTEXT("PikeUI", "Menu_ShopEmpty", "Nothing for sale in this category.")
				: NSLOCTEXT("Inventory", "EmptyInv", "Nothing here yet. Visit the Shop."));
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(10.f))
		[
			Pills
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				Grid
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(S(14.f), 0.f, 0.f, 0.f)
			[
				SAssignNew(DetailHost, SBox).WidthOverride(S(DetailW1080))
			]
		];
}

TSharedPtr<SWidget> UInventoryWidget::BuildEquipDetail(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	const bool bShop = C.Page == EMenuPage::Shop;
	const TArray<const FEquipmentDef*> Items = C.Inv->GetMenuItems();
	const FEquipmentDef* Sel = Items.IsValidIndex(C.Item) ? Items[C.Item] : nullptr;
	if (!Sel)
	{
		return nullptr;
	}

	const bool bOwned = C.Inv->OwnsItem(Sel->Id);
	const bool bEquipped = C.Inv->GetEquipped(Sel->Category) == Sel->Id;
	const UInventoryWidget::EMenuItemBadge Badge = ComputeItemBadge(C.Page, *C.Inv, *Sel, C.Level);

	// Status chip next to the category chip.
	FText StatusLabel;
	FName StatusIcon = NAME_None;
	FLinearColor StatusColor = FPikeUITheme::TextSecondary();
	switch (Badge)
	{
	case UInventoryWidget::EMenuItemBadge::Equipped:
		StatusLabel = NSLOCTEXT("PikeUI", "Menu_BadgeEquipped", "EQUIPPED");
		StatusColor = FPikeUITheme::Accent();
		break;
	case UInventoryWidget::EMenuItemBadge::Owned:
		StatusLabel = NSLOCTEXT("PikeUI", "Menu_BadgeOwned", "OWNED");
		StatusColor = FPikeUITheme::Success();
		break;
	case UInventoryWidget::EMenuItemBadge::Locked:
		StatusLabel = FText::Format(NSLOCTEXT("PikeUI", "Menu_BadgeLv", "Lv {0}"), FText::AsNumber(Sel->RequiredLevel));
		StatusIcon = FName(TEXT("lock"));
		StatusColor = FPikeUITheme::Warning();
		break;
	case UInventoryWidget::EMenuItemBadge::Price:
		StatusLabel = FText::AsNumber(Sel->Price);
		StatusIcon = FName(TEXT("savings"));
		StatusColor = (C.Coins >= Sel->Price) ? FPikeUITheme::Accent() : FPikeUITheme::Danger();
		break;
	default:
		break;
	}

	// Stat rows vs the equipped item of the same category.
	TSharedRef<SVerticalBox> Stats = SNew(SVerticalBox);
	bool bAnyStat = false;
	const FEquipmentDef* EquippedDef = C.Inv->GetEquippedDef(Sel->Category);
	const bool bCompare = EquippedDef != nullptr && EquippedDef->Id != Sel->Id;

	if (Sel->Category == EEquipmentCategory::Boat)
	{
		const UBoatCatalog* Boats = UBoatCatalog::Get();
		const FBoatDef* Def = Boats ? Boats->Find(Sel->Id) : nullptr;
		const FBoatDef* EqBoat = (Boats && EquippedDef) ? Boats->Find(EquippedDef->Id) : nullptr;
		if (Def)
		{
			bAnyStat = true;
			const float KmH = Def->MaxSpeedCmPerSec * 0.036f;
			const float EqKmH = EqBoat ? EqBoat->MaxSpeedCmPerSec * 0.036f : 0.f;
			Stats->AddSlot().AutoHeight()
			[
				SNew(SPikeStatCompareRow)
				.Label(NSLOCTEXT("PikeUI", "Stat_TopSpeed", "Top speed"))
				.ValueText(FText::FromString(FString::Printf(TEXT("%.0f km/h"), KmH)))
				.Bar(FMath::Clamp(KmH / 60.f, 0.f, 1.f))
				.DeltaPercent(StatComparePercent(EqKmH, KmH))
				.bShowDelta(bCompare)
			];
			Stats->AddSlot().AutoHeight()
			[
				SNew(SPikeStatCompareRow)
				.Label(NSLOCTEXT("PikeUI", "Stat_Motor", "Motor"))
				.ValueText(Def->bMotorized ? NSLOCTEXT("PikeUI", "Menu_Yes", "yes") : NSLOCTEXT("PikeUI", "Menu_No", "no"))
				.Bar(Def->bMotorized ? 1.f : 0.f)
				.bShowDelta(false)
			];
		}
	}
	else
	{
		FEquipmentStats NeutralStats;
		const FEquipmentStats& EqStats = EquippedDef ? EquippedDef->Stats : NeutralStats;
		for (const FStatSpec& Spec : MakeStatSpecs())
		{
			const float Cand = Sel->Stats.*(Spec.Member);
			const float Eq = EqStats.*(Spec.Member);
			if (FMath::IsNearlyEqual(Cand, Spec.Neutral) && FMath::IsNearlyEqual(Eq, Spec.Neutral))
			{
				continue;
			}
			bAnyStat = true;
			float Delta = UInventoryWidget::StatComparePercent(Eq, Cand);
			if (Spec.bLowerBetter)
			{
				Delta = -Delta;
			}
			Stats->AddSlot().AutoHeight()
			[
				SNew(SPikeStatCompareRow)
				.Label(Spec.Label)
				.ValueText(FText::FromString(FormatStat(Spec.Fmt, Cand)))
				.Bar(FMath::Clamp(FMath::Abs(Cand) / Spec.BarMax, 0.f, 1.f))
				.DeltaPercent(Delta)
				.bShowDelta(bCompare)
			];
		}
	}
	if (!bAnyStat)
	{
		Stats->AddSlot().AutoHeight()
		[
			MakeText(NSLOCTEXT("PikeUI", "Menu_NoBonuses", "No special bonuses"), FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary())
		];
	}

	// Action button label / state.
	FText ActionLabel;
	FName ActionIcon = NAME_None;
	bool bActionActive = true;
	if (bShop)
	{
		if (bOwned)
		{
			ActionLabel = NSLOCTEXT("PikeUI", "Menu_ActOwned", "Owned");
			ActionIcon = FName(TEXT("check_circle"));
			bActionActive = false;
		}
		else if (C.Level < Sel->RequiredLevel)
		{
			ActionLabel = FText::Format(NSLOCTEXT("PikeUI", "Menu_ActLvReq", "Lv {0} required"), FText::AsNumber(Sel->RequiredLevel));
			ActionIcon = FName(TEXT("lock"));
			bActionActive = false;
		}
		else if (C.Coins < Sel->Price)
		{
			ActionLabel = NSLOCTEXT("PikeUI", "Menu_ActNoCoins", "Not enough coins");
			ActionIcon = FName(TEXT("savings"));
			bActionActive = false;
		}
		else
		{
			ActionLabel = FText::Format(NSLOCTEXT("PikeUI", "Menu_ActBuyPrice", "Buy  {0}"), FText::AsNumber(Sel->Price));
			ActionIcon = FName(TEXT("shopping_cart"));
		}
	}
	else if (bEquipped)
	{
		ActionLabel = NSLOCTEXT("PikeUI", "Menu_ActEquipped", "Equipped");
		ActionIcon = FName(TEXT("check_circle"));
		bActionActive = false;
	}
	else
	{
		ActionLabel = NSLOCTEXT("PikeUI", "Menu_ActEquip", "Equip");
		ActionIcon = FName(TEXT("done"));
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeHeadText(Sel->DisplayName, FPikeUITheme::TitlePx, FPikeUITheme::TextPrimary(), true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, S(8.f), 0.f)
			[
				MakeChip(CategoryIcon(Sel->Category), CategoryText(Sel->Category), FPikeUITheme::TextSecondary())
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				StatusLabel.IsEmpty()
					? SNullWidget::NullWidget
					: MakeChip(StatusIcon, StatusLabel, StatusColor, true)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(12.f), 0.f, 0.f)
		[
			MakeText(Sel->Description, FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary(), true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(16.f), 0.f, S(6.f))
		[
			MakeText(SectionLabel(NSLOCTEXT("PikeUI", "Menu_StatsHeader", "Stats")), FPikeUITheme::SecondaryPx, FPikeUITheme::TextSecondary())
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Stats
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNullWidget::NullWidget
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
		[
			MakeActionButton(ActionLabel, ActionIcon, bActionActive)
		];
}

// ============================================================================
// Map
// ============================================================================

TSharedRef<SWidget> UInventoryWidget::BuildMapPage(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	const TArray<const FLakeDef*> Lakes = C.Inv->GetMenuLakes();

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	Selectables.SetNum(Lakes.Num());

	for (int32 i = 0; i < Lakes.Num(); ++i)
	{
		const FLakeDef* LakePtr = Lakes[i];
		if (!LakePtr)
		{
			continue;
		}
		const FLakeDef& Lake = *LakePtr;
		const bool bCurrent = Lake.LakeId == C.CurrentLakeId;
		const bool bLocked = C.Level < Lake.MinLevel;
		const bool bMapExists = DoesLakeMapExist(Lake);

		// Same status strings as before the redesign.
		FText Status;
		FLinearColor StatusColor = FPikeUITheme::Accent();
		FName StatusIcon = FName(TEXT("near_me"));
		if (bCurrent)
		{
			Status = NSLOCTEXT("Inventory", "LakeCurrent", "CURRENT");
			StatusColor = FPikeUITheme::Success();
			StatusIcon = FName(TEXT("place"));
		}
		else if (bLocked)
		{
			Status = FText::Format(NSLOCTEXT("PikeUI", "Menu_LakeLvReq", "Lv {0} required"), FText::AsNumber(Lake.MinLevel));
			StatusColor = FPikeUITheme::Danger();
			StatusIcon = FName(TEXT("lock"));
		}
		else if (!bMapExists)
		{
			Status = NSLOCTEXT("Inventory", "LakeMapSoon", "Map coming soon");
			StatusColor = DimColor();
			StatusIcon = FName(TEXT("schedule"));
		}
		else
		{
			Status = NSLOCTEXT("Inventory", "LakeTravel", "Travel");
			StatusColor = FPikeUITheme::Accent();
		}

		TArray<FLakeSpeciesRow> Species;
		GatherLakeSpecies(Lake, Species);

		TSharedRef<SVerticalBox> SpeciesBox = SNew(SVerticalBox);
		if (Species.Num() == 0)
		{
			SpeciesBox->AddSlot().AutoHeight()
			[
				MakeText(NSLOCTEXT("Inventory", "LakeNoSpecies", "No species listed"), FPikeUITheme::SecondaryPx, FPikeUITheme::TextSecondary())
			];
		}
		for (const FLakeSpeciesRow& Sp : Species)
		{
			FString Name = Sp.Name;
			if (!Sp.BestPeriod.IsEmpty())
			{
				Name += FString::Printf(TEXT("  (%s)"), *Sp.BestPeriod);
			}
			SpeciesBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, S(6.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						MakeText(FText::FromString(Name), FPikeUITheme::SecondaryPx, FPikeUITheme::TextPrimary())
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S(8.f), 0.f, 0.f, 0.f)
					[
						MakeNumText(FText::FromString(FString::Printf(TEXT("%d%%"), Sp.Pct)), FPikeUITheme::SecondaryPx, FPikeUITheme::Accent())
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(3.f), 0.f, 0.f)
				[
					SNew(SPikeBar)
					.Value(FMath::Clamp(Sp.Pct / 100.f, 0.f, 1.f))
					.FillColor(FPikeUITheme::Accent())
					.Thickness(6.f)
				]
			];
		}

		TSharedRef<SInventoryClickable> CardWidget = SNew(SInventoryClickable)
			.bSelected(i == C.Item)
			.bDimmed(bLocked)
			.Padding(M(18.f))
			.OnClicked(SInventoryClickable::FOnActivate::CreateUObject(this, &UInventoryWidget::HandleItemClicked, i))
			.OnDoubleClicked(SInventoryClickable::FOnActivate::CreateUObject(this, &UInventoryWidget::HandleItemDoubleClicked, i))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						MakeIcon(FName(TEXT("waves")), 44.f, bLocked ? DimColor() : FLinearColor(1.f, 1.f, 1.f, 0.35f))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						MakeChip(StatusIcon, Status, StatusColor, true)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(10.f), 0.f, 0.f)
				[
					MakeHeadText(Lake.DisplayName, FPikeUITheme::TitlePx, bLocked ? FPikeUITheme::TextSecondary() : FPikeUITheme::TextPrimary(), true)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
				[
					MakeText(
						FText::Format(
							NSLOCTEXT("Inventory", "LakeDetailDesc", "{0}\nRequired level: {1}"),
							Lake.Description,
							FText::AsNumber(Lake.MinLevel)),
						FPikeUITheme::SecondaryPx, FPikeUITheme::TextSecondary(), true)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(14.f), 0.f, S(6.f))
				[
					MakeText(SectionLabel(NSLOCTEXT("PikeUI", "Menu_LakeSpecies", "Species")), FPikeUITheme::SecondaryPx, FPikeUITheme::TextSecondary())
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SpeciesBox
				]
			];
		Selectables[i] = CardWidget;

		Row->AddSlot().FillWidth(1.f).Padding(i == 0 ? 0.f : S(14.f), 0.f, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(S(500.f))
			[
				CardWidget
			]
		];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(10.f))
		[
			MakeText(NSLOCTEXT("Inventory", "MapTabs", "Select a lake"), FPikeUITheme::EmphasisPx, FPikeUITheme::TextSecondary())
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Row
		];
}

// ============================================================================
// Quests
// ============================================================================

TSharedRef<SWidget> UInventoryWidget::BuildQuestsPage(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	FQuestsModel Model;
	GatherQuestsModel(C, Model);
	Selectables.SetNum(Model.Selectable.Num());

	auto MakeColumn = [&](const FText& Title, FName Icon, const TArray<FQuestRowModel>& Rows) -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		for (const FQuestRowModel& Row : Rows)
		{
			const FQuestProgressEntry& E = Row.Entry;
			const FString TitleStr = Row.Def ? Row.Def->Title.ToString() : E.QuestId.ToString();
			const float Fraction = E.bCompleted
				? 1.f
				: FMath::Clamp(E.Target > 0 ? static_cast<float>(E.Progress) / static_cast<float>(E.Target) : 0.f, 0.f, 1.f);
			const FLinearColor Tint = E.bCompleted ? FPikeUITheme::Success() : FPikeUITheme::Accent();
			const FText Right = E.bCompleted
				? NSLOCTEXT("PikeUI", "Menu_QuestDone", "Done")
				: FText::FromString(FString::Printf(TEXT("%d/%d"), E.Progress, E.Target));

			TSharedRef<SWidget> Content =
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, S(10.f), 0.f)
					[
						MakeIcon(E.bCompleted ? FName(TEXT("check_circle")) : FName(TEXT("assignment")), FPikeUITheme::EmphasisPx, Tint)
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						MakeText(FText::FromString(TitleStr), FPikeUITheme::BodyPx,
							E.bCompleted ? FPikeUITheme::TextSecondary() : FPikeUITheme::TextPrimary(), true)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S(10.f), 0.f, 0.f, 0.f)
					[
						MakeNumText(Right, FPikeUITheme::BodyPx, Tint)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
				[
					SNew(SPikeBar).Value(Fraction).FillColor(Tint).Thickness(6.f)
				];

			TSharedRef<SWidget> RowWidget = SNullWidget::NullWidget;
			if (Row.SelectableIndex != INDEX_NONE)
			{
				TSharedRef<SInventoryClickable> Clickable = SNew(SInventoryClickable)
					.bSelected(Row.SelectableIndex == C.Item)
					.Padding(M(14.f, 10.f, 14.f, 10.f))
					.OnClicked(SInventoryClickable::FOnActivate::CreateUObject(this, &UInventoryWidget::HandleItemClicked, Row.SelectableIndex))
					[
						Content
					];
				if (Selectables.IsValidIndex(Row.SelectableIndex))
				{
					Selectables[Row.SelectableIndex] = Clickable;
				}
				RowWidget = Clickable;
			}
			else
			{
				RowWidget = MakeInsetPanel(Content, 12.f, 0.18f);
			}

			List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, S(8.f))
			[
				RowWidget
			];
		}
		if (Rows.Num() == 0)
		{
			List->AddSlot().AutoHeight()
			[
				MakeText(NSLOCTEXT("PikeUI", "Menu_QuestsNone", "Nothing here right now."), FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary())
			];
		}

		TSharedPtr<SScrollBox> Scroll;
		SAssignNew(Scroll, SScrollBox)
			.ScrollBarVisibility(EVisibility::Collapsed)
			+ SScrollBox::Slot()
			[
				SNew(SBox).Padding(M(4.f, 4.f, 4.f, 4.f))
				[
					List
				]
			];
		PageScrolls.Add(Scroll);

		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(S(4.f), 0.f, 0.f, S(8.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, S(8.f), 0.f)
				[
					MakeIcon(Icon, FPikeUITheme::EmphasisPx, FPikeUITheme::Accent())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeHeadText(Title, FPikeUITheme::EmphasisPx, FPikeUITheme::TextPrimary())
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				Scroll.ToSharedRef()
			];
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, S(7.f), 0.f)
			[
				MakeColumn(NSLOCTEXT("PikeUI", "Menu_QuestsDaily", "Daily"), FName(TEXT("schedule")), Model.Dailies)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(S(7.f), 0.f, 0.f, 0.f)
			[
				MakeColumn(NSLOCTEXT("PikeUI", "Menu_QuestsMilestones", "Quests"), FName(TEXT("assignment")), Model.Milestones)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(10.f), 0.f, 0.f)
		[
			SAssignNew(DetailHost, SBox)
		];
}

TSharedPtr<SWidget> UInventoryWidget::BuildQuestDetail(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	FQuestsModel Model;
	GatherQuestsModel(C, Model);
	const FQuestProgressEntry* Selected = Model.Selectable.IsValidIndex(C.Item) ? &Model.Selectable[C.Item] : nullptr;
	const FQuestDef* Def = (Selected && Model.Catalog) ? Model.Catalog->Find(Selected->QuestId) : nullptr;
	if (!Def)
	{
		return nullptr;
	}

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeHeadText(Def->Title, FPikeUITheme::EmphasisPx, FPikeUITheme::TextPrimary(), true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(4.f), 0.f, 0.f)
			[
				MakeText(Def->Description, FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary(), true)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S(16.f), 0.f, 0.f, 0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(6.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, S(6.f), 0.f)
				[
					MakeChip(FName(TEXT("savings")),
						FText::Format(NSLOCTEXT("PikeUI", "Menu_RewardCoins", "{0} coins"), FText::AsNumber(Def->RewardMoney)),
						FPikeUITheme::Accent(), true)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeChip(FName(TEXT("star")),
						FText::Format(NSLOCTEXT("PikeUI", "Menu_RewardXp", "{0} xp"), FText::AsNumber(Def->RewardXp)),
						FPikeUITheme::Success(), true)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeText(
					FText::Format(NSLOCTEXT("Inventory", "QuestRequiredLevel", "Required level: {0}"), FText::AsNumber(Def->MinLevel)),
					FPikeUITheme::SecondaryPx, FPikeUITheme::TextSecondary())
			]
		];
}

// ============================================================================
// Journal
// ============================================================================

TSharedRef<SWidget> UInventoryWidget::BuildJournalPage(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	const TArray<const UFishData*> Species = C.Inv->GetMenuSpecies();

	int32 Discovered = 0;
	TArray<TSharedRef<SWidget>> CardWidgets;
	for (int32 i = 0; i < Species.Num(); ++i)
	{
		const UFishData* Fish = Species[i];
		if (!Fish)
		{
			continue;
		}
		const FSpeciesRecord* Rec = FindSpeciesRecord(C.Profile, Fish->SpeciesId);
		if (Rec)
		{
			++Discovered;
		}

		TSharedRef<SPikeMenuCard> Card = SNew(SPikeMenuCard)
			.Title(Rec ? Fish->SpeciesName : NSLOCTEXT("Inventory", "JournalUnknown", "???"))
			.Icon(FName(TEXT("set_meal")))
			.Badge(Rec ? SPikeMenuCard::EBadge::Done : SPikeMenuCard::EBadge::None)
			.BadgeLabel(Rec
				? FText::Format(NSLOCTEXT("PikeUI", "Menu_JournalCaught", "Caught {0}"), FText::AsNumber(Rec->Count))
				: FText::GetEmpty())
			.bSelected(i == C.Item)
			.bDimmed(Rec == nullptr)
			.CardWidth1080(CardW1080)
			.CardHeight1080(CardH1080)
			.OnClicked(SPikeMenuCard::FOnClicked::CreateUObject(this, &UInventoryWidget::HandleItemClicked, i))
			.OnDoubleClicked(SPikeMenuCard::FOnDoubleClicked::CreateUObject(this, &UInventoryWidget::HandleItemClicked, i));
		Cards.Add(Card);
		CardWidgets.Add(Card);
	}

	TSharedRef<SWidget> Grid = CardWidgets.Num() > 0
		? MakeCardGrid(CardWidgets)
		: MakeEmptyState(FName(TEXT("menu_book")), NSLOCTEXT("PikeUI", "Menu_JournalEmpty", "No species listed."));

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(10.f))
		[
			MakeText(
				FText::FromString(UInventoryComponent::FormatJournalDiscoveredHeader(Discovered, Species.Num())),
				FPikeUITheme::EmphasisPx, FPikeUITheme::TextSecondary())
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				Grid
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(S(14.f), 0.f, 0.f, 0.f)
			[
				SAssignNew(DetailHost, SBox).WidthOverride(S(DetailW1080))
			]
		];
}

TSharedPtr<SWidget> UInventoryWidget::BuildJournalDetail(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	const TArray<const UFishData*> Species = C.Inv->GetMenuSpecies();
	const UFishData* Selected = Species.IsValidIndex(C.Item) ? Species[C.Item] : nullptr;
	if (!Selected)
	{
		return nullptr;
	}
	const FSpeciesRecord* Rec = FindSpeciesRecord(C.Profile, Selected->SpeciesId);
	const bool bDiscovered = Rec != nullptr;

	const FString Lakes = UInventoryComponent::FormatLakesForSpecies(Selected->SpeciesId);
	const FText Activity = UInventoryComponent::FormatJournalActivityLabel(*Selected, bDiscovered);

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()
	[
		MakeHeadText(bDiscovered ? Selected->SpeciesName : NSLOCTEXT("Inventory", "JournalUnknown", "???"),
			FPikeUITheme::TitlePx, FPikeUITheme::TextPrimary(), true)
	];
	Box->AddSlot().AutoHeight().Padding(0.f, S(10.f), 0.f, 0.f)
	[
		MakeText(
			FText::Format(NSLOCTEXT("Inventory", "JournalLakes", "Lakes: {0}"),
				FText::FromString(Lakes.IsEmpty() ? TEXT("-") : Lakes)),
			FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary(), true)
	];
	if (bDiscovered && Rec)
	{
		Box->AddSlot().AutoHeight().Padding(0.f, S(16.f), 0.f, 0.f)
		[
			MakeInfoRow(NSLOCTEXT("PikeUI", "Menu_JournalCaughtLabel", "Caught"),
				FText::AsNumber(Rec->Count), FPikeUITheme::TextPrimary())
		];
		Box->AddSlot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
		[
			MakeInfoRow(NSLOCTEXT("PikeUI", "Menu_JournalBestLabel", "Best"),
				FText::Format(NSLOCTEXT("PikeUI", "Menu_CmFmt", "{0} cm"), FText::AsNumber(FMath::RoundToInt(Rec->BestLengthCm))),
				FPikeUITheme::Accent())
		];
	}
	Box->AddSlot().AutoHeight().Padding(0.f, S(16.f), 0.f, 0.f)
	[
		bDiscovered
			? MakeText(Activity, FPikeUITheme::BodyPx, FPikeUITheme::TextPrimary(), true)
			: MakeText(
				FText::Format(NSLOCTEXT("Inventory", "JournalHint", "Activity: {0}"), Activity),
				FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary(), true)
	];
	return Box;
}

// ============================================================================
// Trophies
// ============================================================================

TSharedRef<SWidget> UInventoryWidget::BuildTrophiesPage(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	const TArray<FCaughtFish> Trophies = C.Inv->GetMenuTrophiesSorted();

	const int32 Count = C.Profile ? C.Profile->Trophies.Num() : 0;
	int32 Cap = 10;
	if (C.Profile)
	{
		if (const UProgressionData* Prog = C.Profile->ResolveProgressionData())
		{
			Cap = Prog->TrophyCapacity;
		}
	}

	TSharedRef<SWidget> Header = MakeText(
		FText::FromString(FString::Printf(TEXT("Trophy room %d/%d"), Count, Cap)),
		FPikeUITheme::EmphasisPx, FPikeUITheme::TextSecondary());

	if (Trophies.Num() == 0)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(10.f))
			[
				Header
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				MakeEmptyState(FName(TEXT("emoji_events")),
					NSLOCTEXT("Inventory", "TrophyEmpty", "No trophies yet. Press T on the catch screen to keep a fish."))
			];
	}

	TArray<TSharedRef<SWidget>> CardWidgets;
	for (int32 i = 0; i < Trophies.Num(); ++i)
	{
		const FCaughtFish& Fish = Trophies[i];
		TSharedRef<SPikeMenuCard> Card = SNew(SPikeMenuCard)
			.Title(Fish.SpeciesName)
			.Icon(FName(TEXT("emoji_events")))
			.Badge(SPikeMenuCard::EBadge::Owned)
			.BadgeLabel(FText::FromString(FString::Printf(TEXT("%.0f cm  %.1f kg"), Fish.LengthCm, Fish.WeightKg)))
			.bSelected(i == C.Item)
			.CardWidth1080(CardW1080)
			.CardHeight1080(CardH1080)
			.OnClicked(SPikeMenuCard::FOnClicked::CreateUObject(this, &UInventoryWidget::HandleItemClicked, i))
			.OnDoubleClicked(SPikeMenuCard::FOnDoubleClicked::CreateUObject(this, &UInventoryWidget::HandleItemDoubleClicked, i));
		Cards.Add(Card);
		CardWidgets.Add(Card);
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(10.f))
		[
			Header
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				MakeCardGrid(CardWidgets)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(S(14.f), 0.f, 0.f, 0.f)
			[
				SAssignNew(DetailHost, SBox).WidthOverride(S(DetailW1080))
			]
		];
}

TSharedPtr<SWidget> UInventoryWidget::BuildTrophyDetail(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	const TArray<FCaughtFish> Trophies = C.Inv->GetMenuTrophiesSorted();
	if (!Trophies.IsValidIndex(C.Item))
	{
		return nullptr;
	}
	const FCaughtFish& Selected = Trophies[C.Item];

	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
	const UFishData* FishData = SpeciesCat ? SpeciesCat->Find(Selected.SpeciesId) : nullptr;
	if (!FishData)
	{
		FishData = GetDefault<UFishData>();
	}
	const int32 Sale = FishData
		? UPlayerProfileComponent::ComputeTrophySalePrice(Selected, *FishData)
		: 1;

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeHeadText(Selected.SpeciesName, FPikeUITheme::TitlePx, FPikeUITheme::TextPrimary(), true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakeChip(FName(TEXT("military_tech")), FText::FromString(RarityLabel(Selected.Rarity)), RarityColor(Selected.Rarity))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(16.f), 0.f, 0.f)
		[
			MakeInfoRow(NSLOCTEXT("PikeUI", "Menu_TrophyLength", "Length"),
				FText::FromString(FString::Printf(TEXT("%d cm"), FMath::RoundToInt(Selected.LengthCm))), FPikeUITheme::TextPrimary())
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
		[
			MakeInfoRow(NSLOCTEXT("PikeUI", "Menu_TrophyWeight", "Weight"),
				FText::FromString(FString::Printf(TEXT("%.1f kg"), Selected.WeightKg)), FPikeUITheme::TextPrimary())
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
		[
			MakeInfoRow(NSLOCTEXT("PikeUI", "Menu_TrophyFight", "Fight"),
				FText::FromString(FString::Printf(TEXT("%.1f s"), Selected.FightSeconds)), FPikeUITheme::TextPrimary())
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
		[
			MakeInfoRow(NSLOCTEXT("PikeUI", "Menu_TrophySell", "Sell value"),
				FText::Format(NSLOCTEXT("PikeUI", "Menu_CoinsFmt", "{0} coins"), FText::AsNumber(Sale)), FPikeUITheme::Accent())
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNullWidget::NullWidget
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
		[
			MakeActionButton(NSLOCTEXT("PikeUI", "Menu_ActSellTrophy", "Sell trophy"), FName(TEXT("sell")), true)
		];
}

// ============================================================================
// Online
// ============================================================================

TSharedRef<SWidget> UInventoryWidget::BuildOnlinePage(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	FOnlineModel Model;
	GatherOnlineModel(C, Model);
	TournamentRowIndex = Model.bTournamentAdjustable ? Model.TournamentRow : INDEX_NONE;
	Selectables.SetNum(Model.Rows.Num());

	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (int32 i = 0; i < Model.Rows.Num(); ++i)
	{
		const FOnlineRowModel& Row = Model.Rows[i];
		const FLinearColor Color = Row.bActive ? FPikeUITheme::TextPrimary() : DimColor();
		TSharedRef<SInventoryClickable> Clickable = SNew(SInventoryClickable)
			.bSelected(i == C.Item)
			.Padding(M(16.f, 12.f, 16.f, 12.f))
			.OnClicked(SInventoryClickable::FOnActivate::CreateUObject(this, &UInventoryWidget::HandleItemClicked, i))
			.OnDoubleClicked(SInventoryClickable::FOnActivate::CreateUObject(this, &UInventoryWidget::HandleItemDoubleClicked, i))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, S(12.f), 0.f)
				[
					MakeIcon(Row.Icon, FPikeUITheme::EmphasisPx, Row.bActive ? FPikeUITheme::Accent() : DimColor())
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					MakeText(FText::FromString(Row.Title), FPikeUITheme::BodyPx, Color, true)
				]
			];
		Selectables[i] = Clickable;
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, S(8.f))
		[
			Clickable
		];
	}

	TSharedPtr<SScrollBox> Scroll;
	SAssignNew(Scroll, SScrollBox)
		.ScrollBarVisibility(EVisibility::Collapsed)
		+ SScrollBox::Slot()
		[
			SNew(SBox).Padding(M(4.f))
			[
				List
			]
		];
	PageScrolls.Add(Scroll);

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(10.f))
		[
			MakeText(Model.Status, FPikeUITheme::EmphasisPx, FPikeUITheme::TextSecondary())
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				Scroll.ToSharedRef()
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(S(14.f), 0.f, 0.f, 0.f)
			[
				SAssignNew(DetailHost, SBox).WidthOverride(S(DetailW1080))
			]
		];
}

TSharedPtr<SWidget> UInventoryWidget::BuildOnlineDetail(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	FOnlineModel Model;
	GatherOnlineModel(C, Model);
	if (!Model.Rows.IsValidIndex(C.Item))
	{
		return nullptr;
	}
	const FOnlineRowModel& Row = Model.Rows[C.Item];
	DurationPills.Reset();

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()
	[
		MakeHeadText(FText::FromString(Row.Title), FPikeUITheme::EmphasisPx, FPikeUITheme::TextPrimary(), true)
	];
	if (!Row.Detail.IsEmpty())
	{
		Box->AddSlot().AutoHeight().Padding(0.f, S(10.f), 0.f, 0.f)
		[
			MakeText(FText::FromString(Row.Detail), FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary(), true)
		];
	}
	Box->AddSlot().AutoHeight().Padding(0.f, S(12.f), 0.f, 0.f)
	[
		MakeText(Model.Status, FPikeUITheme::BodyPx, FPikeUITheme::Accent())
	];

	// Duration pills only on the tournament row (host, idle).
	if (Row.bTournament && Model.bTournamentAdjustable && C.Item == Model.TournamentRow)
	{
		TSharedRef<SHorizontalBox> Pills = SNew(SHorizontalBox);
		for (int32 Choice = 0; Choice < 3; ++Choice)
		{
			const int32 Mins = ATournamentManager::MinutesForChoiceIndex(Choice);
			TSharedRef<SPikeTabPill> Pill = SNew(SPikeTabPill)
				.Icon(FName(TEXT("schedule")))
				.Label(FText::Format(NSLOCTEXT("PikeUI", "Menu_MinFmt", "{0} min"), FText::AsNumber(Mins)))
				.bSelected(Choice == Model.DurationChoice)
				.OnClicked(SPikeTabPill::FOnClicked::CreateUObject(this, &UInventoryWidget::HandleDurationClicked, Choice));
			DurationPills.Add(Pill);
			Pills->AddSlot().AutoWidth().Padding(0.f, 0.f, S(6.f), 0.f)
			[
				Pill
			];
		}
		Box->AddSlot().AutoHeight().Padding(0.f, S(16.f), 0.f, 0.f)
		[
			Pills
		];
	}

	Box->AddSlot().FillHeight(1.f)
	[
		SNullWidget::NullWidget
	];
	if (!Row.Action.IsEmpty())
	{
		Box->AddSlot().AutoHeight().Padding(0.f, S(8.f), 0.f, 0.f)
		[
			MakeActionButton(FText::FromString(Row.Action), Row.Icon, Row.bActive)
		];
	}
	return Box;
}

// ============================================================================
// Boards
// ============================================================================

TSharedRef<SWidget> UInventoryWidget::BuildBoardsPage(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	const TArray<FName>& SpeciesOrder = ULeaderboardSubsystem::GetSpeciesOrder();
	const int32 ActiveSpecies = C.Inv->GetBoardsSpeciesIndex();
	const TArray<FLeaderboardEntry>& Entries = C.Inv->GetCachedLeaderboard();

	TSharedRef<SHorizontalBox> Pills = SNew(SHorizontalBox);
	for (int32 i = 0; i < SpeciesOrder.Num(); ++i)
	{
		TSharedRef<SPikeTabPill> Pill = SNew(SPikeTabPill)
			.Icon(FName(TEXT("set_meal")))
			.Label(BoardsSpeciesTitle(SpeciesOrder[i]))
			.bSelected(i == ActiveSpecies)
			.OnClicked(SPikeTabPill::FOnClicked::CreateUObject(this, &UInventoryWidget::HandleBoardsSpeciesClicked, i));
		BoardPills.Add(Pill);
		Pills->AddSlot().AutoWidth().Padding(0.f, 0.f, S(8.f), 0.f)
		[
			Pill
		];
	}

	TSharedRef<SWidget> Body = SNullWidget::NullWidget;
	if (Entries.Num() == 0)
	{
		Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				MakeEmptyState(FName(TEXT("leaderboard")), NSLOCTEXT("Inventory", "BoardEmpty", "No records yet."))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, S(24.f))
			[
				MakeText(NSLOCTEXT("Inventory", "BoardEmptyDetail", "Verified catches appear here (best length per species)."),
					FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary(), true, ETextJustify::Center)
			];
	}
	else
	{
		TSharedRef<SVerticalBox> Table = SNew(SVerticalBox);

		auto HeaderCell = [](const FText& T) -> TSharedRef<SWidget>
		{
			return MakeText(SectionLabel(T), FPikeUITheme::SecondaryPx, FPikeUITheme::TextSecondary());
		};
		Table->AddSlot().AutoHeight().Padding(S(16.f), 0.f, S(16.f), S(6.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(S(60.f))[ HeaderCell(NSLOCTEXT("PikeUI", "Menu_BoardRank", "#")) ]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				HeaderCell(NSLOCTEXT("PikeUI", "Menu_BoardPlayer", "Player"))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(S(140.f))[ HeaderCell(NSLOCTEXT("PikeUI", "Menu_BoardBest", "Best")) ]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(S(240.f))[ HeaderCell(NSLOCTEXT("PikeUI", "Menu_BoardLake", "Lake")) ]
			]
		];

		for (int32 i = 0; i < Entries.Num() && i < 10; ++i)
		{
			const FLeaderboardEntry& E = Entries[i];
			const int32 Rank = i + 1;
			const FLinearColor Color = BoardRowColor(Rank, E.bIsLocalPlayer);
			Table->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, S(6.f))
			[
				SNew(SBorder)
				.BorderImage(&FPikeUITheme::PanelFillBrush())
				.BorderBackgroundColor(FSlateColor(E.bIsLocalPlayer
					? FLinearColor(Color.R, Color.G, Color.B, 0.20f)
					: FLinearColor(1.f, 1.f, 1.f, 0.06f)))
				.Padding(M(16.f, 8.f, 16.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(S(60.f))
						[
							MakeNumText(FText::AsNumber(Rank), FPikeUITheme::EmphasisPx, Color)
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						MakeText(FText::FromString(E.PlayerName), FPikeUITheme::BodyPx, Color)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(S(140.f))
						[
							MakeNumText(FText::FromString(FString::Printf(TEXT("%.1f cm"), E.Value)), FPikeUITheme::BodyPx, Color)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(S(240.f))
						[
							MakeText(FText::FromString(LakeShortName(E.LakeId)), FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary())
						]
					]
				]
			];
		}

		TSharedPtr<SScrollBox> Scroll;
		SAssignNew(Scroll, SScrollBox)
			.ScrollBarVisibility(EVisibility::Collapsed)
			+ SScrollBox::Slot()
			[
				Table
			];
		PageScrolls.Add(Scroll);

		Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(10.f))
			[
				MakeText(NSLOCTEXT("Inventory", "BoardDetail", "Best verified length (cm). Your row is highlighted."),
					FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary(), true)
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				Scroll.ToSharedRef()
			];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(12.f))
		[
			Pills
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			Body
		];
}

// ============================================================================
// Events
// ============================================================================

TSharedRef<SWidget> UInventoryWidget::BuildEventsPage(const FInventoryMenuCtx& C)
{
	using namespace InventoryWidgetPrivate;
	FEventsModel Model;
	GatherEventsModel(C, Model);

	// Card = icon + caption, main line, optional progress bar.
	auto MakeEventCard = [](FName Icon, const FText& Caption, const FString& Main, bool bBar, float BarValue,
		const FLinearColor& Tint) -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, S(8.f), 0.f)
			[
				MakeIcon(Icon, FPikeUITheme::EmphasisPx, Tint)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeText(SectionLabel(Caption), FPikeUITheme::SecondaryPx, FPikeUITheme::TextSecondary())
			]
		];
		Box->AddSlot().AutoHeight().Padding(0.f, S(12.f), 0.f, 0.f)
		[
			MakeText(FText::FromString(Main), FPikeUITheme::BodyPx, FPikeUITheme::TextPrimary(), true)
		];
		if (bBar)
		{
			Box->AddSlot().AutoHeight().Padding(0.f, S(14.f), 0.f, 0.f)
			[
				SNew(SPikeBar).Value(BarValue).FillColor(Tint).Thickness(10.f)
			];
		}
		return MakeInsetPanel(Box, 20.f, 0.28f);
	};

	const float ChallengeBar = Model.bChallengeDone
		? 1.f
		: FMath::Clamp(static_cast<float>(Model.ChallengeProgress) / static_cast<float>(Model.ChallengeTarget), 0.f, 1.f);

	TSharedRef<SWidget> SeasonCard = MakeEventCard(
		FName(TEXT("event")), NSLOCTEXT("PikeUI", "Menu_EventSeason", "Season"),
		Model.SeasonLine + TEXT("\n") + Model.TierLine, true, Model.TierBar, FPikeUITheme::Accent());

	TSharedRef<SWidget> ChallengeCard = MakeEventCard(
		FName(TEXT("flag")), NSLOCTEXT("PikeUI", "Menu_EventChallenge", "Weekly challenge"),
		Model.bHasChallenge ? Model.ChallengeLine : NSLOCTEXT("PikeUI", "Menu_EventNoChallenge", "No challenge this week").ToString(),
		Model.bHasChallenge, ChallengeBar,
		Model.bChallengeDone ? FPikeUITheme::Success() : FPikeUITheme::Warning());

	TSharedRef<SWidget> FeaturedCard = MakeEventCard(
		FName(TEXT("star")), NSLOCTEXT("PikeUI", "Menu_EventFeatured", "Featured species"),
		Model.FeaturedLine, false, 0.f, FPikeUITheme::Warning());

	TSharedRef<SWidget> LastCard = MakeEventCard(
		FName(TEXT("military_tech")), NSLOCTEXT("PikeUI", "Menu_EventLast", "Last season"),
		Model.LastSeasonLine, false, 0.f,
		Model.bLastSeasonReward ? FPikeUITheme::Success() : DimColor());

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(10.f))
		[
			MakeText(NSLOCTEXT("Inventory", "EventsTabs", "Weekly challenge and season"), FPikeUITheme::EmphasisPx, FPikeUITheme::TextSecondary())
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(14.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, S(7.f), 0.f)
			[
				SeasonCard
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(S(7.f), 0.f, 0.f, 0.f)
			[
				ChallengeCard
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S(14.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, S(7.f), 0.f)
			[
				FeaturedCard
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(S(7.f), 0.f, 0.f, 0.f)
			[
				LastCard
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeText(NSLOCTEXT("Inventory", "EventsDetail", "Weekly challenges award season points. Seasons last 4 weeks."),
				FPikeUITheme::BodyPx, FPikeUITheme::TextSecondary(), true)
		];
}
