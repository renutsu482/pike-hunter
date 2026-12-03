// Pike Hunter - replicated visual for a landed fish (no gameplay effect).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FishVisual.generated.h"

class UStaticMeshComponent;

/**
 * Server-spawned catch prop. SpeciesId / LengthCm replicate; mesh and scale apply on OnRep.
 * Flop is local-only visual. Release slides toward water then destroys.
 */
UCLASS()
class AFishVisual : public AActor
{
	GENERATED_BODY()

public:

	AFishVisual();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: set species/length before or right after spawn (triggers mesh apply). */
	void Configure(FName InSpeciesId, float InLengthCm);

	/** Server: slide toward water, shrink, then Destroy (release decision). */
	void BeginReleaseAndDestroy();

	UFUNCTION(BlueprintPure, Category="Visuals")
	FName GetSpeciesId() const { return SpeciesId; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetLengthCm() const { return LengthCm; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetFishMesh() const { return FishMesh; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	bool IsReleasing() const { return bReleasing; }

	/** Build /Game/Fishing/Visuals/SM_Fish_<CapitalizedId> path. */
	static FString MakeFishMeshPath(FName InSpeciesId);

protected:

	UFUNCTION()
	void OnRep_SpeciesId();

	UFUNCTION()
	void OnRep_LengthCm();

	void ApplyMeshAndScale();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> FishMesh;

	UPROPERTY(ReplicatedUsing=OnRep_SpeciesId, VisibleAnywhere, BlueprintReadOnly, Category="Visuals")
	FName SpeciesId = NAME_None;

	UPROPERTY(ReplicatedUsing=OnRep_LengthCm, VisibleAnywhere, BlueprintReadOnly, Category="Visuals")
	float LengthCm = 100.f;

	/** Base rotation before flop (includes resting Roll ~90). */
	FRotator RestRotation = FRotator::ZeroRotator;

	float FlopTime = 0.f;
	float FlopAmplitudeDeg = 8.f;
	float SwimWiggleTime = 0.f;

	bool bReleasing = false;
	float ReleaseElapsed = 0.f;
	FVector ReleaseStart = FVector::ZeroVector;
	FVector ReleaseEnd = FVector::ZeroVector;
	static constexpr float ReleaseDuration = 0.8f;
};
