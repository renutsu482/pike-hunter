// Pike Hunter - fight / cast / command HUD (Nordic dusk kit).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/PikeUIAnim.h"
#include "FishingHUDWidget.generated.h"

class UFishingComponent;
class SBox;
class STextBlock;
class SPikeBar;
class SPikeKeyCap;
class SPikeIcon;
class SHorizontalBox;
class SOverlay;

/**
 * Command bar (bottom), cast power, fight tension/stamina/distance/side arrows,
 * bite hook prompt, and catch/loss banners.
 */
UCLASS()
class UFishingHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	void SetFishingComponent(UFishingComponent* InComponent);

	/** Drive NativeTick without a real slate geometry (autotest). */
	void TickForTest(float DeltaTime);

	/** True while fight overlays are visible (for mode 55 / stage shots). */
	bool IsFightHudVisible() const;

	/** Seconds since fight HUD started hiding (0 if visible/shown). */
	float GetFightHudHideElapsed() const { return FightHideElapsed; }

	void ReportHudBounds() const;

protected:

	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:

	void RebuildCommandPrompts(UFishingComponent* Comp);
	void UpdateBoatHint(UFishingComponent* Comp);
	void UpdateFightVisuals(UFishingComponent* Comp, float DeltaTime);
	void UpdateCastPower(UFishingComponent* Comp, float DeltaTime);
	void UpdateBanners(float DeltaTime);

	UPROPERTY()
	TWeakObjectPtr<UFishingComponent> FishingComponent;

	TSharedPtr<SBox> CommandBarBox;
	TSharedPtr<SHorizontalBox> CommandRow;
	TSharedPtr<SPikeKeyCap> Key0;
	TSharedPtr<SPikeKeyCap> Key1;
	TSharedPtr<SPikeKeyCap> Key2;
	TSharedPtr<SBox> BoatHintBox;
	TSharedPtr<STextBlock> BoatHintText;

	TSharedPtr<SBox> CastPowerBox;
	TSharedPtr<SPikeBar> CastPowerBar;
	TSharedPtr<STextBlock> CastPowerText;
	FPikeUIAppear CastAppear;
	float CastFadeOut = 0.f;
	float LastCastPower = 0.f;

	TSharedPtr<SBox> FightRoot;
	TSharedPtr<SPikeBar> TensionBar;
	TSharedPtr<STextBlock> TensionLabel;
	TSharedPtr<SPikeIcon> TensionWarnIcon;
	TSharedPtr<SPikeKeyCap> LineOutKey;
	TSharedPtr<SPikeIcon> StaminaIcon;
	TSharedPtr<SPikeBar> StaminaBar;
	TSharedPtr<SBox> DistanceBox;
	TSharedPtr<SPikeIcon> DistanceIcon;
	TSharedPtr<STextBlock> DistanceText;
	TSharedPtr<SPikeBar> DistanceBar;
	TSharedPtr<STextBlock> LeftArrow;
	TSharedPtr<STextBlock> RightArrow;
	FPikeUIAppear FightAppear;
	FPikeUIPulse TensionPulse;
	float FightHideElapsed = 0.f;
	bool bFightWasVisible = false;

	TSharedPtr<SBox> BiteHintBox;
	TSharedPtr<STextBlock> BiteHintText;
	FPikeUIPulse BitePulse;

	TSharedPtr<SBox> CatchBannerBox;
	TSharedPtr<SPikeIcon> BannerIcon;
	TSharedPtr<STextBlock> CatchBannerTitle;
	TSharedPtr<STextBlock> CatchBannerDetail;
	FPikeUIAppear BannerAppear;
	bool bBannerWasVisible = false;

	int32 LastPromptSignature = 0;
};
