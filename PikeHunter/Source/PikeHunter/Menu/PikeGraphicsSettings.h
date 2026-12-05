// Pike Hunter - thin wrapper around UGameUserSettings for graphics options.

#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericWindow.h"

struct FPikeGraphicsSnapshot
{
	int32 OverallQuality = 2;
	EWindowMode::Type WindowMode = EWindowMode::Fullscreen;
	FIntPoint Resolution = FIntPoint(1920, 1080);
	bool bVSync = true;
	float FrameRateLimit = 0.f;
	int32 ShadowQuality = 2;
	int32 FoliageQuality = 2;
	int32 ViewDistanceQuality = 2;
	int32 AntiAliasingQuality = 2;
	float ScreenPercentage = 100.f;
};

/** Local graphics prefs via GameUserSettings.ini (no save-game version bump). */
struct FPikeGraphicsSettings
{
	static UGameUserSettings* Get();

	/** Load from disk, apply first-run High+VSync defaults if needed, then ApplySettings. */
	static void EnsureAppliedAtStartup();

	static FPikeGraphicsSnapshot Capture();
	static void Restore(const FPikeGraphicsSnapshot& Snap, bool bApply = true);

	static void ApplyAndSave();
	static void ResetToDefaults();

	/** 0 Low / 1 Medium / 2 High / 3 Epic; -1 means Custom (mixed). */
	static int32 GetOverallQuality();
	static void SetOverallQuality(int32 Level0to3);

	static EWindowMode::Type GetWindowMode();
	static void SetWindowMode(EWindowMode::Type Mode);
	static void CycleWindowMode(int32 Delta);

	static FIntPoint GetResolution();
	static void SetResolution(FIntPoint Res);
	static TArray<FIntPoint> GetAvailableResolutions();
	static void CycleResolution(int32 Delta);

	static bool IsVSyncEnabled();
	static void SetVSyncEnabled(bool bEnabled);
	static void CycleVSync(int32 Delta);

	/** 0 = unlimited. */
	static float GetFrameRateLimit();
	static void SetFrameRateLimit(float Limit);
	static void CycleFrameRateLimit(int32 Delta);

	static int32 GetShadowQuality();
	static void SetShadowQuality(int32 Level0to3);
	static void CycleShadowQuality(int32 Delta);

	static int32 GetFoliageQuality();
	static void SetFoliageQuality(int32 Level0to3);
	static void CycleFoliageQuality(int32 Delta);

	static int32 GetViewDistanceQuality();
	static void SetViewDistanceQuality(int32 Level0to3);
	static void CycleViewDistanceQuality(int32 Delta);

	static int32 GetAntiAliasingQuality();
	static void SetAntiAliasingQuality(int32 Level0to3);
	static void CycleAntiAliasingQuality(int32 Delta);

	/** 50 / 75 / 100. */
	static int32 GetScreenPercentage();
	static void SetScreenPercentage(int32 Percent);
	static void CycleScreenPercentage(int32 Delta);

	static FText OverallQualityLabel();
	static FText WindowModeLabel();
	static FText ResolutionLabel();
	static FText VSyncLabel();
	static FText FrameRateLimitLabel();
	static FText QualityLevelLabel(int32 Level0to3);
	static FText ScreenPercentageLabel();

#if !UE_BUILD_SHIPPING
	/** Autotest: set/get round-trips; does not leave user ini dirty (caller restores). */
	static bool AutoTest_RoundTrip(FString& OutFailReason);
#endif

private:
	static void EnsureInitOnce();
	static int32 ClampQuality(int32 Level);
	static void CycleQuality(int32& OutLevel, int32 Delta);
	static int32 FindResolutionIndex(const TArray<FIntPoint>& List, FIntPoint Res);

	static inline bool bStartupApplied = false;
};
