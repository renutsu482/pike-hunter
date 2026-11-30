// Pike Hunter - C++-only Tab menu (inventory / shop / map / quests / journal / trophies / online / boards / events).
// Nordic-dusk shell: dark veil + centered panel (nav rail, header, page, footer) built from the UI kit.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Equipment/EquipmentTypes.h"
#include "Styling/SlateBrush.h"
#include "UI/PikeUIAnim.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "InventoryWidget.generated.h"

class UInventoryComponent;
class SBorder;
class SBox;
class SHorizontalBox;
class SPikeKeyCap;
class SPikeMenuCard;
class SPikeTabPill;
class SScrollBox;
class STextBlock;
class SVerticalBox;
struct FLakeDef;
struct FInventoryMenuCtx;

/**
 * Clickable surface used by menu rows, lake cards and action buttons.
 * Left click = OnClicked, double click = OnDoubleClicked. Selected state draws an accent bar.
 */
class SInventoryClickable : public SCompoundWidget
{
public:
	DECLARE_DELEGATE(FOnActivate);

	SLATE_BEGIN_ARGS(SInventoryClickable)
		: _Content()
		, _Padding(FMargin(10.f))
		, _bButton(false)
		, _bSelected(false)
		, _bDimmed(false)
		, _Accent(FLinearColor(0.f, 0.f, 0.f, 0.f))
	{}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_ARGUMENT(FMargin, Padding)
		SLATE_ARGUMENT(bool, bButton)
		SLATE_ARGUMENT(bool, bSelected)
		SLATE_ARGUMENT(bool, bDimmed)
		SLATE_ARGUMENT(FLinearColor, Accent)
		SLATE_EVENT(FOnActivate, OnClicked)
		SLATE_EVENT(FOnActivate, OnDoubleClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetSelected(bool bInSelected);
	void SetDimmed(bool bInDimmed);

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

private:
	void RefreshChrome();

	TSharedPtr<SBorder> Root;
	TSharedPtr<SBorder> SelectBar;
	FOnActivate OnClicked;
	FOnActivate OnDoubleClicked;
	FLinearColor Accent = FLinearColor::White;
	bool bButton = false;
	bool bSelected = false;
	bool bDimmed = false;
	bool bHovered = false;
};

/**
 * Fullscreen Tab menu. UUserWidget is HitTestInvisible while closed and Visible while open
 * (so the mouse can click rail / cards / buttons). All data comes from UInventoryComponent.
 */
UCLASS()
class UInventoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** Badge shown on an Inventory / Shop card (test helper mirrors the card logic). */
	enum class EMenuItemBadge : uint8
	{
		None,
		Equipped,
		Owned,
		Locked,
		Price
	};

	void SetInventoryComponent(UInventoryComponent* InComponent);

	/** ((Candidate - Equipped) / Equipped) * 100. If Equipped ~ 0 and Candidate > 0 returns +100. */
	static float StatComparePercent(float EquippedValue, float CandidateValue);

	/** Badge of the currently selected Inventory / Shop item (None on other pages). */
	EMenuItemBadge GetSelectedItemBadge() const;

	/** Pure badge helper for tests (no Slate required). */
	static EMenuItemBadge ComputeItemBadgeFor(
		EMenuPage Page, const UInventoryComponent& Inv, const FEquipmentDef& Def, int32 Level);

	/** Selected item's CastSpeedMultiplier compared with the equipped item of the same category. */
	float GetSelectedCastSpeedComparePercent() const;

	/** Report the main panel geometry to FPikeUITheme paint stats. */
	void ReportMenuPaintBounds() const;

	/** Drive NativeTick without real slate geometry (autotest). */
	void TickForTest(float Dt);

protected:

	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:

	// ----- Per-frame driver -----
	void RefreshMenu(float DeltaTime);
	void RebuildPage(const FInventoryMenuCtx& C);
	void RebuildDetail(const FInventoryMenuCtx& C);
	void RebuildFooter(EMenuPage Page);
	void ApplySelectionChrome(const FInventoryMenuCtx& C);
	FString MakeContentKey(const FInventoryMenuCtx& C);
	bool DoesLakeMapExist(const FLakeDef& Lake);

	// ----- Page builders -----
	TSharedRef<SWidget> BuildEquipPage(const FInventoryMenuCtx& C);
	TSharedRef<SWidget> BuildMapPage(const FInventoryMenuCtx& C);
	TSharedRef<SWidget> BuildQuestsPage(const FInventoryMenuCtx& C);
	TSharedRef<SWidget> BuildJournalPage(const FInventoryMenuCtx& C);
	TSharedRef<SWidget> BuildTrophiesPage(const FInventoryMenuCtx& C);
	TSharedRef<SWidget> BuildOnlinePage(const FInventoryMenuCtx& C);
	TSharedRef<SWidget> BuildBoardsPage(const FInventoryMenuCtx& C);
	TSharedRef<SWidget> BuildEventsPage(const FInventoryMenuCtx& C);

	// ----- Detail builders (nullptr = hide detail host) -----
	TSharedPtr<SWidget> BuildEquipDetail(const FInventoryMenuCtx& C);
	TSharedPtr<SWidget> BuildJournalDetail(const FInventoryMenuCtx& C);
	TSharedPtr<SWidget> BuildTrophyDetail(const FInventoryMenuCtx& C);
	TSharedPtr<SWidget> BuildOnlineDetail(const FInventoryMenuCtx& C);
	TSharedPtr<SWidget> BuildQuestDetail(const FInventoryMenuCtx& C);

	TSharedRef<SWidget> MakeCardGrid(const TArray<TSharedRef<SWidget>>& CardWidgets);
	TSharedRef<SWidget> MakeActionButton(const FText& Label, FName Icon, bool bActive);

	// ----- Mouse handlers (route into UInventoryComponent so keyboard path stays identical) -----
	void SelectItemIndex(int32 Index);
	void HandleRailClicked(int32 PageIndex);
	void HandleCategoryClicked(int32 CategoryIndex);
	void HandleItemClicked(int32 Index);
	void HandleItemDoubleClicked(int32 Index);
	void HandleActionClicked();
	void HandleBoardsSpeciesClicked(int32 SpeciesIndex);
	void HandleDurationClicked(int32 ChoiceIndex);

	UPROPERTY()
	TWeakObjectPtr<UInventoryComponent> InventoryComponent;

	// ----- Shell -----
	TSharedPtr<SBox> PanelBox;
	TSharedPtr<SBox> AnimBox;
	TSharedPtr<SBox> MainPanelBox;
	TSharedPtr<SBox> PageHost;
	TSharedPtr<SBox> FooterHost;
	TSharedPtr<SBox> DetailHost;
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> CoinsText;
	TSharedPtr<STextBlock> LevelText;
	TSharedPtr<STextBlock> LakeText;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<SPikeKeyCap> RailKeyCap;
	TArray<TSharedPtr<SPikeTabPill>> RailPills;

	// ----- Current page widgets -----
	TArray<TSharedPtr<SPikeTabPill>> CategoryPills;
	TArray<TSharedPtr<SPikeTabPill>> BoardPills;
	TArray<TSharedPtr<SPikeMenuCard>> Cards;
	TArray<TSharedPtr<SInventoryClickable>> Selectables;
	TArray<TSharedPtr<SScrollBox>> PageScrolls;
	TArray<TSharedPtr<SPikeTabPill>> DurationPills;

	TSharedPtr<FSlateBrush> MainPanelBrush;
	TSharedPtr<float> FadeAlpha;
	TMap<FName, bool> LakeMapExistsCache;

	FPikeUIAppear Appear;
	FString ContentKey;
	FString DetailKey;
	FString LastStatus;
	int32 AppliedPage = INDEX_NONE;
	int32 AppliedCategory = INDEX_NONE;
	int32 AppliedItem = INDEX_NONE;
	int32 AppliedBoardSpecies = INDEX_NONE;
	int32 FooterPage = INDEX_NONE;
	int32 TournamentRowIndex = INDEX_NONE;
	int32 LastCoins = INDEX_NONE;
	int32 LastLevel = INDEX_NONE;
	FString LastLakeName;
	bool bFooterGamepad = false;
	bool bWasOpen = false;
	bool bAnimSettled = false;
};

/** Convenience alias so tests can use either UInventoryWidget::EMenuItemBadge or EMenuItemBadge. */
using EMenuItemBadge = UInventoryWidget::EMenuItemBadge;
