// Pike Hunter - server-authoritative fishing component (charge, cast, reel in).

#include "Fishing/FishingComponent.h"
#include "Fishing/FishingRodData.h"
#include "Fishing/Lure.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarFishingAutoTest(
	TEXT("pike.fishing.autotest"),
	0,
	TEXT("0=off, 1=auto cast then stop after first escape, 2=auto cast and auto hook on bite"),
	ECVF_Default);
#endif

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

void UFishingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearFlightTimer();
	ClearBiteTimers();
#if !UE_BUILD_SHIPPING
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoTestReleaseTimerHandle);
		World->GetTimerManager().ClearTimer(AutoTestHookTimerHandle);
	}
#endif
	Super::EndPlay(EndPlayReason);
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
	if (State == EFishingState::FishBiting)
	{
		if (const UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(BiteWindowTimerHandle);
		}

		if (ActiveLure)
		{
			ActiveLure->SetBiting(false);
		}

		const double ReactionSeconds = GetServerNow() - BiteStartServerTime;
		State = EFishingState::Hooked;
		UE_LOG(LogPikeFishing, Log, TEXT("Hook set: reaction time %.2f s"), ReactionSeconds);
		return;
	}

	if (State == EFishingState::Hooked)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("Fish released (fight is not implemented yet)"));
		ClearFlightTimer();
		ClearBiteTimers();
		DestroyActiveLure();
		State = EFishingState::Idle;
		return;
	}

	ClearFlightTimer();
	ClearBiteTimers();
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
		ScheduleBite();
	}
}

void UFishingComponent::ScheduleBite()
{
	if (!RodData)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("ScheduleBite: RodData is missing."));
		return;
	}

	if (!ActiveLure)
	{
		return;
	}

	float MinWait = RodData->MinBiteWaitSeconds;
	float MaxWait = RodData->MaxBiteWaitSeconds;
	if (MaxWait < MinWait)
	{
		MaxWait = MinWait;
	}

	const float WaitSeconds = FMath::FRandRange(MinWait, MaxWait);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BiteWaitTimerHandle, this, &UFishingComponent::HandleBiteStart, WaitSeconds, false);
	}

	UE_LOG(LogPikeFishing, Log, TEXT("Bite scheduled in %.1f s"), WaitSeconds);
}

void UFishingComponent::HandleBiteStart()
{
	if (State != EFishingState::LureInWater || !ActiveLure || !RodData)
	{
		return;
	}

	State = EFishingState::FishBiting;
	ActiveLure->SetBiting(true);
	BiteStartServerTime = GetServerNow();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BiteWindowTimerHandle, this, &UFishingComponent::HandleBiteWindowExpired, RodData->BiteWindowSeconds, false);
	}

	UE_LOG(LogPikeFishing, Log, TEXT("Bite: fish is biting, window %.1f s"), RodData->BiteWindowSeconds);
}

void UFishingComponent::HandleBiteWindowExpired()
{
	if (State != EFishingState::FishBiting)
	{
		return;
	}

	if (!ActiveLure)
	{
		State = EFishingState::Idle;
		return;
	}

	const float WindowSeconds = RodData ? RodData->BiteWindowSeconds : 0.f;
	ActiveLure->SetBiting(false);
	State = EFishingState::LureInWater;
	UE_LOG(LogPikeFishing, Log, TEXT("Fish escaped: no reaction within %.1f s"), WindowSeconds);

#if !UE_BUILD_SHIPPING
	if (!bAutoTestFinished && CVarFishingAutoTest.GetValueOnGameThread() == 1)
	{
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	}
#endif

	ScheduleBite();
}

void UFishingComponent::HandleFlightTimeExpired()
{
	if (State != EFishingState::LureInFlight)
	{
		return;
	}

	UE_LOG(LogPikeFishing, Warning, TEXT("Lure did not land within %.1f seconds, reeling it in automatically."), RodData ? RodData->MaxLureFlightTimeSeconds : 0.f);
	ClearBiteTimers();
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

void UFishingComponent::ClearBiteTimers()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BiteWaitTimerHandle);
		World->GetTimerManager().ClearTimer(BiteWindowTimerHandle);
	}
}

void UFishingComponent::DestroyActiveLure()
{
	ClearBiteTimers();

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

#if !UE_BUILD_SHIPPING
void UFishingComponent::AutoTest_ReleaseCast()
{
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: releasing cast"));
	Server_ReleaseCast_Implementation();
}

void UFishingComponent::AutoTest_Hook()
{
	if (State != EFishingState::FishBiting)
	{
		return;
	}

	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: setting hook"));
	Server_ReelIn_Implementation();
}
#endif

void UFishingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if !UE_BUILD_SHIPPING
	APawn* OwnerPawn = Cast<APawn>(GetOwner());

	if (OwnerPawn && OwnerPawn->HasAuthority() && OwnerPawn->IsPlayerControlled() && !bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode > 0)
		{
			UWorld* World = GetWorld();
			const double WorldTime = World ? World->GetTimeSeconds() : 0.0;

			if (State == EFishingState::Idle && WorldTime >= 2.0 && !bAutoTestCastQueued)
			{
				bAutoTestCastQueued = true;
				UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: starting charge"));
				Server_StartCharge_Implementation();

				const float ReleaseDelay = (RodData ? RodData->ChargeTimeSeconds : 1.5f) + 0.1f;
				if (World)
				{
					World->GetTimerManager().SetTimer(AutoTestReleaseTimerHandle, this, &UFishingComponent::AutoTest_ReleaseCast, ReleaseDelay, false);
				}
			}

			if (AutoTestMode == 2 && State == EFishingState::FishBiting && !bAutoTestHookQueued)
			{
				bAutoTestHookQueued = true;
				UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: bite seen, hooking in 0.3 s"));
				if (World)
				{
					World->GetTimerManager().SetTimer(AutoTestHookTimerHandle, this, &UFishingComponent::AutoTest_Hook, 0.3f, false);
				}
			}

			if (State == EFishingState::Hooked)
			{
				bAutoTestFinished = true;
				UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
			}
		}
	}

	// Temporary on-screen readout, to be replaced by real UI.
	if (OwnerPawn && OwnerPawn->IsLocallyControlled() && GEngine)
	{
		if (State == EFishingState::Charging)
		{
			const float PowerPercent = ComputeChargeAlpha() * 100.f;
			GEngine->AddOnScreenDebugMessage(1001, 0.f, FColor::Yellow, FString::Printf(TEXT("Cast power: %.0f%%"), PowerPercent));
		}

		if (State == EFishingState::FishBiting)
		{
			GEngine->AddOnScreenDebugMessage(1002, 0.f, FColor::Red, TEXT("BITE! Press R / Face Button Left"));
		}

		if (State == EFishingState::Hooked)
		{
			GEngine->AddOnScreenDebugMessage(1003, 0.f, FColor::Green, TEXT("Hooked! (fight comes in step 1.5)"));
		}
	}
#endif
}
