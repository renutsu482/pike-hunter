// Pike Hunter - reusable Slate widget kit (panel, chip, keycap, bar, icon).

#pragma once

#include "CoreMinimal.h"
#include "UI/PikeUITheme.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class STextBlock;
class SBorder;

/** Rounded translucent panel with thin border and padding. */
class SPikePanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPikePanel)
		: _Padding(FMargin(12.f))
		, _Content()
	{}
		SLATE_ARGUMENT(FMargin, Padding)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};

/** Small pill: optional icon glyph + label. */
class SPikeChip : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPikeChip)
		: _Icon(NAME_None)
		, _Label()
		, _Color()
	{}
		SLATE_ARGUMENT(FName, Icon)
		SLATE_ARGUMENT(FText, Label)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetLabel(const FText& InLabel);
	void SetIcon(FName InIcon);
	void SetColor(const FLinearColor& InColor);

private:
	TSharedPtr<STextBlock> IconText;
	TSharedPtr<STextBlock> LabelText;
	FLinearColor Color = FLinearColor::White;
};

/** Keycap + action label; swaps keyboard/gamepad captions. */
class SPikeKeyCap : public SCompoundWidget
{
public:
	enum class EAction : uint8
	{
		CastHold,
		Hook,
		Reel,
		PayOut,
		Counter,
		Sell,
		Trophy,
		Release,
		LeaveBoat,
		BoardBoat,
		Custom
	};

	SLATE_BEGIN_ARGS(SPikeKeyCap)
		: _Action(EAction::Custom)
		, _KeyLabel()
		, _ActionLabel()
		, _AccentColor()
		, _bPulse(false)
	{}
		SLATE_ARGUMENT(EAction, Action)
		SLATE_ARGUMENT(FText, KeyLabel)
		SLATE_ARGUMENT(FText, ActionLabel)
		SLATE_ARGUMENT(FLinearColor, AccentColor)
		SLATE_ARGUMENT(bool, bPulse)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetAction(EAction InAction);
	void SetCustom(const FText& Key, const FText& Action);
	void SetPulse(bool bInPulse);
	void SetAccent(const FLinearColor& InColor);
	void TickLocal(float DeltaTime);

	static FText KeyboardLabelFor(EAction Action);
	static FText GamepadLabelFor(EAction Action);
	static FText ActionTextFor(EAction Action);

private:
	void RefreshLabels();

	EAction Action = EAction::Custom;
	FText CustomKey;
	FText CustomAction;
	TSharedPtr<STextBlock> KeyText;
	TSharedPtr<STextBlock> ActionTextBlock;
	FLinearColor Accent = FLinearColor::White;
	bool bPulse = false;
	float PulseTime = 0.f;
};

/** Rounded progress bar with optional zone bands and a marker. */
class SPikeBar : public SCompoundWidget
{
public:
	struct FZone
	{
		float Start = 0.f; // 0..1
		float End = 1.f;
		FLinearColor Color = FLinearColor::White;
	};

	SLATE_BEGIN_ARGS(SPikeBar)
		: _Value(0.f)
		, _FillColor()
		, _bVertical(false)
		, _Thickness(10.f)
		, _bShowMarker(false)
		, _bGradient(false)
		, _GradientEnd()
	{}
		SLATE_ARGUMENT(float, Value)
		SLATE_ARGUMENT(FLinearColor, FillColor)
		SLATE_ARGUMENT(bool, bVertical)
		SLATE_ARGUMENT(float, Thickness)
		SLATE_ARGUMENT(TArray<FZone>, Zones)
		SLATE_ARGUMENT(bool, bShowMarker)
		SLATE_ARGUMENT(bool, bGradient)
		SLATE_ARGUMENT(FLinearColor, GradientEnd)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetValue(float InValue);
	void SetFillColor(const FLinearColor& InColor);
	void SetZones(const TArray<FZone>& InZones);
	void SetShowMarker(bool bShow);
	float GetValue() const { return Value; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	virtual FVector2D ComputeDesiredSize(float) const override;

private:
	float Value = 0.f;
	FLinearColor FillColor = FLinearColor::White;
	FLinearColor GradientEnd = FLinearColor::White;
	bool bVertical = false;
	bool bShowMarker = false;
	bool bGradient = false;
	float Thickness = 10.f;
	TArray<FZone> Zones;
};

/** Single Material Icon glyph. */
class SPikeIcon : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPikeIcon)
		: _Icon(NAME_None)
		, _Size1080(22.f)
		, _Color()
	{}
		SLATE_ARGUMENT(FName, Icon)
		SLATE_ARGUMENT(float, Size1080)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetIcon(FName InIcon);
	void SetColor(const FLinearColor& InColor);
	void SetSize1080(float InSize);

private:
	TSharedPtr<STextBlock> Glyph;
	FName IconName = NAME_None;
	float Size1080 = 22.f;
	FLinearColor Color = FLinearColor::White;
};

/** Three rising bars for bite-activity signal (1/2/3 filled). */
class SPikeSignalBars : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPikeSignalBars)
		: _Filled(2)
		, _Color()
	{}
		SLATE_ARGUMENT(int32, Filled)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetFilled(int32 InFilled, const FLinearColor& InColor);

private:
	TSharedPtr<SBorder> Bar0;
	TSharedPtr<SBorder> Bar1;
	TSharedPtr<SBorder> Bar2;
	FLinearColor Color = FLinearColor::White;
	int32 Filled = 2;
};

/** Bottom/center reward or quest toast line. */
class SPikeToast : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPikeToast) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetContent(const FText& Line, FName OptionalIcon, const FLinearColor& Accent);
	void SetOpacity(float Alpha);

private:
	TSharedPtr<STextBlock> IconText;
	TSharedPtr<STextBlock> LabelText;
	TSharedPtr<SBorder> RootBorder;
};

/** One catch-card decision row (Sell / Trophy / Release). */
class SPikeCatchDecisionRow : public SCompoundWidget
{
public:
	DECLARE_DELEGATE(FOnChosen);

	SLATE_BEGIN_ARGS(SPikeCatchDecisionRow)
		: _KeyLabel()
		, _Title()
		, _Reward()
		, _Detail()
		, _bEnabled(true)
		, _bSelected(false)
		, _RewardIcon(NAME_None)
	{}
		SLATE_ARGUMENT(FText, KeyLabel)
		SLATE_ARGUMENT(FText, Title)
		SLATE_ARGUMENT(FText, Reward)
		SLATE_ARGUMENT(FText, Detail)
		SLATE_ARGUMENT(bool, bEnabled)
		SLATE_ARGUMENT(bool, bSelected)
		SLATE_ARGUMENT(FName, RewardIcon)
		SLATE_EVENT(FOnChosen, OnChosen)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetKeyLabel(const FText& InKey);
	void SetTitle(const FText& InTitle);
	void SetReward(const FText& InReward, FName Icon);
	void SetDetail(const FText& InDetail, bool bError);
	void SetEnabled(bool bInEnabled);
	void SetSelected(bool bInSelected);
	bool IsRowEnabled() const { return bEnabled; }

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

private:
	void RefreshChrome();

	TSharedPtr<SBorder> Root;
	TSharedPtr<STextBlock> KeyText;
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> RewardText;
	TSharedPtr<STextBlock> DetailText;
	TSharedPtr<STextBlock> RewardIconText;
	FOnChosen OnChosen;
	bool bEnabled = true;
	bool bSelected = false;
	bool bHovered = false;
	bool bDetailError = false;
};
