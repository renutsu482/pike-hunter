// Pike Hunter - server-authoritative fishing component (cast, bite, fight, catch).

#include "Fishing/FishingComponent.h"
#include "Fishing/CatchScreenWidget.h"
#include "Fishing/FishData.h"
#include "Fishing/FishingHUDWidget.h"
#include "Fishing/FishingRodData.h"
#include "Fishing/Lure.h"
#include "Equipment/EquipmentCatalog.h"
#include "Equipment/InventoryComponent.h"
#include "Progression/PikeSaveGame.h"
#include "Progression/PlayerProfileComponent.h"
#include "Progression/ProgressionData.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Net/UnrealNetwork.h"

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarFishingAutoTest(
	TEXT("pike.fishing.autotest"),
	0,
	TEXT("0=off, 1=escape, 2=hook then DONE, 3=good fight bot Sell, 4=passive FishLost, 5=hard LineBroken, 6=good fight bot Release, 7=good fight bot Trophy, 8=economy unit test, 9=save/load in-process, 10=persist across process (after 9), 11=inventory unit test, 12=inventory persist (after 11), 13=pacing sim, 14=shop unit test, 15=shop persist (after 14)"),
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

void UFishingComponent::SellFish()
{
	Server_SellFish();
}

void UFishingComponent::TrophyFish()
{
	Server_TrophyFish();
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

	// Catch decisions and end banners must not be skipped by pressing Reel.
	if (State == EFishingState::CatchScreen
		|| State == EFishingState::LineBroken
		|| State == EFishingState::FishLost)
	{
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

void UFishingComponent::ReturnToIdleAfterDecision()
{
	FightTension = 0.f;
	FightStamina = 1.f;
	FightDistanceAlpha = 0.f;
	bReelHeld = false;
	State = EFishingState::Idle;
}

void UFishingComponent::Server_SellFish_Implementation()
{
	if (State != EFishingState::CatchScreen)
	{
		return;
	}

	UPlayerProfileComponent* Profile = ResolveProfile();
	const UFishData* Fish = ResolveFishData();
	if (!Profile || !Fish)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("SellFish: profile or fish data missing."));
		return;
	}

	const int32 Coins = UPlayerProfileComponent::ComputeSalePrice(LastCatch, *Fish);
	const UProgressionData* Prog = Profile->ResolveProgressionData();
	const int32 BaseXp = UPlayerProfileComponent::ComputeXp(LastCatch, *Fish);
	const int32 AwardedXp = Prog
		? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->SellXpFactor)
		: BaseXp;

	Profile->ApplySale(LastCatch, *Fish);
	UE_LOG(LogPikeFishing, Log, TEXT("Decision: Sold (+%d coins, +%d xp)"), Coins, AwardedXp);

	ReturnToIdleAfterDecision();

#if !UE_BUILD_SHIPPING
	if (!bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode == 3 || AutoTestMode == 6 || AutoTestMode == 7)
		{
			bAutoTestFinished = true;
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		}
	}
#endif
}

void UFishingComponent::Server_TrophyFish_Implementation()
{
	if (State != EFishingState::CatchScreen)
	{
		return;
	}

	UPlayerProfileComponent* Profile = ResolveProfile();
	const UFishData* Fish = ResolveFishData();
	if (!Profile || !Fish)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("TrophyFish: profile or fish data missing."));
		return;
	}

	const UProgressionData* Prog = Profile->ResolveProgressionData();
	const int32 BaseXp = UPlayerProfileComponent::ComputeXp(LastCatch, *Fish);
	const int32 AwardedXp = Prog
		? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->TrophyXpFactor)
		: BaseXp;

	if (!Profile->ApplyTrophy(LastCatch, *Fish))
	{
		UE_LOG(LogPikeFishing, Log, TEXT("Decision: Trophy room full (smaller than all trophies)"));
		return;
	}

	const int32 Capacity = Prog ? Prog->TrophyCapacity : 0;
	UE_LOG(LogPikeFishing, Log, TEXT("Decision: Trophy (+%d xp, %d/%d)"),
		AwardedXp,
		Profile->Trophies.Num(),
		Capacity);

	ReturnToIdleAfterDecision();

#if !UE_BUILD_SHIPPING
	if (!bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode == 3 || AutoTestMode == 6 || AutoTestMode == 7)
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

	UPlayerProfileComponent* Profile = ResolveProfile();
	const UFishData* Fish = ResolveFishData();
	if (!Profile || !Fish)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("ReleaseFish: profile or fish data missing."));
		return;
	}

	const UProgressionData* Prog = Profile->ResolveProgressionData();
	const int32 BaseXp = UPlayerProfileComponent::ComputeXp(LastCatch, *Fish);
	const int32 AwardedXp = Prog
		? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->ReleaseXpFactor)
		: BaseXp;

	Profile->ApplyRelease(LastCatch, *Fish);
	UE_LOG(LogPikeFishing, Log, TEXT("Decision: Released (+%d xp)"), AwardedXp);

	ReturnToIdleAfterDecision();

#if !UE_BUILD_SHIPPING
	if (!bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode == 3 || AutoTestMode == 6 || AutoTestMode == 7)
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

UPlayerProfileComponent* UFishingComponent::ResolveProfile() const
{
	AActor* OwnerActor = GetOwner();
	return OwnerActor ? OwnerActor->FindComponentByClass<UPlayerProfileComponent>() : nullptr;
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
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: selling fish"));
		Server_SellFish_Implementation();
	}
	else if (Mode == 6)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: releasing fish"));
		Server_ReleaseFish_Implementation();
	}
	else if (Mode == 7)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: trophying fish"));
		Server_TrophyFish_Implementation();
	}
}

void UFishingComponent::AutoTest_RunEconomy()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UFishData* Fish = ResolveFishData();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();
	if (!Profile || !Fish || !Prog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ECONOMY FAIL missing profile/fish/progression"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	// Fixture sizes; expected price/XP computed from current FishData formulas.
	struct FEconomyCase
	{
		EFishRarity Rarity;
		float LengthCm;
		float WeightKg;
	};

	const FEconomyCase Cases[] = {
		{EFishRarity::Common, 50.f, 0.73f},
		{EFishRarity::Rare, 90.f, 4.2f},
		{EFishRarity::Legendary, 115.f, 8.8f},
	};

	bool bOk = true;
	TArray<FCaughtFish> FakeFish;
	FakeFish.Reserve(UE_ARRAY_COUNT(Cases));
	int32 SumPrice = 0;
	int32 SumXp = 0;

	for (const FEconomyCase& Case : Cases)
	{
		FCaughtFish Catch;
		Catch.SpeciesName = Fish->SpeciesName;
		Catch.LengthCm = Case.LengthCm;
		Catch.WeightKg = Case.WeightKg;
		Catch.Rarity = Case.Rarity;
		FakeFish.Add(Catch);

		const int32 Price = UPlayerProfileComponent::ComputeSalePrice(Catch, *Fish);
		const int32 XpAward = UPlayerProfileComponent::ComputeXp(Catch, *Fish);

		// Recompute from DataAsset fields so defaults staying in sync is what we lock.
		const int32 RarityIndex = static_cast<int32>(Case.Rarity);
		const float PriceMult = Fish->RarityPriceMultiplier.IsValidIndex(RarityIndex)
			? Fish->RarityPriceMultiplier[RarityIndex] : 1.f;
		const float XpMult = Fish->RarityXpMultiplier.IsValidIndex(RarityIndex)
			? Fish->RarityXpMultiplier[RarityIndex] : 1.f;
		const int32 ExpectedPrice = FMath::RoundToInt(Case.WeightKg * Fish->PricePerKg * PriceMult);
		const int32 ExpectedXp = FMath::RoundToInt((Fish->BaseXp + Case.LengthCm * Fish->XpPerCm) * XpMult);
		SumPrice += ExpectedPrice;
		SumXp += ExpectedXp;

		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: economy %s %.0f cm %.2f kg -> price=%d xp=%d"),
			*RarityToString(Case.Rarity),
			Case.LengthCm,
			Case.WeightKg,
			Price,
			XpAward);

		if (Price != ExpectedPrice || XpAward != ExpectedXp)
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: ECONOMY FAIL price/xp mismatch for %s (got %d/%d, expected %d/%d)"),
				*RarityToString(Case.Rarity),
				Price,
				XpAward,
				ExpectedPrice,
				ExpectedXp);
			bOk = false;
		}
	}

	const int32 MoneyBefore = Profile->Money;
	const int32 ExpectedStartMoney = Prog->StartingMoney;
	if (MoneyBefore != ExpectedStartMoney)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ECONOMY FAIL starting money %d (expected %d)"),
			MoneyBefore, ExpectedStartMoney);
		bOk = false;
	}

	for (const FCaughtFish& Catch : FakeFish)
	{
		Profile->ApplySale(Catch, *Fish);
	}

	const int32 ExpectedMoney = ExpectedStartMoney + SumPrice;
	const int32 ExpectedXp = SumXp;
	const int32 ExpectedLevel = Profile->ComputeLevelFromXp(ExpectedXp);
	if (Profile->Money != ExpectedMoney || Profile->Xp != ExpectedXp || Profile->Level != ExpectedLevel)
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: ECONOMY FAIL after sales money=%d xp=%d level=%d (expected %d/%d/%d)"),
			Profile->Money,
			Profile->Xp,
			Profile->Level,
			ExpectedMoney,
			ExpectedXp,
			ExpectedLevel);
		bOk = false;
	}

	// Fill trophy room to capacity, then reject a smaller fish.
	Profile->Trophies.Reset();
	for (int32 i = 0; i < Prog->TrophyCapacity; ++i)
	{
		FCaughtFish Trophy;
		Trophy.SpeciesName = Fish->SpeciesName;
		Trophy.LengthCm = 40.f + static_cast<float>(i);
		Trophy.WeightKg = 0.5f;
		Trophy.Rarity = EFishRarity::Common;
		if (!Profile->ApplyTrophy(Trophy, *Fish))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ECONOMY FAIL trophy fill rejected at %d/%d"),
				i, Prog->TrophyCapacity);
			bOk = false;
			break;
		}
	}

	if (Profile->Trophies.Num() != Prog->TrophyCapacity)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ECONOMY FAIL trophy count %d (expected %d)"),
			Profile->Trophies.Num(), Prog->TrophyCapacity);
		bOk = false;
	}

	FCaughtFish TooSmall;
	TooSmall.SpeciesName = Fish->SpeciesName;
	TooSmall.LengthCm = 10.f;
	TooSmall.WeightKg = 0.1f;
	TooSmall.Rarity = EFishRarity::Common;
	if (Profile->ApplyTrophy(TooSmall, *Fish))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ECONOMY FAIL expected trophy reject for small fish"));
		bOk = false;
	}
	else
	{
		UE_LOG(LogPikeFishing, Log, TEXT("Decision: Trophy room full (smaller than all trophies)"));
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: ECONOMY OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ECONOMY FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

namespace AutoTestSavePrivate
{
	/** Deterministic fixture used by modes 9/10 (Rare sell + Legendary sell + Common trophy). */
	constexpr float RareLengthCm = 90.f;
	constexpr float RareWeightKg = 4.2f;
	constexpr float LegendaryLengthCm = 115.f;
	constexpr float LegendaryWeightKg = 8.8f;
	constexpr float TrophyLengthCm = 50.f;
	constexpr float TrophyWeightKg = 0.73f;
	constexpr int32 ExpectedTrophies = 1;
	constexpr int32 ExpectedCatches = 3;
	constexpr float ExpectedBestLengthCm = 115.f;

	void ComputeExpected(
		const UFishData& Fish,
		const UProgressionData& Prog,
		const UPlayerProfileComponent& Profile,
		int32& OutMoney,
		int32& OutXp,
		int32& OutLevel)
	{
		FCaughtFish Rare;
		Rare.LengthCm = RareLengthCm;
		Rare.WeightKg = RareWeightKg;
		Rare.Rarity = EFishRarity::Rare;

		FCaughtFish Legendary;
		Legendary.LengthCm = LegendaryLengthCm;
		Legendary.WeightKg = LegendaryWeightKg;
		Legendary.Rarity = EFishRarity::Legendary;

		FCaughtFish Trophy;
		Trophy.LengthCm = TrophyLengthCm;
		Trophy.WeightKg = TrophyWeightKg;
		Trophy.Rarity = EFishRarity::Common;

		const int32 RarePrice = UPlayerProfileComponent::ComputeSalePrice(Rare, Fish);
		const int32 LegendaryPrice = UPlayerProfileComponent::ComputeSalePrice(Legendary, Fish);
		const int32 RareXp = FMath::RoundToInt(
			static_cast<float>(UPlayerProfileComponent::ComputeXp(Rare, Fish)) * Prog.SellXpFactor);
		const int32 LegendaryXp = FMath::RoundToInt(
			static_cast<float>(UPlayerProfileComponent::ComputeXp(Legendary, Fish)) * Prog.SellXpFactor);
		const int32 TrophyXp = FMath::RoundToInt(
			static_cast<float>(UPlayerProfileComponent::ComputeXp(Trophy, Fish)) * Prog.TrophyXpFactor);

		OutMoney = Prog.StartingMoney + RarePrice + LegendaryPrice;
		OutXp = RareXp + LegendaryXp + TrophyXp;
		OutLevel = Profile.ComputeLevelFromXp(OutXp);
	}
}

void UFishingComponent::AutoTest_RunSaveLoad()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UFishData* Fish = ResolveFishData();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();
	if (!Profile || !Fish || !Prog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SAVELOAD FAIL missing profile/fish/progression"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	int32 ExpectedMoney = 0;
	int32 ExpectedXp = 0;
	int32 ExpectedLevel = 1;
	AutoTestSavePrivate::ComputeExpected(*Fish, *Prog, *Profile, ExpectedMoney, ExpectedXp, ExpectedLevel);

	UPlayerProfileComponent::DeleteSlot(Profile->GetSaveSlotName());
	Profile->ResetProfileToDefaults();

	auto MakeFish = [Fish](EFishRarity Rarity, float LengthCm, float WeightKg) -> FCaughtFish
	{
		FCaughtFish Catch;
		Catch.SpeciesName = Fish->SpeciesName;
		Catch.LengthCm = LengthCm;
		Catch.WeightKg = WeightKg;
		Catch.Rarity = Rarity;
		return Catch;
	};

	// Rare sell, Legendary sell, Common trophy — same sizes as economy fixtures.
	Profile->ApplySale(MakeFish(EFishRarity::Rare, AutoTestSavePrivate::RareLengthCm, AutoTestSavePrivate::RareWeightKg), *Fish);
	Profile->ApplySale(MakeFish(EFishRarity::Legendary, AutoTestSavePrivate::LegendaryLengthCm, AutoTestSavePrivate::LegendaryWeightKg), *Fish);
	if (!Profile->ApplyTrophy(MakeFish(EFishRarity::Common, AutoTestSavePrivate::TrophyLengthCm, AutoTestSavePrivate::TrophyWeightKg), *Fish))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SAVELOAD FAIL trophy rejected"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	Profile->SaveProfile();
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: saved money=%d xp=%d level=%d trophies=%d"),
		Profile->Money,
		Profile->Xp,
		Profile->Level,
		Profile->Trophies.Num());

	// Wipe in-memory state, then reload from disk (slot intentionally left for mode 10).
	Profile->Money = -1;
	Profile->Xp = -1;
	Profile->Level = -1;
	Profile->TotalCatches = -1;
	Profile->BestLengthCm = -1.f;
	Profile->Trophies.Reset();

	if (!Profile->LoadProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SAVELOAD FAIL LoadProfile returned false"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const bool bOk =
		Profile->Money == ExpectedMoney
		&& Profile->Xp == ExpectedXp
		&& Profile->Level == ExpectedLevel
		&& Profile->Trophies.Num() == AutoTestSavePrivate::ExpectedTrophies
		&& Profile->TotalCatches == AutoTestSavePrivate::ExpectedCatches
		&& FMath::IsNearlyEqual(Profile->BestLengthCm, AutoTestSavePrivate::ExpectedBestLengthCm);

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: SAVELOAD OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: SAVELOAD FAIL money=%d xp=%d level=%d trophies=%d catches=%d best=%.0f (expected %d/%d/%d/%d/%d/%.0f)"),
			Profile->Money,
			Profile->Xp,
			Profile->Level,
			Profile->Trophies.Num(),
			Profile->TotalCatches,
			Profile->BestLengthCm,
			ExpectedMoney,
			ExpectedXp,
			ExpectedLevel,
			AutoTestSavePrivate::ExpectedTrophies,
			AutoTestSavePrivate::ExpectedCatches,
			AutoTestSavePrivate::ExpectedBestLengthCm);
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunPersist()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UFishData* Fish = ResolveFishData();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();
	if (!Profile || !Fish || !Prog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: PERSIST FAIL missing profile/fish/progression"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	int32 ExpectedMoney = 0;
	int32 ExpectedXp = 0;
	int32 ExpectedLevel = 1;
	AutoTestSavePrivate::ComputeExpected(*Fish, *Prog, *Profile, ExpectedMoney, ExpectedXp, ExpectedLevel);

	// BeginPlay already loaded AutoTest_Profile without deleting it (mode 10).
	const bool bOk =
		Profile->Money == ExpectedMoney
		&& Profile->Xp == ExpectedXp
		&& Profile->Level == ExpectedLevel
		&& Profile->Trophies.Num() == AutoTestSavePrivate::ExpectedTrophies
		&& Profile->TotalCatches == AutoTestSavePrivate::ExpectedCatches
		&& FMath::IsNearlyEqual(Profile->BestLengthCm, AutoTestSavePrivate::ExpectedBestLengthCm);

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: PERSIST OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: PERSIST FAIL money=%d xp=%d level=%d trophies=%d catches=%d best=%.0f (expected %d/%d/%d/%d/%d/%.0f)"),
			Profile->Money,
			Profile->Xp,
			Profile->Level,
			Profile->Trophies.Num(),
			Profile->TotalCatches,
			Profile->BestLengthCm,
			ExpectedMoney,
			ExpectedXp,
			ExpectedLevel,
			AutoTestSavePrivate::ExpectedTrophies,
			AutoTestSavePrivate::ExpectedCatches,
			AutoTestSavePrivate::ExpectedBestLengthCm);
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunInventory()
{
	UInventoryComponent* Inventory = GetOwner()
		? GetOwner()->FindComponentByClass<UInventoryComponent>()
		: nullptr;
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UEquipmentCatalog* Catalog = Inventory ? Inventory->ResolveCatalog() : UEquipmentCatalog::Get();

	if (!Inventory || !Profile || !Catalog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL missing inventory/profile/catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	// 4 categories × 3 items
	for (int32 i = 0; i < EquipmentCategoryCount; ++i)
	{
		const EEquipmentCategory Category = static_cast<EEquipmentCategory>(i);
		const TArray<const FEquipmentDef*> Items = Catalog->GetByCategory(Category);
		if (Items.Num() != 3)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL category %d count %d (expected 3)"),
				i, Items.Num());
			bOk = false;
		}
	}

	const FName StarterRod = Catalog->GetStarterId(EEquipmentCategory::Rod);
	const FName StarterReel = Catalog->GetStarterId(EEquipmentCategory::Reel);
	const FName StarterLine = Catalog->GetStarterId(EEquipmentCategory::Line);
	const FName StarterLure = Catalog->GetStarterId(EEquipmentCategory::Lure);

	if (Inventory->GetEquipped(EEquipmentCategory::Rod) != StarterRod
		|| Inventory->GetEquipped(EEquipmentCategory::Reel) != StarterReel
		|| Inventory->GetEquipped(EEquipmentCategory::Line) != StarterLine
		|| Inventory->GetEquipped(EEquipmentCategory::Lure) != StarterLure
		|| !Inventory->OwnsItem(StarterRod)
		|| !Inventory->OwnsItem(StarterReel)
		|| !Inventory->OwnsItem(StarterLine)
		|| !Inventory->OwnsItem(StarterLure))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL starter loadout rod=%s reel=%s line=%s lure=%s"),
			*Inventory->GetEquipped(EEquipmentCategory::Rod).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Reel).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Line).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Lure).ToString());
		bOk = false;
	}

	const FName RodTrail(TEXT("rod_trail"));
	const FName ReelSmooth(TEXT("reel_smooth"));
	const FName BogusId(TEXT("not_a_real_item"));

	if (Inventory->EquipItem(RodTrail))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL equip unowned rod_trail should fail"));
		bOk = false;
	}

	if (!Inventory->GrantItem(RodTrail) || !Inventory->EquipItem(RodTrail))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL grant+equip rod_trail"));
		bOk = false;
	}

	if (Inventory->GrantItem(BogusId) || Inventory->EquipItem(BogusId))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL bogus id should be rejected"));
		bOk = false;
	}

	if (Inventory->GetEquipped(EEquipmentCategory::Rod) != RodTrail
		|| Inventory->GetEquipped(EEquipmentCategory::Reel) != StarterReel
		|| Inventory->GetEquipped(EEquipmentCategory::Line) != StarterLine
		|| Inventory->GetEquipped(EEquipmentCategory::Lure) != StarterLure)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL other categories changed after equipping rod"));
		bOk = false;
	}

	// Server_EquipItem Idle gate: verified by code review (not forced here).

	if (!Inventory->GrantItem(ReelSmooth) || !Inventory->EquipItem(ReelSmooth))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL grant+equip reel_smooth"));
		bOk = false;
	}

	if (!Profile->SaveProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL final SaveProfile"));
		bOk = false;
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: INVENTORY OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL"));
	}

	// --- v1 migration: empty inventory fields → starters ---
	{
		UPikeSaveGame* V1Save = Cast<UPikeSaveGame>(
			UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
		bool bMigrationOk = true;
		if (!V1Save)
		{
			bMigrationOk = false;
		}
		else
		{
			V1Save->SaveVersion = 1;
			V1Save->Money = Profile->Money;
			V1Save->Xp = Profile->Xp;
			V1Save->TotalCatches = Profile->TotalCatches;
			V1Save->BestLengthCm = Profile->BestLengthCm;
			V1Save->Trophies = Profile->Trophies;
			// OwnedItems / EquippedItems left empty (v1 layout).
			const FString Slot = Profile->GetSaveSlotName();
			if (!UGameplayStatics::SaveGameToSlot(V1Save, Slot, UPikeSaveGame::UserIndex))
			{
				bMigrationOk = false;
			}
			else if (!Profile->LoadProfile())
			{
				bMigrationOk = false;
			}
			else if (Inventory->GetEquipped(EEquipmentCategory::Rod) != StarterRod
				|| Inventory->GetEquipped(EEquipmentCategory::Reel) != StarterReel
				|| Inventory->GetEquipped(EEquipmentCategory::Line) != StarterLine
				|| Inventory->GetEquipped(EEquipmentCategory::Lure) != StarterLure
				|| Inventory->OwnsItem(RodTrail)
				|| Inventory->OwnsItem(ReelSmooth))
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: MIGRATION FAIL equipped rod=%s reel=%s line=%s lure=%s ownedTrail=%d ownedSmooth=%d"),
					*Inventory->GetEquipped(EEquipmentCategory::Rod).ToString(),
					*Inventory->GetEquipped(EEquipmentCategory::Reel).ToString(),
					*Inventory->GetEquipped(EEquipmentCategory::Line).ToString(),
					*Inventory->GetEquipped(EEquipmentCategory::Lure).ToString(),
					Inventory->OwnsItem(RodTrail) ? 1 : 0,
					Inventory->OwnsItem(ReelSmooth) ? 1 : 0);
				bMigrationOk = false;
			}
		}

		if (bMigrationOk)
		{
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: MIGRATION OK"));
		}
		else
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: MIGRATION FAIL"));
			bOk = false;
		}

		// Restore the inventory progress for mode 12 (persist) and leave the slot on disk.
		Inventory->EnsureStarters();
		Inventory->GrantItem(RodTrail);
		Inventory->EquipItem(RodTrail);
		Inventory->GrantItem(ReelSmooth);
		Inventory->EquipItem(ReelSmooth);
		Profile->SaveProfile();
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunInventoryPersist()
{
	UInventoryComponent* Inventory = GetOwner()
		? GetOwner()->FindComponentByClass<UInventoryComponent>()
		: nullptr;
	const UEquipmentCatalog* Catalog = Inventory ? Inventory->ResolveCatalog() : UEquipmentCatalog::Get();

	if (!Inventory || !Catalog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY PERSIST FAIL missing inventory/catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const FName RodTrail(TEXT("rod_trail"));
	const FName ReelSmooth(TEXT("reel_smooth"));
	const FName StarterLine = Catalog->GetStarterId(EEquipmentCategory::Line);
	const FName StarterLure = Catalog->GetStarterId(EEquipmentCategory::Lure);

	const bool bOk =
		Inventory->OwnsItem(RodTrail)
		&& Inventory->OwnsItem(ReelSmooth)
		&& Inventory->GetEquipped(EEquipmentCategory::Rod) == RodTrail
		&& Inventory->GetEquipped(EEquipmentCategory::Reel) == ReelSmooth
		&& Inventory->GetEquipped(EEquipmentCategory::Line) == StarterLine
		&& Inventory->GetEquipped(EEquipmentCategory::Lure) == StarterLure;

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: INVENTORY PERSIST OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: INVENTORY PERSIST FAIL rod=%s reel=%s line=%s lure=%s ownedTrail=%d ownedSmooth=%d"),
			*Inventory->GetEquipped(EEquipmentCategory::Rod).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Reel).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Line).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Lure).ToString(),
			Inventory->OwnsItem(RodTrail) ? 1 : 0,
			Inventory->OwnsItem(ReelSmooth) ? 1 : 0);
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunPacing()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UFishData* Fish = ResolveFishData();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();
	if (!Profile || !Fish || !Prog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: PACING FAIL missing profile/fish/progression"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	constexpr int32 SampleCount = 2000;
	constexpr int32 Seed = 1234;
	FRandomStream Rng(Seed);

	TArray<int32> CoinSamples;
	TArray<int32> XpSamples;
	CoinSamples.Reserve(SampleCount);
	XpSamples.Reserve(SampleCount);

	double SumCoins = 0.0;
	double SumXp = 0.0;

	for (int32 i = 0; i < SampleCount; ++i)
	{
		const float SizeSkew = FMath::Max(Fish->SizeSkew, KINDA_SMALL_NUMBER);
		const float SizeAlpha = FMath::Pow(Rng.FRand(), SizeSkew);
		const float LengthCm = FMath::Lerp(Fish->MinLengthCm, Fish->MaxLengthCm, SizeAlpha);
		const float WeightKg = Fish->WeightCoefficient * FMath::Pow(LengthCm, 3.f);

		EFishRarity Rarity = EFishRarity::Common;
		if (SizeAlpha >= Fish->LegendaryFromAlpha)
		{
			Rarity = EFishRarity::Legendary;
		}
		else if (SizeAlpha >= Fish->RareFromAlpha)
		{
			Rarity = EFishRarity::Rare;
		}
		else if (SizeAlpha >= Fish->UncommonFromAlpha)
		{
			Rarity = EFishRarity::Uncommon;
		}

		FCaughtFish Catch;
		Catch.LengthCm = LengthCm;
		Catch.WeightKg = WeightKg;
		Catch.Rarity = Rarity;

		const int32 Price = UPlayerProfileComponent::ComputeSalePrice(Catch, *Fish);
		const int32 BaseXp = UPlayerProfileComponent::ComputeXp(Catch, *Fish);
		const int32 AwardedXp = FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->SellXpFactor);
		CoinSamples.Add(Price);
		XpSamples.Add(AwardedXp);
		SumCoins += Price;
		SumXp += AwardedXp;
	}

	CoinSamples.Sort();
	XpSamples.Sort();

	// Even sample count: median = average of the two central values.
	const float MedianCoins = 0.5f * static_cast<float>(
		CoinSamples[SampleCount / 2 - 1] + CoinSamples[SampleCount / 2]);
	const float MedianXp = 0.5f * static_cast<float>(
		XpSamples[SampleCount / 2 - 1] + XpSamples[SampleCount / 2]);
	const float MeanCoins = static_cast<float>(SumCoins / SampleCount);
	const float MeanXp = static_cast<float>(SumXp / SampleCount);

	UE_LOG(LogPikeFishing, Log,
		TEXT("AutoTest: pacing median coins=%.1f median xp=%.1f (mean coins=%.1f mean xp=%.1f)"),
		MedianCoins,
		MedianXp,
		MeanCoins,
		MeanXp);

	auto CatchesToAfford = [Prog, MedianCoins](int32 TargetCoins) -> float
	{
		if (MedianCoins <= KINDA_SMALL_NUMBER)
		{
			return 9999.f;
		}
		return static_cast<float>(FMath::Max(0, TargetCoins - Prog->StartingMoney)) / MedianCoins;
	};

	auto CatchesToLevel = [Prog, MedianXp](int32 TargetLevel) -> float
	{
		if (MedianXp <= KINDA_SMALL_NUMBER)
		{
			return 9999.f;
		}
		int32 NeedXp = 0;
		for (int32 L = 1; L < TargetLevel; ++L)
		{
			NeedXp += Prog->XpToNextLevel(L);
		}
		return static_cast<float>(NeedXp) / MedianXp;
	};

	const float To150 = CatchesToAfford(150);
	const float ToLevel3 = CatchesToLevel(3);
	const float ToLevel6 = CatchesToLevel(6);
	const float To450 = CatchesToAfford(450);

	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: pacing catches to afford 150 coins=%.1f"), To150);
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: pacing catches to reach level 3=%.1f"), ToLevel3);
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: pacing catches to reach level 6=%.1f"), ToLevel6);
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: pacing catches to afford 450 coins=%.1f"), To450);

	struct FPacingTarget
	{
		const TCHAR* Name;
		float Value;
		float Min;
		float Max;
	};

	const FPacingTarget Targets[] = {
		{TEXT("afford 150"), To150, 6.f, 10.f},
		{TEXT("level 3"), ToLevel3, 4.f, 8.f},
		{TEXT("level 6"), ToLevel6, 18.f, 30.f},
		{TEXT("afford 450"), To450, 20.f, 35.f},
	};

	bool bOk = true;
	for (const FPacingTarget& Target : Targets)
	{
		if (Target.Value < Target.Min || Target.Value > Target.Max)
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: PACING FAIL %s=%.1f (want %.0f-%.0f)"),
				Target.Name,
				Target.Value,
				Target.Min,
				Target.Max);
			bOk = false;
		}
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: PACING OK"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunShop()
{
	UInventoryComponent* Inventory = GetOwner()
		? GetOwner()->FindComponentByClass<UInventoryComponent>()
		: nullptr;
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UEquipmentCatalog* Catalog = Inventory ? Inventory->ResolveCatalog() : UEquipmentCatalog::Get();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();

	if (!Inventory || !Profile || !Catalog || !Prog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL missing inventory/profile/catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	const FName LureJerkbait(TEXT("lure_jerkbait"));
	const FName RodPro(TEXT("rod_pro"));
	const FName ReelSmooth(TEXT("reel_smooth"));

	const FEquipmentDef* JerkDef = Catalog->Find(LureJerkbait);
	const FEquipmentDef* RodProDef = Catalog->Find(RodPro);
	const FEquipmentDef* ReelSmoothDef = Catalog->Find(ReelSmooth);
	if (!JerkDef || !RodProDef || !ReelSmoothDef)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL catalog missing shop items"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	if (Profile->GetMoney() != Prog->StartingMoney || Profile->GetLevel() != 1)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL start money=%d level=%d (expected %d/1)"),
			Profile->GetMoney(), Profile->GetLevel(), Prog->StartingMoney);
		bOk = false;
	}

	// Level 1 + 50 coins: jerkbait needs level 2 and 120 coins → level check first.
	Inventory->Server_BuyItem(LureJerkbait);
	if (Inventory->OwnsItem(LureJerkbait) || Profile->GetMoney() != Prog->StartingMoney)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL expected level reject for lure_jerkbait"));
		bOk = false;
	}

	// Reach level 2 with XP, then fund the purchase.
	const int32 XpForLevel2 = Prog->XpToNextLevel(1);
	Profile->Xp = XpForLevel2;
	Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
	if (Profile->GetLevel() < 2)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL failed to reach level 2 (xp=%d level=%d)"),
			Profile->Xp, Profile->GetLevel());
		bOk = false;
	}

	const int32 NeedForJerk = FMath::Max(0, JerkDef->Price - Profile->GetMoney());
	Profile->AddMoneyForTest(NeedForJerk);
	const int32 MoneyBeforeBuy = Profile->GetMoney();

	Inventory->Server_BuyItem(LureJerkbait);
	if (!Inventory->OwnsItem(LureJerkbait)
		|| Profile->GetMoney() != MoneyBeforeBuy - JerkDef->Price)
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: SHOP FAIL buy lure_jerkbait owned=%d money=%d (expected %d)"),
			Inventory->OwnsItem(LureJerkbait) ? 1 : 0,
			Profile->GetMoney(),
			MoneyBeforeBuy - JerkDef->Price);
		bOk = false;
	}

	const int32 MoneyAfterBuy = Profile->GetMoney();
	Inventory->Server_BuyItem(LureJerkbait);
	if (Profile->GetMoney() != MoneyAfterBuy)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL rebuy should be already owned (money changed)"));
		bOk = false;
	}

	Inventory->Server_BuyItem(RodPro);
	if (Inventory->OwnsItem(RodPro))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL rod_pro should be level too low"));
		bOk = false;
	}

	// Raise to reel_smooth required level, leave money below price.
	const int32 TargetLevel = ReelSmoothDef->RequiredLevel;
	int32 XpNeed = 0;
	for (int32 L = 1; L < TargetLevel; ++L)
	{
		XpNeed += Prog->XpToNextLevel(L);
	}
	Profile->Xp = FMath::Max(Profile->Xp, XpNeed);
	Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
	if (Profile->GetMoney() >= ReelSmoothDef->Price)
	{
		// Spend down so the coin check can fire (direct set; test-only).
		Profile->Money = ReelSmoothDef->Price - 1;
	}

	Inventory->Server_BuyItem(ReelSmooth);
	if (Inventory->OwnsItem(ReelSmooth))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL reel_smooth should be not enough coins"));
		bOk = false;
	}

	if (!Inventory->EquipItem(LureJerkbait)
		|| Inventory->GetEquipped(EEquipmentCategory::Lure) != LureJerkbait)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL equip lure_jerkbait"));
		bOk = false;
	}

	if (!Profile->SaveProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL final SaveProfile"));
		bOk = false;
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: SHOP OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunShopPersist()
{
	UInventoryComponent* Inventory = GetOwner()
		? GetOwner()->FindComponentByClass<UInventoryComponent>()
		: nullptr;
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UEquipmentCatalog* Catalog = Inventory ? Inventory->ResolveCatalog() : UEquipmentCatalog::Get();

	if (!Inventory || !Profile || !Catalog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP PERSIST FAIL missing inventory/profile"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const FName LureJerkbait(TEXT("lure_jerkbait"));
	const FEquipmentDef* JerkDef = Catalog->Find(LureJerkbait);
	const UProgressionData* Prog = Profile->ResolveProgressionData();
	if (!JerkDef || !Prog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOP PERSIST FAIL missing catalog/progression"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	// Mode 14 leaves: owned+equipped jerkbait, money = max(StartingMoney, Price) - Price.
	const int32 ExpectedMoney = FMath::Max(Prog->StartingMoney, JerkDef->Price) - JerkDef->Price;

	const bool bOk =
		Inventory->OwnsItem(LureJerkbait)
		&& Inventory->GetEquipped(EEquipmentCategory::Lure) == LureJerkbait
		&& Profile->GetMoney() == ExpectedMoney
		&& Profile->GetLevel() >= 2;

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: SHOP PERSIST OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: SHOP PERSIST FAIL owned=%d equipped=%s money=%d level=%d (expected money=%d)"),
			Inventory->OwnsItem(LureJerkbait) ? 1 : 0,
			*Inventory->GetEquipped(EEquipmentCategory::Lure).ToString(),
			Profile->GetMoney(),
			Profile->GetLevel(),
			ExpectedMoney);
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_UpdateFightBot(float DeltaTime)
{
	const int32 Mode = CVarFishingAutoTest.GetValueOnGameThread();
	if (State != EFishingState::Fighting || !RodData)
	{
		return;
	}

	const bool bGoodBot = (Mode == 3 || Mode == 6 || Mode == 7);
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

			if (AutoTestMode == 8)
			{
				if (WorldTime >= 1.0 && !bAutoTestEconomyQueued)
				{
					bAutoTestEconomyQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running economy checks"));
					AutoTest_RunEconomy();
				}
			}
			else if (AutoTestMode == 9)
			{
				if (WorldTime >= 1.0 && !bAutoTestSaveLoadQueued)
				{
					bAutoTestSaveLoadQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running save/load checks"));
					AutoTest_RunSaveLoad();
				}
			}
			else if (AutoTestMode == 10)
			{
				if (WorldTime >= 1.0 && !bAutoTestSaveLoadQueued)
				{
					bAutoTestSaveLoadQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running persist checks"));
					AutoTest_RunPersist();
				}
			}
			else if (AutoTestMode == 11)
			{
				if (WorldTime >= 1.0 && !bAutoTestInventoryQueued)
				{
					bAutoTestInventoryQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running inventory checks"));
					AutoTest_RunInventory();
				}
			}
			else if (AutoTestMode == 12)
			{
				if (WorldTime >= 1.0 && !bAutoTestInventoryQueued)
				{
					bAutoTestInventoryQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running inventory persist checks"));
					AutoTest_RunInventoryPersist();
				}
			}
			else if (AutoTestMode == 13)
			{
				if (WorldTime >= 1.0 && !bAutoTestPacingQueued)
				{
					bAutoTestPacingQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running pacing checks"));
					AutoTest_RunPacing();
				}
			}
			else if (AutoTestMode == 14)
			{
				if (WorldTime >= 1.0 && !bAutoTestShopQueued)
				{
					bAutoTestShopQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running shop checks"));
					AutoTest_RunShop();
				}
			}
			else if (AutoTestMode == 15)
			{
				if (WorldTime >= 1.0 && !bAutoTestShopQueued)
				{
					bAutoTestShopQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running shop persist checks"));
					AutoTest_RunShopPersist();
				}
			}
			else
			{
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

				const bool bAutoHook = (AutoTestMode == 2 || AutoTestMode == 3 || AutoTestMode == 4
					|| AutoTestMode == 5 || AutoTestMode == 6 || AutoTestMode == 7);
				if (bAutoHook && State == EFishingState::FishBiting && !bAutoTestHookQueued)
				{
					bAutoTestHookQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: bite seen, hooking in 0.3 s"));
					if (World)
					{
						World->GetTimerManager().SetTimer(AutoTestHookTimerHandle, this, &UFishingComponent::AutoTest_Hook, 0.3f, false);
					}
				}

				if ((AutoTestMode == 3 || AutoTestMode == 6 || AutoTestMode == 7)
					&& State == EFishingState::CatchScreen
					&& !bAutoTestCatchQueued)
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
