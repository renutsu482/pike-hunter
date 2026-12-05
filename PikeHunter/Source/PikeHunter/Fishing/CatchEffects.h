// Pike Hunter - pooled splash rings / droplets and catch banner state (cosmetic).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Fishing/FishingTypes.h"
#include "CatchEffects.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class APlayerController;

/** Local catch / loss banner shown above the catch screen. */
USTRUCT(BlueprintType)
struct FCatchBannerState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Catch")
	bool bVisible = false;

	UPROPERTY(BlueprintReadOnly, Category="Catch")
	FText Title;

	UPROPERTY(BlueprintReadOnly, Category="Catch")
	FText Detail;

	UPROPERTY(BlueprintReadOnly, Category="Catch")
	FLinearColor Color = FLinearColor::White;

	UPROPERTY(BlueprintReadOnly, Category="Catch")
	float ShowSeconds = 0.f;

	/** Auto-hide after this many seconds (0 = no auto-hide). */
	UPROPERTY(BlueprintReadOnly, Category="Catch")
	float MaxSeconds = 3.f;
};

/**
 * Pooled SM_SplashRing / SM_Droplet instances (max 8 rings, 40 droplets).
 * Also tracks bite hint / catch banner / camera FX flags for HUD and autotests.
 */
UCLASS(ClassGroup=(Fishing), meta=(BlueprintSpawnableComponent))
class UCatchEffectsComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UCatchEffectsComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void SpawnSplashBurst(const FVector& WorldLoc, int32 RingCount, int32 DropletCount);
	void SpawnBiteMarker(const FVector& WorldLoc);
	void ClearBiteMarker();
	bool HasBiteMarker() const;

	void ShowBiteHint(bool bShow);
	bool IsBiteHintVisible() const { return bBiteHintVisible; }

	/**
	 * Show a catch/loss banner. MaxSeconds: loss/snapped typically 3.0; CAUGHT! 8.0
	 * (cleared earlier on Idle / decision / new cast).
	 */
	void ShowCatchBanner(const FText& Title, const FText& Detail, const FLinearColor& Color, float MaxSeconds = 3.f);
	void ClearCatchBanner();
	const FCatchBannerState& GetBanner() const { return Banner; }

	/** Seconds the current banner has been visible (0 when hidden). */
	float GetBannerShowSeconds() const { return Banner.ShowSeconds; }

	void TriggerCameraShake(float DurationSec, float RotDeg, float LocCm);
	void TriggerFovPunch(float Degrees, float DurationSec);
	void TriggerGamepadPulse(float DurationSec, float Strength);

	/** Soft surface ripple (expanding ring). EndRadiusCm ≈ mesh scale * ~20. */
	void SpawnSurfaceRipple(const FVector& WorldLoc, float EndRadiusCm = 60.f, float LifeSec = 2.5f);

	/**
	 * Short V-wake behind a moving near-surface lure: two offset ripples.
	 * Counts toward LifetimeWakeCount for autotests.
	 */
	void SpawnWakeRipples(const FVector& WorldLoc, const FVector& MoveDirXY, float SpeedCm);

	bool WasCameraShakeActive() const { return bCameraShakeWasActive; }
	void ClearCameraShakeFlag() { bCameraShakeWasActive = false; }

	bool IsCameraShakeActive() const { return CameraShakeTimeLeft > 0.f; }

	int32 GetActiveRingCount() const;
	int32 GetActiveDropletCount() const;

	/** Autotest counters (local FX only). */
	void ResetLifetimeFxCounters();
	int32 GetLifetimeSplashCount() const { return LifetimeSplashCount; }
	int32 GetLifetimeRippleCount() const { return LifetimeRippleCount; }
	int32 GetLifetimeWakeCount() const { return LifetimeWakeCount; }
	int32 GetLifetimeIdleRippleCount() const { return LifetimeIdleRippleCount; }
	int32 GetPeakActiveRingCount() const { return PeakActiveRingCount; }

	/** Calm waiting ripple (separate counter for LUREWATER idle check). */
	void SpawnIdleRipple(const FVector& WorldLoc, float EndRadiusCm = 20.f, float LifeSec = 1.6f);

	static FLinearColor RarityColor(EFishRarity Rarity);

protected:

	void EnsurePools();
	void UpdateRingInstances(float DeltaTime);
	void UpdateDropletInstances(float DeltaTime);
	void UpdateBiteMarker(float DeltaTime);
	void ApplyCameraFx(float DeltaTime);

	struct FRingParticle
	{
		FVector Location = FVector::ZeroVector;
		float Age = 0.f;
		float Life = 1.2f;
		float StartScale = 0.4f;
		float EndScale = 2.5f;
		bool bActive = false;
	};

	struct FDropletParticle
	{
		FVector Location = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Age = 0.f;
		float Life = 1.2f;
		bool bActive = false;
	};

	static constexpr int32 MaxRings = 8;
	/** Soft cap for concurrent rings (performance / LUREWATER). */
	static constexpr int32 MaxConcurrentRings = 6;
	static constexpr int32 MaxDroplets = 40;

	int32 LifetimeSplashCount = 0;
	int32 LifetimeRippleCount = 0;
	int32 LifetimeWakeCount = 0;
	int32 LifetimeIdleRippleCount = 0;
	int32 PeakActiveRingCount = 0;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> RingISM;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> DropletISM;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BiteMarkerMesh;

	FRingParticle Rings[MaxRings];
	FDropletParticle Droplets[MaxDroplets];

	FCatchBannerState Banner;
	bool bBiteHintVisible = false;

	float BiteMarkerBobTime = 0.f;
	FVector BiteMarkerBase = FVector::ZeroVector;

	float CameraShakeTimeLeft = 0.f;
	float CameraShakeDuration = 0.f;
	float CameraShakeRotDeg = 0.f;
	float CameraShakeLocCm = 0.f;
	bool bCameraShakeWasActive = false;

	float FovPunchTimeLeft = 0.f;
	float FovPunchDuration = 0.f;
	float FovPunchDegrees = 0.f;
	float BaseFov = 90.f;
	bool bStoredBaseFov = false;

	float GamepadPulseLeft = 0.f;

	/** True after we wrote cast lean into camera relative rotation. */
	bool bCastCamPitchApplied = false;
};
