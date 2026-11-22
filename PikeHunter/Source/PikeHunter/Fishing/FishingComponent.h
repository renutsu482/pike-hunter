// Pike Hunter - server-authoritative fishing component (charge, cast, reel in).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Fishing/FishingTypes.h"
#include "TimerManager.h"
#include "FishingComponent.generated.h"

class ALure;
class UFishingRodData;

/**
 * Handles the fishing loop. Input calls the local API (StartCharge/ReleaseCast/ReelIn),
 * which sends parameterless RPCs. All power and trajectory math happens on the server.
 */
UCLASS(ClassGroup=(Fishing), meta=(BlueprintSpawnableComponent))
class UFishingComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UFishingComponent();

	/** Rod settings. Set on the Blueprint or the component in the editor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fishing")
	TObjectPtr<UFishingRodData> RodData;

	/** Local API: begin charging a cast (call on input pressed). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void StartCharge();

	/** Local API: release the cast (call on input released). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void ReleaseCast();

	/** Local API: reel the lure back in. */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void ReelIn();

	UFUNCTION(BlueprintPure, Category="Fishing")
	EFishingState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category="Fishing")
	ALure* GetActiveLure() const { return ActiveLure; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	UFUNCTION(Server, Reliable)
	void Server_StartCharge();

	UFUNCTION(Server, Reliable)
	void Server_ReleaseCast();

	UFUNCTION(Server, Reliable)
	void Server_ReelIn();

	UFUNCTION()
	void OnRep_State();

	/** Bound to ALure::OnLureLanded on the server. */
	UFUNCTION()
	void HandleLureLanded();

	/** Bound to ALure::OnLureEnteredWater on the server. */
	UFUNCTION()
	void HandleLureEnteredWater();

	/** Server only. Called when the flight time limit runs out. */
	void HandleFlightTimeExpired();

	/** Server only. Cancels the flight time limit timer. */
	void ClearFlightTimer();

	/** Current server world time in seconds (0 if there is no game state yet). */
	double GetServerNow() const;

	/** Charge power in [0,1] based on server time. Needs valid RodData. */
	float ComputeChargeAlpha() const;

	/** Server only. Destroys the active lure, if any. */
	void DestroyActiveLure();

	UPROPERTY(ReplicatedUsing=OnRep_State, VisibleAnywhere, BlueprintReadOnly, Category="Fishing")
	EFishingState State = EFishingState::Idle;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fishing")
	float ChargeStartServerTime = 0.f;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fishing")
	TObjectPtr<ALure> ActiveLure;

	/** Server only. Fires when the lure has been in the air for too long. */
	FTimerHandle FlightTimerHandle;
};
