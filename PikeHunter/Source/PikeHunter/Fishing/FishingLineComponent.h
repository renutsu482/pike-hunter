// Pike Hunter - local-only fishing line visual (rod tip → lure).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FishingLineComponent.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * Draws a thin sagging line from the active rod tip to the lure.
 * Computed locally on every client; no new replicated fields.
 */
UCLASS(ClassGroup=(Fishing), meta=(BlueprintSpawnableComponent))
class UFishingLineComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UFishingLineComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintPure, Category="Visuals")
	bool IsLineVisible() const { return bLineVisible; }

	UFUNCTION(BlueprintPure, Category="Visuals")
	int32 GetSegmentCount() const { return SegmentCount; }

	/** World position of the first segment start (rod tip), or Zero if hidden. */
	UFUNCTION(BlueprintPure, Category="Visuals")
	FVector GetTipWorldLocation() const { return CachedTipLocation; }

	/** World position of the last segment end (lure), or Zero if hidden. */
	UFUNCTION(BlueprintPure, Category="Visuals")
	FVector GetLureAttachWorldLocation() const { return CachedLureLocation; }

	/**
	 * Where the line crosses the water surface (tip above, lure below), or false if none.
	 * Local visual helper only — not replicated.
	 */
	UFUNCTION(BlueprintPure, Category="Visuals")
	bool GetWaterSurfaceEntry(FVector& OutEntry) const;

	UFUNCTION(BlueprintPure, Category="Visuals")
	UInstancedStaticMeshComponent* GetLineMesh() const { return LineISM; }

	/** Cosmetic slack after a fish jump (does not affect sim). */
	void SetVisualSlack(float InSlack01, float DurationSec);

	/** Last computed polyline points (tip → lure), world space. Empty when hidden. */
	const TArray<FVector>& GetLastLinePoints() const { return LastLinePoints; }

	/**
	 * Autotest / debug: rebuild geometry from tip→lure with clipping (does not require fishing state).
	 */
	void ForceUpdateLineForTest(const FVector& Tip, const FVector& Lure, float CurveTension = 0.12f);

protected:

	void EnsureLineMesh();
	bool ResolveEndpoints(FVector& OutTip, FVector& OutLure, float& OutCurveTension, float& OutColorTension) const;
	void UpdateLineGeometry(const FVector& Tip, const FVector& Lure, float CurveTension, float ColorTension);
	void ApplyWorldClipping(TArray<FVector>& Points);
	void SetLineHidden();
	void ApplyTensionColor(float ColorTension);

	UPROPERTY(VisibleAnywhere, Category="Visuals")
	TObjectPtr<UInstancedStaticMeshComponent> LineISM;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> LineColorMID;

	/** Number of cylinder segments between tip and lure. */
	UPROPERTY(EditAnywhere, Category="Visuals", meta=(ClampMin="1", ClampMax="64"))
	int32 SegmentCount = 16;

	/**
	 * Apparent line thickness in screen pixels (converted to world radius per segment).
	 * Legacy fixed LineRadiusCm=0.12 was <1 px at cast distance — line looked invisible.
	 */
	UPROPERTY(EditAnywhere, Category="Visuals", meta=(ClampMin="0.3", ClampMax="6.0"))
	float LineThicknessPx = 0.9f;

	/** Sag = Distance * SagFactor * (1 - Tension). */
	UPROPERTY(EditAnywhere, Category="Visuals", meta=(ClampMin="0.0"))
	float SagFactor = 0.06f;

	bool bLineVisible = false;
	FVector CachedTipLocation = FVector::ZeroVector;
	FVector CachedLureLocation = FVector::ZeroVector;
	float VisualSlack01 = 0.f;
	float VisualSlackTimeLeft = 0.f;

	/** Local line-entry drip cooldown while lure is moving. */
	float LineEntryRippleCooldown = 0.f;
	FVector PrevLureLocForEntry = FVector::ZeroVector;
	bool bHasPrevLureLocForEntry = false;

	TArray<FVector> LastLinePoints;
	int32 ClipFrameCounter = 0;
};
