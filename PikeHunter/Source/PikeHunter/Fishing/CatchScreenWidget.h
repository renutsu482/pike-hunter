// Pike Hunter - C++-only catch screen (no .uasset widget).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CatchScreenWidget.generated.h"

class UFishingComponent;
class SBox;
class STextBlock;

/**
 * Centered catch readout: species, length, weight, rarity, sell/trophy/release hints.
 * Built entirely in RebuildWidget with Slate; no Blueprint widget asset required.
 * The UUserWidget stays HitTestInvisible so NativeTick keeps running; only PanelBox collapses.
 */
UCLASS()
class UCatchScreenWidget : public UUserWidget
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
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> SpeciesText;
	TSharedPtr<STextBlock> NewSpeciesText;
	TSharedPtr<STextBlock> PersonalBestText;
	TSharedPtr<STextBlock> LengthText;
	TSharedPtr<STextBlock> WeightText;
	TSharedPtr<STextBlock> RarityText;
	TSharedPtr<STextBlock> SellText;
	TSharedPtr<STextBlock> TrophyText;
	TSharedPtr<STextBlock> ReleaseText;
	TSharedPtr<STextBlock> HintText;
};
