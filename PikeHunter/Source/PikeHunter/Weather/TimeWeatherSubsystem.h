// Pike Hunter - world subsystem that owns / finds ATimeWeatherActor.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TimeWeatherSubsystem.generated.h"

class ATimeWeatherActor;
struct FWeatherDef;

/**
 * Spawns ATimeWeatherActor on authoritative lake worlds.
 * Provides a stable API for fishing activity (step 3.3).
 */
UCLASS()
class UTimeWeatherSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	static UTimeWeatherSubsystem* Get(const UWorld* World);

	ATimeWeatherActor* GetActor() const;

	float GetGameHours() const;
	FName GetWeatherId() const;
	const FWeatherDef* GetWeatherDef() const;
	float GetDaylightFactor() const;
	float GetTwilightFactor() const;
	int32 GetDayNumber() const;

private:

	void EnsureActorSpawned(UWorld& World);

	UPROPERTY()
	TObjectPtr<ATimeWeatherActor> CachedActor;
};
