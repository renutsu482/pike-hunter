// Pike Hunter - reusable Slate widget kit (panel, chip, keycap, bar, icon).

#pragma once

#include "CoreMinimal.h"
#include "UI/PikeUITheme.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class STextBlock;
class SBorder;
class SSlider;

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

/** Nav rail row or category pill (icon + label, selected accent). */
class SPikeTabPill : public SCompoundWidget
{
public:
	DECLARE_DELEGATE(FOnClicked);

	SLATE_BEGIN_ARGS(SPikeTabPill)
		: _Icon(NAME_None)
		, _Label()
		, _bSelected(false)
		, _bRailStyle(false)
	{}
		SLATE_ARGUMENT(FName, Icon)
		SLATE_ARGUMENT(FText, Label)
		SLATE_ARGUMENT(bool, bSelected)
		SLATE_ARGUMENT(bool, bRailStyle)
		SLATE_EVENT(FOnClicked, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetSelected(bool bInSelected);
	void SetLabel(const FText& InLabel);
	void SetIcon(FName InIcon);

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

private:
	void RefreshChrome();

	TSharedPtr<SBorder> Root;
	TSharedPtr<SBorder> AccentBar;
	TSharedPtr<STextBlock> IconText;
	TSharedPtr<STextBlock> LabelText;
	FOnClicked OnClicked;
	bool bSelected = false;
	bool bRailStyle = false;
	bool bHovered = false;
};

/** Equipment / journal / trophy style card for menu grids. */
class SPikeMenuCard : public SCompoundWidget
{
public:
	DECLARE_DELEGATE(FOnClicked);
	DECLARE_DELEGATE(FOnDoubleClicked);

	enum class EBadge : uint8
	{
		None = 0,
		Equipped,
		Owned,
		Locked,
		Price,
		Here,
		Done
	};

	SLATE_BEGIN_ARGS(SPikeMenuCard)
		: _Title()
		, _Icon(NAME_None)
		, _Badge(EBadge::None)
		, _BadgeLabel()
		, _bSelected(false)
		, _bDimmed(false)
		, _CardWidth1080(232.f)
		, _CardHeight1080(168.f)
	{}
		SLATE_ARGUMENT(FText, Title)
		SLATE_ARGUMENT(FName, Icon)
		SLATE_ARGUMENT(EBadge, Badge)
		SLATE_ARGUMENT(FText, BadgeLabel)
		SLATE_ARGUMENT(bool, bSelected)
		SLATE_ARGUMENT(bool, bDimmed)
		SLATE_ARGUMENT(float, CardWidth1080)
		SLATE_ARGUMENT(float, CardHeight1080)
		SLATE_EVENT(FOnClicked, OnClicked)
		SLATE_EVENT(FOnDoubleClicked, OnDoubleClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetTitle(const FText& InTitle);
	void SetIcon(FName InIcon);
	void SetBadge(EBadge InBadge, const FText& InLabel);
	void SetSelected(bool bInSelected);
	void SetDimmed(bool bInDimmed);
	EBadge GetBadge() const { return Badge; }

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

private:
	void RefreshChrome();

	TSharedPtr<SBorder> Root;
	TSharedPtr<SBorder> LockOverlay;
	TSharedPtr<STextBlock> IconText;
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> BadgeText;
	TSharedPtr<STextBlock> BadgeIconText;
	TSharedPtr<SBorder> BadgeBorder;
	FOnClicked OnClicked;
	FOnDoubleClicked OnDoubleClicked;
	EBadge Badge = EBadge::None;
	bool bSelected = false;
	bool bDimmed = false;
	bool bHovered = false;
	float SelectScale = 1.f;
};

/** Detail panel stat line: label + bar + value + optional delta. */
class SPikeStatCompareRow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPikeStatCompareRow)
		: _Label()
		, _ValueText()
		, _Bar(0.f)
		, _DeltaPercent(0.f)
		, _bShowDelta(false)
	{}
		SLATE_ARGUMENT(FText, Label)
		SLATE_ARGUMENT(FText, ValueText)
		SLATE_ARGUMENT(float, Bar)
		SLATE_ARGUMENT(float, DeltaPercent)
		SLATE_ARGUMENT(bool, bShowDelta)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetRow(const FText& Label, const FText& ValueText, float Bar01, float DeltaPercent, bool bShowDelta);

private:
	TSharedPtr<STextBlock> LabelText;
	TSharedPtr<STextBlock> ValueTextBlock;
	TSharedPtr<STextBlock> DeltaText;
	TSharedPtr<SPikeBar> Bar;
};

/** Audio/settings slider exposing a friendly 0..100 value. */
class SPikeSlider : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnValueChanged, float);

	SLATE_BEGIN_ARGS(SPikeSlider)
		: _Value(100.f)
	{}
		SLATE_ARGUMENT(float, Value)
		SLATE_EVENT(FOnValueChanged, OnValueChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetValue(float InValue);
	float GetValue() const { return Value; }

private:
	void HandleValueChanged(float NormalizedValue);

	TSharedPtr<SSlider> Slider;
	TSharedPtr<STextBlock> ValueText;
	FOnValueChanged OnValueChanged;
	float Value = 100.f;
	bool bUpdating = false;
};

/** Integer minus/value/plus stepper with clamped bounds. */
class SPikeStepper : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnValueChanged, int32);

	SLATE_BEGIN_ARGS(SPikeStepper)
		: _Value(4)
		, _MinValue(2)
		, _MaxValue(4)
	{}
		SLATE_ARGUMENT(int32, Value)
		SLATE_ARGUMENT(int32, MinValue)
		SLATE_ARGUMENT(int32, MaxValue)
		SLATE_EVENT(FOnValueChanged, OnValueChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetValue(int32 InValue);
	int32 GetValue() const { return Value; }

private:
	FReply ChangeBy(int32 Delta);

	TSharedPtr<STextBlock> ValueText;
	FOnValueChanged OnValueChanged;
	int32 Value = 4;
	int32 MinValue = 2;
	int32 MaxValue = 4;
};

/** Main-menu row: icon, title, optional subtitle and selected/hover chrome. */
class SPikeMenuButton : public SCompoundWidget
{
public:
	DECLARE_DELEGATE(FOnClicked);
	DECLARE_DELEGATE(FOnHovered);

	SLATE_BEGIN_ARGS(SPikeMenuButton)
		: _Icon(NAME_None)
		, _Label()
		, _Subtitle()
		, _bSelected(false)
		, _bEnabled(true)
		, _bPrimary(false)
	{}
		SLATE_ARGUMENT(FName, Icon)
		SLATE_ARGUMENT(FText, Label)
		SLATE_ARGUMENT(FText, Subtitle)
		SLATE_ARGUMENT(bool, bSelected)
		SLATE_ARGUMENT(bool, bEnabled)
		/** Emphasized CTA (Continue / Play). */
		SLATE_ARGUMENT(bool, bPrimary)
		SLATE_EVENT(FOnClicked, OnClicked)
		SLATE_EVENT(FOnHovered, OnHovered)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetSelected(bool bInSelected);
	void SetEnabled(bool bInEnabled);
	void SetLabel(const FText& InLabel);
	void SetSubtitle(const FText& InSubtitle);
	void SetPrimary(bool bInPrimary);

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

private:
	void RefreshChrome();

	TSharedPtr<SBorder> Root;
	TSharedPtr<SBorder> AccentBar;
	TSharedPtr<STextBlock> IconText;
	TSharedPtr<STextBlock> LabelText;
	TSharedPtr<STextBlock> SubtitleText;
	FOnClicked OnClicked;
	FOnHovered OnHovered;
	bool bSelected = false;
	bool bEnabled = true;
	bool bHovered = false;
	bool bPrimary = false;
};
