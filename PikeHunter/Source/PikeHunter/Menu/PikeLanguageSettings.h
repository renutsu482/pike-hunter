// Pike Hunter - English / Turkish language preference (GameUserSettings.ini).

#pragma once

#include "CoreMinimal.h"

/** Local language prefs via [Pike.Language] Culture=en|tr (no save-game version bump). */
struct FPikeLanguageSettings
{
	static constexpr const TCHAR* Section = TEXT("Pike.Language");
	static constexpr const TCHAR* CultureKey = TEXT("Culture");

	/** Load preferred culture (or detect first-run), apply, optionally persist. */
	static void EnsureAppliedAtStartup();

	/** Force English while autotests run (user setting restored afterward by mode 69). */
	static void ForceEnglishForAutotest();

	static FString GetCulture();
	static void SetCulture(const FString& CultureCode, bool bPersist = true);
	static void CycleCulture(int32 Delta);
	static FText CultureLabel();

	/** Rebuild open main-menu / pause widgets so NSLOCTEXT refreshes immediately. */
	static void RefreshOpenMenus();

	static bool IsSupportedCulture(const FString& CultureCode);
	static FString NormalizeCulture(const FString& CultureCode);

#if !UE_BUILD_SHIPPING
	/** Round-trip culture + sample NSLOCTEXT keys; restores caller's culture. */
	static bool AutoTest_Localization(FString& OutFailReason, int32& OutTranslated, int32& OutMissing);
#endif

private:
	static void ApplyCultureInternal(const FString& CultureCode);
	static FString DetectFirstRunCulture();
	static void PersistCulture(const FString& CultureCode);

	static inline bool bStartupApplied = false;
	static inline bool bPersistToDisk = true;
	static inline FString CachedCulture = TEXT("en");
};
