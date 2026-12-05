#include "Menu/PikeGraphicsSettings.h"

#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"

namespace PikeGraphicsPrivate
{
	static const float FrameRateOptions[] = { 0.f, 30.f, 60.f, 120.f, 144.f };
	static const int32 ScreenPctOptions[] = { 50, 75, 100 };

	static int32 FindNearestFrameRateIndex(float Limit)
	{
		int32 Best = 0;
		float BestDist = FMath::Abs(Limit - FrameRateOptions[0]);
		for (int32 i = 1; i < UE_ARRAY_COUNT(FrameRateOptions); ++i)
		{
			const float Dist = FMath::Abs(Limit - FrameRateOptions[i]);
			if (Dist < BestDist)
			{
				BestDist = Dist;
				Best = i;
			}
		}
		return Best;
	}

	static int32 FindNearestScreenPctIndex(int32 Pct)
	{
		int32 Best = 0;
		int32 BestDist = FMath::Abs(Pct - ScreenPctOptions[0]);
		for (int32 i = 1; i < UE_ARRAY_COUNT(ScreenPctOptions); ++i)
		{
			const int32 Dist = FMath::Abs(Pct - ScreenPctOptions[i]);
			if (Dist < BestDist)
			{
				BestDist = Dist;
				Best = i;
			}
		}
		return Best;
	}
}

UGameUserSettings* FPikeGraphicsSettings::Get()
{
	EnsureInitOnce();
	return UGameUserSettings::GetGameUserSettings();
}

void FPikeGraphicsSettings::EnsureInitOnce()
{
	if (bStartupApplied)
	{
		return;
	}
	bStartupApplied = true;

	UGameUserSettings* S = UGameUserSettings::GetGameUserSettings();
	if (!S)
	{
		return;
	}

	S->LoadSettings(true);

	bool bInitialized = false;
	GConfig->GetBool(TEXT("Pike.Graphics"), TEXT("bInitialized"), bInitialized, GGameUserSettingsIni);
	if (!bInitialized)
	{
		S->SetOverallScalabilityLevel(2); // High
		S->SetVSyncEnabled(true);
		S->SetFrameRateLimit(0.f);
		S->SetResolutionScaleValueEx(100.f);
		GConfig->SetBool(TEXT("Pike.Graphics"), TEXT("bInitialized"), true, GGameUserSettingsIni);
		S->ApplySettings(false);
		S->SaveSettings();
	}
	else
	{
		S->ApplySettings(false);
	}
}

void FPikeGraphicsSettings::EnsureAppliedAtStartup()
{
	EnsureInitOnce();
}

FPikeGraphicsSnapshot FPikeGraphicsSettings::Capture()
{
	EnsureInitOnce();
	FPikeGraphicsSnapshot Snap;
	if (UGameUserSettings* S = UGameUserSettings::GetGameUserSettings())
	{
		Snap.OverallQuality = S->GetOverallScalabilityLevel();
		Snap.WindowMode = S->GetFullscreenMode();
		Snap.Resolution = S->GetScreenResolution();
		Snap.bVSync = S->IsVSyncEnabled();
		Snap.FrameRateLimit = S->GetFrameRateLimit();
		Snap.ShadowQuality = S->GetShadowQuality();
		Snap.FoliageQuality = S->GetFoliageQuality();
		Snap.ViewDistanceQuality = S->GetViewDistanceQuality();
		Snap.AntiAliasingQuality = S->GetAntiAliasingQuality();
		float Norm = 0.f, Value = 100.f, MinV = 50.f, MaxV = 100.f;
		S->GetResolutionScaleInformationEx(Norm, Value, MinV, MaxV);
		Snap.ScreenPercentage = Value;
	}
	return Snap;
}

void FPikeGraphicsSettings::Restore(const FPikeGraphicsSnapshot& Snap, bool bApply)
{
	EnsureInitOnce();
	if (UGameUserSettings* S = UGameUserSettings::GetGameUserSettings())
	{
		if (Snap.OverallQuality >= 0)
		{
			S->SetOverallScalabilityLevel(Snap.OverallQuality);
		}
		else
		{
			S->SetShadowQuality(ClampQuality(Snap.ShadowQuality));
			S->SetFoliageQuality(ClampQuality(Snap.FoliageQuality));
			S->SetViewDistanceQuality(ClampQuality(Snap.ViewDistanceQuality));
			S->SetAntiAliasingQuality(ClampQuality(Snap.AntiAliasingQuality));
		}
		S->SetFullscreenMode(Snap.WindowMode);
		S->SetScreenResolution(Snap.Resolution);
		S->SetVSyncEnabled(Snap.bVSync);
		S->SetFrameRateLimit(Snap.FrameRateLimit);
		S->SetShadowQuality(ClampQuality(Snap.ShadowQuality));
		S->SetFoliageQuality(ClampQuality(Snap.FoliageQuality));
		S->SetViewDistanceQuality(ClampQuality(Snap.ViewDistanceQuality));
		S->SetAntiAliasingQuality(ClampQuality(Snap.AntiAliasingQuality));
		S->SetResolutionScaleValueEx(Snap.ScreenPercentage);
		if (bApply)
		{
			S->ApplySettings(false);
			S->SaveSettings();
		}
	}
}

void FPikeGraphicsSettings::ApplyAndSave()
{
	if (UGameUserSettings* S = Get())
	{
		S->ApplySettings(false);
		S->SaveSettings();
		GConfig->SetBool(TEXT("Pike.Graphics"), TEXT("bInitialized"), true, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void FPikeGraphicsSettings::ResetToDefaults()
{
	if (UGameUserSettings* S = Get())
	{
		S->SetFullscreenMode(EWindowMode::Fullscreen);
		const FIntPoint Desktop = S->GetDesktopResolution();
		if (Desktop.X > 0 && Desktop.Y > 0)
		{
			S->SetScreenResolution(Desktop);
		}
		else
		{
			S->SetScreenResolution(FIntPoint(1920, 1080));
		}
		S->SetVSyncEnabled(true);
		S->SetFrameRateLimit(0.f);
		// Overall last so resolution-scale from the High preset is not marked Custom.
		S->SetOverallScalabilityLevel(2);
		ApplyAndSave();
	}
}

int32 FPikeGraphicsSettings::ClampQuality(int32 Level)
{
	return FMath::Clamp(Level, 0, 3);
}

void FPikeGraphicsSettings::CycleQuality(int32& OutLevel, int32 Delta)
{
	OutLevel = ClampQuality(OutLevel);
	const int32 Count = 4;
	OutLevel = (OutLevel + Delta) % Count;
	if (OutLevel < 0)
	{
		OutLevel += Count;
	}
}

int32 FPikeGraphicsSettings::GetOverallQuality()
{
	if (UGameUserSettings* S = Get())
	{
		return S->GetOverallScalabilityLevel();
	}
	return 2;
}

void FPikeGraphicsSettings::SetOverallQuality(int32 Level0to3)
{
	if (UGameUserSettings* S = Get())
	{
		S->SetOverallScalabilityLevel(ClampQuality(Level0to3));
		ApplyAndSave();
	}
}

EWindowMode::Type FPikeGraphicsSettings::GetWindowMode()
{
	if (UGameUserSettings* S = Get())
	{
		return S->GetFullscreenMode();
	}
	return EWindowMode::Fullscreen;
}

void FPikeGraphicsSettings::SetWindowMode(EWindowMode::Type Mode)
{
	if (UGameUserSettings* S = Get())
	{
		S->SetFullscreenMode(Mode);
		ApplyAndSave();
	}
}

void FPikeGraphicsSettings::CycleWindowMode(int32 Delta)
{
	static const EWindowMode::Type Modes[] = {
		EWindowMode::Fullscreen,
		EWindowMode::WindowedFullscreen,
		EWindowMode::Windowed
	};
	int32 Idx = 0;
	const EWindowMode::Type Cur = GetWindowMode();
	for (int32 i = 0; i < UE_ARRAY_COUNT(Modes); ++i)
	{
		if (Modes[i] == Cur)
		{
			Idx = i;
			break;
		}
	}
	Idx = (Idx + Delta) % UE_ARRAY_COUNT(Modes);
	if (Idx < 0)
	{
		Idx += UE_ARRAY_COUNT(Modes);
	}
	SetWindowMode(Modes[Idx]);
}

FIntPoint FPikeGraphicsSettings::GetResolution()
{
	if (UGameUserSettings* S = Get())
	{
		return S->GetScreenResolution();
	}
	return FIntPoint(1920, 1080);
}

void FPikeGraphicsSettings::SetResolution(FIntPoint Res)
{
	if (UGameUserSettings* S = Get())
	{
		S->SetScreenResolution(Res);
		ApplyAndSave();
	}
}

TArray<FIntPoint> FPikeGraphicsSettings::GetAvailableResolutions()
{
	TArray<FIntPoint> Out;
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Out);
	if (Out.Num() == 0)
	{
		Out.Add(FIntPoint(1280, 720));
		Out.Add(FIntPoint(1920, 1080));
		Out.Add(FIntPoint(2560, 1440));
	}
	Out.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		if (A.X != B.X)
		{
			return A.X < B.X;
		}
		return A.Y < B.Y;
	});
	// Unique
	for (int32 i = Out.Num() - 1; i > 0; --i)
	{
		if (Out[i] == Out[i - 1])
		{
			Out.RemoveAt(i);
		}
	}
	return Out;
}

int32 FPikeGraphicsSettings::FindResolutionIndex(const TArray<FIntPoint>& List, FIntPoint Res)
{
	for (int32 i = 0; i < List.Num(); ++i)
	{
		if (List[i] == Res)
		{
			return i;
		}
	}
	// Nearest by pixel count
	int32 Best = 0;
	int64 BestDist = TNumericLimits<int64>::Max();
	const int64 Target = static_cast<int64>(Res.X) * Res.Y;
	for (int32 i = 0; i < List.Num(); ++i)
	{
		const int64 Dist = FMath::Abs(static_cast<int64>(List[i].X) * List[i].Y - Target);
		if (Dist < BestDist)
		{
			BestDist = Dist;
			Best = i;
		}
	}
	return Best;
}

void FPikeGraphicsSettings::CycleResolution(int32 Delta)
{
	const TArray<FIntPoint> List = GetAvailableResolutions();
	if (List.Num() == 0)
	{
		return;
	}
	int32 Idx = FindResolutionIndex(List, GetResolution());
	Idx = (Idx + Delta) % List.Num();
	if (Idx < 0)
	{
		Idx += List.Num();
	}
	SetResolution(List[Idx]);
}

bool FPikeGraphicsSettings::IsVSyncEnabled()
{
	if (UGameUserSettings* S = Get())
	{
		return S->IsVSyncEnabled();
	}
	return true;
}

void FPikeGraphicsSettings::SetVSyncEnabled(bool bEnabled)
{
	if (UGameUserSettings* S = Get())
	{
		S->SetVSyncEnabled(bEnabled);
		ApplyAndSave();
	}
}

void FPikeGraphicsSettings::CycleVSync(int32 Delta)
{
	if (Delta == 0)
	{
		return;
	}
	SetVSyncEnabled(!IsVSyncEnabled());
}

float FPikeGraphicsSettings::GetFrameRateLimit()
{
	if (UGameUserSettings* S = Get())
	{
		return S->GetFrameRateLimit();
	}
	return 0.f;
}

void FPikeGraphicsSettings::SetFrameRateLimit(float Limit)
{
	if (UGameUserSettings* S = Get())
	{
		S->SetFrameRateLimit(FMath::Max(0.f, Limit));
		ApplyAndSave();
	}
}

void FPikeGraphicsSettings::CycleFrameRateLimit(int32 Delta)
{
	using namespace PikeGraphicsPrivate;
	int32 Idx = FindNearestFrameRateIndex(GetFrameRateLimit());
	const int32 Count = UE_ARRAY_COUNT(FrameRateOptions);
	Idx = (Idx + Delta) % Count;
	if (Idx < 0)
	{
		Idx += Count;
	}
	SetFrameRateLimit(FrameRateOptions[Idx]);
}

int32 FPikeGraphicsSettings::GetShadowQuality()
{
	if (UGameUserSettings* S = Get())
	{
		return ClampQuality(S->GetShadowQuality());
	}
	return 2;
}

void FPikeGraphicsSettings::SetShadowQuality(int32 Level0to3)
{
	if (UGameUserSettings* S = Get())
	{
		S->SetShadowQuality(ClampQuality(Level0to3));
		ApplyAndSave();
	}
}

void FPikeGraphicsSettings::CycleShadowQuality(int32 Delta)
{
	int32 L = GetShadowQuality();
	CycleQuality(L, Delta);
	SetShadowQuality(L);
}

int32 FPikeGraphicsSettings::GetFoliageQuality()
{
	if (UGameUserSettings* S = Get())
	{
		return ClampQuality(S->GetFoliageQuality());
	}
	return 2;
}

void FPikeGraphicsSettings::SetFoliageQuality(int32 Level0to3)
{
	if (UGameUserSettings* S = Get())
	{
		S->SetFoliageQuality(ClampQuality(Level0to3));
		ApplyAndSave();
	}
}

void FPikeGraphicsSettings::CycleFoliageQuality(int32 Delta)
{
	int32 L = GetFoliageQuality();
	CycleQuality(L, Delta);
	SetFoliageQuality(L);
}

int32 FPikeGraphicsSettings::GetViewDistanceQuality()
{
	if (UGameUserSettings* S = Get())
	{
		return ClampQuality(S->GetViewDistanceQuality());
	}
	return 2;
}

void FPikeGraphicsSettings::SetViewDistanceQuality(int32 Level0to3)
{
	if (UGameUserSettings* S = Get())
	{
		S->SetViewDistanceQuality(ClampQuality(Level0to3));
		ApplyAndSave();
	}
}

void FPikeGraphicsSettings::CycleViewDistanceQuality(int32 Delta)
{
	int32 L = GetViewDistanceQuality();
	CycleQuality(L, Delta);
	SetViewDistanceQuality(L);
}

int32 FPikeGraphicsSettings::GetAntiAliasingQuality()
{
	if (UGameUserSettings* S = Get())
	{
		return ClampQuality(S->GetAntiAliasingQuality());
	}
	return 2;
}

void FPikeGraphicsSettings::SetAntiAliasingQuality(int32 Level0to3)
{
	if (UGameUserSettings* S = Get())
	{
		S->SetAntiAliasingQuality(ClampQuality(Level0to3));
		ApplyAndSave();
	}
}

void FPikeGraphicsSettings::CycleAntiAliasingQuality(int32 Delta)
{
	int32 L = GetAntiAliasingQuality();
	CycleQuality(L, Delta);
	SetAntiAliasingQuality(L);
}

int32 FPikeGraphicsSettings::GetScreenPercentage()
{
	if (UGameUserSettings* S = Get())
	{
		float Norm = 0.f, Value = 100.f, MinV = 50.f, MaxV = 100.f;
		S->GetResolutionScaleInformationEx(Norm, Value, MinV, MaxV);
		return FMath::RoundToInt(Value);
	}
	return 100;
}

void FPikeGraphicsSettings::SetScreenPercentage(int32 Percent)
{
	if (UGameUserSettings* S = Get())
	{
		S->SetResolutionScaleValueEx(static_cast<float>(FMath::Clamp(Percent, 50, 100)));
		ApplyAndSave();
	}
}

void FPikeGraphicsSettings::CycleScreenPercentage(int32 Delta)
{
	using namespace PikeGraphicsPrivate;
	int32 Idx = FindNearestScreenPctIndex(GetScreenPercentage());
	const int32 Count = UE_ARRAY_COUNT(ScreenPctOptions);
	Idx = (Idx + Delta) % Count;
	if (Idx < 0)
	{
		Idx += Count;
	}
	SetScreenPercentage(ScreenPctOptions[Idx]);
}

FText FPikeGraphicsSettings::OverallQualityLabel()
{
	const int32 Q = GetOverallQuality();
	if (Q < 0)
	{
		return NSLOCTEXT("PikeUI", "GfxCustom", "Custom");
	}
	return QualityLevelLabel(Q);
}

FText FPikeGraphicsSettings::WindowModeLabel()
{
	switch (GetWindowMode())
	{
	case EWindowMode::Fullscreen:
		return NSLOCTEXT("PikeUI", "GfxFullscreen", "Fullscreen");
	case EWindowMode::WindowedFullscreen:
		return NSLOCTEXT("PikeUI", "GfxBorderless", "Borderless");
	default:
		return NSLOCTEXT("PikeUI", "GfxWindowed", "Windowed");
	}
}

FText FPikeGraphicsSettings::ResolutionLabel()
{
	const FIntPoint R = GetResolution();
	return FText::FromString(FString::Printf(TEXT("%dx%d"), R.X, R.Y));
}

FText FPikeGraphicsSettings::VSyncLabel()
{
	return IsVSyncEnabled()
		? NSLOCTEXT("PikeUI", "GfxOn", "On")
		: NSLOCTEXT("PikeUI", "GfxOff", "Off");
}

FText FPikeGraphicsSettings::FrameRateLimitLabel()
{
	const float Limit = GetFrameRateLimit();
	if (Limit <= 0.f)
	{
		return NSLOCTEXT("PikeUI", "GfxUnlimited", "Unlimited");
	}
	return FText::AsNumber(FMath::RoundToInt(Limit));
}

FText FPikeGraphicsSettings::QualityLevelLabel(int32 Level0to3)
{
	switch (ClampQuality(Level0to3))
	{
	case 0: return NSLOCTEXT("PikeUI", "GfxLow", "Low");
	case 1: return NSLOCTEXT("PikeUI", "GfxMedium", "Medium");
	case 2: return NSLOCTEXT("PikeUI", "GfxHigh", "High");
	default: return NSLOCTEXT("PikeUI", "GfxEpic", "Epic");
	}
}

FText FPikeGraphicsSettings::ScreenPercentageLabel()
{
	return FText::FromString(FString::Printf(TEXT("%d%%"), GetScreenPercentage()));
}

#if !UE_BUILD_SHIPPING
bool FPikeGraphicsSettings::AutoTest_RoundTrip(FString& OutFailReason)
{
	auto Fail = [&OutFailReason](const TCHAR* Why) -> bool
	{
		OutFailReason = Why;
		return false;
	};

	const TArray<FIntPoint> ResList = GetAvailableResolutions();
	if (ResList.Num() <= 0)
	{
		return Fail(TEXT("resolution list empty"));
	}

	for (int32 Q = 0; Q <= 3; ++Q)
	{
		SetOverallQuality(Q);
		if (GetOverallQuality() != Q)
		{
			return Fail(*FString::Printf(TEXT("overall quality %d"), Q));
		}
	}

	SetVSyncEnabled(false);
	if (IsVSyncEnabled())
	{
		return Fail(TEXT("vsync off"));
	}
	SetVSyncEnabled(true);
	if (!IsVSyncEnabled())
	{
		return Fail(TEXT("vsync on"));
	}

	SetFrameRateLimit(60.f);
	if (!FMath::IsNearlyEqual(GetFrameRateLimit(), 60.f, 0.1f))
	{
		return Fail(TEXT("fps 60"));
	}
	SetFrameRateLimit(0.f);
	if (GetFrameRateLimit() > 0.1f)
	{
		return Fail(TEXT("fps unlimited"));
	}

	SetScreenPercentage(50);
	if (GetScreenPercentage() != 50)
	{
		return Fail(TEXT("screen pct 50"));
	}
	SetScreenPercentage(100);
	if (GetScreenPercentage() != 100)
	{
		return Fail(TEXT("screen pct 100"));
	}

	SetShadowQuality(1);
	if (GetShadowQuality() != 1)
	{
		return Fail(TEXT("shadow"));
	}
	SetFoliageQuality(0);
	if (GetFoliageQuality() != 0)
	{
		return Fail(TEXT("foliage"));
	}
	SetViewDistanceQuality(3);
	if (GetViewDistanceQuality() != 3)
	{
		return Fail(TEXT("view distance"));
	}
	SetAntiAliasingQuality(2);
	if (GetAntiAliasingQuality() != 2)
	{
		return Fail(TEXT("aa"));
	}

	ResetToDefaults();
	if (!IsVSyncEnabled()
		|| GetShadowQuality() != 2
		|| GetFoliageQuality() != 2
		|| GetViewDistanceQuality() != 2
		|| GetAntiAliasingQuality() != 2
		|| GetFrameRateLimit() > 0.1f)
	{
		return Fail(*FString::Printf(
			TEXT("reset defaults (vsync=%d shadow=%d foliage=%d view=%d aa=%d fps=%.0f overall=%d)"),
			IsVSyncEnabled() ? 1 : 0,
			GetShadowQuality(),
			GetFoliageQuality(),
			GetViewDistanceQuality(),
			GetAntiAliasingQuality(),
			GetFrameRateLimit(),
			GetOverallQuality()));
	}

	OutFailReason.Reset();
	return true;
}
#endif
