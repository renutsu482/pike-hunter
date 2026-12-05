// Pike Hunter - world audio subsystem (event-driven, spatial, adjustable) — step 13.1.

#pragma once

#include "CoreMinimal.h"
#include "Audio/PikeAudioTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "PikeAudioSubsystem.generated.h"

class AActor;
class APawn;
class UAudioComponent;
class USoundAttenuation;
class USoundBase;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeAudio, Log, All);

/** Per-playbookkeeping for headless counters. */
USTRUCT()
struct FPikeSoundPlayRecord
{
	GENERATED_BODY()

	UPROPERTY()
	uint32 PlayCount = 0;

	UPROPERTY()
	float LastVolume = 0.f;

	UPROPERTY()
	float LastPitch = 1.f;

	UPROPERTY()
	FVector LastLocation = FVector::ZeroVector;

	UPROPERTY()
	double LastPlayWorldTime = 0.0;
};

/** Active looping component keyed by sound id (+ optional attach actor). */
USTRUCT()
struct FPikeLoopRecord
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UAudioComponent> Component;

	UPROPERTY()
	TWeakObjectPtr<AActor> AttachActor;

	UPROPERTY()
	float TargetVolume = 1.f;

	UPROPERTY()
	float CurrentVolume = 0.f;

	UPROPERTY()
	float Pitch = 1.f;

	UPROPERTY()
	float FadeOutSeconds = 0.f;

	UPROPERTY()
	float FadeOutLeft = -1.f;

	UPROPERTY()
	bool bActive = false;
};

/**
 * Client/listen-server world audio. Dedicated servers skip.
 * Volumes: Master / Ui / Sfx / Ambient (Boat uses Sfx slider).
 * Autotest keeps volumes in memory (no GameUserSettings.ini IO).
 */
UCLASS()
class UPikeAudioSubsystem : public UWorldSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return false; }
	virtual UWorld* GetTickableGameObjectWorld() const override { return GetWorld(); }

	static UPikeAudioSubsystem* Get(const UWorld* World);

	/** One-shot 2D (UI / owner-local). */
	void Play2D(EPikeSound Sound, float VolMul = 1.f, float Pitch = 1.f);

	/** One-shot 3D at world location. */
	void PlayAt(EPikeSound Sound, const FVector& Location, float VolMul = 1.f, float Pitch = 1.f);

	/**
	 * Start or reuse a loop. Attach may be null (2D / floating).
	 * Returns the audio component (may be null if asset missing / dedicated server).
	 */
	UAudioComponent* StartLoop(EPikeSound Sound, AActor* Attach = nullptr);

	void SetLoopVolume(EPikeSound Sound, float Volume, float FadeSeconds = 0.f);
	void SetLoopPitch(EPikeSound Sound, float Pitch);
	void StopLoop(EPikeSound Sound, float FadeOutSeconds = 0.15f);

	bool IsLoopActive(EPikeSound Sound) const;
	float GetLoopVolume(EPikeSound Sound) const;

	void SetMasterVolume(float V);
	void SetUiVolume(float V);
	void SetSfxVolume(float V);
	void SetAmbientVolume(float V);

	float GetMasterVolume() const { return MasterVolume; }
	float GetUiVolume() const { return UiVolume; }
	float GetSfxVolume() const { return SfxVolume; }
	float GetAmbientVolume() const { return AmbientVolume; }

	/** Apply bus volumes to ambient loops immediately. */
	void RefreshAmbientVolumes();

	uint32 GetPlayCount(EPikeSound Sound) const;
	float GetLastVolume(EPikeSound Sound) const;
	FVector GetLastLocation(EPikeSound Sound) const;

	/** Load-check every table path (returns false if any missing; still safe). */
	bool VerifyAllAssetsLoaded(int32& OutLoaded, int32& OutMissing) const;

	/** Classify ground under a pawn for footsteps (wood / sand / grass). */
	EPikeSound ClassifyFootstep(const APawn* Pawn) const;

	/** Classify footstep surface at a world location (also used by autotest). */
	EPikeSound ClassifyFootstepAt(const FVector& FeetLoc) const;

	/** Distance to real shoreline XY (cm); 0 when over water; large if none. Cached ~0.5 s. */
	float GetDistanceToWaterCm(const FVector& WorldLoc) const;

	/** Autotest / debug: how many shore wave-lap one-shots have played. */
	uint32 GetWaveLapPlayCount() const { return WaveLapPlayCount; }

	/** Table volume for a sound id (mix defaults; for autotest volume caps). */
	float GetTableVolume(EPikeSound Sound) const;

	/** After LandSplash: up to 2 fish_thrash plays 1.2 s apart at Location. */
	void ScheduleLandThrash(const FVector& Location, bool bPlay2D);

	/** Menu open dampens ambience ×0.5. */
	void SetMenuOpen(bool bOpen);

	bool IsMenuOpen() const { return bMenuOpen; }

	/** Disable GameUserSettings.ini persistence (autotest). */
	void SetPersistVolumesToDisk(bool bPersist);

	/** True when this world should play audio (not dedicated server). */
	bool IsAudioWorld() const;

	/** Dump play counters to log. */
	void DumpPlayCounts() const;

	/** Force ambience targets for autotest (optional override). */
	void ForceAmbienceUpdate();

#if !UE_BUILD_SHIPPING
	/** Mode 59: reset all play counters / last records. */
	void AutoTest_ResetCounters();

	/** Mode 59: temporarily pin ambient lake multipliers. */
	void AutoTest_SetLakeIdOverride(FName LakeId);
	void AutoTest_ClearLakeIdOverride();
#endif

private:

	const FPikeSoundDef* GetDef(EPikeSound Sound) const;
	USoundBase* ResolveSound(EPikeSound Sound);
	float BusMul(EPikeSoundBus Bus) const;
	float ComputeFinalVolume(const FPikeSoundDef& Def, float VolMul) const;
	float ComputePitch(const FPikeSoundDef& Def, float PitchMul) const;
	void RecordPlay(EPikeSound Sound, float FinalVolume, float Pitch, const FVector& Loc);
	USoundAttenuation* GetOrCreateAttenuation();
	FPikeLoopRecord* FindLoop(EPikeSound Sound);
	const FPikeLoopRecord* FindLoop(EPikeSound Sound) const;
	void EnsureAmbienceLoops();
	void UpdateAmbience(float DeltaTime);
	void UpdateFootsteps(float DeltaTime);
	void UpdateBoatAudio(float DeltaTime);
	void UpdateFightLoops(float DeltaTime);
	void UpdateThrash(float DeltaTime);
	void SmoothToward(float& Current, float Target, float Seconds, float DeltaTime);
	FName ResolveLakeId() const;
	void LoadVolumesFromConfig();
	void SaveVolumesToConfig() const;

	/** Uncached shoreline distance (WaterBody spline or visibility probe). */
	float ComputeDistanceToWaterCm(const FVector& WorldLoc) const;

	FPikeSoundDef SoundDefs[static_cast<int32>(EPikeSound::COUNT)];
	FPikeSoundPlayRecord PlayRecords[static_cast<int32>(EPikeSound::COUNT)];
	bool bMissingLogged[static_cast<int32>(EPikeSound::COUNT)] = {};

	UPROPERTY()
	TObjectPtr<USoundAttenuation> SharedAttenuation;

	UPROPERTY()
	TMap<uint8, FPikeLoopRecord> Loops;

	float MasterVolume = 0.6f;
	float UiVolume = 0.7f;
	float SfxVolume = 0.6f;
	float AmbientVolume = 0.6f;

	bool bMenuOpen = false;
	bool bPersistVolumes = true;
	bool bAmbienceStarted = false;

	float AmbWindCurrent = 0.f;
	float AmbWaterCurrent = 0.f;
	float AmbBirdsCurrent = 0.f;
	float AmbRainCurrent = 0.f;

	float AmbWindTarget = 0.f;
	float AmbWaterTarget = 0.f;
	float AmbBirdsTarget = 0.f;
	float AmbRainTarget = 0.f;

	/** Shore wave-lap one-shots (replaces continuous AmbWaterLoop). */
	float WaveLapCooldownLeft = 0.f;
	int32 LastWaveLapVariant = -1;
	uint32 WaveLapPlayCount = 0;

	/** Footstep accumulators keyed by pawn unique id. */
	TMap<uint32, float> FootstepDistanceAccum;
	TMap<uint32, bool> FootstepGrassToggle;
	TMap<uint32, float> OarSplashAccum;

	/** Single pending thrash sequence (local catch). */
	FVector ThrashLocation = FVector::ZeroVector;
	float ThrashCooldownLeft = -1.f;
	int32 ThrashPlaysLeft = 0;
	bool bThrashPlay2D = false;

	float FightReelFadeLeft = -1.f;
	float FightCreakFadeLeft = -1.f;

	/** Ambience calls GetDistanceToWaterCm often; shoreline probes are relatively expensive. */
	mutable bool bWaterDistCacheValid = false;
	mutable double WaterDistCacheTime = -1.0;
	mutable FVector WaterDistCacheLoc = FVector::ZeroVector;
	mutable float WaterDistCacheValue = 1.e9f;

#if !UE_BUILD_SHIPPING
	FName LakeIdOverride = NAME_None;
#endif
};
