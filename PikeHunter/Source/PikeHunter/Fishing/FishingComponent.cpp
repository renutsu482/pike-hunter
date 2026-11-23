// Pike Hunter - server-authoritative fishing component (cast, bite, fight, catch).

#include "Fishing/FishingComponent.h"
#include "Fishing/CatchScreenWidget.h"
#include "Fishing/FishData.h"
#include "Fishing/FishingHUDWidget.h"
#include "Fishing/FishingRodData.h"
#include "Fishing/Lure.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Net/UnrealNetwork.h"

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarFishingAutoTest(
	TEXT("pike.fishing.autotest"),
	0,
	TEXT("0=off, 1=escape, 2=hook then DONE, 3=good fight bot Keep, 4=passive FishLost, 5=hard LineBroken, 6=good fight bot Release"),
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
	DOREPLIFETIME(UFishingComponent, FightTension);
	DOREPLIFETIME(UFishingComponent, FightStamina);
	DOREPLIFETIME(UFishingComponent, FightDistanceAlpha);
	DOREPLIFETIME(UFishingComponent, DragSetting);
	DOREPLIFETIME(UFishingComponent, FightPhase);
	DOREPLIFETIME(UFishingComponent, bReelHeld);
	DOREPLIFETIME(UFishingComponent, LastCatch);
	DOREPLIFETIME(UFishingComponent, KeptCount);
	DOREPLIFETIME(UFishingComponent, BestLengthCm);
}

void UFishingComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!FApp::CanEverRender())
	{
		return;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !OwnerPawn->IsLocallyControlled())
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController());
	if (!PC)
	{
		return;
	}

	FightHUD = CreateWidget<UFishingHUDWidget>(PC);
	if (FightHUD)
	{
		FightHUD->SetFishingComponent(this);
		FightHUD->AddToViewport();
	}

	CatchHUD = CreateWidget<UCatchScreenWidget>(PC);
	if (CatchHUD)
	{
		CatchHUD->SetFishingComponent(this);
		CatchHUD->AddToViewport();
	}
}

void UFishingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearFlightTimer();
	ClearBiteTimers();
	ClearEndStateTimer();

	if (FightHUD)
	{
		FightHUD->RemoveFromParent();
		FightHUD = nullptr;
	}

	if (CatchHUD)
	{
		CatchHUD->RemoveFromParent();
		CatchHUD = nullptr;
	}

#if !UE_BUILD_SHIPPING
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoTestReleaseTimerHandle);
		World->GetTimerManager().ClearTimer(AutoTestHookTimerHandle);
		World->GetTimerManager().ClearTimer(AutoTestCatchTimerHandle);
	}
#endif
	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------
// Local API (called from input). Only forwards to the server.
// ---------------------------------------------------------------------------

void UFishingComponent::StartCharge()
{
	Server_StartCharge();
}

void UFishingComponent::ReleaseCast()
{
	Server_ReleaseCast();
}

void UFishingComponent::ReelPressed()
{
	Server_ReelHold();
}

void UFishingComponent::ReelReleased()
{
	Server_ReelRelease();
}

void UFishingComponent::DragUp()
{
	Server_DragUp();
}

void UFishingComponent::DragDown()
{
	Server_DragDown();
}

void UFishingComponent::KeepFish()
{
	Server_KeepFish();
}

void UFishingComponent::ReleaseFish()
{
	Server_ReleaseFish();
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

void UFishingComponent::Server_ReelHold_Implementation()
{
	if (State == EFishingState::Fighting)
	{
		bReelHeld = true;
		return;
	}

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
		UE_LOG(LogPikeFishing, Log, TEXT("Hook set: reaction time %.2f s"), ReactionSeconds);
		StartFight();
		return;
	}

	ClearFlightTimer();
	ClearBiteTimers();
	DestroyActiveLure();
	State = EFishingState::Idle;
}

void UFishingComponent::Server_ReelRelease_Implementation()
{
	bReelHeld = false;
}

void UFishingComponent::Server_DragUp_Implementation()
{
	if (!RodData)
	{
		return;
	}

	DragSetting = FMath::Clamp(DragSetting + RodData->DragStep, 0.f, 1.f);
}

void UFishingComponent::Server_DragDown_Implementation()
{
	if (!RodData)
	{
		return;
	}

	DragSetting = FMath::Clamp(DragSetting - RodData->DragStep, 0.f, 1.f);
}

void UFishingComponent::Server_KeepFish_Implementation()
{
	if (State != EFishingState::CatchScreen)
	{
		return;
	}

	KeptCount += 1;
	BestLengthCm = FMath::Max(BestLengthCm, LastCatch.LengthCm);
	UE_LOG(LogPikeFishing, Log, TEXT("Decision: Kept (total %d, best %.0f cm)"), KeptCount, BestLengthCm);

	FightTension = 0.f;
	FightStamina = 1.f;
	FightDistanceAlpha = 0.f;
	bReelHeld = false;
	State = EFishingState::Idle;

#if !UE_BUILD_SHIPPING
	if (!bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode == 3 || AutoTestMode == 6)
		{
			bAutoTestFinished = true;
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		}
	}
#endif
}

void UFishingComponent::Server_ReleaseFish_Implementation()
{
	if (State != EFishingState::CatchScreen)
	{
		return;
	}

	UE_LOG(LogPikeFishing, Log, TEXT("Decision: Released"));

	FightTension = 0.f;
	FightStamina = 1.f;
	FightDistanceAlpha = 0.f;
	bReelHeld = false;
	State = EFishingState::Idle;

#if !UE_BUILD_SHIPPING
	if (!bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode == 3 || AutoTestMode == 6)
		{
			bAutoTestFinished = true;
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		}
	}
#endif
}

FString UFishingComponent::RarityToString(EFishRarity Rarity)
{
	switch (Rarity)
	{
	case EFishRarity::Uncommon:
		return TEXT("Uncommon");
	case EFishRarity::Rare:
		return TEXT("Rare");
	case EFishRarity::Legendary:
		return TEXT("Legendary");
	case EFishRarity::Common:
	default:
		return TEXT("Common");
	}
}

void UFishingComponent::BuildLastCatch(float FightSeconds)
{
	const UFishData* Fish = ResolveFishData();
	if (!Fish)
	{
		LastCatch = FCaughtFish();
		return;
	}

	FCaughtFish Catch;
	Catch.SizeAlpha = PendingSizeAlpha;
	Catch.SpeciesName = Fish->SpeciesName;
	Catch.LengthCm = FMath::Lerp(Fish->MinLengthCm, Fish->MaxLengthCm, PendingSizeAlpha);
	Catch.WeightKg = Fish->WeightCoefficient * FMath::Pow(Catch.LengthCm, 3.f);
	Catch.FightSeconds = FightSeconds;

	if (PendingSizeAlpha >= Fish->LegendaryFromAlpha)
	{
		Catch.Rarity = EFishRarity::Legendary;
	}
	else if (PendingSizeAlpha >= Fish->RareFromAlpha)
	{
		Catch.Rarity = EFishRarity::Rare;
	}
	else if (PendingSizeAlpha >= Fish->UncommonFromAlpha)
	{
		Catch.Rarity = EFishRarity::Uncommon;
	}
	else
	{
		Catch.Rarity = EFishRarity::Common;
	}

	LastCatch = Catch;

	UE_LOG(LogPikeFishing, Log, TEXT("Catch: %s %.0f cm %.2f kg %s (fight %.1f s)"),
		*Catch.SpeciesName.ToString(),
		Catch.LengthCm,
		Catch.WeightKg,
		*RarityToString(Catch.Rarity),
		Catch.FightSeconds);
}

void UFishingComponent::StartFight()
{
	const UFishData* Fish = ResolveFishData();
	if (!RodData || !Fish)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("StartFight: RodData or FishData missing."));
		DestroyActiveLure();
		State = EFishingState::Idle;
		return;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	float DistanceCm = RodData->LandDistanceCm + 500.f;
	if (OwnerPawn && ActiveLure)
	{
		DistanceCm = FVector::Dist(OwnerPawn->GetActorLocation(), ActiveLure->GetActorLocation());
	}

#if !UE_BUILD_SHIPPING
	const int32 Seed = IsAutoTestActive() ? 1234 : FMath::Rand();
#else
	const int32 Seed = FMath::Rand();
#endif

	FRandomStream SizeRng(Seed);
	const float SizeSkew = FMath::Max(Fish->SizeSkew, KINDA_SMALL_NUMBER);
	PendingSizeAlpha = FMath::Pow(SizeRng.FRand(), SizeSkew);

	const float PullScale = FMath::Lerp(Fish->PullScaleAtMinSize, Fish->PullScaleAtMaxSize, PendingSizeAlpha);
	FightSim.Init(DistanceCm, Seed, *Fish, *RodData, PullScale);

	DragSetting = RodData->InitialDrag;
	bReelHeld = false;
	FightTension = 0.f;
	FightStamina = FightSim.Stamina;
	FightDistanceAlpha = RodData->MaxLineLengthCm > KINDA_SMALL_NUMBER
		? FightSim.DistanceCm / RodData->MaxLineLengthCm
		: 0.f;
	FightPhase = FightSim.Phase;
	FightStartServerTime = GetServerNow();

	State = EFishingState::Fighting;
	UE_LOG(LogPikeFishing, Log, TEXT("Fight started: distance %.0f cm, size alpha %.2f"), FightSim.DistanceCm, PendingSizeAlpha);
}

void UFishingComponent::FinishFight(EFishingState EndState, bool bLostToSlack)
{
	const float FightSeconds = static_cast<float>(GetServerNow() - FightStartServerTime);

	switch (EndState)
	{
	case EFishingState::Landed:
		UE_LOG(LogPikeFishing, Log, TEXT("Fight result: Landed (stamina %.2f, time %.1f s)"), FightSim.Stamina, FightSeconds);
		break;
	case EFishingState::LineBroken:
		UE_LOG(LogPikeFishing, Log, TEXT("Fight result: LineBroken (tension %.2f, time %.1f s)"), FightSim.Tension, FightSeconds);
		break;
	case EFishingState::FishLost:
		UE_LOG(LogPikeFishing, Log, TEXT("Fight result: FishLost (%s)"), bLostToSlack ? TEXT("slack") : TEXT("line out"));
		break;
	default:
		UE_LOG(LogPikeFishing, Warning, TEXT("FinishFight: unexpected end state"));
		break;
	}

	ClearBiteTimers();
	DestroyActiveLure();
	bReelHeld = false;

	if (EndState == EFishingState::Landed)
	{
		BuildLastCatch(FightSeconds);
		State = EFishingState::CatchScreen;
		return;
	}

	State = EndState;

	const float DisplaySeconds = RodData ? RodData->EndStateDisplaySeconds : 2.5f;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(EndStateTimerHandle, this, &UFishingComponent::HandleEndStateExpired, DisplaySeconds, false);
	}

#if !UE_BUILD_SHIPPING
	if (!bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode == 4 || AutoTestMode == 5)
		{
			bAutoTestFinished = true;
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		}
	}
#endif
}

void UFishingComponent::HandleEndStateExpired()
{
	if (State == EFishingState::LineBroken || State == EFishingState::FishLost)
	{
		FightTension = 0.f;
		FightStamina = 1.f;
		FightDistanceAlpha = 0.f;
		bReelHeld = false;
		State = EFishingState::Idle;
	}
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

void UFishingComponent::ClearEndStateTimer()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(EndStateTimerHandle);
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

const UFishData* UFishingComponent::ResolveFishData() const
{
	return FishData ? FishData.Get() : GetDefault<UFishData>();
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
bool UFishingComponent::IsAutoTestActive() const
{
	return CVarFishingAutoTest.GetValueOnGameThread() > 0;
}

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
	Server_ReelHold_Implementation();
}

void UFishingComponent::AutoTest_DecideCatch()
{
	if (State != EFishingState::CatchScreen)
	{
		return;
	}

	const int32 Mode = CVarFishingAutoTest.GetValueOnGameThread();
	if (Mode == 3)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: keeping fish"));
		Server_KeepFish_Implementation();
	}
	else if (Mode == 6)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: releasing fish"));
		Server_ReleaseFish_Implementation();
	}
}

void UFishingComponent::AutoTest_UpdateFightBot(float DeltaTime)
{
	const int32 Mode = CVarFishingAutoTest.GetValueOnGameThread();
	if (State != EFishingState::Fighting || !RodData)
	{
		return;
	}

	const bool bGoodBot = (Mode == 3 || Mode == 6);
	if (!bGoodBot && Mode != 4 && Mode != 5)
	{
		return;
	}

	if (bGoodBot)
	{
		// Good player: drag ~0.7 while calm; ease off during head-shakes so a single spike cannot snap the line.
		// (From InitialDrag 0.55 + DragStep 0.1 the reachable steps are 0.55 / 0.65 / 0.75.)
		if (FightPhase == EFishPhase::HeadShake)
		{
			while (DragSetting > RodData->InitialDrag + KINDA_SMALL_NUMBER)
			{
				Server_DragDown_Implementation();
			}
		}
		else
		{
			while (DragSetting + KINDA_SMALL_NUMBER < 0.7f)
			{
				Server_DragUp_Implementation();
			}
		}

		if (FightTension > 0.8f)
		{
			if (bReelHeld)
			{
				Server_ReelRelease_Implementation();
			}
		}
		else if (FightTension < 0.6f)
		{
			if (!bReelHeld)
			{
				Server_ReelHold_Implementation();
			}
		}
	}
	else if (Mode == 4)
	{
		// Passive: never reel, leave drag at initial.
		if (bReelHeld)
		{
			Server_ReelRelease_Implementation();
		}
	}
	else if (Mode == 5)
	{
		// Hard: always reel, max drag.
		while (DragSetting + KINDA_SMALL_NUMBER < 1.f)
		{
			Server_DragUp_Implementation();
		}
		if (!bReelHeld)
		{
			Server_ReelHold_Implementation();
		}
	}

	AutoTestLogAccumulator += DeltaTime;
	if (AutoTestLogAccumulator >= 1.f)
	{
		AutoTestLogAccumulator = 0.f;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: tension %.2f stamina %.2f distAlpha %.2f drag %.2f reel %d phase %s"),
			FightTension,
			FightStamina,
			FightDistanceAlpha,
			DragSetting,
			bReelHeld ? 1 : 0,
			*UEnum::GetValueAsString(FightPhase));
	}
}
#endif

void UFishingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	APawn* OwnerPawn = Cast<APawn>(GetOwner());

	if (OwnerPawn && OwnerPawn->HasAuthority() && State == EFishingState::Fighting && RodData)
	{
		const UFishData* Fish = ResolveFishData();
		if (Fish)
		{
#if !UE_BUILD_SHIPPING
			AutoTest_UpdateFightBot(DeltaTime);
#endif
			FFishingFightInput Input;
			Input.bReeling = bReelHeld;
			Input.Drag01 = DragSetting;

			const FFishingFightResult StepResult = FightSim.Step(DeltaTime, Input, *RodData, *Fish);

			FightTension = FightSim.Tension;
			FightStamina = FightSim.Stamina;
			FightPhase = FightSim.Phase;
			FightDistanceAlpha = RodData->MaxLineLengthCm > KINDA_SMALL_NUMBER
				? FightSim.DistanceCm / RodData->MaxLineLengthCm
				: 0.f;

			if (StepResult.bFinished)
			{
				FinishFight(StepResult.EndState, StepResult.bLostToSlack);
			}
		}
	}

#if !UE_BUILD_SHIPPING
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

			const bool bAutoHook = (AutoTestMode == 2 || AutoTestMode >= 3);
			if (bAutoHook && State == EFishingState::FishBiting && !bAutoTestHookQueued)
			{
				bAutoTestHookQueued = true;
				UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: bite seen, hooking in 0.3 s"));
				if (World)
				{
					World->GetTimerManager().SetTimer(AutoTestHookTimerHandle, this, &UFishingComponent::AutoTest_Hook, 0.3f, false);
				}
			}

			if ((AutoTestMode == 3 || AutoTestMode == 6) && State == EFishingState::CatchScreen && !bAutoTestCatchQueued)
			{
				bAutoTestCatchQueued = true;
				UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: catch screen, deciding in 0.5 s"));
				if (World)
				{
					World->GetTimerManager().SetTimer(AutoTestCatchTimerHandle, this, &UFishingComponent::AutoTest_DecideCatch, 0.5f, false);
				}
			}

			if (AutoTestMode == 2 && State == EFishingState::Fighting)
			{
				bAutoTestFinished = true;
				UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
			}
		}
	}

	// Temporary on-screen readout for cast/bite (fight uses UFishingHUDWidget).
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
	}
#endif
}
