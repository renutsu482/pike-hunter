// Pike Hunter - world subsystem for time / weather.

#include "Weather/TimeWeatherSubsystem.h"
#include "Weather/TimeOfDay.h"
#include "Weather/TimeWeatherActor.h"
#include "Weather/WeatherCatalog.h"
#include "Lake/LakeCatalog.h"
#include "Engine/World.h"
#include "EngineUtils.h"

void UTimeWeatherSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	EnsureActorSpawned(InWorld);
}

void UTimeWeatherSubsystem::EnsureActorSpawned(UWorld& World)
{
	// Only spawn on authority (standalone / listen / dedicated).
	if (World.GetNetMode() == NM_Client)
	{
		return;
	}

	if (!ULakeCatalog::GetCurrent(&World))
	{
		return;
	}

	for (TActorIterator<ATimeWeatherActor> It(&World); It; ++It)
	{
		CachedActor = *It;
		return;
	}

	FActorSpawnParameters Params;
	Params.Name = TEXT("TimeWeather");
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	CachedActor = World.SpawnActor<ATimeWeatherActor>(ATimeWeatherActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (CachedActor)
	{
		UE_LOG(LogPikeWeather, Log, TEXT("Spawned ATimeWeatherActor for lake map %s"), *World.GetMapName());
	}
}

UTimeWeatherSubsystem* UTimeWeatherSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UTimeWeatherSubsystem>() : nullptr;
}

ATimeWeatherActor* UTimeWeatherSubsystem::GetActor() const
{
	if (CachedActor)
	{
		return CachedActor;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	for (TActorIterator<ATimeWeatherActor> It(World); It; ++It)
	{
		const_cast<UTimeWeatherSubsystem*>(this)->CachedActor = *It;
		return CachedActor;
	}
	return nullptr;
}

float UTimeWeatherSubsystem::GetGameHours() const
{
	if (const ATimeWeatherActor* Actor = GetActor())
	{
		return Actor->GetGameHours();
	}
	return 12.f;
}

FName UTimeWeatherSubsystem::GetWeatherId() const
{
	if (const ATimeWeatherActor* Actor = GetActor())
	{
		return Actor->GetWeatherId();
	}
	return FName(TEXT("clear"));
}

const FWeatherDef* UTimeWeatherSubsystem::GetWeatherDef() const
{
	if (const ATimeWeatherActor* Actor = GetActor())
	{
		return Actor->GetWeatherDef();
	}

	const UWeatherCatalog* Catalog = UWeatherCatalog::Get();
	return Catalog ? Catalog->Find(FName(TEXT("clear"))) : nullptr;
}

float UTimeWeatherSubsystem::GetDaylightFactor() const
{
	if (const ATimeWeatherActor* Actor = GetActor())
	{
		return Actor->GetDaylightFactor();
	}
	return FTimeOfDay::DaylightFactor(12.f);
}

float UTimeWeatherSubsystem::GetTwilightFactor() const
{
	if (const ATimeWeatherActor* Actor = GetActor())
	{
		return Actor->GetTwilightFactor();
	}
	return FTimeOfDay::TwilightFactor(12.f);
}

int32 UTimeWeatherSubsystem::GetDayNumber() const
{
	if (const ATimeWeatherActor* Actor = GetActor())
	{
		return Actor->GetDayNumber();
	}
	return 1;
}
