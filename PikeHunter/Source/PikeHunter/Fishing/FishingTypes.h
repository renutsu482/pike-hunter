// Pike Hunter - shared fishing types.

#pragma once

#include "CoreMinimal.h"
#include "Logging/LogMacros.h"
#include "FishingTypes.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogPikeFishing, Log, All);

/** High level state of the fishing loop. Replicated from server to clients. */
UENUM(BlueprintType)
enum class EFishingState : uint8
{
	/** Nothing happening, ready to charge a cast. */
	Idle,
	/** Player is holding the cast input, power is building up. */
	Charging,
	/** Lure was thrown and is flying. */
	LureInFlight,
	/** Lure came to rest (ground or water surface). */
	LureLanded,
	/** Lure is floating on a water surface. */
	LureInWater,
	/** A fish is biting; the player has a short reaction window to set the hook. */
	FishBiting,
	/** Hook is set; kept for compatibility. Fight uses Fighting. */
	Hooked,
	/** Active fight: tension, drag, stamina. */
	Fighting,
	/** Fish brought close enough and exhausted. */
	Landed,
	/** Line snapped under sustained high tension. */
	LineBroken,
	/** Fish threw the hook (slack) or ran out the line. */
	FishLost
};

/** Fish behavior phases during a fight. */
UENUM(BlueprintType)
enum class EFishPhase : uint8
{
	Resting,
	Running,
	HeadShake
};
