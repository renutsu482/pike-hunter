// Pike Hunter - the lure (bait) actor thrown by the player.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Lure.generated.h"

class USphereComponent;
class UProjectileMovementComponent;

/** Broadcast on the server when the lure comes to rest. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLureLanded);

/**
 * Lure thrown by the fishing component. Has no mesh; add one in a Blueprint subclass.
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

	/** Fired on the server when the lure stops moving. */
	UPROPERTY(BlueprintAssignable, Category="Fishing")
	FOnLureLanded OnLureLanded;

	/** True once the lure has come to rest. */
	UPROPERTY(ReplicatedUsing=OnRep_bLanded, BlueprintReadOnly, Category="Fishing")
	bool bLanded = false;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	virtual void PostInitializeComponents() override;

	UFUNCTION()
	void OnRep_bLanded();

	UFUNCTION()
	void HandleProjectileStop(const FHitResult& ImpactResult);

	/** Collision sphere radius (cm). */
	UPROPERTY(EditDefaultsOnly, Category="Lure", meta=(ClampMin="0.1"))
	float SphereRadius = 6.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;
};
