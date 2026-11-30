// Pike Hunter - catch decision card (right-center panel).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/PikeUIAnim.h"
#include "CatchScreenWidget.generated.h"

class UFishingComponent;
class SBox;
class STextBlock;
class SBorder;
class SPikeCatchDecisionRow;
class SPikeChip;

UENUM()
enum class ECatchCardPhase : uint8
{
	Hidden = 0,
	Entering,
	Open,
	Exiting
};

/**
 * Right-center catch card: species, stats, Sell/Trophy/Release rows.
 * Decision RPCs stay on UFishingComponent; this widget only presents and confirms.
 */
UCLASS()
class UCatchScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	void SetFishingComponent(UFishingComponent* InComponent);

	/** Drive NativeTick without real slate geometry (autotest). */
	void TickForTest(float DeltaTime);

	ECatchCardPhase GetCardPhase() const { return Phase; }
	bool IsCardInteractive() const { return Phase == ECatchCardPhase::Open; }

	void NavigateRows(int32 Delta);
	void ConfirmSelectedRow();

	/** Last computed rewards (for mode 56). */
	int32 GetSellCoins() const { return CachedSellCoins; }
	int32 GetSellXp() const { return CachedSellXp; }
	int32 GetTrophyXp() const { return CachedTrophyXp; }
	int32 GetReleaseXp() const { return CachedReleaseXp; }
	bool IsTrophyRowEnabled() const { return bTrophyEnabled; }
	int32 GetSelectedRow() const { return SelectedRow; }

	/** Names unlocked exactly at Level (equipment RequiredLevel / lake MinLevel). */
	static void CollectUnlocksAtLevel(int32 Level, TArray<FText>& OutNames);

protected:

	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:

	void TickCard(float DeltaTime);
	void RefreshContent(UFishingComponent* Comp);
	void ApplySlide(float Alpha01);
	void ChooseSell();
	void ChooseTrophy();
	void ChooseRelease();
	void UpdateRowSelectionVisuals();

	UPROPERTY()
	TWeakObjectPtr<UFishingComponent> FishingComponent;

	TSharedPtr<SBox> PanelBox;
	TSharedPtr<SBorder> RarityStripe;
	TSharedPtr<STextBlock> SpeciesText;
	TSharedPtr<SPikeChip> BadgeChip;
	TSharedPtr<STextBlock> MetaText;
	TSharedPtr<STextBlock> LengthText;
	TSharedPtr<STextBlock> WeightText;
	TSharedPtr<SPikeChip> RarityChip;
	TSharedPtr<SPikeCatchDecisionRow> SellRow;
	TSharedPtr<SPikeCatchDecisionRow> TrophyRow;
	TSharedPtr<SPikeCatchDecisionRow> ReleaseRow;

	ECatchCardPhase Phase = ECatchCardPhase::Hidden;
	float PhaseElapsed = 0.f;
	bool bWasCatchScreen = false;
	bool bContentBound = false;

	FPikeUICountUp LengthCount;
	FPikeUICountUp WeightCount; // weight * 100 for 2 decimals
	float StatAnimElapsed = 0.f;

	int32 CachedSellCoins = 0;
	int32 CachedSellXp = 0;
	int32 CachedTrophyXp = 0;
	int32 CachedReleaseXp = 0;
	bool bTrophyEnabled = true;
	int32 SelectedRow = 0; // 0 sell, 1 trophy, 2 release
};
