// Pike Hunter - shared fishing types.

#pragma once

#include "CoreMinimal.h"
#include "Competition/CatchValidator.h"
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
	/** Fish brought close enough and exhausted (legacy; CatchScreen is used instead). */
	Landed,
	/** Line snapped under sustained high tension. */
	LineBroken,
	/** Fish threw the hook (slack) or ran out the line. */
	FishLost,
	/** Fish landed; player chooses Sell, Trophy, or Release. */
	CatchScreen
};

/** Fish behavior phases during a fight. */
UENUM(BlueprintType)
enum class EFishPhase : uint8
{
	Resting,
	Running,
	HeadShake
};

/** Size-based rarity for a caught fish. */
UENUM(BlueprintType)
enum class EFishRarity : uint8
{
	Common,
	Uncommon,
	Rare,
	Legendary
};

/** Cosmetic catch-action FX kinds (multicast, unreliable). */
UENUM(BlueprintType)
enum class ECatchActionFx : uint8
{
	BiteStart,
	HookSuccess,
	LandSplash,
	LossEscaped,
	LossSnapped
};

/** Why a fight ended in LineBroken / FishLost (HUD message). */
UENUM(BlueprintType)
enum class ELossReason : uint8
{
	/** Tension snapped the line (default LineBroken). */
	LineSnapped UMETA(DisplayName = "Line Snapped"),
	/** Toothy fish bit through the leader. */
	BiteOff UMETA(DisplayName = "Bite Off"),
	/** Slack during a surge threw the hook. */
	FishThrewHook UMETA(DisplayName = "Fish Threw Hook")
};

/** Snapshot of a landed fish shown on the catch screen (also persisted in trophies). */
USTRUCT(BlueprintType)
struct FCaughtFish
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Catch")
	FText SpeciesName;

	/** Matches UFishData::SpeciesId (pike / perch / zander). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Catch")
	FName SpeciesId = NAME_None;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Catch")
	float LengthCm = 0.f;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Catch")
	float WeightKg = 0.f;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Catch")
	EFishRarity Rarity = EFishRarity::Common;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Catch")
	float FightSeconds = 0.f;

	/** Normalized size roll used for length / rarity / pull scale (0..1). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Catch")
	float SizeAlpha = 0.f;

	/** True when this is the first catch of this SpeciesId on the profile. */
	UPROPERTY(BlueprintReadOnly, Category="Catch")
	bool bFirstOfSpecies = false;

	/** True when LengthCm beats BestLengthBySpecies for this SpeciesId. */
	UPROPERTY(BlueprintReadOnly, Category="Catch")
	bool bPersonalBest = false;

	/**
	 * Host catch-validator result for this session catch (not saved).
	 * Defaults true so hand-built autotest catches still update records;
	 * BuildLastCatch overwrites from FCatchValidator.
	 */
	UPROPERTY(BlueprintReadOnly, Category="Catch")
	bool bVerified = true;

	/** Runtime-only validation enum (not UPROPERTY / not saved / not replicated). */
	ECatchValidation ValidationResult = ECatchValidation::Ok;
};
