// Pike Hunter - the lure (bait) actor thrown by the player.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Lure.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UStaticMeshComponent;
class AFishingWater;

/** Broadcast on the server when the lure comes to rest on the ground. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLureLanded);

/** Broadcast on the server when the lure reaches a water surface. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLureEnteredWater);

/**
 * Lure thrown by the fishing component. Visual mesh is chosen from LureVisualId.
 * Launched only on the server, movement is replicated to clients.
 */
UCLASS()
class ALure : public AActor
{
	GENERATED_BODY()

public:

	ALure();

	/** Server only. Starts the flight of the lure. */
	void Launch(const FVector& InVelocity, float InGravityScale, AActor* InCaster);

	/** Server only. Stops the lure and places it on the water surface. Does nothing if already landed or in water. */
	void EnterWater(AFishingWater* Water);

	/** Server only. Starts or stops the bite bob visual. */
	void SetBiting(bool bInBiting);

	/**
	 * Server only. Sets the replicated visual id (equipped lure item id) and applies the mesh.
	 * lure_jerkbait → SM_Lure_Jerkbait; lure_spoon → SM_Lure_Spoon; else SM_Lure_Float.
	 */
	void SetLureVisualId(FName InVisualId);

	virtual void Tick(float DeltaSeconds) override;

	/** Fired on the server when the lure stops moving on the ground. */
	UPROPERTY(BlueprintAssignable, Category="Fishing")
	FOnLureLanded OnLureLanded;

	/** Fired on the server when the lure comes to rest on a water surface. */
	UPROPERTY(BlueprintAssignable, Category="Fishing")
	FOnLureEnteredWater OnLureEnteredWater;

	/** True once the lure has come to rest on the ground. */
	UPROPERTY(ReplicatedUsing=OnRep_bLanded, BlueprintReadOnly, Category="Fishing")
	bool bLanded = false;

	/** True once the lure is floating on a water surface. */
	UPROPERTY(ReplicatedUsing=OnRep_bInWater, BlueprintReadOnly, Category="Fishing")
	bool bInWater = false;

	/** True while a fish is biting (lure bobbing on the surface). */
	UPROPERTY(ReplicatedUsing=OnRep_bBiting, BlueprintReadOnly, Category="Fishing")
	bool bBiting = false;

	/** Equipped lure item id used to pick the visual mesh (replicated). */
	UPROPERTY(ReplicatedUsing=OnRep_LureVisualId, BlueprintReadOnly, Category="Visuals")
	FName LureVisualId = NAME_None;

	/** Uniform visual scale (real-world size × this). EditAnywhere for tuning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals", meta=(ClampMin="0.5", ClampMax="4.0"))
	float LureVisualScale = 1.6f;

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetVisualMesh() const { return VisualMesh; }

	/** World point for the fishing line end (Eye / Line socket or actor location). */
	FVector GetLineAttachWorldLocation() const;

	/**
	 * Cosmetic only: slide VisualMesh from TipWorldLoc to actor origin over ~0.12 s
	 * so the lure appears to leave the rod tip. Collision / launch stay unchanged.
	 */
	void BeginCosmeticTipBlend(const FVector& TipWorldLoc);

	bool IsCosmeticTipBlendActive() const { return bTipBlendActive; }

	/** True after the first BeginCosmeticTipBlend call this flight. */
	bool HasCosmeticTipBlendStarted() const { return bTipBlendStarted; }

	/** Last water-entry speed (cm/s) for splash intensity (local). */
	float GetLastWaterEntrySpeed() const { return LastWaterEntrySpeed; }

	/** Cosmetic sink depth below float pose (VisualMesh only, cm). */
	float GetCosmeticSinkDepth() const { return SinkDepthCurrent; }

	/** Horizontal speed used for wake / wobble (cm/s, local estimate). */
	float GetEstimatedHorizontalSpeed() const { return EstimatedHorizSpeed; }

#if !UE_BUILD_SHIPPING
	/**
	 * Stage-shot helper: stop physics and freeze at Loc.
	 * bAir clears water flags so orientation uses flight pose; else float on SurfaceZ.
	 */
	void StageFreezeAt(const FVector& Loc, bool bAir, float SurfaceZ);

	/** Autotest: snap to Loc as landed (logs "landed on dock" when on a BoatDock). */
	void ForceLandAtForTest(const FVector& Loc);

	/** Autotest: true if this flight was rescued from a hang / flagged as stuck in air. */
	bool bHungInAirThisFlight = false;
	FString LastStopActorName;
	FString LastStopCompName;
#endif

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnRep_bLanded();

	UFUNCTION()
	void OnRep_bInWater();

	UFUNCTION()
	void OnRep_bBiting();

	UFUNCTION()
	void OnRep_LureVisualId();

	UFUNCTION()
	void HandleProjectileStop(const FHitResult& ImpactResult);
	void LogLandedMessage(const FVector& Loc) const;

	void ApplyLureVisualMesh();
	void HideBlueprintMeshes();
	void UpdateVisualOrientation(float DeltaSeconds);
	void UpdateCosmeticTipBlend(float DeltaSeconds);
	void PlayLocalWaterEnterFx(float EntrySpeedCm);
	void UpdateWaterMotionFx(float DeltaSeconds);
	void UpdateFlightSafety(float DeltaSeconds);
	void ForceResumeFall(AActor* IgnoreHitActor);
	AFishingWater* FindWaterForLocation(const FVector& WorldLoc) const;
	bool TraceGroundZ(float& OutGroundZ) const;
	static bool ActorOrCompLooksLikeWater(const AActor* Actor, const UPrimitiveComponent* Comp);
	enum class ELureMeshKind : uint8 { Float, Spoon, Jerkbait };
	ELureMeshKind ResolveMeshKind() const;
	void ResolveSinkParams(float& OutRateCm, float& OutMaxDepthCm, bool& OutHeavy) const;

	/** Collision sphere radius (cm). */
	UPROPERTY(EditDefaultsOnly, Category="Lure", meta=(ClampMin="0.1"))
	float SphereRadius = 6.f;

	/** How far the lure dips below the surface while biting (cm). */
	UPROPERTY(EditDefaultsOnly, Category="Lure", meta=(ClampMin="0.0"))
	float BiteDipDepth = 6.f;

	/** Bobbing frequency while biting (Hz). */
	UPROPERTY(EditDefaultsOnly, Category="Lure", meta=(ClampMin="0.1"))
	float BiteBobFrequency = 6.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	/** Runtime lure model (float / spoon / jerkbait). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> VisualMesh;

	/** Server only. Surface position used as the bite bob origin. */
	FVector BiteBaseLocation = FVector::ZeroVector;

	/** Water surface Z used for float depth (set on EnterWater). */
	float WaterSurfaceZ = 0.f;

	float WaterBobTime = 0.f;
	ELureMeshKind MeshKind = ELureMeshKind::Float;

	/** Cosmetic tip blend (VisualMesh relative only). */
	bool bTipBlendActive = false;
	bool bTipBlendStarted = false;
	float TipBlendElapsed = 0.f;
	FVector TipBlendStartRelative = FVector::ZeroVector;
	static constexpr float TipBlendDuration = 0.12f;

	/** Cosmetic entry dip (VisualMesh Z only; does not move WaterSurfaceZ / BiteBase). */
	float EntryDipOffsetZ = 0.f;
	float EntryDipVelZ = 0.f;
	bool bEntryDipActive = false;

	float LastWaterEntrySpeed = 0.f;
	float SurfaceRippleCooldown = 0.f;

	/** Cosmetic sink (VisualMesh Z only). */
	float SinkDepthCurrent = 0.f;
	float SinkDepthTarget = 0.f;
	float SinkRateCm = 20.f;
	float SinkMaxDepthCm = 25.f;

	/** Local XY speed estimate for wake / wobble. */
	FVector PrevWaterLoc = FVector::ZeroVector;
	bool bHasPrevWaterLoc = false;
	float EstimatedHorizSpeed = 0.f;
	FVector EstimatedMoveDir = FVector::ForwardVector;
	float WakeCooldown = 0.f;
	float WobblePhase = 0.f;

	/** Seconds the lure has been nearly still high above ground (authority, in-flight). */
	float HangAirSeconds = 0.f;
	bool bHangAirWarned = false;
	float StuckFallGraceSeconds = 0.f;
};
