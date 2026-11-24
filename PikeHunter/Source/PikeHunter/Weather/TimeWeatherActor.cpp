// Pike Hunter - server-authoritative time-of-day and weather actor.

#include "Weather/TimeWeatherActor.h"
#include "Weather/TimeOfDay.h"
#include "Weather/WeatherCatalog.h"
#include "Lake/LakeCatalog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY(LogPikeWeather);

static TAutoConsoleVariable<float> CVarTimeDayLengthMin(
	TEXT("pike.time.daylength_min"),
	24.f,
	TEXT("Real minutes for one full in-game day (default 24)."),
	ECVF_Default);

#if !UE_BUILD_SHIPPING
static void PikeTimeSetHour(const TArray<FString>& Args, UWorld* World)
{
	if (!World || Args.Num() < 1)
	{
		return;
	}
	const float Hours = FCString::Atof(*Args[0]);
	for (TActorIterator<ATimeWeatherActor> It(World); It; ++It)
	{
		if (It->HasAuthority())
		{
			It->DebugSetHour(Hours);
			UE_LOG(LogPikeWeather, Log, TEXT("pike.time.set_hour -> %.2f"), Hours);
			return;
		}
	}
}

static void PikeTimeSetWeather(const TArray<FString>& Args, UWorld* World)
{
	if (!World || Args.Num() < 1)
	{
		return;
	}
	const FName Id(*Args[0]);
	for (TActorIterator<ATimeWeatherActor> It(World); It; ++It)
	{
		if (It->HasAuthority())
		{
			It->DebugSetWeather(Id);
			UE_LOG(LogPikeWeather, Log, TEXT("pike.time.set_weather -> %s"), *Id.ToString());
			return;
		}
	}
}

static FAutoConsoleCommandWithWorldAndArgs GPikeTimeSetHourCmd(
	TEXT("pike.time.set_hour"),
	TEXT("Set game hours 0-24 (non-shipping)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&PikeTimeSetHour));

static FAutoConsoleCommandWithWorldAndArgs GPikeTimeSetWeatherCmd(
	TEXT("pike.time.set_weather"),
	TEXT("Set weather id: clear|cloudy|rain|fog (non-shipping)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&PikeTimeSetWeather));
#endif

ATimeWeatherActor::ATimeWeatherActor()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(2.f);
	SetReplicatingMovement(false);

	WeatherRng.Initialize(20261124);
}

void ATimeWeatherActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ATimeWeatherActor, GameHours);
	DOREPLIFETIME(ATimeWeatherActor, WeatherId);
	DOREPLIFETIME(ATimeWeatherActor, NextWeatherId);
	DOREPLIFETIME(ATimeWeatherActor, WeatherBlend);
	DOREPLIFETIME(ATimeWeatherActor, DayNumber);
}

void ATimeWeatherActor::BeginPlay()
{
	Super::BeginPlay();

	LocalGameHours = GameHours;

	if (HasAuthority())
	{
		// Default clear. Misty Lake (lake_02) starts foggy outside autotest.
		// Autotest keeps clear for older modes; mode 38 (Lake02 map test) allows fog.
		FName StartWeather = FName(TEXT("clear"));
		int32 AutoTestMode = 0;
#if !UE_BUILD_SHIPPING
		if (const IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.fishing.autotest")))
		{
			AutoTestMode = CVar->GetInt();
		}
		if (AutoTestMode <= 0)
		{
			const FString Cmd = FCommandLine::Get();
			const FString Key = TEXT("pike.fishing.autotest");
			const int32 Idx = Cmd.Find(Key, ESearchCase::IgnoreCase);
			if (Idx != INDEX_NONE)
			{
				FString Number = Cmd.Mid(Idx + Key.Len()).TrimStart();
				if (Number.StartsWith(TEXT("=")))
				{
					Number.RightChopInline(1);
				}
				AutoTestMode = FCString::Atoi(*Number);
			}
		}
#endif
		const bool bAllowLakeStartWeather = (AutoTestMode == 0 || AutoTestMode == 38);
		if (bAllowLakeStartWeather)
		{
			if (const FLakeDef* Lake = ULakeCatalog::GetCurrent(GetWorld()))
			{
				if (Lake->LakeId == FName(TEXT("lake_02")))
				{
					StartWeather = FName(TEXT("fog"));
				}
			}
		}

		WeatherId = StartWeather;
		NextWeatherId = NAME_None;
		WeatherBlend = 0.f;
		bWeatherBlending = false;
		WeatherBlendSeconds = 0.f;
		if (GameHours <= 0.f)
		{
			GameHours = 8.f;
		}
		if (DayNumber < 1)
		{
			DayNumber = 1;
		}
		LocalGameHours = GameHours;
		RollWeatherDuration(WeatherRng);
	}

	CacheSceneActors();
}

void ATimeWeatherActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ForceTick(DeltaSeconds);
}

void ATimeWeatherActor::ForceTick(float DeltaSeconds)
{
	if (HasAuthority())
	{
		SimulateAuthority(DeltaSeconds);
		LocalGameHours = GameHours;
	}
	else
	{
		SimulateClientClock(DeltaSeconds);
	}

	ApplyVisuals(DeltaSeconds);
}

float ATimeWeatherActor::SoftCorrectGameHours(float Local, float Authority, float MaxAbsError, float Alpha)
{
	return FTimeOfDay::SoftCorrectGameHours(Local, Authority, MaxAbsError, Alpha);
}

void ATimeWeatherActor::SimulateAuthority(float DeltaSeconds)
{
	const float DayLength = FMath::Max(CVarTimeDayLengthMin.GetValueOnGameThread(), 0.01f);
	const float HoursPerSecond = 24.f / (DayLength * 60.f);
	const float DeltaHours = DeltaSeconds * HoursPerSecond;

	float NewHours = GameHours + DeltaHours;
	while (NewHours >= 24.f)
	{
		NewHours -= 24.f;
		++DayNumber;
	}
	while (NewHours < 0.f)
	{
		NewHours += 24.f;
		DayNumber = FMath::Max(1, DayNumber - 1);
	}
	GameHours = NewHours;

	if (bWeatherBlending)
	{
		WeatherBlendSeconds += DeltaSeconds;
		WeatherBlend = FMath::Clamp(WeatherBlendSeconds / WeatherBlendDurationSeconds, 0.f, 1.f);
		if (WeatherBlend >= 1.f)
		{
			FinishWeatherTransition(WeatherRng);
		}
	}
	else
	{
		WeatherSecondsRemaining -= DeltaSeconds;
		if (WeatherSecondsRemaining <= 0.f)
		{
			BeginWeatherTransition(WeatherRng);
		}
	}
}

void ATimeWeatherActor::SimulateClientClock(float DeltaSeconds)
{
	const float DayLength = FMath::Max(CVarTimeDayLengthMin.GetValueOnGameThread(), 0.01f);
	LocalGameHours = FTimeOfDay::AdvanceHours(LocalGameHours, DeltaSeconds, DayLength);
	LocalGameHours = SoftCorrectGameHours(LocalGameHours, GameHours, 0.05f, 1.f);
}

void ATimeWeatherActor::RollWeatherDuration(FRandomStream& Rng)
{
	const UWeatherCatalog* Catalog = UWeatherCatalog::Get();
	const FWeatherDef* Def = Catalog ? Catalog->Find(WeatherId) : nullptr;
	float MinM = Def ? Def->MinDurationMinutes : 8.f;
	float MaxM = Def ? Def->MaxDurationMinutes : 15.f;
	if (MaxM < MinM)
	{
		Swap(MinM, MaxM);
	}
	const float Minutes = (MaxM > MinM) ? Rng.FRandRange(MinM, MaxM) : MinM;
	WeatherSecondsRemaining = Minutes * 60.f;
}

void ATimeWeatherActor::BeginWeatherTransition(FRandomStream& Rng)
{
	const UWeatherCatalog* Catalog = UWeatherCatalog::Get();
	const FLakeDef* Lake = ULakeCatalog::GetCurrent(GetWorld());
	NextWeatherId = UWeatherCatalog::PickNext(Catalog, WeatherId, Lake, Rng);
	if (NextWeatherId.IsNone() || NextWeatherId == WeatherId)
	{
		// Still advance a fresh duration so we do not spin every tick.
		RollWeatherDuration(Rng);
		return;
	}

	bWeatherBlending = true;
	WeatherBlendSeconds = 0.f;
	WeatherBlend = 0.f;
}

void ATimeWeatherActor::FinishWeatherTransition(FRandomStream& Rng)
{
	WeatherId = NextWeatherId;
	NextWeatherId = NAME_None;
	WeatherBlend = 0.f;
	WeatherBlendSeconds = 0.f;
	bWeatherBlending = false;
	RollWeatherDuration(Rng);
}

void ATimeWeatherActor::DebugSetHour(float Hours)
{
	if (!HasAuthority())
	{
		return;
	}
	GameHours = FTimeOfDay::WrapHours(Hours);
	LocalGameHours = GameHours;
}

void ATimeWeatherActor::DebugSetWeather(FName NewWeatherId)
{
	if (!HasAuthority())
	{
		return;
	}

	const UWeatherCatalog* Catalog = UWeatherCatalog::Get();
	if (!Catalog || !Catalog->Find(NewWeatherId))
	{
		UE_LOG(LogPikeWeather, Warning, TEXT("DebugSetWeather: unknown id %s"), *NewWeatherId.ToString());
		return;
	}

	WeatherId = NewWeatherId;
	NextWeatherId = NAME_None;
	WeatherBlend = 0.f;
	WeatherBlendSeconds = 0.f;
	bWeatherBlending = false;
	RollWeatherDuration(WeatherRng);
}

void ATimeWeatherActor::DebugForceWeatherExpire()
{
	if (!HasAuthority())
	{
		return;
	}
	WeatherSecondsRemaining = 0.f;
	if (!bWeatherBlending)
	{
		BeginWeatherTransition(WeatherRng);
	}
}

const FWeatherDef* ATimeWeatherActor::GetWeatherDef() const
{
	const UWeatherCatalog* Catalog = UWeatherCatalog::Get();
	return Catalog ? Catalog->Find(WeatherId) : nullptr;
}

float ATimeWeatherActor::GetDaylightFactor() const
{
	return FTimeOfDay::DaylightFactor(HasAuthority() ? GameHours : LocalGameHours);
}

float ATimeWeatherActor::GetTwilightFactor() const
{
	return FTimeOfDay::TwilightFactor(HasAuthority() ? GameHours : LocalGameHours);
}

FWeatherDef ATimeWeatherActor::GetBlendedWeatherScales() const
{
	const UWeatherCatalog* Catalog = UWeatherCatalog::Get();
	FWeatherDef Current;
	FWeatherDef Next;
	if (Catalog)
	{
		if (const FWeatherDef* A = Catalog->Find(WeatherId))
		{
			Current = *A;
		}
		if (const FWeatherDef* B = Catalog->Find(NextWeatherId))
		{
			Next = *B;
		}
		else
		{
			Next = Current;
		}
	}

	const float Alpha = bWeatherBlending ? WeatherBlend : 0.f;
	FWeatherDef Out = Current;
	Out.SunIntensityScale = FMath::Lerp(Current.SunIntensityScale, Next.SunIntensityScale, Alpha);
	Out.SkyLightScale = FMath::Lerp(Current.SkyLightScale, Next.SkyLightScale, Alpha);
	Out.FogDensityScale = FMath::Lerp(Current.FogDensityScale, Next.FogDensityScale, Alpha);
	Out.FogColorTint = FMath::Lerp(Current.FogColorTint, Next.FogColorTint, Alpha);
	Out.RainIntensity = FMath::Lerp(Current.RainIntensity, Next.RainIntensity, Alpha);
	return Out;
}

void ATimeWeatherActor::CacheSceneActors()
{
	if (bSceneCached)
	{
		return;
	}
	bSceneCached = true;

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (It->ActorHasTag(FName(TEXT("Sun"))) || !CachedSun)
		{
			CachedSun = *It;
			if (It->ActorHasTag(FName(TEXT("Sun"))))
			{
				break;
			}
		}
	}

	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (It->ActorHasTag(FName(TEXT("SkyLight"))) || !CachedSkyLight)
		{
			CachedSkyLight = *It;
			if (It->ActorHasTag(FName(TEXT("SkyLight"))))
			{
				break;
			}
		}
	}

	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		if (It->ActorHasTag(FName(TEXT("HeightFog"))) || !CachedFog)
		{
			CachedFog = *It;
			if (It->ActorHasTag(FName(TEXT("HeightFog"))))
			{
				break;
			}
		}
	}

	if (CachedSun)
	{
		if (UDirectionalLightComponent* Comp = CachedSun->GetComponent())
		{
			BaseSunIntensity = Comp->Intensity;
			bSunMovable = (Comp->Mobility == EComponentMobility::Movable);
		}
	}

	if (CachedSkyLight)
	{
		if (USkyLightComponent* Comp = CachedSkyLight->GetLightComponent())
		{
			BaseSkyIntensity = Comp->Intensity;
			bSkyMovable = (Comp->Mobility == EComponentMobility::Movable);
		}
	}

	if (CachedFog)
	{
		if (UExponentialHeightFogComponent* Comp = CachedFog->GetComponent())
		{
			BaseFogDensity = Comp->FogDensity;
			BaseFogColor = Comp->FogInscatteringLuminance;
			bFogMovable = (Comp->Mobility == EComponentMobility::Movable);
		}
	}

	if ((!bSunMovable && CachedSun) || (!bSkyMovable && CachedSkyLight) || (!bFogMovable && CachedFog))
	{
		if (!bWarnedImmobile)
		{
			bWarnedImmobile = true;
			UE_LOG(LogPikeWeather, Warning,
				TEXT("TimeWeather: non-Movable light/fog found (Sun=%d Sky=%d Fog=%d). Visual apply skipped for immobile."),
				bSunMovable ? 1 : 0, bSkyMovable ? 1 : 0, bFogMovable ? 1 : 0);
		}
	}
}

void ATimeWeatherActor::ApplyVisuals(float DeltaSeconds)
{
	if (!FApp::CanEverRender())
	{
		return;
	}

	CacheSceneActors();

	VisualApplyAccumulator += DeltaSeconds;
	const bool bApplyNow = VisualApplyAccumulator >= 0.1f; // ~10 Hz
	if (!bApplyNow)
	{
		return;
	}
	VisualApplyAccumulator = 0.f;

	const float Hours = HasAuthority() ? GameHours : LocalGameHours;
	const FWeatherDef Scales = GetBlendedWeatherScales();
	const float Sun01 = FTimeOfDay::SunIntensity(Hours);
	const float Day01 = FTimeOfDay::DaylightFactor(Hours);
	const float Twilight01 = FTimeOfDay::TwilightFactor(Hours);

	if (CachedSun && bSunMovable)
	{
		if (UDirectionalLightComponent* Comp = CachedSun->GetComponent())
		{
			const float Pitch = FTimeOfDay::SunPitchDegrees(Hours);
			CachedSun->SetActorRotation(FRotator(Pitch, SunYawDegrees, 0.f));
			Comp->SetIntensity(BaseSunIntensity * Sun01 * Scales.SunIntensityScale);

			// Color temperature: warm at twilight, 5600K day, bluish night.
			float TempK = FMath::Lerp(5600.f, 3800.f, Twilight01);
			if (Day01 < 0.15f)
			{
				const float NightAlpha = 1.f - (Day01 / 0.15f);
				TempK = FMath::Lerp(TempK, 10000.f, NightAlpha);
			}
			Comp->SetLightColor(FLinearColor::MakeFromColorTemperature(TempK));
		}
	}
	else if (CachedSun && !bSunMovable && !bWarnedImmobile)
	{
		// Already logged in CacheSceneActors.
	}

	if (CachedSkyLight && bSkyMovable)
	{
		if (USkyLightComponent* Comp = CachedSkyLight->GetLightComponent())
		{
			const float SkyScale = FMath::Max(0.08f, Day01) * Scales.SkyLightScale;
			Comp->SetIntensity(BaseSkyIntensity * SkyScale);

			const float RecaptureDeltaHours = FMath::Abs(FTimeOfDay::ShortestHoursDelta(LastSkyRecaptureGameHours, Hours));
			if (RecaptureDeltaHours >= (SkyRecaptureGameMinutes / 60.f))
			{
				Comp->RecaptureSky();
				LastSkyRecaptureGameHours = Hours;
			}
		}
	}

	if (CachedFog && bFogMovable)
	{
		if (UExponentialHeightFogComponent* Comp = CachedFog->GetComponent())
		{
			Comp->SetFogDensity(BaseFogDensity * Scales.FogDensityScale);
			Comp->SetFogInscatteringColor(BaseFogColor * Scales.FogColorTint);
		}
	}
}
