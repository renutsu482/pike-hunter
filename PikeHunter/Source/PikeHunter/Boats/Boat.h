// Pike Hunter - replicated boat actor (server sim + cosmetic mesh).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Boats/BoatSim.h"
#include "Boat.generated.h"

class APawn;
class UStaticMeshComponent;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeBoat, Log, All);

/**
 * Server-authoritative boat. Movement uses FBoatSim; mesh roll/bob is cosmetic only.
 * Mesh tries /Game/Boats/SM_Rowboat, else Engine cube scaled to ~4.2 x 1.5 x 0.5 m.
 */
UCLASS()
class ABoat : public AActor
{
	GENERATED_BODY()

public:

	ABoat();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boat")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Matches EquipmentCatalog / BoatCatalog id (e.g. boat_rowboat). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Boat")
	FName BoatId = NAME_None;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Boat")
	TObjectPtr<APawn> RiderPawn;

	/** Signed speed cm/s (replicated for HUD). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Boat")
	float Speed = 0.f;

	/** Server: apply rider input (-1..1). */
	void SetDriverInput(float InThrottle, float InSteer);

	/** Server: assign boat type and refresh mesh scale from catalog. */
	void ConfigureBoat(FName InBoatId);

	/** Server sim state (not replicated; actor transform + Speed are). */
	FBoatSimState& GetSimStateMutable() { return SimState; }
	const FBoatSimState& GetSimState() const { return SimState; }

	/** Sync actor transform from SimState + water Z (server). */
	void ApplySimToActor();

	/** World water surface Z, or -10 if no AFishingWater. */
	static float ResolveWaterSurfaceZ(const UWorld* World, const FVector& NearLocation);

	/** True when XY is over water (ground Z < water Z - 25 cm). */
	static bool IsWaterAt(
		const UWorld* World,
		const FVector2D& PosXY,
		float WaterSurfaceZ,
		const AActor* IgnoreActor = nullptr);

	/**
	 * Server: run one simulation step (also used by autotests to advance without waiting on world tick).
	 */
	void ServerSimulate(float DeltaSeconds);

	UFUNCTION(BlueprintPure, Category="Boat")
	float GetAbsSpeed() const { return FMath::Abs(Speed); }

protected:

	void LoadOrFallbackMesh();
	const FBoatDef* ResolveDef() const;

	FBoatSimState SimState;
	float ThrottleInput = 0.f;
	float SteerInput = 0.f;
	float BobPhase = 0.f;
	bool bUsingFallbackCube = false;
};
