// Pike Hunter - C++-only fight HUD (no .uasset widget).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "FishingHUDWidget.generated.h"

class UFishingComponent;
class SBox;
class SProgressBar;
class STextBlock;

/**
 * Bottom-center fight readout: tension, stamina, distance, drag, and end-state banners.
 * Built entirely in RebuildWidget with Slate; no Blueprint widget asset required.
 * The UUserWidget stays HitTestInvisible so NativeTick keeps running; only PanelBox collapses.
 * Also shows cast power while Charging (functional minimum; polish in phase 9).
 */
UCLASS()
class UFishingHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	void SetFishingComponent(UFishingComponent* InComponent);

protected:

	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:

	UPROPERTY()
	TWeakObjectPtr<UFishingComponent> FishingComponent;

	TSharedPtr<SBox> PanelBox;
	TSharedPtr<SProgressBar> TensionBar;
	TSharedPtr<SProgressBar> StaminaBar;
	TSharedPtr<SProgressBar> DistanceBar;
	TSharedPtr<SProgressBar> CastPowerBar;
	TSharedPtr<STextBlock> DragText;
	TSharedPtr<STextBlock> DirectionText;
	TSharedPtr<STextBlock> HintText;
	TSharedPtr<STextBlock> ResultText;
	TSharedPtr<STextBlock> CastPowerText;
	TSharedPtr<SBox> FightBarsBox;
	TSharedPtr<SBox> CastPowerBox;
	TSharedPtr<SBox> BiteHintBox;
	TSharedPtr<STextBlock> BiteHintText;
	TSharedPtr<SBox> CatchBannerBox;
	TSharedPtr<STextBlock> CatchBannerTitle;
	TSharedPtr<STextBlock> CatchBannerDetail;
};
