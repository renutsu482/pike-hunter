// Pike Hunter - server-authoritative fishing component (charge, cast, reel in).

#include "Fishing/FishingComponent.h"
#include "Fishing/FishingRodData.h"
#include "Fishing/Lure.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"

UFishingComponent::UFishingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UFishingComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UFishingComponent, State);
	DOREPLIFETIME(UFishingComponent, ChargeStartServerTime);
	DOREPLIFETIME(UFishingComponent, ActiveLure);
}

// ---------------------------------------------------------------------------
// Local API (called from input). Only forwards to the server, no power data is sent.
// ---------------------------------------------------------------------------

void UFishingComponent::StartCharge()
{
	Server_StartCharge();
}

void UFishingComponent::ReleaseCast()
{
	Server_ReleaseCast();
}

void UFishingComponent::ReelIn()
{
	Server_ReelIn();
}

// ---------------------------------------------------------------------------
// Server logic
// ---------------------------------------------------------------------------

void UFishingComponent::Server_StartCharge_Implementation()
{
	// A lure resting on the ground is simply picked up, so the player can cast again without reeling in.
	// A lure floating in water must be reeled in first (fishing flow).
	if (State == EFishingState::LureLanded)
	{
		DestroyActiveLure();
		State = EFishingState::Idle;
	}

	if (State != EFishingState::Idle)
	{
		return;
	}

	ChargeStartServerTime = static_cast<float>(GetServerNow());
	State = EFishingState::Charging;
	UE_LOG(LogPikeFishing, Verbose, TEXT("Charge started at server time %.3f"), ChargeStartServerTime);
}

void UFishingComponent::Server_ReleaseCast_Implementation()
{
	if (State != EFishingState::Charging)
	{
		return;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	UWorld* World = GetWorld();

	if (!OwnerPawn || !World || !RodData || !RodData->LureClass)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("Cannot cast: owner pawn, world, RodData or RodData->LureClass is missing on '%s'."), *GetNameSafe(GetOwner()));
		State = EFishingState::Idle;
		return;
	}

	// Power is computed from server time only. The client never sends it.
	const float ChargeAlpha = ComputeChargeAlpha();
	const float CastSpeed = FMath::Lerp(RodData->MinCastSpeed, RodData->MaxCastSpeed, ChargeAlpha);

	FRotator AimRotation = OwnerPawn->GetBaseAimRotation();
	AimRotation.Pitch += RodData->CastPitchOffsetDegrees;
	const FVector AimDirection = AimRotation.Vector();
	const FVector SpawnLocation = OwnerPawn->GetPawnViewLocation() + AimDirection * RodData->LureSpawnForwardOffset;

	// A new cast always removes the previous lure first.
	DestroyActiveLure();

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = OwnerPawn;
	SpawnParams.Instigator = OwnerPawn;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ALure* NewLure = World->SpawnActor<ALure>(RodData->LureClass, SpawnLocation, AimRotation, SpawnParams);
	if (!NewLure)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("Failed to spawn lure of class '%s'."), *GetNameSafe(RodData->LureClass));
		State = EFishingState::Idle;
		return;
	}

	NewLure->OnLureLanded.AddDynamic(this, &UFishingComponent::HandleLureLanded);
	NewLure->OnLureEnteredWater.AddDynamic(this, &UFishingComponent::HandleLureEnteredWater);
	NewLure->Launch(AimDirection * CastSpeed, RodData->LureGravityScale, OwnerPawn);

	ActiveLure = NewLure;
	State = EFishingState::LureInFlight;

	// If the lure does not land or reach water in time, it is picked up automatically.
	World->GetTimerManager().SetTimer(FlightTimerHandle, this, &UFishingComponent::HandleFlightTimeExpired, RodData->MaxLureFlightTimeSeconds, false);

	UE_LOG(LogPikeFishing, Log, TEXT("Cast: power %.2f, speed %.0f cm/s"), ChargeAlpha, CastSpeed);

	// The lure can already be in water at spawn (before the delegate was bound), so handle that case here.
	if (NewLure->bInWater)
	{
		HandleLureEnteredWater();
	}
}

void UFishingComponent::Server_ReelIn_Implementation()
{
	// Works for every state that holds a lure (in flight, on the ground, in water).
	ClearFlightTimer();
	DestroyActiveLure();
	State = EFishingState::Idle;
}

void UFishingComponent::HandleLureLanded()
{
	if (State == EFishingState::LureInFlight)
	{
		ClearFlightTimer();
		State = EFishingState::LureLanded;
	}
}

void UFishingComponent::HandleLureEnteredWater()
{
	if (State == EFishingState::LureInFlight)
	{
		ClearFlightTimer();
		State = EFishingState::LureInWater;
	}
}

void UFishingComponent::HandleFlightTimeExpired()
{
	if (State != EFishingState::LureInFlight)
	{
		return;
	}

	UE_LOG(LogPikeFishing, Warning, TEXT("Lure did not land within %.1f seconds, reeling it in automatically."), RodData ? RodData->MaxLureFlightTimeSeconds : 0.f);
	DestroyActiveLure();
	State = EFishingState::Idle;
}

void UFishingComponent::ClearFlightTimer()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FlightTimerHandle);
	}
}

void UFishingComponent::DestroyActiveLure()
{
	if (ActiveLure)
	{
		ActiveLure->OnLureLanded.RemoveDynamic(this, &UFishingComponent::HandleLureLanded);
		ActiveLure->OnLureEnteredWater.RemoveDynamic(this, &UFishingComponent::HandleLureEnteredWater);
		ActiveLure->Destroy();
		ActiveLure = nullptr;
	}
}

// ---------------------------------------------------------------------------
// Shared helpers
// ---------------------------------------------------------------------------

double UFishingComponent::GetServerNow() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	return GameState ? GameState->GetServerWorldTimeSeconds() : 0.0;
}

float UFishingComponent::ComputeChargeAlpha() const
{
	if (!RodData || RodData->ChargeTimeSeconds <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}

	const double Elapsed = GetServerNow() - static_cast<double>(ChargeStartServerTime);
	return FMath::Clamp(static_cast<float>(Elapsed / RodData->ChargeTimeSeconds), 0.f, 1.f);
}

void UFishingComponent::OnRep_State()
{
	UE_LOG(LogPikeFishing, Verbose, TEXT("Fishing state replicated: %s"), *UEnum::GetValueAsString(State));
}

void UFishingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if !UE_BUILD_SHIPPING
	// Temporary on-screen power readout, to be replaced by real UI.
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (State == EFishingState::Charging && OwnerPawn && OwnerPawn->IsLocallyControlled() && GEngine)
	{
		const float PowerPercent = ComputeChargeAlpha() * 100.f;
		GEngine->AddOnScreenDebugMessage(1001, 0.f, FColor::Yellow, FString::Printf(TEXT("Cast power: %.0f%%"), PowerPercent));
	}
#endif
}
