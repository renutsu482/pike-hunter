// Pike Hunter - audio sound ids, buses and table entries (step 13.1).

#pragma once

#include "CoreMinimal.h"
#include "PikeAudioTypes.generated.h"

/** Mixing bus used when applying volume sliders. */
UENUM(BlueprintType)
enum class EPikeSoundBus : uint8
{
	Ui,
	Sfx,
	Ambient,
	Boat
};

/** Stable ids for every synthesized SoundWave under /Game/Audio. */
UENUM(BlueprintType)
enum class EPikeSound : uint8
{
	UiClick = 0,
	UiOpen,
	UiClose,
	UiConfirm,
	UiError,
	Coin,
	CastWhoosh,
	ReelLoop,
	LineCreakLoop,
	SplashLure,
	SplashBig,
	BitePlop,
	HookSet,
	FishThrash,
	CatchFanfare,
	LevelUp,
	LineSnap,
	FootstepGrassA,
	FootstepGrassB,
	FootstepSand,
	FootstepWood,
	AmbWindLoop,
	AmbWaterLoop,
	AmbBirdsLoop,
	AmbRainLoop,
	AmbWaveLapA,
	AmbWaveLapB,
	AmbWaveLapC,
	BoatMotorLoop,
	OarSplash,
	COUNT UMETA(Hidden)
};

/** One row in the in-code sound table. */
USTRUCT()
struct FPikeSoundDef
{
	GENERATED_BODY()

	UPROPERTY()
	FSoftObjectPath Path;

	UPROPERTY()
	float Volume = 1.f;

	UPROPERTY()
	float PitchMin = 1.f;

	UPROPERTY()
	float PitchMax = 1.f;

	UPROPERTY()
	float VolumeRand = 0.f;

	UPROPERTY()
	EPikeSoundBus Bus = EPikeSoundBus::Sfx;

	UPROPERTY()
	bool b3D = false;

	UPROPERTY()
	bool bLooping = false;
};

namespace PikeAudioTable
{
	/** Fill Defs[EPikeSound::COUNT] with default paths and mix values. */
	void BuildDefaults(FPikeSoundDef OutDefs[static_cast<int32>(EPikeSound::COUNT)]);

	const TCHAR* ToString(EPikeSound Sound);
}
