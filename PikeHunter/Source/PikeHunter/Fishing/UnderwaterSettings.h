// Pike Hunter - local underwater PiP preference (GameUserSettings.ini, no save-game version bump).

#pragma once

#include "CoreMinimal.h"
#include "UnderwaterSettings.generated.h"

UENUM(BlueprintType)
enum class EUnderwaterViewMode : uint8
{
	Off = 0,
	Corner = 1,
	FullscreenFlash = 2
};

/** Thin GConfig helper (mirrors Pike.Audio persistence). Default Corner when missing. */
struct FPikeUnderwaterSettings
{
	static EUnderwaterViewMode Load()
	{
		if (!GConfig)
		{
			return EUnderwaterViewMode::Corner;
		}
		int32 Mode = static_cast<int32>(EUnderwaterViewMode::Corner);
		GConfig->GetInt(TEXT("Pike.Underwater"), TEXT("ViewMode"), Mode, GGameUserSettingsIni);
		Mode = FMath::Clamp(Mode, 0, 2);
		return static_cast<EUnderwaterViewMode>(Mode);
	}

	static void Save(EUnderwaterViewMode Mode)
	{
		if (!GConfig || !bPersistToDisk)
		{
			Cached = Mode;
			return;
		}
		Cached = Mode;
		GConfig->SetInt(TEXT("Pike.Underwater"), TEXT("ViewMode"), static_cast<int32>(Mode), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	static EUnderwaterViewMode Get()
	{
		if (!bLoaded)
		{
			Cached = Load();
			bLoaded = true;
		}
		return Cached;
	}

	static void Set(EUnderwaterViewMode Mode)
	{
		Save(Mode);
	}

	/** Autotest: keep changes in memory only. */
	static void SetPersistToDisk(bool bPersist)
	{
		bPersistToDisk = bPersist;
	}

	static void ResetCacheForTest()
	{
		bLoaded = false;
		Cached = EUnderwaterViewMode::Corner;
	}

private:
	static inline bool bLoaded = false;
	static inline bool bPersistToDisk = true;
	static inline EUnderwaterViewMode Cached = EUnderwaterViewMode::Corner;
};
