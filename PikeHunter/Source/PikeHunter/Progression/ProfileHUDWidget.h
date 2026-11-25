// Pike Hunter - C++-only always-on profile bar (no .uasset widget).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ProfileHUDWidget.generated.h"

class UPlayerProfileComponent;
class SBox;
class SProgressBar;
class STextBlock;

/**
 * Top-left profile readout: level, XP bar, coins, brief LEVEL UP / Saved banners.
 * The UUserWidget stays HitTestInvisible so NativeTick keeps running; only PanelBox collapses.
 */
UCLASS()
class UProfileHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	void SetProfileComponent(UPlayerProfileComponent* InComponent);

	/** Brief status line under the profile bar (~4 seconds). Never collapses the widget. */
	void ShowTransientMessage(const FText& Message);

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

	UPROPERTY()
	TWeakObjectPtr<UPlayerProfileComponent> ProfileComponent;

	TSharedPtr<SBox> PanelBox;
	TSharedPtr<STextBlock> LevelText;
	TSharedPtr<SProgressBar> XpBar;
	TSharedPtr<STextBlock> XpText;
	TSharedPtr<STextBlock> CoinsText;
	TSharedPtr<STextBlock> LevelUpText;
	TSharedPtr<STextBlock> SavedText;
	TSharedPtr<STextBlock> SyncingText;
	TSharedPtr<STextBlock> TimeWeatherText;
	TSharedPtr<STextBlock> BoatSpeedText;
	TSharedPtr<STextBlock> ZoneText;
	TSharedPtr<STextBlock> ActivityText;
	TSharedPtr<STextBlock> TournamentCenterText;
	TSharedPtr<STextBlock> TournamentPanelText;
	TSharedPtr<STextBlock> TransientMessageText;

	float LevelUpSecondsRemaining = 0.f;
	float SavedSecondsRemaining = 0.f;
	float TransientMessageSecondsRemaining = 0.f;
	float ActivityRefreshAccumulator = 0.f;
	bool bBoundDelegates = false;
};
