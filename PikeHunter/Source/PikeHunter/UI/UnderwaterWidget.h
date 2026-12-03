// Pike Hunter - corner / fullscreen underwater PiP slate widget.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UnderwaterWidget.generated.h"

class SBorder;
class SBox;
class SImage;
class STextBlock;
class UTextureRenderTarget2D;

UCLASS()
class UUnderwaterWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	void SetRenderTarget(UTextureRenderTarget2D* InRT);
	void SetOpacity(float InOpacity);
	void SetFullscreen(bool bInFullscreen);
	float GetOpacity() const { return Opacity; }
	bool IsFullscreen() const { return bFullscreen; }

	/** Autotest / shots: panel size at 1080p design space. */
	FVector2D GetDesignSize() const { return bFullscreen ? FVector2D(1920.f, 1080.f) : FVector2D(360.f, 203.f); }

protected:

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;

	void RefreshBrush();

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> RenderTarget;

	TSharedPtr<SBox> RootBox;
	TSharedPtr<SBorder> PanelBorder;
	TSharedPtr<SImage> Image;
	TSharedPtr<STextBlock> Label;
	FSlateBrush RTBrush;
	float Opacity = 0.f;
	bool bFullscreen = false;
};
