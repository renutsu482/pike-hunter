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
	 * Ids containing "spoon" use SM_Lure_Spoon; otherwise SM_Lure_Float.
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

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetVisualMesh() const { return VisualMesh; }

	/** World point for the fishing line end (Line/Eye socket or actor location). */
	FVector GetLineAttachWorldLocation() const;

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

	void ApplyLureVisualMesh();
	void HideBlueprintMeshes();

	/** Collision sphere radius (cm). */
	UPROPERTY(EditDefaultsOnly, Category="Lure", meta=(ClampMin="0.1"))
	float SphereRadius = 6.f;

	/** How far the lure dips below the surface while biting (cm). */
	UPROPERTY(EditDefaultsOnly, Category="Lure", meta=(ClampMin="0.0"))
	float BiteDipDepth = 8.f;

	/** Bobbing frequency while biting (Hz). */
	UPROPERTY(EditDefaultsOnly, Category="Lure", meta=(ClampMin="0.1"))
	float BiteBobFrequency = 6.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	/** Runtime lure model (float or spoon). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> VisualMesh;

	/** Server only. Surface position used as the bite bob origin. */
	FVector BiteBaseLocation = FVector::ZeroVector;
};
