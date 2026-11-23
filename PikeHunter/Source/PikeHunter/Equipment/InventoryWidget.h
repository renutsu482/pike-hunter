// Pike Hunter - C++-only Tab inventory / shop screen (no .uasset widget).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InventoryWidget.generated.h"

class UInventoryComponent;
class SBox;
class STextBlock;
class SVerticalBox;

/**
 * Centered inventory/shop panel: page header, category tabs, item list, stats.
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
	TSharedPtr<STextBlock> PageTitleText;
	TSharedPtr<STextBlock> PageHintText;
	TSharedPtr<STextBlock> ProfileText;
	TSharedPtr<STextBlock> TabText;
	TSharedPtr<SVerticalBox> ItemListBox;
	TSharedPtr<STextBlock> DetailTitleText;
	TSharedPtr<STextBlock> DetailDescText;
	TSharedPtr<STextBlock> DetailStatsText;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<STextBlock> HintText;

	/** Cached item row labels rebuilt when selection/ownership changes. */
	TArray<TSharedPtr<STextBlock>> ItemRowTexts;
};
