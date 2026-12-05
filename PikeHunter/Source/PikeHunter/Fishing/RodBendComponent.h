// Pike Hunter - segmented bending rod visual (cosmetic only).

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "RodBendComponent.generated.h"

class UStaticMeshComponent;

/**
 * Nine-mesh rod (handle + 8 segments) that bends from Tension01 / FishSide / Slack01.
 * Local cosmetic; Kick is a short impulse. Tip comes from segment 7 End socket.
 * First-person also attaches gloved hands (authored in rod space) and applies
 * owner-only view motion (breath / walk / look sway / fight jitter) on the root.
 */
UCLASS(ClassGroup=(Fishing), meta=(BlueprintSpawnableComponent))
class URodBendComponent : public USceneComponent
{
	GENERATED_BODY()

public:

	URodBendComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Drive bend targets. Values are clamped. */
	void SetBendInputs(float InTension01, float InFishSide, float InSlack01);

	/** Impulse: positive = tip dips / whip; decays over ~0.35 s. */
	UFUNCTION(BlueprintCallable, Category="Visuals")
	void Kick(float Strength);

	/**
	 * Cosmetic cast charge pose (0 = neutral, 1 = full backswing).
	 * Springs toward the pose; call every tick while Charging, else 0.
	 */
	UFUNCTION(BlueprintCallable, Category="Visuals")
	void SetCastCharge(float Alpha01);

	/**
	 * Cosmetic cast release: forward whip + tip Kick. Power 0..1.
	 * Call once on Charging → LureInFlight.
	 */
	UFUNCTION(BlueprintCallable, Category="Visuals")
	void TriggerCastWhip(float Power01);

	/** Clear whip/charge springs and snap pose to Alpha (stage shots / tests). */
	UFUNCTION(BlueprintCallable, Category="Visuals")
	void SnapCastCharge(float Alpha01);

	UFUNCTION(BlueprintPure, Category="Visuals")
	FVector GetTipWorldLocation() const;

	/** Cast-pose root offsets (before view bob). Autotest / debug. */
	UFUNCTION(BlueprintPure, Category="Visuals")
	FVector GetCastPoseLocationOffset() const { return CastPoseLoc; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	FRotator GetCastPoseRotationOffset() const { return CastPoseRot; }

	/** Cosmetic camera pitch lean/recoil (degrees). Does not touch ControlRotation. */
	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetCastCameraPitchOffset() const { return CastCameraPitch; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	bool IsCastWhipActive() const { return CastWhipAge >= 0.f; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	int32 GetLoadedMeshCount() const;

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetHandleMesh() const { return HandleMesh; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetCrankMesh() const { return CrankMesh; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetSpoolMesh() const { return SpoolMesh; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetSegmentMesh(int32 Index) const;

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetHandMeshR() const { return HandMeshR; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetHandMeshL() const { return HandMeshL; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetTension01() const { return Tension01; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetFishSide() const { return FishSide; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	bool WasKickCalled() const { return bKickWasCalled; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetHandleAngleDeg() const { return HandleAngleDeg; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetSpoolAngleDeg() const { return SpoolAngleDeg; }

	/** Alias for handle angle (legacy autotest / callers). */
	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetReelAngleDeg() const { return HandleAngleDeg; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetHandleSpinDegPerSec() const { return HandleSpinDegPerSec; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetSpoolSpinDegPerSec() const { return SpoolSpinDegPerSec; }

	/** Alias for handle spin rate (legacy). */
	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetReelSpinDegPerSec() const { return HandleSpinDegPerSec; }

	/** Test helper: clear kick flag after asserting. */
	void ClearKickFlag() { bKickWasCalled = false; }

	/** Handle (crank) spin target in deg/s. Only nonzero while the player is reeling. */
	void SetHandleSpin(float InDegPerSec);

	/** Spool spin target in deg/s (free-spool or geared from handle). Cap applied internally. */
	void SetSpoolSpin(float InDegPerSec);

	/** Legacy: drives handle only. Prefer SetHandleSpin / SetSpoolSpin. */
	void SetReelSpin(float InDegPerSec);

	/** Hide/show all rod meshes (e.g. while Tab menu is open). Hands follow. */
	void SetRodHidden(bool bHidden);

	/** True when SetRodHidden(true) was last applied. */
	bool IsRodHidden() const { return bRodHidden; }

	/**
	 * Base attach transform (camera-relative for FP). View bob is applied on top.
	 * Call when RodFPLocation/Rotation changes (BeginPlay / BP defaults).
	 */
	void SetBaseRelativeTransform(const FVector& Loc, const FRotator& Rot);

	/** Current cosmetic root offset after view bob (cm / degrees). Autotest helper. */
	UFUNCTION(BlueprintPure, Category="Visuals")
	FVector GetViewBobLocationOffset() const { return ViewBobLocOffset; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	FRotator GetViewBobRotationOffset() const { return ViewBobRotOffset; }

	/** Degrees of pitch bend per segment at Tension01=1 (tip weight uses WeightCurve). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RodBend", meta=(ClampMin="0.1", ClampMax="20.0"))
	float MaxBendDeg = 3.2f;

	/** Lateral yaw bend per segment at Tension01=1 (scaled by FishSide). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RodBend", meta=(ClampMin="0.0", ClampMax="10.0"))
	float MaxSideBendDeg = 1.2f;

	/** Spring response toward target bend (Hz). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RodBend", meta=(ClampMin="1.0", ClampMax="40.0"))
	float BendResponseHz = 12.f;

	/** Idle sway amplitude (degrees) when Tension≈0 and Slack≈0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="RodBend", meta=(ClampMin="0.0", ClampMax="3.0"))
	float IdleSwayDeg = 0.6f;

	/** First-person: owner-only, no shadow. Third-person: owner-no-see, cast shadow. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RodBend")
	bool bFirstPersonView = true;

	/** Master scale for FP view bob (0 = off). Owner view only; no replication. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.0", ClampMax="2.0"))
	float ViewBobScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.0", ClampMax="2.0"))
	float BreathAmpCm = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.0", ClampMax="2.0"))
	float BreathPitchDeg = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.05", ClampMax="2.0"))
	float BreathHzA = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.05", ClampMax="2.0"))
	float BreathHzB = 0.37f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.0", ClampMax="3.0"))
	float WalkBobZCm = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.0", ClampMax="3.0"))
	float WalkBobYCm = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.5", ClampMax="4.0"))
	float WalkStepHzMin = 1.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.5", ClampMax="4.0"))
	float WalkStepHzMax = 2.0f;

	/** Seconds to ease walk bob to zero when stopped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.05", ClampMax="1.0"))
	float WalkBobStopSeconds = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.0", ClampMax="5.0"))
	float LookSwayMaxDeg = 1.8f;

	/** Look-sway settle time (seconds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.02", ClampMax="0.5"))
	float LookSwayDampSeconds = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ViewBob", meta=(ClampMin="0.0", ClampMax="2.0"))
	float FightJitterCm = 0.6f;

protected:

	void EnsureMeshes();
	void EnsureHands();
	void ConfigureMeshVisibility(UStaticMeshComponent* Mesh) const;
	float SegmentWeight(int32 SegmentIndex) const;
	void UpdateCastPose(float DeltaTime);
	void UpdateViewBob(float DeltaTime);
	void ApplyRootTransform();

	UPROPERTY(VisibleAnywhere, Category="RodBend")
	TObjectPtr<UStaticMeshComponent> HandleMesh;

	/** Bobbin + line layer; spins on free-spool and when geared to the crank. */
	UPROPERTY(VisibleAnywhere, Category="RodBend")
	TObjectPtr<UStaticMeshComponent> SpoolMesh;

	/** Crank arm only (offset from Reel socket). Spins only while the player reels. */
	UPROPERTY(VisibleAnywhere, Category="RodBend")
	TObjectPtr<UStaticMeshComponent> CrankMesh;

	UPROPERTY(VisibleAnywhere, Category="RodBend")
	TObjectPtr<UStaticMeshComponent> SegmentMeshes[8];

	/** FP only: right gloved hand (rod-space mesh). */
	UPROPERTY(VisibleAnywhere, Category="RodBend")
	TObjectPtr<UStaticMeshComponent> HandMeshR;

	/** FP only: left gloved hand (rod-space mesh). */
	UPROPERTY(VisibleAnywhere, Category="RodBend")
	TObjectPtr<UStaticMeshComponent> HandMeshL;

	float Tension01 = 0.f;
	float FishSide = 0.f;
	float Slack01 = 0.f;

	float CurrentPitchDeg[8] = {};
	float CurrentYawDeg[8] = {};
	float PitchVel[8] = {};
	float YawVel[8] = {};

	float KickPitch = 0.f;
	float KickYaw = 0.f;
	float KickPitchVel = 0.f;
	float KickYawVel = 0.f;
	float KickTimeLeft = 0.f;

	bool bMeshesLoaded = false;
	bool bHandsLoaded = false;
	bool bKickWasCalled = false;
	bool bRodHidden = false;
	float SwayTime = 0.f;

	FVector BaseRelativeLocation = FVector::ZeroVector;
	FRotator BaseRelativeRotation = FRotator::ZeroRotator;
	bool bHasBaseTransform = false;

	FVector ViewBobLocOffset = FVector::ZeroVector;
	FRotator ViewBobRotOffset = FRotator::ZeroRotator;

	float WalkBobAmount = 0.f;
	float WalkPhase = 0.f;
	FRotator PrevControlRot = FRotator::ZeroRotator;
	bool bHavePrevControlRot = false;
	float LookSwayYaw = 0.f;
	float LookSwayPitch = 0.f;

	/** Desired charge alpha 0..1 (set by FishingComponent). */
	float CastChargeTarget = 0.f;
	float CastChargeSmoothed = 0.f;
	float CastChargeVel = 0.f;

	/** Whip: Age from trigger; <0 = idle. */
	float CastWhipAge = -1.f;
	float CastWhipPower = 0.f;
	float CastWhipStartPitch = 0.f;
	float CastWhipPitch = 0.f;
	float CastWhipPitchVel = 0.f;

	FVector CastPoseLoc = FVector::ZeroVector;
	FRotator CastPoseRot = FRotator::ZeroRotator;
	float CastCameraPitch = 0.f;
	float CastCameraRecoil = 0.f;

	float HandleSpinTargetDegPerSec = 0.f;
	float HandleSpinDegPerSec = 0.f;
	float HandleAngleDeg = 0.f;

	float SpoolSpinTargetDegPerSec = 0.f;
	float SpoolSpinDegPerSec = 0.f;
	float SpoolAngleDeg = 0.f;

	/** Soft caps so mesh rotation does not skip frames. */
	static constexpr float MaxHandleSpinDegPerSec = 1200.f;
	static constexpr float MaxSpoolSpinDegPerSec = 2400.f;
};
