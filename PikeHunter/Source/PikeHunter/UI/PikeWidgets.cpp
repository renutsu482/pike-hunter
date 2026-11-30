// Pike Hunter - Slate widget kit implementation.

#include "UI/PikeWidgets.h"
#include "UI/PikeUITheme.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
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
	case EAction::LeaveBoat: return NSLOCTEXT("PikeUI", "Key_B", "B");
	case EAction::BoardBoat: return NSLOCTEXT("PikeUI", "Key_B", "B");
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
				.Font(FPikeUITheme::FontHeading(FPikeUITheme::SecondaryPx))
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
