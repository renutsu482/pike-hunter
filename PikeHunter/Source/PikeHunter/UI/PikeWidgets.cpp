// Pike Hunter - Slate widget kit implementation.

#include "UI/PikeWidgets.h"
#include "UI/PikeUITheme.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Text/STextBlock.h"

// ---- SPikePanel ----

void SPikePanel::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	const float Pad = FPikeUITheme::Scaled(InArgs._Padding.Left > 0.f ? InArgs._Padding.Left : 12.f);
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(&FPikeUITheme::PanelFillBrush())
		.BorderBackgroundColor(FSlateColor(FPikeUITheme::PanelBg()))
		.Padding(FMargin(Pad))
		[
			InArgs._Content.Widget
		]
	];
}

int32 SPikePanel::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FPikeUITheme::ReportPaintedBounds(AllottedGeometry);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
}

// ---- SPikeChip ----

void SPikeChip::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	Color = InArgs._Color.A > 0.f ? InArgs._Color : FPikeUITheme::TextPrimary();

	const float PadX = FPikeUITheme::Scaled(10.f);
	const float PadY = FPikeUITheme::Scaled(4.f);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(&FPikeUITheme::ChipFillBrush())
		.BorderBackgroundColor(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.10f)))
		.Padding(FMargin(PadX, PadY))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(6.f), 0.f)
			[
				SAssignNew(IconText, STextBlock)
				.Text(FPikeUITheme::IconGlyph(InArgs._Icon))
				.Font(FPikeUITheme::FontIcon(FPikeUITheme::SecondaryPx))
				.ColorAndOpacity(FSlateColor(Color))
				.Visibility(InArgs._Icon.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(LabelText, STextBlock)
				.Text(InArgs._Label)
				.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
				.ColorAndOpacity(FSlateColor(Color))
			]
		]
	];
}

void SPikeChip::SetLabel(const FText& InLabel)
{
	if (LabelText.IsValid())
	{
		LabelText->SetText(InLabel);
	}
}

void SPikeChip::SetIcon(FName InIcon)
{
	if (IconText.IsValid())
	{
		IconText->SetText(FPikeUITheme::IconGlyph(InIcon));
		IconText->SetVisibility(InIcon.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	}
}

void SPikeChip::SetColor(const FLinearColor& InColor)
{
	Color = InColor;
	if (IconText.IsValid())
	{
		IconText->SetColorAndOpacity(FSlateColor(Color));
	}
	if (LabelText.IsValid())
	{
		LabelText->SetColorAndOpacity(FSlateColor(Color));
	}
}

// ---- SPikeKeyCap ----

FText SPikeKeyCap::KeyboardLabelFor(EAction Action)
{
	switch (Action)
	{
	case EAction::CastHold: return NSLOCTEXT("PikeUI", "Key_LMBHold", "LMB hold");
	case EAction::Hook: return NSLOCTEXT("PikeUI", "Key_LMB", "LMB");
	case EAction::Reel: return NSLOCTEXT("PikeUI", "Key_LMB", "LMB");
	case EAction::PayOut: return NSLOCTEXT("PikeUI", "Key_RMB", "RMB");
	case EAction::Counter: return NSLOCTEXT("PikeUI", "Key_AD", "A / D");
	case EAction::Sell: return NSLOCTEXT("PikeUI", "Key_F", "F");
	case EAction::Trophy: return NSLOCTEXT("PikeUI", "Key_T", "T");
	case EAction::Release: return NSLOCTEXT("PikeUI", "Key_G", "G");
	case EAction::LeaveBoat: return NSLOCTEXT("PikeUI", "Key_E", "E");
	case EAction::BoardBoat: return NSLOCTEXT("PikeUI", "Key_E", "E");
	default: return FText::GetEmpty();
	}
}

FText SPikeKeyCap::GamepadLabelFor(EAction Action)
{
	switch (Action)
	{
	case EAction::CastHold: return NSLOCTEXT("PikeUI", "Pad_RTHold", "RT hold");
	case EAction::Hook: return NSLOCTEXT("PikeUI", "Pad_RT", "RT");
	case EAction::Reel: return NSLOCTEXT("PikeUI", "Pad_RT", "RT");
	case EAction::PayOut: return NSLOCTEXT("PikeUI", "Pad_LT", "LT");
	case EAction::Counter: return NSLOCTEXT("PikeUI", "Pad_LStick", "L-Stick");
	case EAction::Sell: return NSLOCTEXT("PikeUI", "Pad_Y", "Y");
	case EAction::Trophy: return NSLOCTEXT("PikeUI", "Pad_X", "X");
	case EAction::Release: return NSLOCTEXT("PikeUI", "Pad_B", "B");
	case EAction::LeaveBoat: return NSLOCTEXT("PikeUI", "Pad_Back", "Back");
	case EAction::BoardBoat: return NSLOCTEXT("PikeUI", "Pad_Back", "Back");
	default: return FText::GetEmpty();
	}
}

FText SPikeKeyCap::ActionTextFor(EAction Action)
{
	switch (Action)
	{
	case EAction::CastHold: return NSLOCTEXT("PikeUI", "Act_Cast", "Cast");
	case EAction::Hook: return NSLOCTEXT("PikeUI", "Act_Hook", "Hook!");
	case EAction::Reel: return NSLOCTEXT("PikeUI", "Act_Reel", "Reel");
	case EAction::PayOut: return NSLOCTEXT("PikeUI", "Act_PayOut", "Pay out");
	case EAction::Counter: return NSLOCTEXT("PikeUI", "Act_Counter", "Counter");
	case EAction::Sell: return NSLOCTEXT("PikeUI", "Act_Sell", "Sell");
	case EAction::Trophy: return NSLOCTEXT("PikeUI", "Act_Trophy", "Trophy");
	case EAction::Release: return NSLOCTEXT("PikeUI", "Act_Release", "Release");
	case EAction::LeaveBoat: return NSLOCTEXT("PikeUI", "Act_LeaveBoat", "Leave boat");
	case EAction::BoardBoat: return NSLOCTEXT("PikeUI", "Act_BoardBoat", "Board boat");
	default: return FText::GetEmpty();
	}
}

void SPikeKeyCap::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	Action = InArgs._Action;
	CustomKey = InArgs._KeyLabel;
	CustomAction = InArgs._ActionLabel;
	Accent = InArgs._AccentColor.A > 0.f ? InArgs._AccentColor : FPikeUITheme::TextPrimary();
	bPulse = InArgs._bPulse;

	const float PadX = FPikeUITheme::Scaled(8.f);
	const float PadY = FPikeUITheme::Scaled(3.f);

	ChildSlot
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(&FPikeUITheme::KeyCapFillBrush())
			.BorderBackgroundColor(FSlateColor(FLinearColor(0.15f, 0.22f, 0.28f, 0.92f)))
			.Padding(FMargin(PadX, PadY))
			[
				SAssignNew(KeyText, STextBlock)
				.Font(FPikeUITheme::FontNumber(FPikeUITheme::SecondaryPx))
				.ColorAndOpacity(FSlateColor(Accent))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FPikeUITheme::Scaled(8.f), 0.f, 0.f, 0.f)
		[
			SAssignNew(ActionTextBlock, STextBlock)
			.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
			.ColorAndOpacity(FSlateColor(Accent))
		]
	];

	RefreshLabels();
}

void SPikeKeyCap::RefreshLabels()
{
	FText Key = CustomKey;
	FText Act = CustomAction;
	if (Action != EAction::Custom)
	{
		Key = FPikeUITheme::PrefersGamepad() ? GamepadLabelFor(Action) : KeyboardLabelFor(Action);
		Act = ActionTextFor(Action);
	}
	if (KeyText.IsValid())
	{
		KeyText->SetText(Key);
		KeyText->SetColorAndOpacity(FSlateColor(Accent));
	}
	if (ActionTextBlock.IsValid())
	{
		ActionTextBlock->SetText(Act);
		ActionTextBlock->SetColorAndOpacity(FSlateColor(Accent));
	}
}

void SPikeKeyCap::SetAction(EAction InAction)
{
	Action = InAction;
	RefreshLabels();
}

void SPikeKeyCap::SetCustom(const FText& Key, const FText& Act)
{
	Action = EAction::Custom;
	CustomKey = Key;
	CustomAction = Act;
	RefreshLabels();
}

void SPikeKeyCap::SetPulse(bool bInPulse)
{
	bPulse = bInPulse;
}

void SPikeKeyCap::SetAccent(const FLinearColor& InColor)
{
	Accent = InColor;
	RefreshLabels();
}

void SPikeKeyCap::TickLocal(float DeltaTime)
{
	RefreshLabels();
	if (bPulse)
	{
		PulseTime += DeltaTime;
		const float Pulse = 0.55f + 0.45f * (0.5f + 0.5f * FMath::Sin(PulseTime * 8.f));
		FLinearColor C = Accent;
		C.A = Pulse;
		if (KeyText.IsValid())
		{
			KeyText->SetColorAndOpacity(FSlateColor(C));
		}
		if (ActionTextBlock.IsValid())
		{
			ActionTextBlock->SetColorAndOpacity(FSlateColor(C));
		}
	}
}

// ---- SPikeBar ----

void SPikeBar::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	Value = FMath::Clamp(InArgs._Value, 0.f, 1.f);
	FillColor = InArgs._FillColor.A > 0.f ? InArgs._FillColor : FPikeUITheme::Accent();
	bVertical = InArgs._bVertical;
	Thickness = InArgs._Thickness;
	Zones = InArgs._Zones;
	bShowMarker = InArgs._bShowMarker;
	bGradient = InArgs._bGradient;
	GradientEnd = InArgs._GradientEnd.A > 0.f ? InArgs._GradientEnd : FPikeUITheme::Warning();
}

void SPikeBar::SetValue(float InValue)
{
	Value = FMath::Clamp(InValue, 0.f, 1.f);
}

void SPikeBar::SetFillColor(const FLinearColor& InColor)
{
	FillColor = InColor;
}

void SPikeBar::SetZones(const TArray<FZone>& InZones)
{
	Zones = InZones;
}

void SPikeBar::SetShowMarker(bool bShow)
{
	bShowMarker = bShow;
}

FVector2D SPikeBar::ComputeDesiredSize(float) const
{
	const float T = FPikeUITheme::Scaled(Thickness);
	if (bVertical)
	{
		return FVector2D(T, FPikeUITheme::Scaled(300.f));
	}
	return FVector2D(FPikeUITheme::Scaled(220.f), T);
}

int32 SPikeBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FPikeUITheme::ReportPaintedBounds(AllottedGeometry);

	const bool bEnabled = ShouldBeEnabled(bParentEnabled);
	const ESlateDrawEffect DrawEffects = bEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const float R = FMath::Min(Size.X, Size.Y) * 0.5f;

	FSlateRoundedBoxBrush Track(FLinearColor(1.f, 1.f, 1.f, 0.10f), R);
	FSlateDrawElement::MakeBox(
		OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(),
		&Track, DrawEffects, FLinearColor::White * InWidgetStyle.GetColorAndOpacityTint());

	++LayerId;

	if (Zones.Num() > 0)
	{
		for (const FZone& Z : Zones)
		{
			const float A = FMath::Clamp(Z.Start, 0.f, 1.f);
			const float B = FMath::Clamp(Z.End, 0.f, 1.f);
			if (B <= A)
			{
				continue;
			}
			FPaintGeometry ZoneGeo;
			if (bVertical)
			{
				// Vertical: 0 at bottom, 1 at top
				const float Y0 = Size.Y * (1.f - B);
				const float H = Size.Y * (B - A);
				ZoneGeo = AllottedGeometry.ToPaintGeometry(FVector2D(Size.X, H), FSlateLayoutTransform(FVector2D(0.f, Y0)));
			}
			else
			{
				const float X0 = Size.X * A;
				const float W = Size.X * (B - A);
				ZoneGeo = AllottedGeometry.ToPaintGeometry(FVector2D(W, Size.Y), FSlateLayoutTransform(FVector2D(X0, 0.f)));
			}
			FSlateRoundedBoxBrush ZoneBrush(Z.Color, R);
			FSlateDrawElement::MakeBox(
				OutDrawElements, LayerId, ZoneGeo, &ZoneBrush, DrawEffects,
				Z.Color * InWidgetStyle.GetColorAndOpacityTint());
		}
		++LayerId;
	}

	const float Clamped = FMath::Clamp(Value, 0.f, 1.f);
	if (Clamped > 0.001f)
	{
		FPaintGeometry FillGeo;
		FLinearColor Col = FillColor;
		if (bGradient)
		{
			Col = FMath::Lerp(FillColor, GradientEnd, Clamped);
		}
		if (bVertical)
		{
			const float H = Size.Y * Clamped;
			const float Y0 = Size.Y - H;
			FillGeo = AllottedGeometry.ToPaintGeometry(FVector2D(Size.X, H), FSlateLayoutTransform(FVector2D(0.f, Y0)));
		}
		else
		{
			FillGeo = AllottedGeometry.ToPaintGeometry(FVector2D(Size.X * Clamped, Size.Y), FSlateLayoutTransform(FVector2D::ZeroVector));
		}
		FSlateRoundedBoxBrush Fill(Col, R);
		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId, FillGeo, &Fill, DrawEffects,
			Col * InWidgetStyle.GetColorAndOpacityTint());
		++LayerId;
	}

	if (bShowMarker)
	{
		const float Marker = 6.f;
		TArray<FVector2D> Points;
		if (bVertical)
		{
			const float Y = Size.Y * (1.f - Clamped);
			Points.Add(FVector2D(-2.f, Y));
			Points.Add(FVector2D(Size.X + Marker, Y - Marker));
			Points.Add(FVector2D(Size.X + Marker, Y + Marker));
		}
		else
		{
			const float X = Size.X * Clamped;
			Points.Add(FVector2D(X, -2.f));
			Points.Add(FVector2D(X - Marker, -Marker - 2.f));
			Points.Add(FVector2D(X + Marker, -Marker - 2.f));
		}
		FSlateDrawElement::MakeLines(
			OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(),
			Points, DrawEffects, FLinearColor::White * InWidgetStyle.GetColorAndOpacityTint(), true, 2.f);
	}

	return LayerId + 1;
}

// ---- SPikeIcon ----

void SPikeIcon::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	IconName = InArgs._Icon;
	Size1080 = InArgs._Size1080;
	Color = InArgs._Color.A > 0.f ? InArgs._Color : FPikeUITheme::TextPrimary();

	ChildSlot
	[
		SAssignNew(Glyph, STextBlock)
		.Text(FPikeUITheme::IconGlyph(IconName))
		.Font(FPikeUITheme::FontIcon(Size1080))
		.ColorAndOpacity(FSlateColor(Color))
		.Justification(ETextJustify::Center)
	];
}

void SPikeIcon::SetIcon(FName InIcon)
{
	IconName = InIcon;
	if (Glyph.IsValid())
	{
		Glyph->SetText(FPikeUITheme::IconGlyph(IconName));
	}
}

void SPikeIcon::SetColor(const FLinearColor& InColor)
{
	Color = InColor;
	if (Glyph.IsValid())
	{
		Glyph->SetColorAndOpacity(FSlateColor(Color));
	}
}

void SPikeIcon::SetSize1080(float InSize)
{
	Size1080 = InSize;
	if (Glyph.IsValid())
	{
		Glyph->SetFont(FPikeUITheme::FontIcon(Size1080));
	}
}

// ---- SPikeSignalBars ----

void SPikeSignalBars::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	Color = InArgs._Color.A > 0.f ? InArgs._Color : FPikeUITheme::Accent();
	Filled = FMath::Clamp(InArgs._Filled, 0, 3);

	const float Gap = FPikeUITheme::Scaled(3.f);
	const float W = FPikeUITheme::Scaled(5.f);
	auto MakeBar = [&](float Height1080, TSharedPtr<SBorder>& Out) -> TSharedRef<SWidget>
	{
		return SNew(SBox)
			.WidthOverride(W)
			.HeightOverride(FPikeUITheme::Scaled(Height1080))
			.VAlign(VAlign_Bottom)
			[
				SAssignNew(Out, SBorder)
				.BorderImage(&FPikeUITheme::WhiteBrush())
				.BorderBackgroundColor(FSlateColor(Color))
			];
	};

	ChildSlot
	[
		SNew(SBox)
		.HeightOverride(FPikeUITheme::Scaled(16.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0.f, 0.f, Gap, 0.f)
			[
				MakeBar(6.f, Bar0)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0.f, 0.f, Gap, 0.f)
			[
				MakeBar(11.f, Bar1)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
			[
				MakeBar(16.f, Bar2)
			]
		]
	];

	SetFilled(Filled, Color);
}

void SPikeSignalBars::SetFilled(int32 InFilled, const FLinearColor& InColor)
{
	Filled = FMath::Clamp(InFilled, 0, 3);
	Color = InColor;
	auto Paint = [&](const TSharedPtr<SBorder>& B, bool bOn)
	{
		if (!B.IsValid())
		{
			return;
		}
		FLinearColor C = Color;
		if (!bOn)
		{
			C = FLinearColor(1.f, 1.f, 1.f, 0.18f);
		}
		B->SetBorderBackgroundColor(FSlateColor(C));
	};
	Paint(Bar0, Filled >= 1);
	Paint(Bar1, Filled >= 2);
	Paint(Bar2, Filled >= 3);
}

// ---- SPikeToast ----

void SPikeToast::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	ChildSlot
	[
		SAssignNew(RootBorder, SBorder)
		.BorderImage(&FPikeUITheme::PanelFillBrush())
		.BorderBackgroundColor(FSlateColor(FPikeUITheme::PanelBg()))
		.Padding(FMargin(FPikeUITheme::Scaled(14.f), FPikeUITheme::Scaled(10.f)))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(8.f), 0.f)
			[
				SAssignNew(IconText, STextBlock)
				.Font(FPikeUITheme::FontIcon(FPikeUITheme::BodyPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::Accent()))
				.Visibility(EVisibility::Collapsed)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(LabelText, STextBlock)
				.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
			]
		]
	];
}

void SPikeToast::SetContent(const FText& Line, FName OptionalIcon, const FLinearColor& Accent)
{
	if (LabelText.IsValid())
	{
		LabelText->SetText(Line);
		LabelText->SetColorAndOpacity(FSlateColor(Accent.A > 0.f ? Accent : FPikeUITheme::TextPrimary()));
	}
	if (IconText.IsValid())
	{
		if (OptionalIcon.IsNone())
		{
			IconText->SetVisibility(EVisibility::Collapsed);
		}
		else
		{
			IconText->SetText(FPikeUITheme::IconGlyph(OptionalIcon));
			IconText->SetColorAndOpacity(FSlateColor(Accent.A > 0.f ? Accent : FPikeUITheme::Accent()));
			IconText->SetVisibility(EVisibility::HitTestInvisible);
		}
	}
}

void SPikeToast::SetOpacity(float Alpha)
{
	SetRenderOpacity(FMath::Clamp(Alpha, 0.f, 1.f));
}

// ---- SPikeCatchDecisionRow ----

void SPikeCatchDecisionRow::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	OnChosen = InArgs._OnChosen;
	bEnabled = InArgs._bEnabled;
	bSelected = InArgs._bSelected;

	ChildSlot
	[
		SAssignNew(Root, SBorder)
		.BorderImage(&FPikeUITheme::ChipFillBrush())
		.BorderBackgroundColor(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.06f)))
		.Padding(FMargin(FPikeUITheme::Scaled(12.f), FPikeUITheme::Scaled(10.f)))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(10.f), 0.f)
				[
					SNew(SBorder)
					.BorderImage(&FPikeUITheme::KeyCapFillBrush())
					.BorderBackgroundColor(FSlateColor(FLinearColor(0.15f, 0.22f, 0.28f, 0.92f)))
					.Padding(FMargin(FPikeUITheme::Scaled(8.f), FPikeUITheme::Scaled(3.f)))
					[
						SAssignNew(KeyText, STextBlock)
						.Text(InArgs._KeyLabel)
						.Font(FPikeUITheme::FontNumber(FPikeUITheme::SecondaryPx))
						.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SAssignNew(TitleText, STextBlock)
					.Text(InArgs._Title)
					.Font(FPikeUITheme::FontBody(FPikeUITheme::EmphasisPx))
					.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(4.f), 0.f)
					[
						SAssignNew(RewardIconText, STextBlock)
						.Text(FPikeUITheme::IconGlyph(InArgs._RewardIcon))
						.Font(FPikeUITheme::FontIcon(FPikeUITheme::BodyPx))
						.ColorAndOpacity(FSlateColor(FPikeUITheme::Accent()))
						.Visibility(InArgs._RewardIcon.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SAssignNew(RewardText, STextBlock)
						.Text(InArgs._Reward)
						.Font(FPikeUITheme::FontNumber(FPikeUITheme::EmphasisPx))
						.ColorAndOpacity(FSlateColor(FPikeUITheme::Accent()))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(4.f), 0.f, 0.f)
			[
				SAssignNew(DetailText, STextBlock)
				.Text(InArgs._Detail)
				.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
				.AutoWrapText(true)
			]
		]
	];

	RefreshChrome();
}

void SPikeCatchDecisionRow::SetKeyLabel(const FText& InKey)
{
	if (KeyText.IsValid())
	{
		KeyText->SetText(InKey);
	}
}

void SPikeCatchDecisionRow::SetTitle(const FText& InTitle)
{
	if (TitleText.IsValid())
	{
		TitleText->SetText(InTitle);
	}
}

void SPikeCatchDecisionRow::SetReward(const FText& InReward, FName Icon)
{
	if (RewardText.IsValid())
	{
		RewardText->SetText(InReward);
	}
	if (RewardIconText.IsValid())
	{
		if (Icon.IsNone())
		{
			RewardIconText->SetVisibility(EVisibility::Collapsed);
		}
		else
		{
			RewardIconText->SetText(FPikeUITheme::IconGlyph(Icon));
			RewardIconText->SetVisibility(EVisibility::HitTestInvisible);
		}
	}
}

void SPikeCatchDecisionRow::SetDetail(const FText& InDetail, bool bError)
{
	bDetailError = bError;
	if (DetailText.IsValid())
	{
		DetailText->SetText(InDetail);
		DetailText->SetColorAndOpacity(FSlateColor(bError ? FPikeUITheme::Danger() : FPikeUITheme::TextSecondary()));
	}
}

void SPikeCatchDecisionRow::SetEnabled(bool bInEnabled)
{
	bEnabled = bInEnabled;
	RefreshChrome();
}

void SPikeCatchDecisionRow::SetSelected(bool bInSelected)
{
	bSelected = bInSelected;
	RefreshChrome();
}

void SPikeCatchDecisionRow::RefreshChrome()
{
	if (!Root.IsValid())
	{
		return;
	}
	FLinearColor Bg(1.f, 1.f, 1.f, 0.06f);
	if (!bEnabled)
	{
		Bg = FLinearColor(1.f, 1.f, 1.f, 0.03f);
	}
	else if (bHovered || bSelected)
	{
		Bg = FLinearColor(1.f, 1.f, 1.f, 0.14f);
	}
	Root->SetBorderBackgroundColor(FSlateColor(Bg));

	const FLinearColor Primary = bEnabled ? FPikeUITheme::TextPrimary() : FPikeUITheme::TextSecondary();
	const FLinearColor Accent = bEnabled ? FPikeUITheme::Accent() : FPikeUITheme::TextSecondary();
	if (TitleText.IsValid())
	{
		TitleText->SetColorAndOpacity(FSlateColor(Primary));
	}
	if (KeyText.IsValid())
	{
		KeyText->SetColorAndOpacity(FSlateColor(Primary));
	}
	if (RewardText.IsValid())
	{
		RewardText->SetColorAndOpacity(FSlateColor(Accent));
	}
	if (RewardIconText.IsValid())
	{
		RewardIconText->SetColorAndOpacity(FSlateColor(Accent));
	}
	if (DetailText.IsValid())
	{
		DetailText->SetColorAndOpacity(FSlateColor(
			bDetailError ? FPikeUITheme::Danger() : FPikeUITheme::TextSecondary()));
	}
}

FReply SPikeCatchDecisionRow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bEnabled && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		OnChosen.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SPikeCatchDecisionRow::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
	bHovered = true;
	RefreshChrome();
}

void SPikeCatchDecisionRow::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	bHovered = false;
	RefreshChrome();
}
// ---- SPikeTabPill ----

void SPikeTabPill::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	bSelected = InArgs._bSelected;
	bRailStyle = InArgs._bRailStyle;
	OnClicked = InArgs._OnClicked;

	ChildSlot
	[
		SAssignNew(Root, SBorder)
		.BorderImage(&FPikeUITheme::ChipFillBrush())
		.Padding(FMargin(FPikeUITheme::Scaled(bRailStyle ? 10.f : 12.f), FPikeUITheme::Scaled(bRailStyle ? 10.f : 6.f)))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(0.f, 0.f, FPikeUITheme::Scaled(8.f), 0.f)
			[
				SAssignNew(AccentBar, SBorder)
				.BorderImage(&FPikeUITheme::WhiteBrush())
				.BorderBackgroundColor(FSlateColor(FPikeUITheme::Accent()))
				.Visibility(bRailStyle ? EVisibility::Visible : EVisibility::Collapsed)
				[
					SNew(SBox).WidthOverride(FPikeUITheme::Scaled(4.f))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(8.f), 0.f)
			[
				SAssignNew(IconText, STextBlock)
				.Text(FPikeUITheme::IconGlyph(InArgs._Icon))
				.Font(FPikeUITheme::FontIcon(FPikeUITheme::EmphasisPx))
				.Visibility(InArgs._Icon.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SAssignNew(LabelText, STextBlock)
				.Text(InArgs._Label)
				.Font(FPikeUITheme::FontBody(FPikeUITheme::EmphasisPx))
			]
		]
	];
	RefreshChrome();
}

void SPikeTabPill::SetSelected(bool bInSelected)
{
	bSelected = bInSelected;
	RefreshChrome();
}

void SPikeTabPill::SetLabel(const FText& InLabel)
{
	if (LabelText.IsValid())
	{
		LabelText->SetText(InLabel);
	}
}

void SPikeTabPill::SetIcon(FName InIcon)
{
	if (IconText.IsValid())
	{
		IconText->SetText(FPikeUITheme::IconGlyph(InIcon));
		IconText->SetVisibility(InIcon.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	}
}

void SPikeTabPill::RefreshChrome()
{
	const FLinearColor Mute(159.f / 255.f, 179.f / 255.f, 189.f / 255.f, 1.f);
	FLinearColor Bg(1.f, 1.f, 1.f, bRailStyle ? 0.0f : 0.06f);
	FLinearColor Fg = Mute;
	if (bSelected)
	{
		Bg = bRailStyle ? FLinearColor(1.f, 1.f, 1.f, 0.10f) : FPikeUITheme::Accent();
		Fg = bRailStyle ? FPikeUITheme::TextPrimary() : FLinearColor(0.05f, 0.08f, 0.10f, 1.f);
	}
	else if (bHovered)
	{
		Bg = FLinearColor(1.f, 1.f, 1.f, 0.12f);
		Fg = FPikeUITheme::TextPrimary();
	}
	if (Root.IsValid())
	{
		Root->SetBorderBackgroundColor(FSlateColor(Bg));
	}
	if (AccentBar.IsValid())
	{
		AccentBar->SetVisibility((bRailStyle && bSelected) ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (IconText.IsValid())
	{
		IconText->SetColorAndOpacity(FSlateColor(Fg));
	}
	if (LabelText.IsValid())
	{
		LabelText->SetColorAndOpacity(FSlateColor(Fg));
	}
}

FReply SPikeTabPill::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		OnClicked.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SPikeTabPill::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
	bHovered = true;
	RefreshChrome();
}

void SPikeTabPill::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	bHovered = false;
	RefreshChrome();
}

// ---- SPikeMenuCard ----

void SPikeMenuCard::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	Badge = InArgs._Badge;
	bSelected = InArgs._bSelected;
	bDimmed = InArgs._bDimmed;
	OnClicked = InArgs._OnClicked;
	OnDoubleClicked = InArgs._OnDoubleClicked;

	const float W = FPikeUITheme::Scaled(InArgs._CardWidth1080);
	const float H = FPikeUITheme::Scaled(InArgs._CardHeight1080);

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(W)
		.MinDesiredHeight(H)
		.HeightOverride(H)
		[
			SAssignNew(Root, SBorder)
			.BorderImage(&FPikeUITheme::PanelFillBrush())
			.Padding(FMargin(FPikeUITheme::Scaled(12.f)))
			.Clipping(EWidgetClipping::ClipToBounds)
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
				[
					SAssignNew(IconText, STextBlock)
					.Text(FPikeUITheme::IconGlyph(InArgs._Icon))
					.Font(FPikeUITheme::FontIcon(42.f))
					.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.18f)))
				]
				+ SOverlay::Slot()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					.Padding(FMargin(0.f, FPikeUITheme::Scaled(2.f), FPikeUITheme::Scaled(22.f), 0.f))
					[
						SAssignNew(TitleText, STextBlock)
						.Text(InArgs._Title)
						.Font(FPikeUITheme::FontBody(FPikeUITheme::EmphasisPx))
						.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
						.AutoWrapText(true)
						.WrappingPolicy(ETextWrappingPolicy::DefaultWrapping)
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SNullWidget::NullWidget
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(10.f), 0.f, 0.f)
					[
						SAssignNew(BadgeBorder, SBorder)
						.BorderImage(&FPikeUITheme::ChipFillBrush())
						.Padding(FMargin(FPikeUITheme::Scaled(8.f), FPikeUITheme::Scaled(4.f)))
						.HAlign(HAlign_Left)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(4.f), 0.f)
							[
								SAssignNew(BadgeIconText, STextBlock)
								.Font(FPikeUITheme::FontIcon(FPikeUITheme::SecondaryPx))
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SAssignNew(BadgeText, STextBlock)
								.Font(FPikeUITheme::FontNumber(FPikeUITheme::SecondaryPx))
							]
						]
					]
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Right)
				.VAlign(VAlign_Top)
				.Padding(FMargin(0.f, FPikeUITheme::Scaled(4.f), FPikeUITheme::Scaled(4.f), 0.f))
				[
					SAssignNew(LockOverlay, SBorder)
					.BorderImage(&FPikeUITheme::WhiteBrush())
					.BorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.0f)))
					.Visibility(EVisibility::Collapsed)
					.Padding(FMargin(0.f))
					[
						SNew(STextBlock)
						.Text(FPikeUITheme::IconGlyph(FName(TEXT("lock"))))
						.Font(FPikeUITheme::FontIcon(20.f))
						.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
					]
				]
			]
		]
	];

	SetBadge(InArgs._Badge, InArgs._BadgeLabel);
	RefreshChrome();
}

void SPikeMenuCard::SetTitle(const FText& InTitle)
{
	if (TitleText.IsValid())
	{
		TitleText->SetText(InTitle);
	}
}

void SPikeMenuCard::SetIcon(FName InIcon)
{
	if (IconText.IsValid())
	{
		IconText->SetText(FPikeUITheme::IconGlyph(InIcon));
	}
}

void SPikeMenuCard::SetBadge(EBadge InBadge, const FText& InLabel)
{
	Badge = InBadge;
	FName Icon = NAME_None;
	FLinearColor Col = FPikeUITheme::TextSecondary();
	switch (Badge)
	{
	case EBadge::Equipped:
		Col = FPikeUITheme::Accent();
		break;
	case EBadge::Owned:
		Col = FPikeUITheme::Success();
		break;
	case EBadge::Locked:
		// Corner lock icon is separate; badge row shows level text only.
		Icon = NAME_None;
		Col = FPikeUITheme::Warning();
		break;
	case EBadge::Price:
		Icon = FName(TEXT("savings"));
		Col = FPikeUITheme::Accent();
		break;
	case EBadge::Here:
		Col = FPikeUITheme::Success();
		break;
	case EBadge::Done:
		Col = FPikeUITheme::Success();
		break;
	default:
		break;
	}
	if (BadgeBorder.IsValid())
	{
		BadgeBorder->SetVisibility(Badge == EBadge::None ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
		BadgeBorder->SetBorderBackgroundColor(FSlateColor(FLinearColor(Col.R, Col.G, Col.B, 0.18f)));
	}
	if (BadgeText.IsValid())
	{
		BadgeText->SetText(InLabel);
		BadgeText->SetColorAndOpacity(FSlateColor(Col));
	}
	if (BadgeIconText.IsValid())
	{
		BadgeIconText->SetText(FPikeUITheme::IconGlyph(Icon));
		BadgeIconText->SetColorAndOpacity(FSlateColor(Col));
		BadgeIconText->SetVisibility(Icon.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	}
	if (LockOverlay.IsValid())
	{
		LockOverlay->SetVisibility(bDimmed || Badge == EBadge::Locked ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
}

void SPikeMenuCard::SetSelected(bool bInSelected)
{
	bSelected = bInSelected;
	RefreshChrome();
}

void SPikeMenuCard::SetDimmed(bool bInDimmed)
{
	bDimmed = bInDimmed;
	if (LockOverlay.IsValid())
	{
		LockOverlay->SetVisibility(bDimmed || Badge == EBadge::Locked ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
	RefreshChrome();
}

void SPikeMenuCard::RefreshChrome()
{
	if (!Root.IsValid())
	{
		return;
	}
	FLinearColor Bg(1.f, 1.f, 1.f, 0.06f);
	if (bHovered)
	{
		Bg = FLinearColor(1.f, 1.f, 1.f, 0.12f);
	}
	if (bSelected)
	{
		Bg = FLinearColor(FPikeUITheme::Accent().R, FPikeUITheme::Accent().G, FPikeUITheme::Accent().B, 0.22f);
	}
	if (bDimmed)
	{
		Bg.A *= 0.5f;
	}
	Root->SetBorderBackgroundColor(FSlateColor(Bg));
	if (IconText.IsValid())
	{
		IconText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, bDimmed ? 0.09f : 0.18f)));
	}
	if (TitleText.IsValid())
	{
		// Keep lake/item names bright even when the card chrome is dimmed.
		TitleText->SetColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()));
	}
	SelectScale = bSelected ? 1.03f : (bHovered ? 1.01f : 1.f);
	SetRenderTransform(FSlateRenderTransform(SelectScale));
	SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
}

FReply SPikeMenuCard::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		OnClicked.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SPikeMenuCard::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		OnDoubleClicked.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SPikeMenuCard::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
	bHovered = true;
	RefreshChrome();
}

void SPikeMenuCard::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	bHovered = false;
	RefreshChrome();
}

// ---- SPikeStatCompareRow ----

void SPikeStatCompareRow::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SAssignNew(LabelText, STextBlock)
				.Text(InArgs._Label)
				.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FPikeUITheme::Scaled(8.f), 0.f)
			[
				SAssignNew(ValueTextBlock, STextBlock)
				.Text(InArgs._ValueText)
				.Font(FPikeUITheme::FontNumber(FPikeUITheme::SecondaryPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(DeltaText, STextBlock)
				.Font(FPikeUITheme::FontNumber(FPikeUITheme::SecondaryPx))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(4.f), 0.f, FPikeUITheme::Scaled(8.f))
		[
			SAssignNew(Bar, SPikeBar)
			.Value(InArgs._Bar)
			.FillColor(FPikeUITheme::Accent())
			.Thickness(8.f)
		]
	];
	SetRow(InArgs._Label, InArgs._ValueText, InArgs._Bar, InArgs._DeltaPercent, InArgs._bShowDelta);
}

void SPikeStatCompareRow::SetRow(const FText& Label, const FText& ValueText, float Bar01, float DeltaPercent, bool bShowDelta)
{
	if (LabelText.IsValid())
	{
		LabelText->SetText(Label);
	}
	if (ValueTextBlock.IsValid())
	{
		ValueTextBlock->SetText(ValueText);
	}
	if (Bar.IsValid())
	{
		Bar->SetValue(Bar01);
	}
	if (DeltaText.IsValid())
	{
		if (!bShowDelta || FMath::IsNearlyZero(DeltaPercent, 0.5f))
		{
			DeltaText->SetVisibility(EVisibility::Collapsed);
		}
		else
		{
			const bool bBetter = DeltaPercent > 0.f;
			DeltaText->SetVisibility(EVisibility::HitTestInvisible);
			DeltaText->SetText(FText::FromString(FString::Printf(
				TEXT("%s%.0f%%"), bBetter ? TEXT("+") : TEXT(""), DeltaPercent)));
			DeltaText->SetColorAndOpacity(FSlateColor(bBetter ? FPikeUITheme::Success() : FPikeUITheme::Danger()));
		}
	}
}

// ---- SPikeSlider ----

void SPikeSlider::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	OnValueChanged = InArgs._OnValueChanged;
	Value = FMath::Clamp(InArgs._Value, 0.f, 100.f);

	ChildSlot
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SAssignNew(Slider, SSlider)
			.Value(Value / 100.f)
			.OnValueChanged(this, &SPikeSlider::HandleValueChanged)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FPikeUITheme::Scaled(12.f), 0.f, 0.f, 0.f)
		[
			SNew(SBox)
			.WidthOverride(FPikeUITheme::Scaled(64.f))
			[
				SAssignNew(ValueText, STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value))))
				.Font(FPikeUITheme::FontNumber(FPikeUITheme::BodyPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
				.Justification(ETextJustify::Right)
			]
		]
	];
}

void SPikeSlider::SetValue(float InValue)
{
	Value = FMath::Clamp(InValue, 0.f, 100.f);
	bUpdating = true;
	if (Slider.IsValid())
	{
		Slider->SetValue(Value / 100.f);
	}
	bUpdating = false;
	if (ValueText.IsValid())
	{
		ValueText->SetText(FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value))));
	}
}

void SPikeSlider::HandleValueChanged(float NormalizedValue)
{
	Value = FMath::Clamp(NormalizedValue * 100.f, 0.f, 100.f);
	if (ValueText.IsValid())
	{
		ValueText->SetText(FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value))));
	}
	if (!bUpdating)
	{
		OnValueChanged.ExecuteIfBound(Value);
	}
}

// ---- SPikeStepper ----

void SPikeStepper::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	MinValue = FMath::Min(InArgs._MinValue, InArgs._MaxValue);
	MaxValue = FMath::Max(InArgs._MinValue, InArgs._MaxValue);
	Value = FMath::Clamp(InArgs._Value, MinValue, MaxValue);
	OnValueChanged = InArgs._OnValueChanged;

	auto MakeStepButton = [this](const FText& Label, int32 Delta)
	{
		return SNew(SButton)
			.ButtonColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.08f))
			.ContentPadding(FMargin(FPikeUITheme::Scaled(10.f), FPikeUITheme::Scaled(4.f)))
			.OnClicked_Lambda([this, Delta]() { return ChangeBy(Delta); })
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(FPikeUITheme::FontNumber(FPikeUITheme::EmphasisPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
			];
	};

	ChildSlot
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeStepButton(NSLOCTEXT("PikeUI", "StepperMinus", "−"), -1)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FPikeUITheme::Scaled(16.f), 0.f)
		[
			SNew(SBox)
			.WidthOverride(FPikeUITheme::Scaled(30.f))
			[
				SAssignNew(ValueText, STextBlock)
				.Text(FText::AsNumber(Value))
				.Font(FPikeUITheme::FontNumber(FPikeUITheme::EmphasisPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
				.Justification(ETextJustify::Center)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeStepButton(NSLOCTEXT("PikeUI", "StepperPlus", "+"), 1)
		]
	];
}

void SPikeStepper::SetValue(int32 InValue)
{
	Value = FMath::Clamp(InValue, MinValue, MaxValue);
	if (ValueText.IsValid())
	{
		ValueText->SetText(FText::AsNumber(Value));
	}
}

FReply SPikeStepper::ChangeBy(int32 Delta)
{
	const int32 OldValue = Value;
	SetValue(Value + Delta);
	if (Value != OldValue)
	{
		OnValueChanged.ExecuteIfBound(Value);
	}
	return FReply::Handled();
}

// ---- SPikeMenuButton ----

void SPikeMenuButton::Construct(const FArguments& InArgs)
{
	FPikeUITheme::EnsureInitialized();
	bSelected = InArgs._bSelected;
	bEnabled = InArgs._bEnabled;
	bPrimary = InArgs._bPrimary;
	OnClicked = InArgs._OnClicked;
	OnHovered = InArgs._OnHovered;

	const bool bHasSubtitle = !InArgs._Subtitle.IsEmpty();
	ChildSlot
	[
		SNew(SBox)
		.MinDesiredHeight(FPikeUITheme::Scaled(
			bHasSubtitle ? FPikeUITheme::MenuButtonHeightPx + 18.f : FPikeUITheme::MenuButtonHeightPx))
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SAssignNew(Root, SBorder)
				.BorderImage(&FPikeUITheme::PanelFillBrush())
				.Padding(FMargin(FPikeUITheme::Scaled(18.f), FPikeUITheme::Scaled(12.f)))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(14.f), 0.f)
					[
						SAssignNew(IconText, STextBlock)
						.Text(FPikeUITheme::IconGlyph(InArgs._Icon))
						.Font(FPikeUITheme::FontIcon(FPikeUITheme::MenuButtonFontPx))
						.Visibility(InArgs._Icon.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(LabelText, STextBlock)
							.Text(InArgs._Label)
							.Font(FPikeUITheme::FontBody(FPikeUITheme::MenuButtonFontPx))
							.AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(SubtitleText, STextBlock)
							.Text(InArgs._Subtitle)
							.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
							.Visibility(bHasSubtitle ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
						]
					]
				]
			]
			+ SOverlay::Slot()
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Fill)
			.Padding(FMargin(0.f, FPikeUITheme::Scaled(8.f)))
			[
				SAssignNew(AccentBar, SBorder)
				.BorderImage(&FPikeUITheme::WhiteBrush())
				.BorderBackgroundColor(FSlateColor(FPikeUITheme::Accent()))
				.Visibility(EVisibility::Collapsed)
				[
					SNew(SBox).WidthOverride(FPikeUITheme::Scaled(4.f))
				]
			]
		]
	];
	RefreshChrome();
}

void SPikeMenuButton::SetSelected(bool bInSelected)
{
	bSelected = bInSelected;
	RefreshChrome();
}

void SPikeMenuButton::SetEnabled(bool bInEnabled)
{
	bEnabled = bInEnabled;
	RefreshChrome();
}

void SPikeMenuButton::SetLabel(const FText& InLabel)
{
	if (LabelText.IsValid())
	{
		LabelText->SetText(InLabel);
	}
}

void SPikeMenuButton::SetSubtitle(const FText& InSubtitle)
{
	if (SubtitleText.IsValid())
	{
		SubtitleText->SetText(InSubtitle);
		SubtitleText->SetVisibility(InSubtitle.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	}
}

void SPikeMenuButton::SetPrimary(bool bInPrimary)
{
	bPrimary = bInPrimary;
	RefreshChrome();
}

void SPikeMenuButton::RefreshChrome()
{
	const bool bHot = bEnabled && (bHovered || bSelected);
	FLinearColor Bg;
	if (!bEnabled)
	{
		Bg = FLinearColor(0.03f, 0.06f, 0.08f, 0.40f);
	}
	else if (bPrimary && !bHot)
	{
		Bg = FPikeUITheme::MenuPrimaryBtnBg();
	}
	else if (bHot)
	{
		Bg = FLinearColor(FPikeUITheme::Accent().R, FPikeUITheme::Accent().G, FPikeUITheme::Accent().B, bPrimary ? 0.78f : 0.38f);
	}
	else
	{
		Bg = FLinearColor(0.05f, 0.09f, 0.12f, 0.88f);
	}
	const FLinearColor Primary = bEnabled ? FPikeUITheme::TextPrimary() : FPikeUITheme::TextSecondary();
	const FLinearColor AccentCol = bHot || bPrimary ? FPikeUITheme::Accent() : Primary;
	if (Root.IsValid())
	{
		Root->SetBorderBackgroundColor(FSlateColor(Bg));
	}
	if (AccentBar.IsValid())
	{
		AccentBar->SetVisibility(bHot ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
	if (IconText.IsValid())
	{
		IconText->SetColorAndOpacity(FSlateColor(AccentCol));
	}
	if (LabelText.IsValid())
	{
		LabelText->SetColorAndOpacity(FSlateColor(Primary));
	}
	if (SubtitleText.IsValid())
	{
		SubtitleText->SetColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()));
	}
}

FReply SPikeMenuButton::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bEnabled && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		OnClicked.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SPikeMenuButton::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
	bHovered = true;
	OnHovered.ExecuteIfBound();
	RefreshChrome();
}

void SPikeMenuButton::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	bHovered = false;
	RefreshChrome();
}

