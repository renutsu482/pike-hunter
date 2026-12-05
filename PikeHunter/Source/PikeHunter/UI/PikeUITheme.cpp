// Pike Hunter - Nordic-dusk UI theme implementation.

#include "UI/PikeUITheme.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Fonts/CompositeFont.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "InputCoreTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogPikeUI, Log, All);

bool FPikeUITheme::bInitialized = false;
bool FPikeUITheme::bFontsOk = false;
bool FPikeUITheme::bIconsLoaded = false;
bool FPikeUITheme::bPreferGamepad = false;
TMap<FName, int32> FPikeUITheme::IconCodepoints;
TSet<FName> FPikeUITheme::MissingIconLogged;
FString FPikeUITheme::KenneyPath;
FString FPikeUITheme::IconsPath;
TSharedPtr<FSlateBrush> FPikeUITheme::BrushPanelFill;
TSharedPtr<FSlateBrush> FPikeUITheme::BrushPanelBorder;
TSharedPtr<FSlateBrush> FPikeUITheme::BrushChip;
TSharedPtr<FSlateBrush> FPikeUITheme::BrushKeyCap;
TSharedPtr<FSlateBrush> FPikeUITheme::BrushBarTrack;
TSharedPtr<FSlateBrush> FPikeUITheme::BrushWhite;
TArray<FBox2D> FPikeUITheme::FrameBounds;
float FPikeUITheme::FrameMinFontPx = 9999.f;
static float GForcedViewportHeight = 0.f;

void FPikeUITheme::SetForcedViewportHeight(float HeightOrZero)
{
	GForcedViewportHeight = HeightOrZero;
}

FLinearColor FPikeUITheme::PanelBg()
{
	return FLinearColor(12.f / 255.f, 20.f / 255.f, 26.f / 255.f, 0.74f);
}

FLinearColor FPikeUITheme::PanelBorder()
{
	return FLinearColor(1.f, 1.f, 1.f, 0.10f);
}

FLinearColor FPikeUITheme::TextPrimary()
{
	return FLinearColor(0xF2 / 255.f, 0xF6 / 255.f, 0xF8 / 255.f, 1.f);
}

FLinearColor FPikeUITheme::TextSecondary()
{
	return FLinearColor(0x9F / 255.f, 0xB3 / 255.f, 0xBD / 255.f, 1.f);
}

FLinearColor FPikeUITheme::Accent()
{
	return FLinearColor(0x38 / 255.f, 0xD6 / 255.f, 0xC4 / 255.f, 1.f);
}

FLinearColor FPikeUITheme::Warning()
{
	return FLinearColor(0xF5 / 255.f, 0xB9 / 255.f, 0x42 / 255.f, 1.f);
}

FLinearColor FPikeUITheme::Danger()
{
	return FLinearColor(0xE5 / 255.f, 0x48 / 255.f, 0x4D / 255.f, 1.f);
}

FLinearColor FPikeUITheme::Success()
{
	return FLinearColor(0x7B / 255.f, 0xE4 / 255.f, 0x95 / 255.f, 1.f);
}

FLinearColor FPikeUITheme::RarityCommon()
{
	return FLinearColor(0xDD / 255.f, 0xE5 / 255.f, 0xEA / 255.f, 1.f);
}

FLinearColor FPikeUITheme::RarityUncommon()
{
	return FLinearColor(0x4C / 255.f, 0xD9 / 255.f, 0x64 / 255.f, 1.f);
}

FLinearColor FPikeUITheme::RarityRare()
{
	return FLinearColor(0x4C / 255.f, 0x9B / 255.f, 0xFF / 255.f, 1.f);
}

FLinearColor FPikeUITheme::RarityLegendary()
{
	return FLinearColor(0xFF / 255.f, 0xC8 / 255.f, 0x3D / 255.f, 1.f);
}

FLinearColor FPikeUITheme::TensionLoose()
{
	return FLinearColor(0.10f, 0.35f, 0.40f, 1.f);
}

FLinearColor FPikeUITheme::TensionSafe()
{
	return Accent();
}

FLinearColor FPikeUITheme::TensionHot()
{
	return Warning();
}

FLinearColor FPikeUITheme::TensionCritical()
{
	return Danger();
}

float FPikeUITheme::GetUIScaleForHeight(float ViewportHeight)
{
	return FMath::Clamp(ViewportHeight / 1080.f, 0.75f, 1.5f);
}

float FPikeUITheme::GetUIScale()
{
	if (GForcedViewportHeight > 1.f)
	{
		return GetUIScaleForHeight(GForcedViewportHeight);
	}
	float H = 1080.f;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size = FVector2D::ZeroVector;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.Y > 1.f)
		{
			H = Size.Y;
		}
	}
	return GetUIScaleForHeight(H);
}

float FPikeUITheme::Scaled(float Px1080)
{
	return Px1080 * GetUIScale();
}

void FPikeUITheme::ResetForTests()
{
	bInitialized = false;
	bFontsOk = false;
	bIconsLoaded = false;
	IconCodepoints.Reset();
	MissingIconLogged.Reset();
	FrameBounds.Reset();
	FrameMinFontPx = 9999.f;
}

void FPikeUITheme::EnsureInitialized()
{
	if (bInitialized)
	{
		return;
	}
	bInitialized = true;

	KenneyPath = FPaths::ProjectContentDir() / TEXT("UI/Fonts/Kenney Future Narrow.ttf");
	IconsPath = FPaths::ProjectContentDir() / TEXT("UI/Fonts/MaterialIcons-Regular.ttf");

	LoadFonts();
	LoadIconCodepoints();

	auto MakeRounded = [](const FLinearColor& Tint, float Radius) -> TSharedPtr<FSlateBrush>
	{
		TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
		*B = FSlateRoundedBoxBrush(Tint, Radius);
		return B;
	};

	// Store neutral white rounded brushes; widgets tint via BorderBackgroundColor / MakeBox tint.
	BrushPanelFill = MakeRounded(FLinearColor::White, CornerRadiusPx);
	BrushPanelBorder = MakeRounded(FLinearColor::White, CornerRadiusPx);
	BrushChip = MakeRounded(FLinearColor::White, 999.f);
	BrushKeyCap = MakeRounded(FLinearColor::White, 6.f);
	BrushBarTrack = MakeRounded(FLinearColor::White, 999.f);
	BrushWhite = MakeShared<FSlateBrush>();
	*BrushWhite = FSlateRoundedBoxBrush(FLinearColor::White, 0.f);
}

FSlateFontInfo FPikeUITheme::MakeFallbackFont(float Size, const FName& Style)
{
	return FCoreStyle::GetDefaultFontStyle(Style, FMath::RoundToInt(Size));
}

FSlateFontInfo FPikeUITheme::MakeFileFont(const FString& Path, float Size, const FName& /*TypefaceName*/)
{
	if (!Path.IsEmpty() && FPaths::FileExists(Path))
	{
		const TSharedRef<FCompositeFont> Composite = MakeShared<FCompositeFont>();
		Composite->DefaultTypeface.Fonts.Add(FTypefaceEntry(
			FName(TEXT("Regular")),
			Path,
			EFontHinting::Default,
			EFontLoadingPolicy::LazyLoad));

		// Kenney (headings) lacks Turkish glyphs (ç ğ ı İ ö ş ü). Fall back to Roboto
		// for Latin Extended-A / Turkish ranges so localized UI stays readable.
		const FString RobotoPath = FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Regular.ttf");
		if (FPaths::FileExists(RobotoPath) && !Path.Equals(RobotoPath, ESearchCase::IgnoreCase))
		{
			FCompositeSubFont& Sub = Composite->SubTypefaces.AddDefaulted_GetRef();
			Sub.CharacterRanges.Add(FInt32Range(0x00C0, 0x024F)); // Latin Extended-A/B
			Sub.CharacterRanges.Add(FInt32Range(0x011E, 0x011F)); // Ğ ğ
			Sub.CharacterRanges.Add(FInt32Range(0x0130, 0x0131)); // İ ı
			Sub.CharacterRanges.Add(FInt32Range(0x015E, 0x015F)); // Ş ş
			Sub.Typeface.Fonts.Add(FTypefaceEntry(
				FName(TEXT("Regular")),
				RobotoPath,
				EFontHinting::Default,
				EFontLoadingPolicy::LazyLoad));
		}

		return FSlateFontInfo(Composite, Size, FName(TEXT("Regular")));
	}
	return MakeFallbackFont(Size, TEXT("Bold"));
}

void FPikeUITheme::LoadFonts()
{
	bFontsOk = FPaths::FileExists(KenneyPath);
	if (!bFontsOk)
	{
		UE_LOG(LogPikeUI, Warning, TEXT("Kenney Future Narrow missing at %s — using default font"), *KenneyPath);
	}
	if (!FPaths::FileExists(IconsPath))
	{
		UE_LOG(LogPikeUI, Warning, TEXT("MaterialIcons font missing at %s — icons disabled"), *IconsPath);
	}
}

void FPikeUITheme::LoadIconCodepoints()
{
	IconCodepoints.Reset();
	bIconsLoaded = false;

	const FString CodepointsPath = FPaths::ProjectContentDir() / TEXT("UI/Fonts/MaterialIcons-Regular.codepoints");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *CodepointsPath))
	{
		UE_LOG(LogPikeUI, Warning, TEXT("Icon codepoints missing at %s — IconGlyph returns empty"), *CodepointsPath);
		return;
	}

	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, false);
	for (const FString& Line : Lines)
	{
		FString Name;
		FString Hex;
		if (!Line.Split(TEXT(" "), &Name, &Hex))
		{
			continue;
		}
		Name.TrimStartAndEndInline();
		Hex.TrimStartAndEndInline();
		if (Name.IsEmpty() || Hex.IsEmpty())
		{
			continue;
		}
		const int32 Code = FParse::HexDigit(Hex[0]) >= 0
			? static_cast<int32>(FCString::Strtoi(*Hex, nullptr, 16))
			: 0;
		if (Code > 0)
		{
			IconCodepoints.Add(FName(*Name), Code);
		}
	}
	bIconsLoaded = IconCodepoints.Num() > 0;
	UE_LOG(LogPikeUI, Log, TEXT("Loaded %d Material Icon codepoints"), IconCodepoints.Num());
}

FSlateFontInfo FPikeUITheme::FontHeading(float Size1080)
{
	EnsureInitialized();
	const float Sz = Scaled(Size1080);
	ReportFontSizePx(Sz);
	if (bFontsOk)
	{
		return MakeFileFont(KenneyPath, Sz, TEXT("Regular"));
	}
	return MakeFallbackFont(Sz, TEXT("Bold"));
}

FSlateFontInfo FPikeUITheme::FontBody(float Size1080)
{
	EnsureInitialized();
	const float Sz = Scaled(Size1080);
	ReportFontSizePx(Sz);
	return MakeFallbackFont(Sz, TEXT("Regular"));
}

FSlateFontInfo FPikeUITheme::FontNumber(float Size1080)
{
	EnsureInitialized();
	const float Sz = Scaled(Size1080);
	ReportFontSizePx(Sz);
	return MakeFallbackFont(Sz, TEXT("Bold"));
}

FSlateFontInfo FPikeUITheme::FontDisplay(float Size1080)
{
	EnsureInitialized();
	const float Sz = Scaled(Size1080);
	ReportFontSizePx(Sz);
	const FString RobotoBold = FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Bold.ttf");
	if (FPaths::FileExists(RobotoBold))
	{
		return MakeFileFont(RobotoBold, Sz, TEXT("Bold"));
	}
	return MakeFallbackFont(Sz, TEXT("Bold"));
}

FLinearColor FPikeUITheme::GlassPanelBg()
{
	return FLinearColor(0.02f, 0.04f, 0.06f, 0.78f);
}

FLinearColor FPikeUITheme::GlassPanelEdge()
{
	return FLinearColor(1.f, 1.f, 1.f, 0.08f);
}

FLinearColor FPikeUITheme::MenuPrimaryBtnBg()
{
	return FLinearColor(Accent().R, Accent().G, Accent().B, 0.55f);
}

FSlateFontInfo FPikeUITheme::FontIcon(float Size1080)
{
	EnsureInitialized();
	const float Sz = Scaled(Size1080);
	ReportFontSizePx(Sz);
	if (FPaths::FileExists(IconsPath))
	{
		return MakeFileFont(IconsPath, Sz, TEXT("Regular"));
	}
	return MakeFallbackFont(Sz, TEXT("Regular"));
}

int32 FPikeUITheme::GetIconCodepoint(FName Name)
{
	EnsureInitialized();
	if (const int32* Found = IconCodepoints.Find(Name))
	{
		return *Found;
	}
	return 0;
}

FString FPikeUITheme::IconGlyphString(FName Name)
{
	EnsureInitialized();
	const int32 Code = GetIconCodepoint(Name);
	if (Code <= 0)
	{
		if (!MissingIconLogged.Contains(Name))
		{
			MissingIconLogged.Add(Name);
			UE_LOG(LogPikeUI, Warning, TEXT("IconGlyph: unknown or unloaded icon '%s'"), *Name.ToString());
		}
		return FString();
	}
	FString Out;
	Out.AppendChar(static_cast<TCHAR>(Code));
	return Out;
}

FText FPikeUITheme::IconGlyph(FName Name)
{
	const FString S = IconGlyphString(Name);
	return S.IsEmpty() ? FText::GetEmpty() : FText::FromString(S);
}

const FSlateBrush& FPikeUITheme::PanelFillBrush()
{
	EnsureInitialized();
	return *BrushPanelFill;
}

const FSlateBrush& FPikeUITheme::PanelBorderBrush()
{
	EnsureInitialized();
	return *BrushPanelBorder;
}

const FSlateBrush& FPikeUITheme::ChipFillBrush()
{
	EnsureInitialized();
	return *BrushChip;
}

const FSlateBrush& FPikeUITheme::KeyCapFillBrush()
{
	EnsureInitialized();
	return *BrushKeyCap;
}

const FSlateBrush& FPikeUITheme::BarTrackBrush()
{
	EnsureInitialized();
	return *BrushBarTrack;
}

const FSlateBrush& FPikeUITheme::WhiteBrush()
{
	EnsureInitialized();
	return *BrushWhite;
}

void FPikeUITheme::BeginPaintStatsFrame()
{
	FrameBounds.Reset();
	FrameMinFontPx = 9999.f;
}

void FPikeUITheme::ReportPaintedBounds(const FGeometry& Geometry)
{
	const FVector2D TL = Geometry.GetAbsolutePosition();
	const FVector2D Sz = Geometry.GetAbsoluteSize();
	FrameBounds.Add(FBox2D(TL, TL + Sz));
}

void FPikeUITheme::ReportFontSizePx(float ScaledPx)
{
	if (ScaledPx > 0.f)
	{
		FrameMinFontPx = FMath::Min(FrameMinFontPx, ScaledPx);
	}
}

void FPikeUITheme::GetPaintStats(TArray<FBox2D>& OutBounds, float& OutMinFontPx)
{
	OutBounds = FrameBounds;
	OutMinFontPx = (FrameMinFontPx < 9000.f) ? FrameMinFontPx : 0.f;
}

bool FPikeUITheme::CheckPaintStatsAgainstViewport(float ViewportW, float ViewportH, FString& OutWarning)
{
	OutWarning.Reset();
	// Use GetUIScale() so forced stage-shot heights (720/1440) match the fonts they create.
	const float MinAllowed = SecondaryPx * GetUIScale();
	bool bOk = true;

	if (FrameMinFontPx < 9000.f && FrameMinFontPx + 0.5f < MinAllowed)
	{
		OutWarning += FString::Printf(TEXT("minFont=%.1f<%.1f "), FrameMinFontPx, MinAllowed);
		bOk = false;
	}

	const float Pad = 1.f;
	for (const FBox2D& B : FrameBounds)
	{
		if (B.Min.X < -Pad || B.Min.Y < -Pad
			|| B.Max.X > ViewportW + Pad || B.Max.Y > ViewportH + Pad)
		{
			OutWarning += FString::Printf(
				TEXT("overflow(%.0f,%.0f)-(%.0f,%.0f) "),
				B.Min.X, B.Min.Y, B.Max.X, B.Max.Y);
			bOk = false;
			break;
		}
	}
	return bOk;
}

void FPikeUITheme::NoteKeyboardInput()
{
	bPreferGamepad = false;
}

void FPikeUITheme::NoteGamepadInput()
{
	bPreferGamepad = true;
}

bool FPikeUITheme::PrefersGamepad()
{
	return bPreferGamepad;
}

void FPikeUITheme::UpdateInputDeviceFromController(APlayerController* PC)
{
	if (!PC)
	{
		return;
	}

	static const FKey GamepadKeys[] = {
		EKeys::Gamepad_FaceButton_Bottom,
		EKeys::Gamepad_FaceButton_Right,
		EKeys::Gamepad_FaceButton_Left,
		EKeys::Gamepad_FaceButton_Top,
		EKeys::Gamepad_LeftTrigger,
		EKeys::Gamepad_RightTrigger,
		EKeys::Gamepad_LeftShoulder,
		EKeys::Gamepad_RightShoulder,
		EKeys::Gamepad_Special_Left,
		EKeys::Gamepad_Special_Right,
		EKeys::Gamepad_LeftStick_Up,
		EKeys::Gamepad_LeftStick_Down,
		EKeys::Gamepad_LeftStick_Left,
		EKeys::Gamepad_LeftStick_Right,
	};
	for (const FKey& Key : GamepadKeys)
	{
		if (PC->WasInputKeyJustPressed(Key) || PC->IsInputKeyDown(Key))
		{
			NoteGamepadInput();
			return;
		}
	}

	static const FKey KeyboardKeys[] = {
		EKeys::LeftMouseButton,
		EKeys::RightMouseButton,
		EKeys::A, EKeys::D, EKeys::F, EKeys::T, EKeys::G, EKeys::B,
		EKeys::Tab, EKeys::W, EKeys::S,
	};
	for (const FKey& Key : KeyboardKeys)
	{
		if (PC->WasInputKeyJustPressed(Key) || PC->IsInputKeyDown(Key))
		{
			NoteKeyboardInput();
			return;
		}
	}
}
