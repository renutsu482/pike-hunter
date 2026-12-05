// Pike Hunter - shared Nordic-dusk UI theme (colors, DPI scale, fonts, icons).

#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"

class SWidget;

/**
 * Static design tokens for in-game Slate UI (no UAsset).
 * Reference resolution is 1080p; Scaled() applies clamp(ViewportH/1080, 0.75, 1.5).
 */
struct FPikeUITheme
{
	// --- Colors (Nordic dusk) ---
	static FLinearColor PanelBg();
	static FLinearColor PanelBorder();
	static FLinearColor TextPrimary();
	static FLinearColor TextSecondary();
	static FLinearColor Accent();       // teal / positive
	static FLinearColor Warning();      // amber
	static FLinearColor Danger();       // red
	static FLinearColor Success();      // XP green
	static FLinearColor RarityCommon();
	static FLinearColor RarityUncommon();
	static FLinearColor RarityRare();
	static FLinearColor RarityLegendary();
	static FLinearColor TensionLoose();
	static FLinearColor TensionSafe();
	static FLinearColor TensionHot();
	static FLinearColor TensionCritical();

	// --- Unscaled type sizes at 1080p (px) ---
	static constexpr float TitlePx = 34.f;
	static constexpr float EmphasisPx = 24.f;
	static constexpr float BodyPx = 24.f;      // 24*0.75=18 @720p (minFont rule)
	static constexpr float SecondaryPx = 24.f; // never below Body for paint-stats minFont
	static constexpr float BannerPx = 54.f;
	static constexpr float LogoPx = 56.f;
	static constexpr float DistancePx = 26.f;
	static constexpr float CornerRadiusPx = 10.f;
	static constexpr float MenuButtonHeightPx = 56.f;
	static constexpr float MenuButtonFontPx = 26.f;
	static constexpr float SettingsRowHeightPx = 48.f;

	/** Viewport-based UI scale (single source of truth). */
	static float GetUIScale();
	static float GetUIScaleForHeight(float ViewportHeight);
	static float Scaled(float Px1080);

	/** Stage shots: force GetUIScale to use this height (0 = real viewport). */
	static void SetForcedViewportHeight(float HeightOrZero);

	/** Ensure theme fonts / icon map are loaded (safe if files missing). */
	static void EnsureInitialized();

	static FSlateFontInfo FontHeading(float Size1080);
	static FSlateFontInfo FontBody(float Size1080);
	/** Readable numbers (coins, level, clock, meters, %): Slate Bold, never Kenney. */
	static FSlateFontInfo FontNumber(float Size1080);
	/** Modern display titles (Roboto Bold) — main menu / settings / pause. */
	static FSlateFontInfo FontDisplay(float Size1080);
	static FSlateFontInfo FontIcon(float Size1080);

	/** Full-height menu glass (dark translucent). */
	static FLinearColor GlassPanelBg();
	static FLinearColor GlassPanelEdge();
	static FLinearColor MenuPrimaryBtnBg();

	/**
	 * Material Icons glyph for Name (e.g. "phishing"). Empty + logged once if unknown
	 * or codepoints file missing (falls back safely, never crashes).
	 */
	static FText IconGlyph(FName Name);
	static FString IconGlyphString(FName Name);

	/** Unit-test helpers (mode 55). */
	static bool HasIconMap() { return bIconsLoaded; }
	static int32 GetIconCodepoint(FName Name); // 0 if missing
	static void ResetForTests();

	/** Soft brushes reused by widgets (valid after EnsureInitialized). */
	static const FSlateBrush& PanelFillBrush();
	static const FSlateBrush& PanelBorderBrush();
	static const FSlateBrush& ChipFillBrush();
	static const FSlateBrush& KeyCapFillBrush();
	static const FSlateBrush& BarTrackBrush();
	static const FSlateBrush& WhiteBrush();

	/** Paint-stats for stage-shot report (bounds + min font). */
	static void BeginPaintStatsFrame();
	static void ReportPaintedBounds(const FGeometry& Geometry);
	static void ReportFontSizePx(float ScaledPx);
	static void GetPaintStats(TArray<FBox2D>& OutBounds, float& OutMinFontPx);
	static bool CheckPaintStatsAgainstViewport(float ViewportW, float ViewportH, FString& OutWarning);

	/** Last-used input device (keyboard vs gamepad) for keycap labels. */
	static void NoteKeyboardInput();
	static void NoteGamepadInput();
	static bool PrefersGamepad();
	static void UpdateInputDeviceFromController(class APlayerController* PC);

private:
	static void LoadFonts();
	static void LoadIconCodepoints();
	static FSlateFontInfo MakeFileFont(const FString& Path, float Size, const FName& TypefaceName);
	static FSlateFontInfo MakeFallbackFont(float Size, const FName& Style);

	static bool bInitialized;
	static bool bFontsOk;
	static bool bIconsLoaded;
	static bool bPreferGamepad;
	static TMap<FName, int32> IconCodepoints;
	static TSet<FName> MissingIconLogged;
	static FString KenneyPath;
	static FString IconsPath;
	static TSharedPtr<FSlateBrush> BrushPanelFill;
	static TSharedPtr<FSlateBrush> BrushPanelBorder;
	static TSharedPtr<FSlateBrush> BrushChip;
	static TSharedPtr<FSlateBrush> BrushKeyCap;
	static TSharedPtr<FSlateBrush> BrushBarTrack;
	static TSharedPtr<FSlateBrush> BrushWhite;

	static TArray<FBox2D> FrameBounds;
	static float FrameMinFontPx;
};
