// Pike Hunter - server-authoritative boat boarding / driving.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BoatRiderComponent.generated.h"

class ABoat;
class ABoatDock;
class UFishingComponent;
class UInventoryComponent;
class UPlayerProfileComponent;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeBoatRider, Log, All);

/**
 * Character component: board/leave at docks, drive with WASD, cast only when nearly stopped.
 */
UCLASS(ClassGroup=(Boats), meta=(BlueprintSpawnableComponent))
class UBoatRiderComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UBoatRiderComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Boat")
	bool bOnBoat = false;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Boat")
	TObjectPtr<ABoat> Boat;

	UFUNCTION(BlueprintPure, Category="Boat")
	bool IsOnBoat() const { return bOnBoat; }

	UFUNCTION(BlueprintPure, Category="Boat")
	ABoat* GetBoat() const { return Boat; }

	/** Local: toggle board/leave (sends Server_ToggleBoat). */
	UFUNCTION(BlueprintCallable, Category="Boat")
	void ToggleBoat();

	/** Local: send throttle/steer when on a boat (rate-limited). */
	UFUNCTION(BlueprintCallable, Category="Boat")
	void SetBoatInput(float Throttle, float Steer);

	UFUNCTION(Server, Reliable)
	void Server_ToggleBoat();

	UFUNCTION(Server, Unreliable)
	void Server_SetBoatInput(float Throttle, float Steer);

	/** Absolute boat speed cm/s (0 if not aboard). */
	float GetBoatAbsSpeed() const;

	/**
	 * Persistent boat UX hint for HUD / autotest (Idle / aboard).
	 * Empty when no boat-related prompt applies.
	 */
	UFUNCTION(BlueprintPure, Category="Boat")
	FText GetBoatUxHintText() const;

	/** Nearest dock within a generous search radius (any distance). */
	ABoatDock* FindNearestDock() const;

	/** True when owner (or boat when aboard) is inside a dock zone. */
	bool IsNearDock() const;

protected:

	UInventoryComponent* ResolveInventory() const;
	UFishingComponent* ResolveFishing() const;
	UPlayerProfileComponent* ResolveProfile() const;
	ABoatDock* FindDockInRange() const;

	void ServerBoard(ABoatDock* Dock);
	void ServerDisembark(ABoatDock* Dock);
	void DestroyOwnedBoat();
	ABoat* SpawnBoatAtDock(ABoatDock* Dock, FName BoatId);
	void ShowMessage(const FText& Message) const;

	float LastSentThrottle = 0.f;
	float LastSentSteer = 0.f;
	double LastInputSendTime = -1000.0;
};
