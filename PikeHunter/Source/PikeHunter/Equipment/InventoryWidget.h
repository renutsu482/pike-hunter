// Pike Hunter - C++-only Tab inventory screen (no .uasset widget).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InventoryWidget.generated.h"

class UInventoryComponent;
class SBox;
class STextBlock;
class SVerticalBox;

/**
 * Centered inventory panel: category tabs, item list, stats, profile summary.
 * UUserWidget stays HitTestInvisible; PanelBox collapses when the menu is closed.
 */
UCLASS()
class UInventoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	void SetInventoryComponent(UInventoryComponent* InComponent);

protected:

	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:

	void RefreshTexts();

	UPROPERTY()
	TWeakObjectPtr<UInventoryComponent> InventoryComponent;

	TSharedPtr<SBox> PanelBox;
	TSharedPtr<STextBlock> TabText;
	TSharedPtr<SVerticalBox> ItemListBox;
	TSharedPtr<STextBlock> DetailTitleText;
	TSharedPtr<STextBlock> DetailDescText;
	TSharedPtr<STextBlock> DetailStatsText;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<STextBlock> HintText;
	TSharedPtr<STextBlock> ProfileText;

	/** Cached item row labels rebuilt when selection/ownership changes. */
	TArray<TSharedPtr<STextBlock>> ItemRowTexts;
};
