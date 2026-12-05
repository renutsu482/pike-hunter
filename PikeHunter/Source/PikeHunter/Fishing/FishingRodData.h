// Pike Hunter - data asset describing a fishing rod's casting behavior.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "FishingRodData.generated.h"

class ALure;

/**
 * Data-driven fishing rod settings. Create instances in the editor
 * (Miscellaneous > Data Asset > FishingRodData) and assign to UFishingComponent::RodData.
 */
UCLASS(BlueprintType)
class UFishingRodData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	/** Seconds of holding the cast input needed to reach full power. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting", meta=(ClampMin="0.01"))
	float ChargeTimeSeconds = 1.5f;

	/** Lure launch speed at zero power (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting", meta=(ClampMin="0.0"))
	float MinCastSpeed = 900.f;

	/** Lure launch speed at full power (cm/s). ~2900 ≈ 50–70 m at ~24° launch pitch. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting", meta=(ClampMin="0.0"))
	float MaxCastSpeed = 2900.f;

	/** Extra upward angle (degrees) added on top of the aim direction. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting")
	float CastPitchOffsetDegrees = 12.f;

	/** Gravity scale applied to the lure while flying. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting")
	float LureGravityScale = 1.f;

	/** If the lure does not land on the ground or reach water within this time, it is reeled in automatically (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting", meta=(ClampMin="0.5"))
	float MaxLureFlightTimeSeconds = 7.5f;

	/** Distance in front of the view location where the lure spawns (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting")
	float LureSpawnForwardOffset = 80.f;

	/** Lure actor class to spawn on cast. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Casting")
	TSubclassOf<ALure> LureClass;

	// Bite timing. Later these move to fish-species / lake DataAssets.
	/** Minimum seconds to wait after the lure enters water before a bite. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite", meta=(ClampMin="0.5"))
	float MinBiteWaitSeconds = 4.f;

	/** Maximum seconds to wait after the lure enters water before a bite. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite", meta=(ClampMin="0.5"))
	float MaxBiteWaitSeconds = 12.f;

	/** How long the player has to reel and set the hook after a bite starts (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite", meta=(ClampMin="0.2"))
	float BiteWindowSeconds = 1.5f;

	/** No bite can fire sooner than this after the lure enters water (settle time). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite", meta=(ClampMin="0.0"))
	float BiteSettleSeconds = 3.5f;

	/** Depth below which the spot is too shallow for any bite (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite|Shore", meta=(ClampMin="1.0"))
	float BiteTooShallowDepthCm = 50.f;

	/** Depth below which wait is stretched and only small species bite (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite|Shore", meta=(ClampMin="1.0"))
	float BiteShallowDepthCm = 120.f;

	/** Shore distance below which wait is stretched and only small species bite (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite|Shore", meta=(ClampMin="1.0"))
	float BiteNearShoreDistCm = 400.f;

	/** While retrieving near shore, stretch an active bite timer below this distance (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite|Shore", meta=(ClampMin="1.0"))
	float BiteRetrieveShoreDistCm = 300.f;

	/** Wait multiplier when near shore / shallow (but not too shallow). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite|Shore", meta=(ClampMin="1.0"))
	float BiteNearShoreWaitMult = 3.f;

	/** Species with (Min+Max)/2 length above this are excluded near shore (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite|Shore", meta=(ClampMin="1.0"))
	float BiteShoreMaxAvgLengthCm = 40.f;

	/** How far to probe for the nearest shoreline when scoring a cast (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Bite|Shore", meta=(ClampMin="100.0"))
	float ShoreProbeMaxCm = 1200.f;

	// Fight. Intentionally MaxDragKg > LineBreakKg so overtight drag can snap the line.
	/** Line breaks when tension stays above the break threshold for BreakTimeSeconds. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.1"))
	float LineBreakKg = 10.f;

	/** Maximum drag force at DragSetting=1 (kg). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.1"))
	float MaxDragKg = 12.f;

	/** Extra load applied while the reel button is held (kg). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float ReelPowerKg = 6.f;

	/** How fast line is recovered while reeling under a controllable load (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float ReelSpeedCmPerSec = 180.f;

	/** Max line payout speed when load exceeds drag (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float SlipSpeedMaxCmPerSec = 700.f;

	/** Hard cap on line length; reaching it loses the fish (cm). Tuned so a passive fight can pay out before the fish exhausts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="100.0"))
	float MaxLineLengthCm = 10000.f;

	/** Distance at which an exhausted fish can be landed (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="1.0"))
	float LandDistanceCm = 350.f;

	/** Drag setting change per DragUp / DragDown press (0..1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.01", ClampMax="1.0"))
	float DragStep = 0.1f;

	/** Drag setting when a fight starts (0..1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0", ClampMax="1.0"))
	float InitialDrag = 0.55f;

	/** Tension (Load / LineBreakKg) above which the break timer runs. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float BreakTensionThreshold = 0.9f;

	/** Seconds of sustained high tension before the line snaps. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.05"))
	float BreakTimeSeconds = 0.6f;

	/** Tension below which the line is considered slack. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.0"))
	float SlackTensionThreshold = 0.05f;

	/** Seconds of slack during a run/headshake before the fish throws the hook. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.05"))
	float SlackTimeSeconds = 2.5f;

	/** How long Landed / LineBroken / FishLost stay on screen before returning to Idle. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Fight", meta=(ClampMin="0.1"))
	float EndStateDisplaySeconds = 2.5f;
};
