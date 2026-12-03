// Pike Hunter - corner / fullscreen underwater PiP slate widget.

#include "UI/UnderwaterWidget.h"
#include "UI/PikeUITheme.h"
#include "UI/PikeWidgets.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

void UUnderwaterWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UUnderwaterWidget::SetRenderTarget(UTextureRenderTarget2D* InRT)
{
	RenderTarget = InRT;
	RefreshBrush();
}

void UUnderwaterWidget::SetOpacity(float InOpacity)
{
	Opacity = FMath::Clamp(InOpacity, 0.f, 1.f);
	if (RootBox.IsValid())
	{
		RootBox->SetRenderOpacity(Opacity);
		RootBox->SetVisibility(Opacity > 0.01f ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
}

void UUnderwaterWidget::SetFullscreen(bool bInFullscreen)
{
	bFullscreen = bInFullscreen;
	if (!RootBox.IsValid())
	{
		return;
	}
	if (bFullscreen)
	{
		RootBox->SetWidthOverride(FOptionalSize());
		RootBox->SetHeightOverride(FOptionalSize());
	}
	else
	{
		RootBox->SetWidthOverride(FPikeUITheme::Scaled(360.f));
		RootBox->SetHeightOverride(FPikeUITheme::Scaled(203.f));
	}
}

void UUnderwaterWidget::RefreshBrush()
{
	RTBrush = FSlateBrush();
	RTBrush.DrawAs = ESlateBrushDrawType::Image;
	RTBrush.Tiling = ESlateBrushTileType::NoTile;
	if (RenderTarget)
	{
		RTBrush.SetResourceObject(RenderTarget);
		RTBrush.ImageSize = FVector2D(RenderTarget->SizeX, RenderTarget->SizeY);
	}
	if (Image.IsValid())
	{
		Image->SetImage(&RTBrush);
	}
}

TSharedRef<SWidget> UUnderwaterWidget::RebuildWidget()
{
	FPikeUITheme::EnsureInitialized();
	RefreshBrush();

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, FPikeUITheme::Scaled(24.f), FPikeUITheme::Scaled(96.f)))
		[
			SAssignNew(RootBox, SBox)
			.WidthOverride(FPikeUITheme::Scaled(360.f))
			.HeightOverride(FPikeUITheme::Scaled(203.f))
			.RenderOpacity(0.f)
			.Visibility(EVisibility::Collapsed)
			[
				SNew(SPikePanel)
				.Padding(FMargin(FPikeUITheme::Scaled(6.f)))
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SAssignNew(Image, SImage)
						.Image(&RTBrush)
					]
					+ SOverlay::Slot()
					.HAlign(HAlign_Left)
					.VAlign(VAlign_Top)
					.Padding(FMargin(FPikeUITheme::Scaled(8.f)))
					[
						SAssignNew(Label, STextBlock)
						.Text(NSLOCTEXT("PikeUI", "UnderwaterLabel", "UNDERWATER"))
						.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
						.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
					]
				]
			]
		];
}
