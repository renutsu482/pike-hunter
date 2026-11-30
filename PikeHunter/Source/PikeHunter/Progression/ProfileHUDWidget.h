// Pike Hunter - always-on profile / world HUD (Nordic dusk kit).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/PikeUIAnim.h"
#include "ProfileHUDWidget.generated.h"

class UPlayerProfileComponent;
class SBox;
class STextBlock;
class SPikeBar;
class SPikeChip;
class SPikeIcon;
class SVerticalBox;

/**
 * Top-left: level chip + XP bar + coins (count-up).
 * Top-right: time / weather / bite-signal chip.
 * Center: tournament banners. Transient messages under profile.
 */
UCLASS()
class UProfileHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	void SetProfileComponent(UPlayerProfileComponent* InComponent);
	void ShowTransientMessage(const FText& Message);

	/** Stage shots: force a coin gain flyout (+N). */
	void DebugTriggerCoinGain(int32 Delta);

	/** Stage-shot paint stats helpers. */
	void ReportHudBounds() const;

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

	void BindDelegates();
	void UnbindDelegates();
	void RefreshActivitySignal(float DeltaTime);

	UPROPERTY()
	TWeakObjectPtr<UPlayerProfileComponent> ProfileComponent;

	TSharedPtr<SBox> PanelBox;
	TSharedPtr<SPikeChip> LevelChip;
	TSharedPtr<SPikeBar> XpBar;
	TSharedPtr<STextBlock> CoinsText;
	TSharedPtr<SPikeIcon> CoinsIcon;
	TSharedPtr<STextBlock> LevelUpText;
	TSharedPtr<STextBlock> SavedText;
	TSharedPtr<STextBlock> SyncingText;
	TSharedPtr<STextBlock> TransientMessageText;
	TSharedPtr<STextBlock> CoinDeltaText;

	TSharedPtr<SPikeChip> TimeChip;
	TSharedPtr<SPikeIcon> WeatherIcon;
	TSharedPtr<STextBlock> WeatherWord;
	TSharedPtr<STextBlock> BiteSignalText;
	TSharedPtr<STextBlock> BoatSpeedText;
	TSharedPtr<STextBlock> ZoneText;
	TSharedPtr<STextBlock> TournamentCenterText;
	TSharedPtr<STextBlock> TournamentPanelText;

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
	float ActivityRefreshAccumulator = 0.f;
	bool bBoundDelegates = false;
};
