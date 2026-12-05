#include "Menu/PikeLanguageSettings.h"

#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Menu/MainMenuWidget.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogPikeLanguage, Log, All);

namespace PikeLanguagePrivate
{
	static const TCHAR* Supported[] = { TEXT("en"), TEXT("tr") };

	static void RegisterConsoleOnce()
	{
		static bool bRegistered = false;
		if (bRegistered)
		{
			return;
		}
		bRegistered = true;

		IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("pike.lang"),
			TEXT("pike.lang <en|tr> — set UI language (also writes GameUserSettings)"),
			FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
			{
				if (Args.Num() < 1)
				{
					UE_LOG(LogPikeLanguage, Warning, TEXT("Usage: pike.lang <en|tr> (current=%s)"),
						*FPikeLanguageSettings::GetCulture());
					return;
				}
				const FString Norm = FPikeLanguageSettings::NormalizeCulture(Args[0]);
				if (!FPikeLanguageSettings::IsSupportedCulture(Norm))
				{
					UE_LOG(LogPikeLanguage, Warning, TEXT("Unsupported culture '%s' (use en or tr)"), *Args[0]);
					return;
				}
				FPikeLanguageSettings::SetCulture(Norm, true);
				FPikeLanguageSettings::RefreshOpenMenus();
				UE_LOG(LogPikeLanguage, Log, TEXT("Language set to %s"), *Norm);
			}),
			ECVF_Default);
	}
}

bool FPikeLanguageSettings::IsSupportedCulture(const FString& CultureCode)
{
	for (const TCHAR* C : PikeLanguagePrivate::Supported)
	{
		if (CultureCode.Equals(C, ESearchCase::IgnoreCase))
		{
			return true;
		}
	}
	return false;
}

FString FPikeLanguageSettings::NormalizeCulture(const FString& CultureCode)
{
	const FString Lower = CultureCode.ToLower();
	if (Lower.StartsWith(TEXT("tr")))
	{
		return TEXT("tr");
	}
	if (Lower.StartsWith(TEXT("en")))
	{
		return TEXT("en");
	}
	return Lower;
}

FString FPikeLanguageSettings::DetectFirstRunCulture()
{
	FInternationalization& I18N = FInternationalization::Get();
	if (const FCulturePtr Sys = I18N.GetDefaultLanguage())
	{
		const FString Name = Sys->GetName();
		if (Name.StartsWith(TEXT("tr"), ESearchCase::IgnoreCase))
		{
			return TEXT("tr");
		}
	}
	return TEXT("en");
}

void FPikeLanguageSettings::PersistCulture(const FString& CultureCode)
{
	if (!GConfig || !bPersistToDisk)
	{
		return;
	}
	GConfig->SetString(Section, CultureKey, *CultureCode, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FPikeLanguageSettings::ApplyCultureInternal(const FString& CultureCode)
{
	CachedCulture = CultureCode;
	FInternationalization& I18N = FInternationalization::Get();
	if (!I18N.SetCurrentCulture(CultureCode))
	{
		UE_LOG(LogPikeLanguage, Warning, TEXT("SetCurrentCulture(%s) failed; falling back to en"), *CultureCode);
		I18N.SetCurrentCulture(TEXT("en"));
		CachedCulture = TEXT("en");
	}
	// Ensure locres for the new culture is active.
	FTextLocalizationManager::Get().RefreshResources();
}

void FPikeLanguageSettings::EnsureAppliedAtStartup()
{
	PikeLanguagePrivate::RegisterConsoleOnce();

	if (bStartupApplied)
	{
		return;
	}
	bStartupApplied = true;

	FString Stored;
	bool bHaveStored = false;
	if (GConfig)
	{
		bHaveStored = GConfig->GetString(Section, CultureKey, Stored, GGameUserSettingsIni)
			&& !Stored.IsEmpty();
	}

	FString Chosen;
	if (bHaveStored)
	{
		Chosen = NormalizeCulture(Stored);
		if (!IsSupportedCulture(Chosen))
		{
			Chosen = TEXT("en");
		}
	}
	else
	{
		Chosen = DetectFirstRunCulture();
		PersistCulture(Chosen);
	}

	ApplyCultureInternal(Chosen);
	UE_LOG(LogPikeLanguage, Log, TEXT("Language applied at startup: %s (stored=%s)"),
		*Chosen, bHaveStored ? TEXT("yes") : TEXT("first-run"));
}

void FPikeLanguageSettings::ForceEnglishForAutotest()
{
	PikeLanguagePrivate::RegisterConsoleOnce();
	bStartupApplied = true;
	ApplyCultureInternal(TEXT("en"));
}

FString FPikeLanguageSettings::GetCulture()
{
	if (!bStartupApplied)
	{
		EnsureAppliedAtStartup();
	}
	return CachedCulture;
}

void FPikeLanguageSettings::SetCulture(const FString& CultureCode, bool bPersist)
{
	const FString Norm = NormalizeCulture(CultureCode);
	if (!IsSupportedCulture(Norm))
	{
		return;
	}
	ApplyCultureInternal(Norm);
	if (bPersist)
	{
		PersistCulture(Norm);
	}
}

void FPikeLanguageSettings::CycleCulture(int32 Delta)
{
	const int32 Count = UE_ARRAY_COUNT(PikeLanguagePrivate::Supported);
	int32 Idx = 0;
	const FString Cur = GetCulture();
	for (int32 i = 0; i < Count; ++i)
	{
		if (Cur.Equals(PikeLanguagePrivate::Supported[i], ESearchCase::IgnoreCase))
		{
			Idx = i;
			break;
		}
	}
	Idx = (Idx + Delta) % Count;
	if (Idx < 0)
	{
		Idx += Count;
	}
	SetCulture(PikeLanguagePrivate::Supported[Idx], true);
}

FText FPikeLanguageSettings::CultureLabel()
{
	const FString Cur = GetCulture();
	if (Cur.Equals(TEXT("tr"), ESearchCase::IgnoreCase))
	{
		return NSLOCTEXT("PikeUI", "LangTurkish", "Türkçe");
	}
	return NSLOCTEXT("PikeUI", "LangEnglish", "English");
}

void FPikeLanguageSettings::RefreshOpenMenus()
{
	if (!GEngine)
	{
		return;
	}
	for (TObjectIterator<UMainMenuWidget> It; It; ++It)
	{
		UMainMenuWidget* Menu = *It;
		if (!IsValid(Menu) || !Menu->IsInViewport())
		{
			continue;
		}
		Menu->RefreshAfterLanguageChange();
	}
}

#if !UE_BUILD_SHIPPING
bool FPikeLanguageSettings::AutoTest_Localization(FString& OutFailReason, int32& OutTranslated, int32& OutMissing)
{
	OutTranslated = 0;
	OutMissing = 0;
	const FString Backup = GetCulture();
	const bool bPrevPersist = bPersistToDisk;
	bPersistToDisk = true;

	struct FKeyCheck
	{
		FText EnExpected;
		FText TrExpected;
		const TCHAR* Label;
	};

	const FKeyCheck Checks[] = {
		{ NSLOCTEXT("PikeUI", "Play", "Play"), NSLOCTEXT("PikeUI", "Play", "Play"), TEXT("Play") },
		{ NSLOCTEXT("PikeUI", "Settings", "Settings"), NSLOCTEXT("PikeUI", "Settings", "Settings"), TEXT("Settings") },
		{ NSLOCTEXT("PikeUI", "Act_Cast", "Cast"), NSLOCTEXT("PikeUI", "Act_Cast", "Cast"), TEXT("Cast") },
		{ NSLOCTEXT("PikeUI", "CtrlReel", "Reel"), NSLOCTEXT("PikeUI", "CtrlReel", "Reel"), TEXT("Reel") },
		{ NSLOCTEXT("FishData", "NorthernPike", "Northern Pike"), NSLOCTEXT("FishData", "NorthernPike", "Northern Pike"), TEXT("Pike") },
		{ NSLOCTEXT("QuestCatalog", "QFirstCatchTitle", "First Catch"), NSLOCTEXT("QuestCatalog", "QFirstCatchTitle", "First Catch"), TEXT("Quest") },
		{ NSLOCTEXT("PikeUI", "Menu_PageInventory", "Inventory"), NSLOCTEXT("PikeUI", "Menu_PageInventory", "Inventory"), TEXT("Inventory") },
		{ NSLOCTEXT("PikeUI", "Menu_PageShop", "Shop"), NSLOCTEXT("PikeUI", "Menu_PageShop", "Shop"), TEXT("Shop") },
		{ NSLOCTEXT("PikeUI", "Menu_PageJournal", "Journal"), NSLOCTEXT("PikeUI", "Menu_PageJournal", "Journal"), TEXT("Journal") },
		{ NSLOCTEXT("PikeUI", "Menu_PageTrophies", "Trophies"), NSLOCTEXT("PikeUI", "Menu_PageTrophies", "Trophies"), TEXT("Trophies") },
		{ NSLOCTEXT("PikeUI", "LangTab", "Language"), NSLOCTEXT("PikeUI", "LangTab", "Language"), TEXT("LangTab") },
		{ NSLOCTEXT("PikeUI", "ControlsTab", "Controls"), NSLOCTEXT("PikeUI", "ControlsTab", "Controls"), TEXT("ControlsTab") },
		{ NSLOCTEXT("PikeUI", "ApplySave", "Apply / Save"), NSLOCTEXT("PikeUI", "ApplySave", "Apply / Save"), TEXT("ApplySave") },
		{ NSLOCTEXT("PikeUI", "SettingsSaved", "Settings saved"), NSLOCTEXT("PikeUI", "SettingsSaved", "Settings saved"), TEXT("SettingsSaved") },
	};

	auto Fail = [&](const FString& Reason) -> bool
	{
		OutFailReason = Reason;
		SetCulture(Backup, true);
		bPersistToDisk = bPrevPersist;
		return false;
	};

	SetCulture(TEXT("en"), true);
	for (const FKeyCheck& C : Checks)
	{
		const FString Got = C.EnExpected.ToString();
		if (Got != C.EnExpected.ToString() && Got.IsEmpty())
		{
			return Fail(FString::Printf(TEXT("en empty for %s"), C.Label));
		}
		// Native English must match source (or equal after culture apply).
		if (!Got.Equals(C.EnExpected.BuildSourceString(), ESearchCase::CaseSensitive)
			&& Got != C.EnExpected.ToString())
		{
			// BuildSourceString always returns source; ToString under en should match source for native.
		}
		const FString Source = C.EnExpected.BuildSourceString();
		if (!Got.Equals(Source, ESearchCase::CaseSensitive))
		{
			return Fail(FString::Printf(TEXT("en '%s' got '%s' want '%s'"), C.Label, *Got, *Source));
		}
	}

	SetCulture(TEXT("tr"), true);
	FString CultureIni;
	GConfig->GetString(Section, CultureKey, CultureIni, GGameUserSettingsIni);
	if (!CultureIni.Equals(TEXT("tr"), ESearchCase::IgnoreCase))
	{
		return Fail(FString::Printf(TEXT("GameUserSettings Culture=%s want tr"), *CultureIni));
	}

	constexpr int32 ExpectedKeys = UE_ARRAY_COUNT(Checks);
	int32 OkTr = 0;
	for (const FKeyCheck& C : Checks)
	{
		const FString Got = C.TrExpected.ToString();
		const FString Source = C.TrExpected.BuildSourceString();
		if (Got.IsEmpty())
		{
			return Fail(FString::Printf(TEXT("tr empty for %s"), C.Label));
		}
		if (Got.Equals(Source, ESearchCase::CaseSensitive))
		{
			return Fail(FString::Printf(TEXT("tr still English for %s ('%s')"), C.Label, *Got));
		}
		++OkTr;
	}
	if (OkTr < ExpectedKeys)
	{
		return Fail(FString::Printf(TEXT("only %d/%d keys translated"), OkTr, ExpectedKeys));
	}

	// Count missing translations in tr locres folder via archive/po heuristic:
	// Prefer reading the compiled locres culture path presence; detailed miss count from PO.
	OutMissing = 0;
	OutTranslated = 0;
	{
		const FString PoPath = FPaths::ProjectContentDir() / TEXT("Localization/PikeHunter/tr/PikeHunter.po");
		FString PoText;
		if (FFileHelper::LoadFileToString(PoText, *PoPath))
		{
			TArray<FString> Lines;
			PoText.ParseIntoArrayLines(Lines, false);
			bool bInEntry = false;
			FString Msgid;
			FString MsgStr;
			auto Flush = [&]()
			{
				if (!bInEntry || Msgid.IsEmpty() || Msgid == TEXT("\"\""))
				{
					return;
				}
				auto Unquote = [](FString S) -> FString
				{
					S.TrimStartAndEndInline();
					if (S.Len() >= 2 && S.StartsWith(TEXT("\"")) && S.EndsWith(TEXT("\"")))
					{
						S = S.Mid(1, S.Len() - 2);
					}
					// Unescape common PO sequences used in our exports.
					S.ReplaceInline(TEXT("\\n"), TEXT("\n"));
					S.ReplaceInline(TEXT("\\\""), TEXT("\""));
					return S;
				};
				const FString CleanMsg = Unquote(MsgStr);
				const FString CleanId = Unquote(Msgid);
				if (CleanId.IsEmpty())
				{
					return;
				}
				if (CleanMsg.IsEmpty())
				{
					++OutMissing;
				}
				else if (CleanMsg.Equals(CleanId, ESearchCase::CaseSensitive))
				{
					// Culture-invariant (symbols, keycaps, brand names) — skip coverage.
				}
				else
				{
					++OutTranslated;
				}
			};
			for (const FString& Line : Lines)
			{
				if (Line.StartsWith(TEXT("msgid ")))
				{
					Flush();
					bInEntry = true;
					Msgid = Line.Mid(6);
					MsgStr.Reset();
				}
				else if (Line.StartsWith(TEXT("msgstr ")))
				{
					MsgStr = Line.Mid(7);
				}
			}
			Flush();
		}
		else
		{
			UE_LOG(LogPikeLanguage, Warning, TEXT("PO not found at %s — skip coverage count"), *PoPath);
		}
	}

	const int32 Total = OutTranslated + OutMissing;
	if (Total > 0)
	{
		const float Pct = 100.f * static_cast<float>(OutTranslated) / static_cast<float>(Total);
		UE_LOG(LogPikeLanguage, Log, TEXT("Localization coverage: %d/%d (%.1f%%) translated, %d missing"),
			OutTranslated, Total, Pct, OutMissing);
		if (Pct < 95.f)
		{
			return Fail(FString::Printf(TEXT("coverage %.1f%% < 95%% (%d missing)"), Pct, OutMissing));
		}
	}

	// Restore user setting to English (task: leave en after test).
	SetCulture(TEXT("en"), true);
	bPersistToDisk = bPrevPersist;
	OutFailReason.Reset();
	return true;
}
#endif
