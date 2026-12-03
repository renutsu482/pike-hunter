// Pike Hunter - local-only fish approach / inspect / strike / shake (not replicated).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FishApproachVisual.generated.h"

class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EFishApproachPhase : uint8
{
	Approach = 0,
	Inspect,
	Strike,
	Shake,
	Leave,
	Done
};

/**
 * Temporary underwater fish for the bite lead-in. Spawns only on the local machine.
 * Phases: Approach → Inspect → Strike → Shake (or Leave if the bite never comes).
 */
UCLASS()
class AFishApproachVisual : public AActor
{
	GENERATED_BODY()

public:

	AFishApproachVisual();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

	/** Configure mesh/scale and start Approach toward the lure. */
	void BeginApproach(FName InSpeciesId, float InLengthCm, const FVector& InLureLocation);

	/** Switch mesh/scale when the real bite species/size is known (crossfade-style snap). */
	void ApplySpecies(FName InSpeciesId, float InLengthCm);

	/** Advance to Strike (then Shake). Call when the server starts FishBiting. */
	void NotifyBiteStart();

	/** Abort: turn away and swim off (no bite). */
	void NotifyBiteMissed();

	/** Fight hold: stay near lure, thrash by tension. */
	void BeginFightHold(const FVector& InLureLocation);

	void SetLureLocation(const FVector& InLureLocation);
	void SetFightMotion(float Tension01, float FishSide);

	/** Stage shots / autotest: jump to a phase with optional elapsed. */
	void ForcePhase(EFishApproachPhase InPhase, float ElapsedInPhase = 0.f);

	UFUNCTION(BlueprintPure, Category="Visuals")
	EFishApproachPhase GetPhase() const { return Phase; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	UStaticMeshComponent* GetFishMesh() const { return FishMesh; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	FName GetSpeciesId() const { return SpeciesId; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetLengthCm() const { return LengthCm; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	bool IsFinished() const { return Phase == EFishApproachPhase::Done; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	bool IsInFightHold() const { return bFightHold; }

protected:

	void ApplyMeshAndScale();
	void AdvancePhase(EFishApproachPhase Next);
	FVector ComputeApproachLocation(float Alpha) const;
	FVector ComputeInspectLocation(float Alpha) const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> FishMesh;

	FName SpeciesId = FName(TEXT("perch"));
	float LengthCm = 35.f;

	EFishApproachPhase Phase = EFishApproachPhase::Approach;
	float PhaseElapsed = 0.f;
	float WiggleTime = 0.f;
	float Speed01 = 0.45f;

	FVector LureLocation = FVector::ZeroVector;
	FVector ApproachStart = FVector::ZeroVector;
	FVector ApproachControl = FVector::ZeroVector;
	float ApproachYaw = 0.f;
	float HeadPitchExtra = 0.f;

	bool bFightHold = false;
	float FightTension = 0.f;
	float FightSide = 1.f;

	static constexpr float ApproachDuration = 3.2f;
	static constexpr float InspectDuration = 1.0f;
	static constexpr float StrikeDuration = 0.35f;
	static constexpr float ShakeDuration = 0.7f;
	static constexpr float LeaveDuration = 1.6f;
};
