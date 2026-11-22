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
	NewLure->Launch(AimDirection * CastSpeed, RodData->LureGravityScale, OwnerPawn);

	ActiveLure = NewLure;
	State = EFishingState::LureInFlight;

	UE_LOG(LogPikeFishing, Log, TEXT("Cast: power %.2f, speed %.0f cm/s"), ChargeAlpha, CastSpeed);
}

void UFishingComponent::Server_ReelIn_Implementation()
{
	DestroyActiveLure();
	State = EFishingState::Idle;
}

void UFishingComponent::HandleLureLanded()
{
	if (State == EFishingState::LureInFlight)
	{
		State = EFishingState::LureLanded;
	}
}

void UFishingComponent::DestroyActiveLure()
{
	if (ActiveLure)
	{
		ActiveLure->OnLureLanded.RemoveDynamic(this, &UFishingComponent::HandleLureLanded);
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
