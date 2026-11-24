// Pike Hunter - server-authoritative time-of-day and weather actor.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimeWeatherActor.generated.h"

class ADirectionalLight;
class AExponentialHeightFog;
class ASkyLight;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class USkyLightComponent;
struct FWeatherDef;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeWeather, Log, All);

/**
 * Replicated game clock + weather. Spawned by UTimeWeatherSubsystem on lake maps.
 * Visual lights/fog are applied only when FApp::CanEverRender().
 */
UCLASS()
class ATimeWeatherActor : public AActor
{
	GENERATED_BODY()

public:

	ATimeWeatherActor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category="TimeWeather")
	float GameHours = 8.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category="TimeWeather")
	FName WeatherId = FName(TEXT("clear"));

	UPROPERTY(Replicated, BlueprintReadOnly, Category="TimeWeather")
	FName NextWeatherId = NAME_None;

	/** 0 = fully current weather, 1 = fully next (during transition). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category="TimeWeather")
	float WeatherBlend = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category="TimeWeather")
	int32 DayNumber = 1;

	float GetGameHours() const { return GameHours; }
	FName GetWeatherId() const { return WeatherId; }
	int32 GetDayNumber() const { return DayNumber; }

	const FWeatherDef* GetWeatherDef() const;
	float GetDaylightFactor() const;
	float GetTwilightFactor() const;

	/** Run one simulation step (authority logic + optional visual). Used by autotests. */
	void ForceTick(float DeltaSeconds);

	/** Debug / autotest: set clock (authority). */
	void DebugSetHour(float Hours);

	/** Debug / autotest: set weather immediately (authority). */
	void DebugSetWeather(FName NewWeatherId);

	/** Debug / autotest: expire current weather duration and begin transition. */
	void DebugForceWeatherExpire();

	/** Pure soft-correct helper (also used by mode 25). */
	static float SoftCorrectGameHours(float Local, float Authority, float MaxAbsError = 0.05f, float Alpha = 1.f);

protected:

	void SimulateAuthority(float DeltaSeconds);
	void SimulateClientClock(float DeltaSeconds);
	void ApplyVisuals(float DeltaSeconds);
	void CacheSceneActors();
	void RollWeatherDuration(FRandomStream& Rng);
	void BeginWeatherTransition(FRandomStream& Rng);
	void FinishWeatherTransition(FRandomStream& Rng);

	FWeatherDef GetBlendedWeatherScales() const;

	/** Client-side smoothing copy of GameHours between net updates. */
	float LocalGameHours = 8.f;

	/** Real seconds remaining until next weather transition starts. */
	float WeatherSecondsRemaining = 0.f;

	/** Real seconds into the 60s weather blend (authority). */
	float WeatherBlendSeconds = 0.f;

	bool bWeatherBlending = false;

	FRandomStream WeatherRng;

	UPROPERTY()
	TObjectPtr<ADirectionalLight> CachedSun;

	UPROPERTY()
	TObjectPtr<ASkyLight> CachedSkyLight;

	UPROPERTY()
	TObjectPtr<AExponentialHeightFog> CachedFog;

	float BaseSunIntensity = 6.f;
	float BaseSkyIntensity = 1.f;
	float BaseFogDensity = 0.005f;
	FLinearColor BaseFogColor = FLinearColor::White;

	bool bSunMovable = false;
	bool bSkyMovable = false;
	bool bFogMovable = false;
	bool bSceneCached = false;
	bool bWarnedImmobile = false;

	float LastSkyRecaptureGameHours = -1000.f;
	float VisualApplyAccumulator = 0.f;

	static constexpr float WeatherBlendDurationSeconds = 60.f;
	static constexpr float SunYawDegrees = 320.f;
	static constexpr float SkyRecaptureGameMinutes = 5.f;
};
