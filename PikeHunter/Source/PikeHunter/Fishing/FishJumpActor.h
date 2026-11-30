// Pike Hunter - local cosmetic fish jump during fight (not replicated).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FishJumpActor.generated.h"

class UStaticMeshComponent;
class UCatchEffectsComponent;

/**
 * Spawns locally from Multicast_FishJump. Arc over ~0.9 s then Destroy.
 * Uses SM_Fish_<Species> scaled by LengthCm/100.
 */
UCLASS()
class AFishJumpActor : public AActor
{
	GENERATED_BODY()

public:

	AFishJumpActor();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

	/** Configure before or right after spawn. */
	void Configure(FName InSpeciesId, float InLengthCm, float InYawDeg, float InPeakHeightCm,
		UCatchEffectsComponent* InEffects);

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetFishMesh() const { return FishMesh; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetPeakHeightCm() const { return PeakHeightCm; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetLengthCm() const { return LengthCm; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	FName GetSpeciesId() const { return SpeciesId; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	bool IsFinished() const { return bFinished; }

protected:

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> FishMesh;

	FName SpeciesId = NAME_None;
	float LengthCm = 100.f;
	float YawDeg = 0.f;
	float PeakHeightCm = 90.f;
	float Duration = 0.9f;
	float Elapsed = 0.f;
	FVector StartLoc = FVector::ZeroVector;
	bool bFinished = false;
	bool bExitSplashDone = false;

	TWeakObjectPtr<UCatchEffectsComponent> Effects;
};
