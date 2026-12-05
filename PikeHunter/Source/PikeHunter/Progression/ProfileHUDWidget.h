// Pike Hunter - always-on profile / world HUD (Nordic dusk kit).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/PikeUIAnim.h"
#include "ProfileHUDWidget.generated.h"

class UPlayerProfileComponent;
class UQuestComponent;
class SBox;
class STextBlock;
class SPikeBar;
class SPikeChip;
class SPikeIcon;
class SPikeSignalBars;
class SPikeToast;
class SVerticalBox;

/**
 * Top-left: level chip + XP bar + coins (count-up).
 * Top-right: time / weather / bite-signal bars.
 * Center: level-up banner / tournament. Bottom: reward toast. Top-right stack: quest toast.
 */
UCLASS()
class UProfileHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	void SetProfileComponent(UPlayerProfileComponent* InComponent);
	void ShowTransientMessage(const FText& Message);

	/** Autotest: current transient HUD text (empty if not visible). */
	FText GetTransientMessageForTest() const;

	/** Autotest: seconds remaining on transient HUD message (0 if hidden). */
	float GetTransientMessageSecondsRemainingForTest() const { return TransientMessageSecondsRemaining; }

	/** After Sell/Trophy/Release: bottom reward toast (coins optional). */
	void ShowCatchRewardToast(int32 Coins, int32 Xp);

	/** Quest complete toast (queued; top-right under clock). */
	void EnqueueQuestToast(const FText& Title, int32 Coins, int32 Xp);

	/** Stage shots: force a coin gain flyout (+N). */
	void DebugTriggerCoinGain(int32 Delta);

	/** Stage shots / tests: force level-up banner with unlocks. */
	void DebugShowLevelUp(int32 NewLevel);

	/** Stage shots: hide level-up / reward / quest overlays immediately. */
	void DebugClearOverlays();

	/** Stage-shot paint stats helpers. */
	void ReportHudBounds() const;

	/** Drive NativeTick without real slate geometry (autotest). */
	void TickForTest(float DeltaTime);

	int32 GetQuestToastQueueCount() const { return QuestToastQueue.Num() + (QuestToastSecondsRemaining > 0.f ? 1 : 0); }
	bool IsRewardToastVisible() const { return RewardToastSecondsRemaining > 0.f; }
	bool IsLevelUpBannerVisible() const { return LevelUpSecondsRemaining > 0.f; }

protected:

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:

	UFUNCTION()
	void HandleLevelUp(int32 NewLevel);

	UFUNCTION()
	void HandleProfileSaved();

	UFUNCTION()
	void HandleQuestCompleted(FText Title, int32 Coins, int32 Xp);

	void BindDelegates();
	void UnbindDelegates();
	void RefreshActivitySignal(float DeltaTime);
	void ShowLevelUpBanner(int32 NewLevel);
	void TickToasts(float DeltaTime);
	void PresentNextQuestToast();

	UPROPERTY()
	TWeakObjectPtr<UPlayerProfileComponent> ProfileComponent;

	UPROPERTY()
	TWeakObjectPtr<UQuestComponent> BoundQuestComponent;

	TSharedPtr<SBox> PanelBox;
	TSharedPtr<SPikeChip> LevelChip;
	TSharedPtr<SPikeBar> XpBar;
	TSharedPtr<STextBlock> CoinsText;
	TSharedPtr<SPikeIcon> CoinsIcon;
	TSharedPtr<STextBlock> LevelUpTitle;
	TSharedPtr<STextBlock> LevelUpLevel;
	TSharedPtr<STextBlock> LevelUpUnlocks;
	TSharedPtr<SBox> LevelUpBox;
	TSharedPtr<STextBlock> SavedText;
	TSharedPtr<STextBlock> SyncingText;
	TSharedPtr<STextBlock> TransientMessageText;
	TSharedPtr<STextBlock> CoinDeltaText;

	TSharedPtr<SPikeChip> TimeChip;
	TSharedPtr<SPikeIcon> WeatherIcon;
	TSharedPtr<STextBlock> WeatherWord;
	TSharedPtr<SPikeSignalBars> BiteSignalBars;
	TSharedPtr<STextBlock> BoatSpeedText;
	TSharedPtr<STextBlock> ZoneText;
	TSharedPtr<STextBlock> TournamentCenterText;
	TSharedPtr<STextBlock> TournamentPanelText;

	TSharedPtr<SBox> RewardToastBox;
	TSharedPtr<SPikeToast> RewardToast;
	TSharedPtr<SBox> QuestToastBox;
	TSharedPtr<SPikeToast> QuestToast;

	struct FQueuedQuestToast
	{
		FText Title;
		int32 Coins = 0;
		int32 Xp = 0;
	};
	TArray<FQueuedQuestToast> QuestToastQueue;

	FPikeUICountUp CoinCount;
	FPikeUIPulse XpFlash;
	float XpFlashSeconds = 0.f;
	float CoinDeltaSeconds = 0.f;
	float CoinDeltaOffsetY = 0.f;
	int32 LastSeenMoney = -1;
	int32 LastSeenXp = -1;
	float LevelUpSecondsRemaining = 0.f;
	float SavedSecondsRemaining = 0.f;
	float TransientMessageSecondsRemaining = 0.f;
	float RewardToastSecondsRemaining = 0.f;
	float QuestToastSecondsRemaining = 0.f;
	float ActivityRefreshAccumulator = 0.f;
	bool bBoundDelegates = false;
};
