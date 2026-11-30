// Pike Hunter - segmented bending rod visual (cosmetic only).

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "RodBendComponent.generated.h"

class UStaticMeshComponent;

/**
 * Nine-mesh rod (handle + 8 segments) that bends from Tension01 / FishSide / Slack01.
 * Local cosmetic; Kick is a short impulse. Tip comes from segment 7 End socket.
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

	UFUNCTION(BlueprintPure, Category="Visuals")
	FVector GetTipWorldLocation() const;

	UFUNCTION(BlueprintPure, Category="Visuals")
	int32 GetLoadedMeshCount() const;

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetHandleMesh() const { return HandleMesh; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetSegmentMesh(int32 Index) const;

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetTension01() const { return Tension01; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetFishSide() const { return FishSide; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	bool WasKickCalled() const { return bKickWasCalled; }

	/** Test helper: clear kick flag after asserting. */
	void ClearKickFlag() { bKickWasCalled = false; }

	/** Hide/show all rod meshes (e.g. while Tab menu is open). */
	void SetRodHidden(bool bHidden);

	/** True when SetRodHidden(true) was last applied. */
	bool IsRodHidden() const { return bRodHidden; }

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

protected:

	void EnsureMeshes();
	void ConfigureMeshVisibility(UStaticMeshComponent* Mesh) const;
	float SegmentWeight(int32 SegmentIndex) const;

	UPROPERTY(VisibleAnywhere, Category="RodBend")
	TObjectPtr<UStaticMeshComponent> HandleMesh;

	UPROPERTY(VisibleAnywhere, Category="RodBend")
	TObjectPtr<UStaticMeshComponent> SegmentMeshes[8];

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
	bool bKickWasCalled = false;
	bool bRodHidden = false;
	float SwayTime = 0.f;
};
