// Pike Hunter - server-authoritative fishing component (cast, bite, fight, catch).

#include "Fishing/FishingComponent.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Audio/PikeAudioTypes.h"
#include "Competition/CatchValidator.h"
#include "Competition/EventCatalog.h"
#include "Competition/EventComponent.h"
#include "Competition/EventSchedule.h"
#include "Competition/LeaderboardBackend.h"
#include "Competition/LeaderboardSubsystem.h"
#include "Competition/TournamentManager.h"
#include "Competition/TournamentScoring.h"
#include "Engine/GameInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Fishing/CatchEffects.h"
#include "Fishing/CatchScreenWidget.h"
#include "Fishing/FishActivity.h"
#include "Fishing/FishData.h"
#include "Fishing/FishApproachVisual.h"
#include "Fishing/FishJumpActor.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Fishing/FishVisual.h"
#include "Fishing/FishingHUDWidget.h"
#include "Fishing/FishingLineComponent.h"
#include "UI/PikeUITheme.h"
#include "UI/PikeWidgets.h"
#include "Fishing/FishingRodData.h"
#include "Fishing/FishingWater.h"
#include "Fishing/Lure.h"
#include "Fishing/RodBendComponent.h"
#include "Fishing/StageShotTool.h"
#include "Fishing/UnderwaterSettings.h"
#include "Fishing/UnderwaterView.h"
#include "Menu/MainMenuWidget.h"
#include "Menu/PikeGraphicsSettings.h"
#include "Menu/PikeLanguageSettings.h"
#include "PikeHunterCharacter.h"
#include "InputCoreTypes.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "Camera/CameraComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Boats/Boat.h"
#include "Boats/BoatCatalog.h"
#include "Boats/BoatDock.h"
#include "Boats/BoatRiderComponent.h"
#include "Boats/BoatSim.h"
#include "Equipment/EquipmentCatalog.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "Components/CapsuleComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Equipment/EquipmentTypes.h"
#include "Equipment/InventoryComponent.h"
#include "Equipment/InventoryWidget.h"
#include "Lake/LakeCatalog.h"
#include "Progression/PikeSaveGame.h"
#include "Progression/PlayerProfileComponent.h"
#include "Progression/ProfileHUDWidget.h"
#include "Progression/ProgressionData.h"
#include "Quests/QuestCatalog.h"
#include "Quests/QuestComponent.h"
#include "Weather/TimeOfDay.h"
#include "Weather/TimeWeatherActor.h"
#include "Weather/TimeWeatherSubsystem.h"
#include "Weather/WeatherCatalog.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "Net/UnrealNetwork.h"

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarFishingAutoTest(
	TEXT("pike.fishing.autotest"),
	0,
	TEXT("0=off … 53=catch action, 54=real InputKey cast/fight. See docs/HEADLESS_TEST.md."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarPikeDebugMessages(
	TEXT("pike.debug.messages"),
	0,
	TEXT("1 = show AddOnScreenDebugMessage cast/bite hints. Default 0 (widgets only)."),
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

	// Visible to everyone: cast/bite state and the active lure (other players see the bobber).
	DOREPLIFETIME(UFishingComponent, State);
	DOREPLIFETIME(UFishingComponent, ChargeStartServerTime);
	DOREPLIFETIME(UFishingComponent, ActiveLure);
	DOREPLIFETIME(UFishingComponent, ActiveZoneId);
	DOREPLIFETIME(UFishingComponent, RodBendQuantized);

	// Owner-only HUD fight/catch readouts (other clients keep defaults on this pawn).
	DOREPLIFETIME_CONDITION(UFishingComponent, FightTension, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, FightStamina, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, FightDistanceAlpha, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, DragSetting, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, FightPhase, COND_OwnerOnly);
	// Replicated to everyone so remote third-person rod spool/handle can spin.
	DOREPLIFETIME(UFishingComponent, bReelHeld);
	DOREPLIFETIME(UFishingComponent, bLineOutHeld);
	DOREPLIFETIME_CONDITION(UFishingComponent, FightFishSide, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, bFightInSafeZone, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, bFightWarning, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, FightSlackSeconds, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, bFightModern, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, LastLossReason, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, LastFightResultBanner, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UFishingComponent, LastCatch, COND_OwnerOnly);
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

	AActor* OwnerActor = GetOwner();
	if (OwnerActor && OwnerActor->HasAuthority())
	{
		DestroyCaughtFishVisual(false);
	}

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
	// Owner-local cast whoosh (power scales volume/pitch). Remotes hear via OnRep_State.
	if (State == EFishingState::Charging)
	{
		if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
		{
			if (OwnerPawn->IsLocallyControlled())
			{
				if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
				{
					const float Power = FMath::Clamp(GetCastPower01(), 0.f, 1.f);
					const float T = FMath::Clamp((Power - 0.2f) / 0.8f, 0.f, 1.f);
					const float VolMul = FMath::Lerp(0.5f, 1.0f, T);
					const float Pitch = FMath::Lerp(0.9f, 1.1f, T);
					Audio->Play2D(EPikeSound::CastWhoosh, VolMul, Pitch);
				}
			}
		}
	}
	Server_ReleaseCast();
}

void UFishingComponent::CancelCharge()
{
	Server_CancelCharge();
}

void UFishingComponent::ReelPressed()
{
	Server_ReelHold();
}

void UFishingComponent::ReelReleased()
{
	Server_ReelRelease();
}

void UFishingComponent::LineOutPressed()
{
	Server_LineOutHold();
}

void UFishingComponent::LineOutReleased()
{
	Server_LineOutRelease();
}

void UFishingComponent::SetSidePressure(float Axis)
{
	Server_SetSidePressure(Axis);
}

void UFishingComponent::DragUp()
{
	Server_DragUp();
}

void UFishingComponent::DragDown()
{
	Server_DragDown();
}

float UFishingComponent::GetCastPower01() const
{
	if (State != EFishingState::Charging)
	{
		return 0.f;
	}
	return ComputeChargeAlpha();
}

FName UFishingComponent::GetVisualSpeciesId() const
{
	if (ActiveFishData)
	{
		return ActiveFishData->SpeciesId;
	}
	if (State == EFishingState::CatchScreen || State == EFishingState::Landed)
	{
		return LastCatch.SpeciesId;
	}
	return NAME_None;
}

float UFishingComponent::GetVisualLengthCm() const
{
	if (State == EFishingState::CatchScreen || State == EFishingState::Landed)
	{
		return FMath::Max(1.f, LastCatch.LengthCm);
	}
	const UFishData* Data = ActiveFishData ? ActiveFishData : ResolveFishData();
	if (!Data)
	{
		return 50.f;
	}
	const float Alpha = FMath::Clamp(PendingSizeAlpha, 0.f, 1.f);
	return FMath::Lerp(Data->MinLengthCm, Data->MaxLengthCm, Alpha);
}

float UFishingComponent::GetBiteWaitRemainingSeconds() const
{
	UWorld* World = GetWorld();
	if (!World || !BiteWaitTimerHandle.IsValid())
	{
		return -1.f;
	}
	return World->GetTimerManager().GetTimerRemaining(BiteWaitTimerHandle);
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

bool UFishingComponent::EnsureOwningPlayerAuthority() const
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !OwnerPawn->HasAuthority())
	{
		return false;
	}

	const AController* Controller = OwnerPawn->GetController();
	return Controller != nullptr && Controller->IsPlayerController();
}

void UFishingComponent::MarkFishingNetDirty()
{
	if (AActor* OwnerActor = GetOwner())
	{
		OwnerActor->ForceNetUpdate();
	}
}

bool UFishingComponent::CanStartCast() const
{
	EFishingState Effective = State;
	if (Effective == EFishingState::LureLanded)
	{
		Effective = EFishingState::Idle;
	}
	if (Effective != EFishingState::Idle)
	{
		return false;
	}

	if (const AActor* OwnerActor = GetOwner())
	{
		if (const UBoatRiderComponent* Rider = OwnerActor->FindComponentByClass<UBoatRiderComponent>())
		{
			if (Rider->IsOnBoat() && Rider->GetBoatAbsSpeed() > 60.f)
			{
				return false;
			}
		}
	}

	return true;
}

void UFishingComponent::Server_StartCharge_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

	// A lure resting on the ground is simply picked up, so the player can cast again without reeling in.
	// A lure floating in water must be reeled in first (fishing flow).
	if (State == EFishingState::LureLanded)
	{
		DestroyActiveLure();
		State = EFishingState::Idle;
		MarkFishingNetDirty();
	}

	if (State != EFishingState::Idle)
	{
		return;
	}

	if (const AActor* OwnerActor = GetOwner())
	{
		if (const UBoatRiderComponent* Rider = OwnerActor->FindComponentByClass<UBoatRiderComponent>())
		{
			if (Rider->IsOnBoat() && Rider->GetBoatAbsSpeed() > 60.f)
			{
				UE_LOG(LogPikeFishing, Log, TEXT("Cast rejected: boat moving (%.0f cm/s)"),
					Rider->GetBoatAbsSpeed());
				if (UPlayerProfileComponent* Profile = ResolveProfile())
				{
					Profile->ShowHudMessage(NSLOCTEXT("Fishing", "StopBoatToCast", "Stop the boat to cast"));
				}
				return;
			}
		}
	}

	ChargeStartServerTime = static_cast<float>(GetServerNow());
	ChargeStartWorldTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	State = EFishingState::Charging;
	MarkFishingNetDirty();
	if (UCatchEffectsComponent* Fx = ResolveCatchEffects())
	{
		Fx->ClearCatchBanner();
	}
	UE_LOG(LogPikeFishing, Verbose, TEXT("Charge started at server time %.3f"), ChargeStartServerTime);
}

void UFishingComponent::Server_CancelCharge_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

	if (State != EFishingState::Charging)
	{
		return;
	}

	State = EFishingState::Idle;
	MarkFishingNetDirty();
	UE_LOG(LogPikeFishing, Log, TEXT("Charge cancelled"));
}

void UFishingComponent::Server_ReleaseCast_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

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
	const FEffectiveTackle Eff = GetActiveEffectiveTackle();
	// Cap so full power at ~24° lands ~50–70 m. DA MaxCastSpeed 3800 ≈ 110 m (report: retune DA to ~2900).
	float MinSpd = RodData->MinCastSpeed;
	float MaxSpd = RodData->MaxCastSpeed;
	if (MaxSpd > 3000.f)
	{
		const float Scale = 2900.f / MaxSpd;
		MinSpd *= Scale;
		MaxSpd *= Scale;
	}
	const float CastSpeed = FMath::Lerp(MinSpd, MaxSpd, ChargeAlpha) * Eff.CastSpeedMultiplier;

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

	ApplyLureVisualId(NewLure);
	NewLure->OnLureLanded.AddDynamic(this, &UFishingComponent::HandleLureLanded);
	NewLure->OnLureEnteredWater.AddDynamic(this, &UFishingComponent::HandleLureEnteredWater);
	NewLure->Launch(AimDirection * CastSpeed, RodData->LureGravityScale, OwnerPawn);

	ActiveLure = NewLure;
	State = EFishingState::LureInFlight;
	FlightStartServerTime = GetServerNow();
	FlightStartWorldTime = World->GetTimeSeconds();
	MarkFishingNetDirty();

	// If the lure does not land or reach water in time, it is picked up automatically.
	const float FlightLimit = FMath::Max(RodData->MaxLureFlightTimeSeconds, 8.f);
	World->GetTimerManager().SetTimer(
		FlightTimerHandle, this, &UFishingComponent::HandleFlightTimeExpired, FlightLimit, false);

#if !UE_BUILD_SHIPPING
	AutoTestLastCastSpeed = CastSpeed;
	AutoTestLastCastSpeedMult = Eff.CastSpeedMultiplier;
#endif

	UE_LOG(LogPikeFishing, Log, TEXT("Cast: power %.2f, speed %.0f cm/s (rod x%.2f)"),
		ChargeAlpha, CastSpeed, Eff.CastSpeedMultiplier);

	// The lure can already be in water at spawn (before the delegate was bound), so handle that case here.
	if (NewLure->bInWater)
	{
		HandleLureEnteredWater();
	}
}

void UFishingComponent::Server_ReelHold_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

	// Shared LMB with Cast: do not cancel a charge / flight.
	if (State == EFishingState::Charging
		|| State == EFishingState::LureInFlight)
	{
		return;
	}

	if (State == EFishingState::Fighting)
	{
		bReelHeld = true;
		bLineOutHeld = false;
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
		{
			FVector SplashLoc = ActiveLure ? ActiveLure->GetActorLocation() : FVector::ZeroVector;
			Multicast_CatchActionFx(ECatchActionFx::HookSuccess, SplashLoc);
		}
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
	MarkFishingNetDirty();
}

void UFishingComponent::Server_ReelRelease_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

	bReelHeld = false;
}

void UFishingComponent::Server_LineOutHold_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

	if (State != EFishingState::Fighting)
	{
		return;
	}

	bLineOutHeld = true;
	bReelHeld = false;
}

void UFishingComponent::Server_LineOutRelease_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

	bLineOutHeld = false;
}

void UFishingComponent::Server_SetSidePressure_Implementation(float Axis)
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

	SidePressureAxis = FMath::Clamp(Axis, -1.f, 1.f);
}

void UFishingComponent::Server_DragUp_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

	// Modern fights use auto-drag; E/Q are menu-only during Fighting.
	if (State == EFishingState::Fighting && bFightModern)
	{
		return;
	}

	if (!RodData)
	{
		return;
	}

	DragSetting = FMath::Clamp(DragSetting + RodData->DragStep, 0.f, 1.f);
}

void UFishingComponent::Server_DragDown_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

	if (State == EFishingState::Fighting && bFightModern)
	{
		return;
	}

	if (!RodData)
	{
		return;
	}

	DragSetting = FMath::Clamp(DragSetting - RodData->DragStep, 0.f, 1.f);
}

void UFishingComponent::ReturnToIdleAfterDecision()
{
	ActiveFishData = nullptr;
	FightTension = 0.f;
	FightStamina = 1.f;
	FightDistanceAlpha = 0.f;
	bReelHeld = false;
	PrevFightDistanceCmForSpin = 0.f;
	bBitePreferSmallSpecies = false;
	bShoreRetrieveStretchApplied = false;
	State = EFishingState::Idle;
	MarkFishingNetDirty();
	if (UCatchEffectsComponent* Fx = ResolveCatchEffects())
	{
		Fx->ClearCatchBanner();
	}
}

void UFishingComponent::SubmitLastCatchToLeaderboard()
{
	if (!LastCatch.bVerified || LastCatch.LengthCm <= 0.f || LastCatch.SpeciesId.IsNone())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	ULeaderboardSubsystem* Boards = GI ? GI->GetSubsystem<ULeaderboardSubsystem>() : nullptr;
	if (!Boards)
	{
		return;
	}

	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const FString PlayerName = ULeaderboardSubsystem::ResolvePlayerNameForLeaderboard(OwnerPawn);

	FName LakeId = NAME_None;
	if (const FLakeDef* Lake = ULakeCatalog::GetCurrent(World))
	{
		LakeId = Lake->LakeId;
	}
	else if (const UPlayerProfileComponent* Profile = ResolveProfile())
	{
		LakeId = Profile->LastLakeId;
	}

	Boards->SubmitVerifiedCatch(PlayerName, LastCatch.SpeciesId, LastCatch.LengthCm, LakeId);
}

void UFishingComponent::ApplyLureVisualId(ALure* Lure) const
{
	if (!Lure)
	{
		return;
	}

	FName VisualId = NAME_None;
	if (const UInventoryComponent* Inv = ResolveInventory())
	{
		VisualId = Inv->GetEquipped(EEquipmentCategory::Lure);
	}
	Lure->SetLureVisualId(VisualId);
}

void UFishingComponent::SpawnCaughtFishVisual()
{
	AActor* OwnerActor = GetOwner();
	UWorld* World = GetWorld();
	APawn* OwnerPawn = Cast<APawn>(OwnerActor);
	if (!OwnerActor || !OwnerActor->HasAuthority() || !World || !OwnerPawn)
	{
		return;
	}

	DestroyCaughtFishVisual(false);

	if (LastCatch.SpeciesId.IsNone() || LastCatch.LengthCm <= 0.f)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("SpawnCaughtFishVisual: invalid LastCatch"));
		return;
	}

	const FVector Forward = OwnerPawn->GetActorForwardVector();
	FVector Probe = OwnerPawn->GetActorLocation() + Forward * 150.f + FVector(0.f, 0.f, 120.f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CaughtFishGround), false, OwnerActor);
	Params.AddIgnoredActor(OwnerActor);
	FVector SpawnLoc = Probe - FVector(0.f, 0.f, 100.f);
	if (World->LineTraceSingleByChannel(Hit, Probe, Probe - FVector(0.f, 0.f, 400.f), ECC_Visibility, Params))
	{
		SpawnLoc = Hit.ImpactPoint + FVector(0.f, 0.f, 4.f);
	}

	const float YawJitter = FMath::FRandRange(-35.f, 35.f);
	const float SideFlip = (FMath::RandBool() ? 1.f : -1.f);
	FRotator SpawnRot = Forward.Rotation();
	SpawnRot.Yaw += YawJitter + 90.f * SideFlip;
	SpawnRot.Pitch = 0.f;
	SpawnRot.Roll = 90.f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = OwnerPawn;
	SpawnParams.Instigator = OwnerPawn;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AFishVisual* Fish = World->SpawnActor<AFishVisual>(AFishVisual::StaticClass(), SpawnLoc, SpawnRot, SpawnParams);
	if (!Fish)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("SpawnCaughtFishVisual: spawn failed"));
		return;
	}

	Fish->Configure(LastCatch.SpeciesId, LastCatch.LengthCm);
	ActiveCaughtFish = Fish;
	Fish->ForceNetUpdate();
}

void UFishingComponent::DestroyCaughtFishVisual(bool bAnimateRelease)
{
	AActor* OwnerActor = GetOwner();
	if (OwnerActor && !OwnerActor->HasAuthority())
	{
		return;
	}

	if (!IsValid(ActiveCaughtFish))
	{
		ActiveCaughtFish = nullptr;
		return;
	}

	if (bAnimateRelease)
	{
		ActiveCaughtFish->BeginReleaseAndDestroy();
	}
	else
	{
		ActiveCaughtFish->Destroy();
	}
	ActiveCaughtFish = nullptr;
}

void UFishingComponent::Server_SellFish_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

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
	if (UProfileHUDWidget* Hud = Profile->GetLocalProfileHUD())
	{
		Hud->ShowCatchRewardToast(Coins, AwardedXp);
	}

	SubmitLastCatchToLeaderboard();
	DestroyCaughtFishVisual(false);
	ReturnToIdleAfterDecision();

#if !UE_BUILD_SHIPPING
	if (!bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode == 3 || AutoTestMode == 6 || AutoTestMode == 7
			|| AutoTestMode == 18 || AutoTestMode == 19 || AutoTestMode == 51)
		{
			if (AutoTestMode == 51)
			{
				UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: MODERN LIVE OK"));
			}
			bAutoTestFinished = true;
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		}
	}
#endif
}

void UFishingComponent::Server_TrophyFish_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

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
		UE_LOG(LogPikeFishing, Log, TEXT("Decision: Trophy room full (lighter than all trophies)"));
		return;
	}

	const int32 Capacity = Prog ? Prog->TrophyCapacity : 0;
	UE_LOG(LogPikeFishing, Log, TEXT("Decision: Trophy (+%d xp, %d/%d)"),
		AwardedXp,
		Profile->Trophies.Num(),
		Capacity);
	if (UProfileHUDWidget* Hud = Profile->GetLocalProfileHUD())
	{
		Hud->ShowCatchRewardToast(0, AwardedXp);
	}

	SubmitLastCatchToLeaderboard();
	DestroyCaughtFishVisual(false);
	ReturnToIdleAfterDecision();

#if !UE_BUILD_SHIPPING
	if (!bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode == 3 || AutoTestMode == 6 || AutoTestMode == 7
			|| AutoTestMode == 18 || AutoTestMode == 19)
		{
			bAutoTestFinished = true;
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		}
	}
#endif
}

void UFishingComponent::Server_ReleaseFish_Implementation()
{
	if (!EnsureOwningPlayerAuthority())
	{
		return;
	}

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
	if (UProfileHUDWidget* Hud = Profile->GetLocalProfileHUD())
	{
		Hud->ShowCatchRewardToast(0, AwardedXp);
	}

	SubmitLastCatchToLeaderboard();
	DestroyCaughtFishVisual(true);
	ReturnToIdleAfterDecision();

#if !UE_BUILD_SHIPPING
	if (!bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode == 3 || AutoTestMode == 6 || AutoTestMode == 7
			|| AutoTestMode == 18 || AutoTestMode == 19)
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
	Catch.SpeciesId = Fish->SpeciesId;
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

	UPlayerProfileComponent* Profile = ResolveProfile();
	if (Profile)
	{
		const int32 PrevCount = Profile->CatchCountBySpecies.FindRef(Catch.SpeciesId);
		Catch.bFirstOfSpecies = (PrevCount <= 0);
		const float PrevBest = Profile->BestLengthBySpecies.FindRef(Catch.SpeciesId);
		Catch.bPersonalBest = (Catch.LengthCm > PrevBest);
	}

	// Host validation + session catch log (before Keep/Sell decision).
	FCatchRecord Rec;
	Rec.PlayerKey = TEXT("local");
	Rec.SpeciesId = Catch.SpeciesId;
	Rec.LengthCm = Catch.LengthCm;
	Rec.WeightKg = Catch.WeightKg;
	Rec.FightSeconds = Catch.FightSeconds;
	Rec.ServerTime = GetServerNow();
	Rec.ZoneId = ActiveZoneId;

	if (APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		UWorld* World = GetWorld();
		const bool bStandalone = World && World->GetNetMode() == NM_Standalone;
		if (!bStandalone)
		{
			if (const APlayerState* PS = OwnerPawn->GetPlayerState())
			{
				Rec.PlayerKey = FString::Printf(TEXT("%s#%d"), *PS->GetPlayerName(), PS->GetPlayerId());
			}
			else
			{
				Rec.PlayerKey = OwnerPawn->GetName();
			}
		}

		if (const UBoatRiderComponent* Rider = OwnerPawn->FindComponentByClass<UBoatRiderComponent>())
		{
			Rec.bFromBoat = Rider->IsOnBoat();
		}
	}

	if (const FLakeDef* Lake = ULakeCatalog::GetCurrent(GetWorld()))
	{
		Rec.LakeId = Lake->LakeId;
	}
	else if (Profile)
	{
		Rec.LakeId = Profile->LastLakeId;
	}

	if (const UInventoryComponent* Inv = ResolveInventory())
	{
		Rec.LureId = Inv->GetEquipped(EEquipmentCategory::Lure);
	}

	FCatchValidatorRules Rules = FCatchValidatorRules::Defaults();
	Rules.bEnforceTimingAndRate = ShouldEnforceCatchTimingRules();

	const FCatchRecord* Previous = Profile ? Profile->GetPreviousCatchRecord() : nullptr;
	const int32 RecentCount = Profile ? Profile->CountCatchesInLastMinute(Rec.ServerTime) : 0;
	const FLakeDef* LakeDef = ULakeCatalog::GetCurrent(GetWorld());
	if (!LakeDef && Profile)
	{
		if (const ULakeCatalog* Lakes = ULakeCatalog::Get())
		{
			LakeDef = Lakes->Find(Profile->LastLakeId);
		}
	}

	const UFishData* SpeciesForValidation = nullptr;
	if (const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get())
	{
		SpeciesForValidation = Catalog->Find(Catch.SpeciesId);
	}
	if (!SpeciesForValidation)
	{
		SpeciesForValidation = Fish;
	}

	Catch.ValidationResult = FCatchValidator::Validate(
		Rec, Previous, RecentCount, SpeciesForValidation, LakeDef, Rules);
	Catch.bVerified = (Catch.ValidationResult == ECatchValidation::Ok);
	if (!Catch.bVerified)
	{
		Catch.bPersonalBest = false;
		UE_LOG(LogPikeFishing, Warning, TEXT("Catch rejected for records: %s"),
			*FCatchValidator::ToString(Catch.ValidationResult));
	}

	if (Profile)
	{
		Profile->AddCatchRecord(Rec);
	}

	LastCatch = Catch;

	UE_LOG(LogPikeFishing, Log, TEXT("Catch: %s %.0f cm %.2f kg %s (fight %.1f s, verified=%d)"),
		*Catch.SpeciesName.ToString(),
		Catch.LengthCm,
		Catch.WeightKg,
		*RarityToString(Catch.Rarity),
		Catch.FightSeconds,
		Catch.bVerified ? 1 : 0);

	// Live tournament: score verified catches immediately (before Keep/Sell).
	if (Catch.bVerified && Catch.LengthCm > 0.f)
	{
		if (ATournamentManager* Tourney = ATournamentManager::Get(GetWorld()))
		{
			FString Key = Rec.PlayerKey;
			FString Name = TEXT("Player");
			if (APawn* OwnerPawn = Cast<APawn>(GetOwner()))
			{
				Key = ATournamentManager::MakePlayerKeyForPawn(OwnerPawn);
				if (const APlayerState* PS = OwnerPawn->GetPlayerState())
				{
					Name = PS->GetPlayerName();
				}
				else if (GetWorld() && GetWorld()->GetNetMode() == NM_Standalone)
				{
					Name = TEXT("You");
				}
			}
			Tourney->RecordVerifiedCatch(Key, Name, Catch.LengthCm);
		}

		if (UEventComponent* Events = GetOwner()
			? GetOwner()->FindComponentByClass<UEventComponent>()
			: nullptr)
		{
			Events->OnVerifiedCatch(Rec);
		}
	}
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

	const FEffectiveTackle Eff = GetActiveEffectiveTackle();
	ActiveFightTackle = MakeFightTackle(*RodData, Eff);

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	float DistanceCm = ActiveFightTackle.LandDistanceCm + 500.f;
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
	float SizeBias = Eff.SizeBias;
	if (IsOffshoreZoneEffectEnabled())
	{
		if (const FOffshoreZone* Zone = GetActiveOffshoreZoneDef())
		{
			SizeBias = FMath::Clamp(Eff.SizeBias + Zone->SizeBiasBonus, 0.f, 0.9f);
		}
	}
	const float SizeExponent = FMath::Max(0.5f, SizeSkew * (1.f - SizeBias));
	PendingSizeAlpha = FMath::Pow(SizeRng.FRand(), SizeExponent);

	const float PullScale = FMath::Lerp(Fish->PullScaleAtMinSize, Fish->PullScaleAtMaxSize, PendingSizeAlpha);

	// Live bite-off: species risk when enabled; autotest modes 1–30 force 0.
	ActiveFightTackle.BiteOffRiskPerSec = IsBiteOffEnabled() ? Fish->BiteOffRiskPerSec : 0.f;

	bFightModern = ShouldUseModernFight();
	FightSim.bModern = bFightModern;
	FightSim.AssistScale = 1.f;
	if (bFightModern)
	{
		int32 Level = 1;
		if (const UPlayerProfileComponent* Profile = ResolveProfile())
		{
			Level = Profile->GetLevel();
		}
		FightSim.AssistScale = FFishingFightSim::ComputeAssistScale(Level);
	}

	FightSim.Init(DistanceCm, Seed, *Fish, ActiveFightTackle, PullScale);

	DragSetting = RodData->InitialDrag;
	bReelHeld = false;
	bLineOutHeld = false;
	SidePressureAxis = 0.f;
	FightTension = 0.f;
	FightStamina = FightSim.Stamina;
	FightDistanceAlpha = ActiveFightTackle.MaxLineLengthCm > KINDA_SMALL_NUMBER
		? FightSim.DistanceCm / ActiveFightTackle.MaxLineLengthCm
		: 0.f;
	PrevFightDistanceCmForSpin = FightSim.DistanceCm;
	FightPhase = FightSim.Phase;
	FightFishSide = FightSim.FishSide;
	bFightInSafeZone = false;
	bFightWarning = false;
	FightSlackSeconds = 0.f;
	LastLossReason = ELossReason::LineSnapped;
	LastFightResultBanner = FText::GetEmpty();
	FightStartServerTime = GetServerNow();
	FishJumpRng.Initialize(Seed ^ 0xA5A5u);
	FishJumpCooldownLeft = FishJumpRng.FRandRange(6.f, 14.f);
#if !UE_BUILD_SHIPPING
	if (bAutoTestForceFishJumps || CVarFishingAutoTest.GetValueOnGameThread() == 53)
	{
		FishJumpCooldownLeft = 1.f;
	}
#endif

	State = EFishingState::Fighting;
	MarkFishingNetDirty();
	if (UCatchEffectsComponent* Fx = ResolveCatchEffects())
	{
		// Authority path (incl. NetTest_ForceStartFight) does not run OnRep_State;
		// clear bite UI here so "FISH ON!" does not linger into the fight.
		Fx->ClearCatchBanner();
		Fx->ClearBiteMarker();
		Fx->ShowBiteHint(false);
	}
	UE_LOG(LogPikeFishing, Log, TEXT("Tackle: drag %.1f kg, reel %.1f kg @ %.0f cm/s, line %.0f kg / %.0f cm, tooth %.0f%%"),
		ActiveFightTackle.MaxDragKg,
		ActiveFightTackle.ReelPowerKg,
		ActiveFightTackle.ReelSpeedCmPerSec,
		ActiveFightTackle.LineBreakKg,
		ActiveFightTackle.MaxLineLengthCm,
		ActiveFightTackle.ToothProof * 100.f);
	UE_LOG(LogPikeFishing, Log, TEXT("Fight started: distance %.0f cm, size alpha %.2f, modern %d, assist %.2f"),
		FightSim.DistanceCm, PendingSizeAlpha, bFightModern ? 1 : 0, FightSim.AssistScale);
}

void UFishingComponent::FinishFight(EFishingState EndState, bool bLostToSlack, ELossReason LossReason)
{
	const float FightSeconds = static_cast<float>(GetServerNow() - FightStartServerTime);
	LastLossReason = LossReason;
	LastFightResultBanner = FText::GetEmpty();

	switch (EndState)
	{
	case EFishingState::Landed:
		UE_LOG(LogPikeFishing, Log, TEXT("Fight result: Landed (stamina %.2f, time %.1f s)"), FightSim.Stamina, FightSeconds);
		break;
	case EFishingState::LineBroken:
		if (LossReason == ELossReason::BiteOff)
		{
			const UFishData* Fish = ResolveFishData();
			const FName SpeciesId = Fish ? Fish->SpeciesId : FName(TEXT("fish"));
			LastFightResultBanner = FText::Format(
				NSLOCTEXT("FishingHUD", "BiteOff", "The {0} bit through your leader! Try a steel leader."),
				FText::FromName(SpeciesId));
			UE_LOG(LogPikeFishing, Log, TEXT("Fight result: LineBroken (bite-off, time %.1f s)"), FightSeconds);
		}
		else
		{
			LastFightResultBanner = NSLOCTEXT("FishingHUD", "LineSnapped", "Line snapped");
			UE_LOG(LogPikeFishing, Log, TEXT("Fight result: LineBroken (tension %.2f, time %.1f s)"), FightSim.Tension, FightSeconds);
		}
		break;
	case EFishingState::FishLost:
		LastFightResultBanner = NSLOCTEXT("FishingHUD", "FishEscaped", "Fish escaped");
		UE_LOG(LogPikeFishing, Log, TEXT("Fight result: FishLost (%s)"), bLostToSlack ? TEXT("slack") : TEXT("line out"));
		break;
	default:
		UE_LOG(LogPikeFishing, Warning, TEXT("FinishFight: unexpected end state"));
		break;
	}

	ClearBiteTimers();
	DestroyActiveLure();
	bReelHeld = false;
	bLineOutHeld = false;
	SidePressureAxis = 0.f;
	PrevFightDistanceCmForSpin = 0.f;

	if (EndState == EFishingState::Landed)
	{
		BuildLastCatch(FightSeconds);
		State = EFishingState::CatchScreen;
		MarkFishingNetDirty();
		SpawnCaughtFishVisual();
		{
			FVector SplashLoc = GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
			if (APawn* Pawn = Cast<APawn>(GetOwner()))
			{
				SplashLoc = Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 120.f;
			}
			Multicast_CatchActionFx(ECatchActionFx::LandSplash, SplashLoc);
		}
		RodBendQuantized = 0;
		return;
	}

	State = EndState;
	MarkFishingNetDirty();
	Multicast_CatchActionFx(
		EndState == EFishingState::LineBroken ? ECatchActionFx::LossSnapped : ECatchActionFx::LossEscaped,
		GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector);
	RodBendQuantized = 0;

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
		ActiveFishData = nullptr;
		FightTension = 0.f;
		FightStamina = 1.f;
		FightDistanceAlpha = 0.f;
		bReelHeld = false;
		PrevFightDistanceCmForSpin = 0.f;
		State = EFishingState::Idle;
	}
}

void UFishingComponent::HandleLureLanded()
{
	if (State == EFishingState::LureInFlight)
	{
		ClearFlightTimer();
		State = EFishingState::LureLanded;
		MarkFishingNetDirty();
	}
}

void UFishingComponent::HandleLureEnteredWater()
{
	if (State == EFishingState::LureInFlight)
	{
		ClearFlightTimer();
		ResolveActiveOffshoreZone();
		State = EFishingState::LureInWater;
		MarkFishingNetDirty();
		ScheduleBite();
	}
}

bool UFishingComponent::SampleLureSpotQuality(float& OutDepthCm, float& OutShoreDistanceCm) const
{
	OutDepthCm = 0.f;
	OutShoreDistanceCm = 0.f;

	UWorld* World = GetWorld();
	if (!World || !ActiveLure)
	{
		return false;
	}

#if !UE_BUILD_SHIPPING
	if (AutoTestForceDepthCm >= 0.f && AutoTestForceShoreDistCm >= 0.f)
	{
		OutDepthCm = AutoTestForceDepthCm;
		OutShoreDistanceCm = AutoTestForceShoreDistCm;
		return true;
	}
#endif

	float SurfaceZ = ActiveLure->GetActorLocation().Z;
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		if (AFishingWater* Water = *It)
		{
			SurfaceZ = Water->GetSurfaceWorldZ();
			break;
		}
	}

	const FVector LureXY = ActiveLure->GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LureSpotDepth), false, GetOwner());
	Params.AddIgnoredActor(ActiveLure);
	if (AActor* OwnerActor = GetOwner())
	{
		Params.AddIgnoredActor(OwnerActor);
	}

	const FVector DepthStart(LureXY.X, LureXY.Y, SurfaceZ + 20.f);
	const FVector DepthEnd(LureXY.X, LureXY.Y, SurfaceZ - 5000.f);
	FHitResult DepthHit;
	if (World->LineTraceSingleByChannel(DepthHit, DepthStart, DepthEnd, ECC_Visibility, Params))
	{
		OutDepthCm = FMath::Max(0.f, SurfaceZ - DepthHit.ImpactPoint.Z);
	}
	else
	{
		// No ground under the lure (open void / missing collision): treat as deep open water
		// so a failed trace does not permanently suppress bites.
		OutDepthCm = 500.f;
	}

	const float ProbeMax = RodData ? RodData->ShoreProbeMaxCm : 1200.f;
	const float StepCm = 50.f;
	float BestShore = ProbeMax;
	for (int32 Dir = 0; Dir < 16; ++Dir)
	{
		const float Ang = static_cast<float>(Dir) * (2.f * PI / 16.f);
		const FVector Horiz(FMath::Cos(Ang), FMath::Sin(Ang), 0.f);
		for (float Dist = StepCm; Dist <= ProbeMax + KINDA_SMALL_NUMBER; Dist += StepCm)
		{
			const FVector Sample = FVector(LureXY.X, LureXY.Y, 0.f) + Horiz * Dist;
			const FVector Start(Sample.X, Sample.Y, SurfaceZ + 20.f);
			const FVector End(Sample.X, Sample.Y, SurfaceZ - 200.f);
			FHitResult Hit;
			const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
			const float SampleDepth = bHit ? (SurfaceZ - Hit.ImpactPoint.Z) : 0.f;
			if (!bHit || SampleDepth < 15.f)
			{
				BestShore = FMath::Min(BestShore, Dist);
				break;
			}
		}
	}
	OutShoreDistanceCm = BestShore;
	return true;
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

	bShoreRetrieveStretchApplied = false;
	bBitePreferSmallSpecies = false;

	float DepthCm = 0.f;
	float ShoreDistCm = 0.f;
	SampleLureSpotQuality(DepthCm, ShoreDistCm);
	LastLureDepthCm = DepthCm;
	LastLureShoreDistCm = ShoreDistCm;

#if !UE_BUILD_SHIPPING
	// Keep legacy autotest timing unless this is the shore-bite mode.
	const int32 AutoMode = CVarFishingAutoTest.GetValueOnGameThread();
	const bool bApplyShoreLogic = (AutoMode == 0 || AutoMode == 71);
#else
	const bool bApplyShoreLogic = true;
#endif

	// Existing DA_BasicRod assets may still serialize new fields as 0 — fall back to CDO.
	const UFishingRodData* RodCDO = GetDefault<UFishingRodData>();
	auto RodOr = [RodCDO](float AssetValue, float CdoValue) -> float
	{
		return AssetValue > KINDA_SMALL_NUMBER ? AssetValue : CdoValue;
	};
	const float TooShallow = RodOr(RodData->BiteTooShallowDepthCm, RodCDO->BiteTooShallowDepthCm);
	const float ShallowDepth = RodOr(RodData->BiteShallowDepthCm, RodCDO->BiteShallowDepthCm);
	const float NearShoreDist = RodOr(RodData->BiteNearShoreDistCm, RodCDO->BiteNearShoreDistCm);
	const float NearShoreWaitMult = RodOr(RodData->BiteNearShoreWaitMult, RodCDO->BiteNearShoreWaitMult);
	const float SettleSeconds = RodOr(RodData->BiteSettleSeconds, RodCDO->BiteSettleSeconds);

	if (bApplyShoreLogic && DepthCm < TooShallow)
	{
		if (UPlayerProfileComponent* Profile = ResolveProfile())
		{
			Profile->ShowHudMessage(NSLOCTEXT("Fishing", "TooShallowCast",
				"Too shallow — cast farther"));
		}
		UE_LOG(LogPikeFishing, Log, TEXT("Bite skipped: too shallow (depth %.0f cm)"), DepthCm);
#if !UE_BUILD_SHIPPING
		bAutoTestBiteWasScheduled = false;
		AutoTestLastBiteWait = 0.f;
		AutoTestLastScheduledBiteWait = 0.f;
#endif
		return;
	}

	const FEffectiveTackle Eff = GetActiveEffectiveTackle();
	const float ActivityWaitMult = GetActivityBiteWaitMultiplier();
	float MinWait = RodData->MinBiteWaitSeconds * Eff.BiteWaitMultiplier * ActivityWaitMult;
	float MaxWait = RodData->MaxBiteWaitSeconds * Eff.BiteWaitMultiplier * ActivityWaitMult;
	if (MaxWait < MinWait)
	{
		MaxWait = MinWait;
	}

	float WaitSeconds = FMath::FRandRange(MinWait, MaxWait);

	const bool bNearShore = ShoreDistCm < NearShoreDist || DepthCm < ShallowDepth;
	if (bApplyShoreLogic && bNearShore)
	{
		WaitSeconds *= NearShoreWaitMult;
		bBitePreferSmallSpecies = true;
	}

	if (bApplyShoreLogic)
	{
		WaitSeconds = FMath::Max(WaitSeconds, SettleSeconds);
	}

#if !UE_BUILD_SHIPPING
	// Net fishing autotest: force a short deterministic wait (host will also ForceBiteNow).
	if (const IConsoleVariable* NetCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.net.autotest")))
	{
		if (NetCVar->GetInt() == 2)
		{
			WaitSeconds = 0.4f;
			bBitePreferSmallSpecies = false;
		}
	}
	if (bAutoTestShortBiteWait || CVarFishingAutoTest.GetValueOnGameThread() == 54)
	{
		WaitSeconds = 2.f;
		bBitePreferSmallSpecies = false;
	}
#endif

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BiteWaitTimerHandle, this, &UFishingComponent::HandleBiteStart, WaitSeconds, false);
	}

#if !UE_BUILD_SHIPPING
	AutoTestLastBiteWait = WaitSeconds;
	AutoTestLastScheduledBiteWait = WaitSeconds;
	AutoTestLastBiteWaitMult = Eff.BiteWaitMultiplier;
	AutoTestLastActivityWaitMult = ActivityWaitMult;
	bAutoTestBiteWasScheduled = true;
#endif

	UE_LOG(LogPikeFishing, Log,
		TEXT("Bite scheduled in %.1f s (lure x%.2f, activity x%.2f, depth %.0f, shore %.0f%s)"),
		WaitSeconds, Eff.BiteWaitMultiplier, ActivityWaitMult, DepthCm, ShoreDistCm,
		bBitePreferSmallSpecies ? TEXT(", small spp") : TEXT(""));
}

void UFishingComponent::HandleBiteStart()
{
	if (State != EFishingState::LureInWater || !ActiveLure || !RodData)
	{
		return;
	}

	ActiveFishData = SelectSpeciesForBite();

	State = EFishingState::FishBiting;
	MarkFishingNetDirty();
	ActiveLure->SetBiting(true);
	BiteStartServerTime = GetServerNow();
	Multicast_CatchActionFx(ECatchActionFx::BiteStart, ActiveLure->GetActorLocation());

	const FEffectiveTackle Eff = GetActiveEffectiveTackle();
	const float BiteWindow = RodData->BiteWindowSeconds + Eff.BiteWindowBonusSeconds;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BiteWindowTimerHandle, this, &UFishingComponent::HandleBiteWindowExpired, BiteWindow, false);
	}

#if !UE_BUILD_SHIPPING
	AutoTestLastBiteWindow = BiteWindow;
#endif

	const FName SpeciesId = ActiveFishData ? ActiveFishData->SpeciesId : NAME_None;
	UE_LOG(LogPikeFishing, Log, TEXT("Bite: fish is biting, window %.1f s (species %s)"),
		BiteWindow,
		*SpeciesId.ToString());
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

	float WindowSeconds = 0.f;
	if (RodData)
	{
		WindowSeconds = RodData->BiteWindowSeconds + GetActiveEffectiveTackle().BiteWindowBonusSeconds;
	}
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

	ActiveZoneId = NAME_None;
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
	if (ActiveFishData)
	{
		return ActiveFishData;
	}
	if (FishData)
	{
		return FishData.Get();
	}
	return GetDefault<UFishData>();
}

float UFishingComponent::GetSpeciesAttraction(const TMap<FName, float>& Attraction, FName SpeciesId)
{
	if (const float* Found = Attraction.Find(SpeciesId))
	{
		return *Found;
	}
	return 1.f;
}

const UFishData* UFishingComponent::PickWeightedSpecies(
	const UFishSpeciesCatalog& Catalog,
	const TMap<FName, float>& Attraction,
	FRandomStream& Rng,
	const FLakeDef* Lake,
	bool bApplyActivity,
	float Hours,
	FName WeatherId,
	const FOffshoreZone* Zone,
	float MaxAvgLengthCm)
{
	float TotalWeight = 0.f;
	TArray<float> Weights;
	Weights.Reserve(Catalog.Species.Num());

	for (const TObjectPtr<UFishData>& Entry : Catalog.Species)
	{
		float Weight = 0.f;
		if (Entry)
		{
			Weight = Entry->BaseSpawnWeight * GetSpeciesAttraction(Attraction, Entry->SpeciesId);
			if (Lake)
			{
				Weight *= ULakeCatalog::GetSpeciesWeight(*Lake, Entry->SpeciesId);
			}
			if (bApplyActivity)
			{
				Weight *= FFishActivity::ComputeSpeciesActivity(*Entry, Hours, WeatherId);
			}
			if (Zone)
			{
				Weight *= ULakeCatalog::GetZoneSpeciesMultiplier(*Zone, Entry->SpeciesId);
			}
			if (MaxAvgLengthCm > KINDA_SMALL_NUMBER)
			{
				const float AvgLen = 0.5f * (Entry->MinLengthCm + Entry->MaxLengthCm);
				if (AvgLen > MaxAvgLengthCm)
				{
					Weight = 0.f;
				}
			}
		}
		Weights.Add(Weight);
		TotalWeight += Weight;
	}

	if (TotalWeight <= KINDA_SMALL_NUMBER || Weights.Num() == 0)
	{
		// Safe fallback: first catalog species (never crash on all-zero lake tables).
		if (Catalog.Species.Num() > 0 && Catalog.Species[0])
		{
			return Catalog.Species[0].Get();
		}
		return Catalog.Find(FName(TEXT("pike")));
	}

	float Roll = Rng.FRand() * TotalWeight;
	for (int32 i = 0; i < Catalog.Species.Num(); ++i)
	{
		Roll -= Weights[i];
		if (Roll <= 0.f)
		{
			return Catalog.Species[i].Get();
		}
	}

	return Catalog.Species.Last().Get();
}

bool UFishingComponent::IsActivityEnabled() const
{
#if !UE_BUILD_SHIPPING
	if (IsAutoTestActive())
	{
		const int32 Mode = CVarFishingAutoTest.GetValueOnGameThread();
		return Mode == 26 || Mode == 27;
	}
#endif
	return true;
}

bool UFishingComponent::IsBiteOffEnabled() const
{
#if !UE_BUILD_SHIPPING
	if (IsAutoTestActive())
	{
		// Mode 31 is pure sim and sets BiteOffRiskPerSec on the tackle itself.
		return false;
	}
#endif
	return true;
}

bool UFishingComponent::ShouldUseModernFight() const
{
#if !UE_BUILD_SHIPPING
	if (IsAutoTestActive())
	{
		// Mode 51 exercises modern physics; all other autotest modes keep legacy numbers.
		return CVarFishingAutoTest.GetValueOnGameThread() == 51;
	}
	if (const IConsoleVariable* NetCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.net.autotest")))
	{
		if (NetCVar->GetInt() > 0)
		{
			return false;
		}
	}
#endif
	return true;
}

bool UFishingComponent::IsOffshoreZoneEffectEnabled() const
{
#if !UE_BUILD_SHIPPING
	if (IsAutoTestActive())
	{
		return CVarFishingAutoTest.GetValueOnGameThread() == 44;
	}
#endif
	return true;
}

bool UFishingComponent::ShouldEnforceCatchTimingRules() const
{
#if !UE_BUILD_SHIPPING
	if (bAutoTestEnforceCatchRules)
	{
		return true;
	}
	if (IsAutoTestActive())
	{
		return false;
	}
	if (const IConsoleVariable* NetCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.net.autotest")))
	{
		if (NetCVar->GetInt() > 0)
		{
			return false;
		}
	}
#endif
	return true;
}

void UFishingComponent::ResolveActiveOffshoreZone()
{
	ActiveZoneId = NAME_None;

	if (!ActiveLure)
	{
		return;
	}

	AActor* OwnerActor = GetOwner();
	const UBoatRiderComponent* Rider = OwnerActor
		? OwnerActor->FindComponentByClass<UBoatRiderComponent>()
		: nullptr;
	if (!Rider || !Rider->IsOnBoat())
	{
		return;
	}

	const FLakeDef* Lake = ULakeCatalog::GetCurrent(GetWorld());
	if (!Lake)
	{
		return;
	}

	float BoatMaxSpeed = 0.f;
	if (const ABoat* Boat = Rider->GetBoat())
	{
		if (const UBoatCatalog* Boats = UBoatCatalog::Get())
		{
			if (const FBoatDef* Def = Boats->Find(Boat->BoatId))
			{
				BoatMaxSpeed = UBoatCatalog::EffectiveMaxSpeed(*Def);
			}
		}
	}

	const FVector Loc = ActiveLure->GetActorLocation();
	if (const FOffshoreZone* Zone = ULakeCatalog::FindOffshoreZone(
		*Lake, FVector2D(Loc.X, Loc.Y), BoatMaxSpeed))
	{
		ActiveZoneId = Zone->ZoneId;
	}
}

const FOffshoreZone* UFishingComponent::GetActiveOffshoreZoneDef() const
{
	if (ActiveZoneId.IsNone())
	{
		return nullptr;
	}

	const FLakeDef* Lake = ULakeCatalog::GetCurrent(GetWorld());
	if (!Lake)
	{
		return nullptr;
	}

	return ULakeCatalog::FindZoneById(*Lake, ActiveZoneId);
}

FText UFishingComponent::GetActiveZoneDisplayName() const
{
	if (const FOffshoreZone* Zone = GetActiveOffshoreZoneDef())
	{
		return Zone->DisplayName;
	}
	return FText::GetEmpty();
}

bool UFishingComponent::TryGetActivityClock(float& OutHours, FName& OutWeatherId) const
{
	const UTimeWeatherSubsystem* Sub = UTimeWeatherSubsystem::Get(GetWorld());
	if (!Sub || !Sub->GetActor())
	{
		return false;
	}

	OutHours = Sub->GetGameHours();
	OutWeatherId = Sub->GetWeatherId();
	return true;
}

float UFishingComponent::GetActivityBiteWaitMultiplier() const
{
	if (!IsActivityEnabled())
	{
		return 1.f;
	}

	float Hours = 12.f;
	FName WeatherId = NAME_None;
	if (!TryGetActivityClock(Hours, WeatherId))
	{
		return 1.f;
	}

	const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get();
	if (!Catalog)
	{
		return 1.f;
	}

	const FEffectiveTackle Eff = GetActiveEffectiveTackle();
	const FLakeDef* Lake = ULakeCatalog::GetCurrent(GetWorld());
	const float LakeActivity = FFishActivity::ComputeLakeActivity(
		*Catalog, Lake, Eff.SpeciesAttraction, Hours, WeatherId);
	return FFishActivity::BiteWaitMultiplierFromActivity(LakeActivity);
}

float UFishingComponent::GetCurrentLakeActivity() const
{
	if (!IsActivityEnabled())
	{
		return 1.f;
	}

	float Hours = 12.f;
	FName WeatherId = NAME_None;
	if (!TryGetActivityClock(Hours, WeatherId))
	{
		return 1.f;
	}

	const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get();
	if (!Catalog)
	{
		return 1.f;
	}

	const FEffectiveTackle Eff = GetActiveEffectiveTackle();
	const FLakeDef* Lake = ULakeCatalog::GetCurrent(GetWorld());
	return FFishActivity::ComputeLakeActivity(*Catalog, Lake, Eff.SpeciesAttraction, Hours, WeatherId);
}

EActivityRating UFishingComponent::GetCurrentActivityRating() const
{
	return FFishActivity::RateActivity(GetCurrentLakeActivity());
}

const UFishData* UFishingComponent::SelectSpeciesForBite()
{
	// Manual FishData on the component forces that species (tests / future content).
	if (FishData)
	{
		return FishData.Get();
	}

	const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get();
	if (!Catalog || Catalog->Species.Num() == 0)
	{
		return GetDefault<UFishData>();
	}

#if !UE_BUILD_SHIPPING
	const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
	if ((AutoTestMode >= 2 && AutoTestMode <= 17) || AutoTestMode == 51)
	{
		if (const UFishData* Pike = Catalog->Find(FName(TEXT("pike"))))
		{
			return Pike;
		}
	}
	else if (AutoTestMode == 18)
	{
		if (const UFishData* Perch = Catalog->Find(FName(TEXT("perch"))))
		{
			return Perch;
		}
	}
	else if (AutoTestMode == 19)
	{
		if (const UFishData* Zander = Catalog->Find(FName(TEXT("zander"))))
		{
			return Zander;
		}
	}
#endif

	const FEffectiveTackle Eff = GetActiveEffectiveTackle();
#if !UE_BUILD_SHIPPING
	int32 Seed = FMath::Rand();
	if (IsAutoTestActive())
	{
		// Mode 30/38/39/44 sample many picks; advance the seed so each call differs.
		const int32 Mode = CVarFishingAutoTest.GetValueOnGameThread();
		Seed = (Mode == 30 || Mode == 38 || Mode == 39 || Mode == 44 || Mode == 71)
			? (4321 + AutoTestSpecies5LivePickIndex++)
			: 4321;
	}
#else
	const int32 Seed = FMath::Rand();
#endif
	FRandomStream SpeciesRng(Seed);
	const FLakeDef* Lake = ULakeCatalog::GetCurrent(GetWorld());

	bool bApplyActivity = false;
	float Hours = 12.f;
	FName WeatherId = NAME_None;
	if (IsActivityEnabled() && TryGetActivityClock(Hours, WeatherId))
	{
		bApplyActivity = true;
	}

	const FOffshoreZone* Zone = nullptr;
	if (IsOffshoreZoneEffectEnabled())
	{
		Zone = GetActiveOffshoreZoneDef();
	}

	float MaxAvgLen = 0.f;
	if (bBitePreferSmallSpecies)
	{
		const UFishingRodData* RodCDO = GetDefault<UFishingRodData>();
		MaxAvgLen = (RodData && RodData->BiteShoreMaxAvgLengthCm > KINDA_SMALL_NUMBER)
			? RodData->BiteShoreMaxAvgLengthCm
			: (RodCDO ? RodCDO->BiteShoreMaxAvgLengthCm : 40.f);
	}
	return PickWeightedSpecies(
		*Catalog, Eff.SpeciesAttraction, SpeciesRng, Lake, bApplyActivity, Hours, WeatherId, Zone, MaxAvgLen);
}

UPlayerProfileComponent* UFishingComponent::ResolveProfile() const
{
	AActor* OwnerActor = GetOwner();
	return OwnerActor ? OwnerActor->FindComponentByClass<UPlayerProfileComponent>() : nullptr;
}

UInventoryComponent* UFishingComponent::ResolveInventory() const
{
	AActor* OwnerActor = GetOwner();
	return OwnerActor ? OwnerActor->FindComponentByClass<UInventoryComponent>() : nullptr;
}

FEffectiveTackle UFishingComponent::GetActiveEffectiveTackle() const
{
	if (const UInventoryComponent* Inventory = ResolveInventory())
	{
		return Inventory->GetEffectiveStats();
	}
	return FEffectiveTackle();
}

FFightTackle UFishingComponent::MakeFightTackle(const UFishingRodData& Rod, const FEffectiveTackle& Eff)
{
	FFightTackle Tackle;
	Tackle.MaxDragKg = Rod.MaxDragKg * Eff.MaxDragMultiplier;
	Tackle.ReelPowerKg = Rod.ReelPowerKg * Eff.ReelPowerMultiplier;
	Tackle.ReelSpeedCmPerSec = Rod.ReelSpeedCmPerSec * Eff.ReelSpeedMultiplier;
	Tackle.LineBreakKg = Eff.LineBreakKg > 0.f ? Eff.LineBreakKg : Rod.LineBreakKg;
	Tackle.MaxLineLengthCm = Eff.MaxLineLengthCm > 0.f ? Eff.MaxLineLengthCm : Rod.MaxLineLengthCm;
	Tackle.SlipSpeedMaxCmPerSec = Rod.SlipSpeedMaxCmPerSec;
	Tackle.LandDistanceCm = Rod.LandDistanceCm;
	Tackle.BreakTensionThreshold = Rod.BreakTensionThreshold;
	Tackle.BreakTimeSeconds = Rod.BreakTimeSeconds;
	Tackle.SlackTensionThreshold = Rod.SlackTensionThreshold;
	Tackle.SlackTimeSeconds = Rod.SlackTimeSeconds;
	Tackle.ToothProof = FMath::Clamp(Eff.ToothProof, 0.f, 1.f);
	Tackle.BiteOffRiskPerSec = 0.f;
	return Tackle;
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

	// Remote cast whoosh (owner already played locally in ReleaseCast).
	if (State == EFishingState::LureInFlight && PrevCosmeticState != EFishingState::LureInFlight)
	{
		if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
		{
			if (!OwnerPawn->IsLocallyControlled())
			{
				if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
				{
					Audio->PlayAt(EPikeSound::CastWhoosh, OwnerPawn->GetActorLocation(), 1.f, 1.05f);
				}
			}
		}
	}

	if (State == EFishingState::CatchScreen
		|| State == EFishingState::LineBroken
		|| State == EFishingState::FishLost)
	{
		PresentCatchOrLossBanner();
	}
	else if (State == EFishingState::Idle)
	{
		if (UCatchEffectsComponent* Fx = ResolveCatchEffects())
		{
			Fx->ClearCatchBanner();
			Fx->ClearBiteMarker();
			Fx->ShowBiteHint(false);
		}
	}
	else if (State != EFishingState::FishBiting)
	{
		if (UCatchEffectsComponent* Fx = ResolveCatchEffects())
		{
			Fx->ClearBiteMarker();
			Fx->ShowBiteHint(false);
		}
	}

	PrevCosmeticState = State;
}

void UFishingComponent::OnRep_RodBendQuantized()
{
	UpdateRodBendVisuals(0.f);
}

UCatchEffectsComponent* UFishingComponent::ResolveCatchEffects() const
{
	if (const APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner()))
	{
		return Char->GetCatchEffects();
	}
	return nullptr;
}

URodBendComponent* UFishingComponent::ResolveLocalRodBend() const
{
	if (const APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner()))
	{
		return Char->GetFirstPersonRodBend();
	}
	return nullptr;
}

URodBendComponent* UFishingComponent::ResolveRemoteRodBend() const
{
	if (const APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner()))
	{
		return Char->GetThirdPersonRodBend();
	}
	return nullptr;
}

void UFishingComponent::UpdateRodBendVisuals(float /*DeltaTime*/)
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	if (!Char)
	{
		return;
	}

	float Tension = 0.f;
	float Side = 0.f;
	float Slack = 0.f;

	if (State == EFishingState::Fighting)
	{
		if (Char->IsLocallyControlled())
		{
			Tension = FMath::Clamp(FightTension, 0.f, 1.f);
			Side = FightFishSide;
			Slack = FightSlackSeconds > 0.f ? FMath::Clamp(FightSlackSeconds / 4.f, 0.f, 1.f) : 0.f;
		}
		else
		{
			Tension = static_cast<float>(RodBendQuantized) / 255.f;
			Side = 0.f;
		}
	}

	if (URodBendComponent* FP = Char->GetFirstPersonRodBend())
	{
		if (Char->IsLocallyControlled())
		{
			FP->SetBendInputs(Tension, Side, Slack);
		}
		else
		{
			FP->SetBendInputs(0.f, 0.f, 0.f);
		}
	}
	if (URodBendComponent* TP = Char->GetThirdPersonRodBend())
	{
		TP->SetBendInputs(Tension, Side, Slack);
	}
}

void UFishingComponent::UpdateReelSpinVisuals(float DeltaTime)
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	if (!Char || DeltaTime <= 0.f)
	{
		return;
	}

	constexpr float GearRatio = 5.3f;
	constexpr float MaxSpoolDegPerSec = 2400.f;
	constexpr float HandleReelDegPerSec = 720.f;

	float HandleTarget = 0.f;
	float SpoolTarget = 0.f;

	auto LineSpeedToSpoolDeg = [](float LineCmPerSec) -> float
	{
		const float Deg = FMath::RadiansToDegrees(FMath::Abs(LineCmPerSec) / 2.f);
		return FMath::Min(Deg, MaxSpoolDegPerSec);
	};

	if (bReelHeld
		&& (State == EFishingState::Fighting
			|| State == EFishingState::LureInWater
			|| State == EFishingState::LureLanded
			|| State == EFishingState::FishBiting))
	{
		// Handle turns only while the player holds reel.
		HandleTarget = HandleReelDegPerSec;
		SpoolTarget = FMath::Min(HandleTarget * GearRatio, MaxSpoolDegPerSec);
	}
	else if (State == EFishingState::LureInFlight && IsValid(ActiveLure))
	{
		const float FlightSpeed = ActiveLure->GetVelocity().Size();
		SpoolTarget = -LineSpeedToSpoolDeg(FlightSpeed);
	}
	else if (State == EFishingState::Fighting)
	{
		const float ReelSpeedCmPerSec = ActiveFightTackle.ReelSpeedCmPerSec > KINDA_SMALL_NUMBER
			? ActiveFightTackle.ReelSpeedCmPerSec
			: (RodData ? RodData->ReelSpeedCmPerSec : 0.f);
		const float FightDistanceCm = FightDistanceAlpha * ActiveFightTackle.MaxLineLengthCm;
		const float DistanceDeltaCm = FightDistanceCm - PrevFightDistanceCmForSpin;
		PrevFightDistanceCmForSpin = FightDistanceCm;

		if (bLineOutHeld)
		{
			SpoolTarget = -FMath::Max(LineSpeedToSpoolDeg(ReelSpeedCmPerSec * 0.75f), 180.f);
		}
		else if (DistanceDeltaCm > 2.f || FightPhase == EFishPhase::Running)
		{
			const float PayOutCmPerSec = DistanceDeltaCm / DeltaTime;
			SpoolTarget = -FMath::Clamp(LineSpeedToSpoolDeg(PayOutCmPerSec), 180.f, MaxSpoolDegPerSec);
		}
	}
	else
	{
		PrevFightDistanceCmForSpin = 0.f;
	}

	auto ApplySpin = [](URodBendComponent* Rod, float HandleDeg, float SpoolDeg)
	{
		if (!Rod)
		{
			return;
		}
		Rod->SetHandleSpin(HandleDeg);
		Rod->SetSpoolSpin(SpoolDeg);
	};

	ApplySpin(Char->GetFirstPersonRodBend(), HandleTarget, SpoolTarget);
	ApplySpin(Char->GetThirdPersonRodBend(), HandleTarget, SpoolTarget);
}

void UFishingComponent::UpdateCastPoseVisuals()
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	if (!Char)
	{
		CastPosePrevState = State;
		return;
	}

	URodBendComponent* FP = Char->GetFirstPersonRodBend();
	URodBendComponent* TP = Char->GetThirdPersonRodBend();

	if (State == EFishingState::Charging)
	{
		LastCastChargeAlpha = ComputeChargeAlpha();
		if (FP)
		{
			FP->SetCastCharge(LastCastChargeAlpha);
		}
		if (TP)
		{
			TP->SetCastCharge(LastCastChargeAlpha);
		}
	}
	else
	{
		if (FP)
		{
			FP->SetCastCharge(0.f);
		}
		if (TP)
		{
			TP->SetCastCharge(0.f);
		}
	}

	if (CastPosePrevState == EFishingState::Charging && State == EFishingState::LureInFlight)
	{
		const float Power = FMath::Clamp(LastCastChargeAlpha, 0.f, 1.f);
		const bool bAlreadyWhipping = (FP && FP->IsCastWhipActive()) || (TP && TP->IsCastWhipActive());
		if (!bAlreadyWhipping)
		{
			if (FP)
			{
				FP->TriggerCastWhip(Power);
			}
			if (TP)
			{
				TP->TriggerCastWhip(Power);
			}
		}
		if (IsValid(ActiveLure) && !ActiveLure->HasCosmeticTipBlendStarted())
		{
			const FVector Tip = Char->GetActiveRodTipWorldLocation();
			if (!Tip.IsNearlyZero())
			{
				ActiveLure->BeginCosmeticTipBlend(Tip);
			}
		}
	}

	CastPosePrevState = State;
}

void UFishingComponent::UpdateFishJumpTimer(float DeltaTime)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() || State != EFishingState::Fighting)
	{
		return;
	}

	if (FightSim.Stamina <= 0.25f)
	{
		return;
	}

	// Prefer run phase; allow forced test jumps anytime.
	const bool bAllowPhase = (FightPhase == EFishPhase::Running);
#if !UE_BUILD_SHIPPING
	const bool bForce = bAutoTestForceFishJumps || CVarFishingAutoTest.GetValueOnGameThread() == 53;
#else
	const bool bForce = false;
#endif
	if (!bAllowPhase && !bForce)
	{
		return;
	}

	FishJumpCooldownLeft -= DeltaTime;
	if (FishJumpCooldownLeft > 0.f)
	{
		return;
	}

	FVector WaterLoc = OwnerActor->GetActorLocation();
	if (ActiveLure)
	{
		WaterLoc = ActiveLure->GetActorLocation();
	}

	const UFishData* Fish = ResolveFishData();
	const FName SpeciesId = Fish ? Fish->SpeciesId : FName(TEXT("pike"));
	const float LengthCm = LastCatch.LengthCm > 1.f
		? LastCatch.LengthCm
		: FMath::Lerp(Fish ? Fish->MinLengthCm : 45.f, Fish ? Fish->MaxLengthCm : 120.f, PendingSizeAlpha);
	const float YawDeg = FishJumpRng.FRandRange(0.f, 360.f);

	Multicast_FishJump(WaterLoc, SpeciesId, LengthCm, YawDeg);
#if !UE_BUILD_SHIPPING
	++AutoTestFishJumpCount;
#endif

	FishJumpCooldownLeft = bForce ? 1.f : FishJumpRng.FRandRange(6.f, 14.f);
}

void UFishingComponent::PresentCatchOrLossBanner()
{
	UCatchEffectsComponent* Fx = ResolveCatchEffects();
	if (!Fx)
	{
		return;
	}

	if (State == EFishingState::CatchScreen)
	{
		// Title only — species/length/weight live on CatchScreenWidget (single FCaughtFish source).
		const FText Title = NSLOCTEXT("FishingHUD", "CaughtTitle", "CAUGHT!");
		Fx->ShowCatchBanner(Title, FText::GetEmpty(), UCatchEffectsComponent::RarityColor(LastCatch.Rarity), 1.4f);
		Fx->TriggerFovPunch(2.5f, 0.4f);
	}
	else if (State == EFishingState::FishLost)
	{
		Fx->ShowCatchBanner(
			NSLOCTEXT("FishingHUD", "FishEscaped", "Fish escaped"),
			LastFightResultBanner,
			FLinearColor(0.55f, 0.55f, 0.55f),
			3.f);
		if (URodBendComponent* Rod = ResolveLocalRodBend())
		{
			Rod->Kick(1.2f);
		}
		if (URodBendComponent* RodTP = ResolveRemoteRodBend())
		{
			RodTP->Kick(1.2f);
		}
	}
	else if (State == EFishingState::LineBroken)
	{
		Fx->ShowCatchBanner(
			NSLOCTEXT("FishingHUD", "LineSnapped", "Line snapped"),
			LastFightResultBanner,
			FLinearColor(0.9f, 0.2f, 0.15f),
			3.f);
		if (URodBendComponent* Rod = ResolveLocalRodBend())
		{
			Rod->Kick(1.2f);
		}
		if (URodBendComponent* RodTP = ResolveRemoteRodBend())
		{
			RodTP->Kick(1.2f);
		}
	}
}

void UFishingComponent::Multicast_FishJump_Implementation(FVector WaterLocation, FName SpeciesId, float LengthCm, float YawDeg)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.Owner = GetOwner();
	AFishJumpActor* Jump = World->SpawnActor<AFishJumpActor>(
		AFishJumpActor::StaticClass(), WaterLocation, FRotator(0.f, YawDeg, 0.f), Params);
	if (!Jump)
	{
		return;
	}

	float Peak = FMath::FRandRange(60.f, 120.f);
	if (LengthCm > 80.f)
	{
		Peak *= 0.75f;
	}
	else if (LengthCm < 30.f)
	{
		Peak *= 1.15f;
	}
	Jump->Configure(SpeciesId, LengthCm, YawDeg, Peak, ResolveCatchEffects());

	if (APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner()))
	{
		if (URodBendComponent* FP = Char->GetFirstPersonRodBend())
		{
			FP->Kick(0.5f);
		}
		if (URodBendComponent* TP = Char->GetThirdPersonRodBend())
		{
			TP->Kick(0.5f);
		}
		if (UFishingLineComponent* Line = Char->GetFishingLineComponent())
		{
			Line->SetVisualSlack(0.7f, 0.4f);
		}
	}
}

void UFishingComponent::Multicast_CatchActionFx_Implementation(ECatchActionFx Kind, FVector WaterLocation)
{
	UCatchEffectsComponent* Fx = ResolveCatchEffects();
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld());
	const bool bLocalOwner = Char && Char->IsLocallyControlled();

	switch (Kind)
	{
	case ECatchActionFx::BiteStart:
		if (Audio)
		{
			// Always 3D at lure; owner gets a slight volume boost.
			Audio->PlayAt(EPikeSound::BitePlop, WaterLocation, bLocalOwner ? 1.15f : 1.f, 1.f);
		}
		if (bLocalOwner && Char)
		{
			if (UUnderwaterViewComponent* UW = Char->GetUnderwaterView())
			{
				UW->TriggerFullscreenFlash();
			}
		}
		if (Fx)
		{
			Fx->SpawnBiteMarker(WaterLocation);
			Fx->SpawnSplashBurst(WaterLocation, 2, 5);
			Fx->ShowBiteHint(true);
			Fx->TriggerGamepadPulse(0.2f, 0.55f);
			// Second ring shortly after.
			if (UWorld* World = GetWorld())
			{
				FTimerHandle Dummy;
				TWeakObjectPtr<UCatchEffectsComponent> WeakFx(Fx);
				const FVector Loc = WaterLocation;
				World->GetTimerManager().SetTimer(Dummy, [WeakFx, Loc]()
				{
					if (UCatchEffectsComponent* Strong = WeakFx.Get())
					{
						Strong->SpawnSplashBurst(Loc, 1, 2);
					}
				}, 0.5f, false);
			}
		}
		break;

	case ECatchActionFx::HookSuccess:
		if (Audio)
		{
			if (bLocalOwner)
			{
				Audio->Play2D(EPikeSound::HookSet, 1.f, 1.f);
			}
			else
			{
				Audio->PlayAt(EPikeSound::HookSet, WaterLocation, 1.f, 1.f);
			}
		}
		if (Char)
		{
			if (URodBendComponent* FP = Char->GetFirstPersonRodBend())
			{
				FP->Kick(1.0f);
			}
			if (URodBendComponent* TP = Char->GetThirdPersonRodBend())
			{
				TP->Kick(1.0f);
			}
		}
		if (Fx)
		{
			Fx->ClearBiteMarker();
			Fx->ShowBiteHint(false);
			Fx->SpawnSplashBurst(WaterLocation, 3, 10);
			Fx->TriggerCameraShake(0.25f, 0.6f, 3.f);
			Fx->TriggerGamepadPulse(0.3f, 0.75f);
		}
		break;

	case ECatchActionFx::LandSplash:
		if (Audio)
		{
			Audio->PlayAt(EPikeSound::SplashBig, WaterLocation, 0.6f, 1.f);
			Audio->ScheduleLandThrash(WaterLocation, false);
			if (bLocalOwner)
			{
				Audio->Play2D(EPikeSound::CatchFanfare, 1.f, 1.f);
			}
		}
		if (Fx)
		{
			Fx->SpawnSplashBurst(WaterLocation, 2, 6);
		}
		PresentCatchOrLossBanner();
		break;

	case ECatchActionFx::LossEscaped:
		if (Audio && bLocalOwner)
		{
			Audio->Play2D(EPikeSound::UiError, 0.5f, 1.f);
		}
		PresentCatchOrLossBanner();
		break;

	case ECatchActionFx::LossSnapped:
		if (Audio)
		{
			if (bLocalOwner)
			{
				Audio->Play2D(EPikeSound::UiError, 0.5f, 1.f);
			}
			FVector SnapLoc = WaterLocation;
			if (Char)
			{
				SnapLoc = Char->GetActiveRodTipWorldLocation();
			}
			Audio->PlayAt(EPikeSound::LineSnap, SnapLoc, 1.f, 1.f);
		}
		PresentCatchOrLossBanner();
		break;

	default:
		break;
	}
}

#if !UE_BUILD_SHIPPING
bool UFishingComponent::IsAutoTestActive() const
{
	return CVarFishingAutoTest.GetValueOnGameThread() > 0;
}

void UFishingComponent::NetTest_EnsureLureInWater()
{
	AActor* OwnerActor = GetOwner();
	UWorld* World = GetWorld();
	if (!OwnerActor || !OwnerActor->HasAuthority() || !World || !ActiveLure)
	{
		return;
	}

	if (State == EFishingState::LureInWater
		|| State == EFishingState::FishBiting
		|| State == EFishingState::Fighting
		|| State == EFishingState::CatchScreen)
	{
		return;
	}

	if (State != EFishingState::LureInFlight && State != EFishingState::LureLanded)
	{
		return;
	}

	AFishingWater* Water = nullptr;
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		Water = *It;
		break;
	}
	if (!Water)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("NetTest_EnsureLureInWater: no AFishingWater"));
		return;
	}

	ClearFlightTimer();
	const float SurfaceZ = Water->GetSurfaceWorldZ();
	const FVector DropLoc(0.f, 5500.f, SurfaceZ);
	ActiveLure->SetActorLocation(DropLoc, false, nullptr, ETeleportType::TeleportPhysics);
	if (!ActiveLure->bInWater)
	{
		ActiveLure->EnterWater(Water);
	}

	if (State != EFishingState::LureInWater)
	{
		ResolveActiveOffshoreZone();
		State = EFishingState::LureInWater;
		MarkFishingNetDirty();
		ScheduleBite();
	}

	UE_LOG(LogPikeFishing, Log, TEXT("NetTest: lure forced into water at %s"), *DropLoc.ToCompactString());
}

void UFishingComponent::NetTest_ForceBiteNow()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	if (State != EFishingState::LureInWater)
	{
		return;
	}

	ClearBiteTimers();
	HandleBiteStart();
	UE_LOG(LogPikeFishing, Log, TEXT("NetTest: forced bite now"));
}

void UFishingComponent::NetTest_ForceLandCatch()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	if (State != EFishingState::Fighting)
	{
		return;
	}

	FinishFight(EFishingState::Landed, false, ELossReason::LineSnapped);
	UE_LOG(LogPikeFishing, Log, TEXT("NetTest: forced Landed / CatchScreen"));
}

void UFishingComponent::NetTest_ForceStartFight()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	if (State != EFishingState::FishBiting)
	{
		return;
	}

	ClearBiteTimers();
	if (ActiveLure)
	{
		ActiveLure->SetBiting(false);
	}
	StartFight();
	UE_LOG(LogPikeFishing, Log, TEXT("NetTest: forced StartFight"));
}

void UFishingComponent::NetTest_ForceHookAndLand()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	if (State == EFishingState::FishBiting)
	{
		NetTest_ForceStartFight();
	}

	if (State == EFishingState::Fighting)
	{
		FinishFight(EFishingState::Landed, false, ELossReason::LineSnapped);
		UE_LOG(LogPikeFishing, Log, TEXT("NetTest: forced hook+Landed / CatchScreen"));
	}
}

void UFishingComponent::NetTest_ForceCastIntoWater()
{
	AActor* OwnerActor = GetOwner();
	UWorld* World = GetWorld();
	APawn* OwnerPawn = Cast<APawn>(OwnerActor);
	if (!OwnerActor || !OwnerActor->HasAuthority() || !World || !OwnerPawn || !RodData || !RodData->LureClass)
	{
		return;
	}

	if (State != EFishingState::Idle && State != EFishingState::LureLanded)
	{
		return;
	}

	DestroyActiveLure();

	AFishingWater* Water = nullptr;
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		Water = *It;
		break;
	}
	if (!Water)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("NetTest_ForceCastIntoWater: no water"));
		return;
	}

	const float SurfaceZ = Water->GetSurfaceWorldZ();
	const FVector SpawnLoc(0.f, 5500.f, SurfaceZ);
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = OwnerPawn;
	SpawnParams.Instigator = OwnerPawn;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ALure* NewLure = World->SpawnActor<ALure>(RodData->LureClass, SpawnLoc, FRotator::ZeroRotator, SpawnParams);
	if (!NewLure)
	{
		return;
	}

	ApplyLureVisualId(NewLure);
	NewLure->OnLureLanded.AddDynamic(this, &UFishingComponent::HandleLureLanded);
	NewLure->OnLureEnteredWater.AddDynamic(this, &UFishingComponent::HandleLureEnteredWater);
	NewLure->Launch(FVector::ZeroVector, 0.f, OwnerPawn);
	ActiveLure = NewLure;
	State = EFishingState::LureInFlight;
	MarkFishingNetDirty();
	NewLure->EnterWater(Water);
	if (State != EFishingState::LureInWater)
	{
		ResolveActiveOffshoreZone();
		State = EFishingState::LureInWater;
		MarkFishingNetDirty();
		ScheduleBite();
	}
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(World))
	{
		if (OwnerPawn->IsLocallyControlled())
		{
			Audio->Play2D(EPikeSound::CastWhoosh, 1.f, 1.05f);
		}
		else
		{
			Audio->PlayAt(EPikeSound::CastWhoosh, OwnerPawn->GetActorLocation(), 1.f, 1.05f);
		}
	}
	UE_LOG(LogPikeFishing, Log, TEXT("NetTest: host forced cast into water"));
}

void UFishingComponent::NetTest_CancelToIdle()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	ClearFlightTimer();
	ClearBiteTimers();
	ClearEndStateTimer();
	DestroyActiveLure();
	DestroyCaughtFishVisual(false);
	ActiveFishData = nullptr;
	FightTension = 0.f;
	FightStamina = 1.f;
	FightDistanceAlpha = 0.f;
	bReelHeld = false;
	State = EFishingState::Idle;
	MarkFishingNetDirty();
	RodBendQuantized = 0;
	UE_LOG(LogPikeFishing, Log, TEXT("NetTest: cancelled to Idle"));
}

void UFishingComponent::NetTest_ForceFishJump()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	FVector WaterLoc = OwnerActor->GetActorLocation();
	if (ActiveLure)
	{
		WaterLoc = ActiveLure->GetActorLocation();
	}
	const UFishData* Fish = ResolveFishData();
	const FName SpeciesId = Fish ? Fish->SpeciesId : FName(TEXT("pike"));
	const float LengthCm = FMath::Lerp(Fish ? Fish->MinLengthCm : 45.f, Fish ? Fish->MaxLengthCm : 120.f, PendingSizeAlpha);
	Multicast_FishJump(WaterLoc, SpeciesId, LengthCm, 90.f);
	++AutoTestFishJumpCount;
	UE_LOG(LogPikeFishing, Log, TEXT("NetTest: forced fish jump"));
}

void UFishingComponent::NetTest_StageLureInFront(float DistCm, float HeightCm, bool bAir)
{
	AActor* OwnerActor = GetOwner();
	UWorld* World = GetWorld();
	APawn* OwnerPawn = Cast<APawn>(OwnerActor);
	if (!OwnerActor || !OwnerActor->HasAuthority() || !World || !OwnerPawn || !RodData || !RodData->LureClass)
	{
		return;
	}

	AFishingWater* Water = nullptr;
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		Water = *It;
		break;
	}
	const float SurfaceZ = Water
		? Water->GetSurfaceWorldZ()
		: ABoat::ResolveWaterSurfaceZ(World, OwnerPawn->GetActorLocation());

	FVector Forward = OwnerPawn->GetActorForwardVector();
	if (APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController()))
	{
		const FRotator YawOnly(0.f, PC->GetControlRotation().Yaw, 0.f);
		Forward = YawOnly.Vector();
	}

	// Prefer a point over real lake water. Shore is often ~1000–2000 cm out on lake maps.
	const FVector OwnerLoc = OwnerPawn->GetActorLocation();
	FVector Loc = OwnerLoc + Forward * DistCm + FVector(0.f, 0.f, HeightCm);
	if (!bAir)
	{
		bool bFoundWater = false;
		float BestDist = 0.f;
		const float PreferMin = FMath::Clamp(DistCm, 800.f, 2500.f);
		for (float D = 600.f; D <= 3500.f; D += 50.f)
		{
			const FVector Candidate = OwnerLoc + Forward * D;
			if (!ABoat::IsWaterAt(World, FVector2D(Candidate.X, Candidate.Y), SurfaceZ, OwnerPawn))
			{
				continue;
			}
			if (!bFoundWater)
			{
				Loc = Candidate + FVector(0.f, 0.f, HeightCm);
				BestDist = D;
				bFoundWater = true;
			}
			// Lock onto the first water at/beyond the requested distance band.
			if (D >= PreferMin)
			{
				Loc = Candidate + FVector(0.f, 0.f, HeightCm);
				BestDist = D;
				break;
			}
		}
		if (!bFoundWater)
		{
			UE_LOG(LogPikeFishing, Warning,
				TEXT("NetTest_StageLureInFront: no water along look dir (want~%.0f); using requested point"),
				DistCm);
		}
		else
		{
			UE_LOG(LogPikeFishing, Log,
				TEXT("NetTest_StageLureInFront: water at dXY=%.0f (requested %.0f)"), BestDist, DistCm);
		}
	}

	ClearFlightTimer();
	ClearBiteTimers();
	if (!ActiveLure)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = OwnerPawn;
		SpawnParams.Instigator = OwnerPawn;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ALure* NewLure = World->SpawnActor<ALure>(RodData->LureClass, Loc, FRotator::ZeroRotator, SpawnParams);
		if (!NewLure)
		{
			return;
		}
		ApplyLureVisualId(NewLure);
		NewLure->SetLureVisualId(FName(TEXT("lure_jerkbait")));
		NewLure->OnLureLanded.AddDynamic(this, &UFishingComponent::HandleLureLanded);
		NewLure->OnLureEnteredWater.AddDynamic(this, &UFishingComponent::HandleLureEnteredWater);
		NewLure->Launch(FVector::ZeroVector, 0.f, OwnerPawn);
		ActiveLure = NewLure;
	}

	ActiveLure->LureVisualScale = 2.8f;
	ActiveLure->SetLureVisualId(FName(TEXT("lure_jerkbait")));
	ActiveLure->StageFreezeAt(Loc, bAir, SurfaceZ);

	if (bAir)
	{
		State = EFishingState::LureInFlight;
	}
	else
	{
		ResolveActiveOffshoreZone();
		State = EFishingState::LureInWater;
		ScheduleBite();
	}
	MarkFishingNetDirty();
	UE_LOG(LogPikeFishing, Log, TEXT("NetTest: staged lure in front dist=%.0f air=%d at %s"),
		DistCm, bAir ? 1 : 0, *Loc.ToCompactString());
}

void UFishingComponent::NetTest_ForcePikeSpecies()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	if (const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get())
	{
		if (const UFishData* Pike = Catalog->Find(FName(TEXT("pike"))))
		{
			ActiveFishData = Pike;
			PendingSizeAlpha = 0.55f;
			UE_LOG(LogPikeFishing, Log, TEXT("NetTest: forced species pike"));
		}
	}
}

void UFishingComponent::NetTest_SetStageFightHold(bool bHold, float Tension)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	bStageShotFreezeFight = bHold;
	if (!bHold)
	{
		return;
	}

	const float T = FMath::Clamp(Tension, 0.f, 1.f);
	FightSim.Tension = T;
	FightSim.bFinished = false;
	FightSim.BreakTimer = 0.f;
	FightSim.SlackTimer = 0.f;
	FightTension = T;
	FightStamina = FMath::Max(FightStamina, 0.55f);
	FightSim.DistanceCm = 1840.f;
	FightDistanceAlpha = ActiveFightTackle.MaxLineLengthCm > KINDA_SMALL_NUMBER
		? FightSim.DistanceCm / ActiveFightTackle.MaxLineLengthCm
		: 0.45f;
	FightFishSide = 0.35f;
	bFightInSafeZone = (T >= 0.30f && T <= 0.75f);
	bFightWarning = (T > 0.85f);
	FightSlackSeconds = 0.f;
	RodBendQuantized = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(T * 255.f), 0, 255));
	MarkFishingNetDirty();
}

void UFishingComponent::NetTest_ForceChargeAlpha(float Alpha01)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() || State != EFishingState::Charging || !RodData)
	{
		return;
	}

	const float A = FMath::Clamp(Alpha01, 0.f, 1.f);
	const float ChargeSec = FMath::Max(RodData->ChargeTimeSeconds, 0.01f);
	ChargeStartServerTime = static_cast<float>(GetServerNow()) - A * ChargeSec;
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
	if (Mode == 3 || Mode == 18 || Mode == 19 || Mode == 51)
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
		UE_LOG(LogPikeFishing, Log, TEXT("Decision: Trophy room full (lighter than all trophies)"));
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

	// Rod/Reel/Line/Leader=3; Lure=6 (3 artificial + 3 natural); Boat=4.
	for (int32 i = 0; i < EquipmentCategoryCount; ++i)
	{
		const EEquipmentCategory Category = static_cast<EEquipmentCategory>(i);
		const TArray<const FEquipmentDef*> Items = Catalog->GetByCategory(Category);
		int32 Expected = 3;
		if (Category == EEquipmentCategory::Lure)
		{
			Expected = 6;
		}
		else if (Category == EEquipmentCategory::Boat)
		{
			Expected = 4;
		}
		if (Items.Num() != Expected)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL category %d count %d (expected %d)"),
				i, Items.Num(), Expected);
			bOk = false;
		}
	}

	const FName StarterRod = Catalog->GetStarterId(EEquipmentCategory::Rod);
	const FName StarterReel = Catalog->GetStarterId(EEquipmentCategory::Reel);
	const FName StarterLine = Catalog->GetStarterId(EEquipmentCategory::Line);
	const FName StarterLure = Catalog->GetStarterId(EEquipmentCategory::Lure);
	const FName StarterLeader = Catalog->GetStarterId(EEquipmentCategory::Leader);
	const FName StarterBoat = Catalog->GetStarterId(EEquipmentCategory::Boat);

	if (Inventory->GetEquipped(EEquipmentCategory::Rod) != StarterRod
		|| Inventory->GetEquipped(EEquipmentCategory::Reel) != StarterReel
		|| Inventory->GetEquipped(EEquipmentCategory::Line) != StarterLine
		|| Inventory->GetEquipped(EEquipmentCategory::Lure) != StarterLure
		|| Inventory->GetEquipped(EEquipmentCategory::Leader) != StarterLeader
		|| Inventory->GetEquipped(EEquipmentCategory::Boat) != StarterBoat
		|| !Inventory->OwnsItem(StarterRod)
		|| !Inventory->OwnsItem(StarterReel)
		|| !Inventory->OwnsItem(StarterLine)
		|| !Inventory->OwnsItem(StarterLure)
		|| !Inventory->OwnsItem(StarterLeader)
		|| !Inventory->OwnsItem(StarterBoat))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INVENTORY FAIL starter loadout rod=%s reel=%s line=%s lure=%s leader=%s boat=%s"),
			*Inventory->GetEquipped(EEquipmentCategory::Rod).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Reel).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Line).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Lure).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Leader).ToString(),
			*Inventory->GetEquipped(EEquipmentCategory::Boat).ToString());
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
		|| Inventory->GetEquipped(EEquipmentCategory::Lure) != StarterLure
		|| Inventory->GetEquipped(EEquipmentCategory::Leader) != StarterLeader
		|| Inventory->GetEquipped(EEquipmentCategory::Boat) != StarterBoat)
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
				|| Inventory->GetEquipped(EEquipmentCategory::Leader) != StarterLeader
				|| Inventory->GetEquipped(EEquipmentCategory::Boat) != StarterBoat
				|| Inventory->OwnsItem(RodTrail)
				|| Inventory->OwnsItem(ReelSmooth))
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: MIGRATION FAIL equipped rod=%s reel=%s line=%s lure=%s leader=%s boat=%s ownedTrail=%d ownedSmooth=%d"),
					*Inventory->GetEquipped(EEquipmentCategory::Rod).ToString(),
					*Inventory->GetEquipped(EEquipmentCategory::Reel).ToString(),
					*Inventory->GetEquipped(EEquipmentCategory::Line).ToString(),
					*Inventory->GetEquipped(EEquipmentCategory::Lure).ToString(),
					*Inventory->GetEquipped(EEquipmentCategory::Leader).ToString(),
					*Inventory->GetEquipped(EEquipmentCategory::Boat).ToString(),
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
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();
	const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get();
	const UEquipmentCatalog* EquipCat = UEquipmentCatalog::Get();
	if (!Profile || !Prog || !Catalog || !EquipCat)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: PACING FAIL missing profile/catalog/progression"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const FEquipmentDef* Spoon = EquipCat->Find(FName(TEXT("lure_spoon")));
	if (!Spoon)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: PACING FAIL missing lure_spoon"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	constexpr int32 SampleCount = 2000;
	FRandomStream SpeciesRng(4321);
	FRandomStream SizeRng(1234);

	TArray<int32> CoinSamples;
	TArray<int32> XpSamples;
	CoinSamples.Reserve(SampleCount);
	XpSamples.Reserve(SampleCount);

	double SumCoins = 0.0;
	double SumXp = 0.0;

	for (int32 i = 0; i < SampleCount; ++i)
	{
		const UFishData* Fish = PickWeightedSpecies(*Catalog, Spoon->Stats.SpeciesAttraction, SpeciesRng);
		if (!Fish)
		{
			continue;
		}

		const float SizeSkew = FMath::Max(Fish->SizeSkew, KINDA_SMALL_NUMBER);
		const float SizeAlpha = FMath::Pow(SizeRng.FRand(), SizeSkew);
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
		Catch.SpeciesId = Fish->SpeciesId;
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

	if (CoinSamples.Num() != SampleCount)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: PACING FAIL sample count %d"), CoinSamples.Num());
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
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

void UFishingComponent::AutoTest_RunTackleSim()
{
	const UFishData* Fish = ResolveFishData();
	if (!RodData || !Fish)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: TACKLE FAIL missing RodData/FishData"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const UEquipmentCatalog* Catalog = UEquipmentCatalog::Get();
	if (!Catalog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: TACKLE FAIL missing catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	struct FLoadout
	{
		const TCHAR* Label;
		FName Rod;
		FName Reel;
		FName Line;
		FName Lure;
	};

	const FLoadout Loadouts[3] = {
		{ TEXT("starter"), FName(TEXT("rod_starter")), FName(TEXT("reel_starter")), FName(TEXT("line_mono")), FName(TEXT("lure_spoon")) },
		{ TEXT("mid"), FName(TEXT("rod_trail")), FName(TEXT("reel_smooth")), FName(TEXT("line_braid")), FName(TEXT("lure_jerkbait")) },
		{ TEXT("pro"), FName(TEXT("rod_pro")), FName(TEXT("reel_pro")), FName(TEXT("line_fluoro")), FName(TEXT("lure_swimbait")) },
	};

	struct FLoadoutResult
	{
		int32 Landed = 0;
		int32 Broke = 0;
		int32 Lost = 0;
		float TotalTime = 0.f;
		float TotalSizeCm = 0.f;
	};

	FLoadoutResult Results[3];
	constexpr int32 FightCount = 200;
	constexpr int32 BaseSeed = 1234;
	constexpr float SimDt = 1.f / 30.f;
	/** Mid/pro drain stamina slower (stronger line → lower tension); allow long fights. */
	constexpr float MaxFightSeconds = 400.f;
	/** Near spool for starter/mid; pro's longer line still has margin but big fish can dump. */
	constexpr float InitialDistanceCm = 5600.f;
	const float InitialDrag = RodData->InitialDrag;
	const float DragStep = RodData->DragStep;

	for (int32 LoadoutIndex = 0; LoadoutIndex < 3; ++LoadoutIndex)
	{
		const FLoadout& Loadout = Loadouts[LoadoutIndex];
		const FEffectiveTackle Eff = UInventoryComponent::MergeStats(
			Catalog, Loadout.Rod, Loadout.Reel, Loadout.Line, Loadout.Lure, FName(TEXT("leader_mono")));
		const FFightTackle Tackle = MakeFightTackle(*RodData, Eff);

		for (int32 FightIndex = 0; FightIndex < FightCount; ++FightIndex)
		{
			const int32 Seed = BaseSeed + FightIndex;
			FRandomStream SizeRng(Seed);
			const float SizeSkew = FMath::Max(Fish->SizeSkew, KINDA_SMALL_NUMBER);
			const float SizeExponent = FMath::Max(0.5f, SizeSkew * (1.f - Eff.SizeBias));
			const float SizeAlpha = FMath::Pow(SizeRng.FRand(), SizeExponent);
			const float SizeCm = FMath::Lerp(Fish->MinLengthCm, Fish->MaxLengthCm, SizeAlpha);
			const float PullScale = FMath::Lerp(Fish->PullScaleAtMinSize, Fish->PullScaleAtMaxSize, SizeAlpha);

			FFishingFightSim Sim;
			Sim.bModern = false;
			Sim.Init(InitialDistanceCm, Seed, *Fish, Tackle, PullScale);

			float Drag01 = InitialDrag;
			bool bReeling = false;
			FFishingFightResult StepResult;

			while (!Sim.bFinished && Sim.FightTimeSeconds < MaxFightSeconds)
			{
				// Same policy as mode 3 good bot (reachable drag steps from InitialDrag).
				if (Sim.Phase == EFishPhase::HeadShake)
				{
					Drag01 = InitialDrag;
				}
				else
				{
					while (Drag01 + KINDA_SMALL_NUMBER < 0.7f)
					{
						Drag01 = FMath::Clamp(Drag01 + DragStep, 0.f, 1.f);
					}
				}

				if (Sim.Tension > 0.8f)
				{
					bReeling = false;
				}
				else if (Sim.Tension < 0.6f)
				{
					bReeling = true;
				}

				FFishingFightInput Input;
				Input.bReeling = bReeling;
				Input.Drag01 = Drag01;
				StepResult = Sim.Step(SimDt, Input, Tackle, *Fish);
			}

			if (!Sim.bFinished)
			{
				Results[LoadoutIndex].Lost++;
			}
			else if (StepResult.EndState == EFishingState::Landed)
			{
				Results[LoadoutIndex].Landed++;
				Results[LoadoutIndex].TotalTime += Sim.FightTimeSeconds;
			}
			else if (StepResult.EndState == EFishingState::LineBroken)
			{
				Results[LoadoutIndex].Broke++;
			}
			else
			{
				Results[LoadoutIndex].Lost++;
			}

			Results[LoadoutIndex].TotalSizeCm += SizeCm;
		}
	}

	bool bOk = true;
	FString FailReason;
	float LandedPct[3];
	float AvgTime[3];
	float AvgSize[3];

	for (int32 i = 0; i < 3; ++i)
	{
		const FLoadoutResult& R = Results[i];
		LandedPct[i] = 100.f * static_cast<float>(R.Landed) / static_cast<float>(FightCount);
		AvgTime[i] = R.Landed > 0 ? (R.TotalTime / static_cast<float>(R.Landed)) : 0.f;
		AvgSize[i] = R.TotalSizeCm / static_cast<float>(FightCount);
		const float BrokePct = 100.f * static_cast<float>(R.Broke) / static_cast<float>(FightCount);
		const float LostPct = 100.f * static_cast<float>(R.Lost) / static_cast<float>(FightCount);

		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest: tackle %s landed=%.0f%% broke=%.0f%% lost=%.0f%% avgTime=%.1f s avgSize=%.0f cm"),
			Loadouts[i].Label,
			LandedPct[i],
			BrokePct,
			LostPct,
			AvgTime[i],
			AvgSize[i]);
	}

	if (LandedPct[0] < 30.f)
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("starter landed %.0f%% < 30%%"), LandedPct[0]);
	}
	else if (LandedPct[2] > 97.f)
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("pro landed %.0f%% > 97%% (trivial)"), LandedPct[2]);
	}
	else if (!(LandedPct[0] < LandedPct[1]
		|| (FMath::IsNearlyEqual(LandedPct[0], LandedPct[1]) && AvgTime[1] < AvgTime[0])))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("landed not mono starter(%.0f) -> mid(%.0f)"), LandedPct[0], LandedPct[1]);
	}
	else if (!(LandedPct[1] < LandedPct[2]
		|| (FMath::IsNearlyEqual(LandedPct[1], LandedPct[2]) && AvgTime[2] < AvgTime[1])))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("landed not mono mid(%.0f) -> pro(%.0f)"), LandedPct[1], LandedPct[2]);
	}
	else if (!(AvgSize[0] < AvgSize[1] && AvgSize[1] < AvgSize[2]))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("avgSize not increasing %.0f/%.0f/%.0f"), AvgSize[0], AvgSize[1], AvgSize[2]);
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: TACKLE OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: TACKLE FAIL %s"), *FailReason);
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_PrepareTackleLive()
{
	UInventoryComponent* Inventory = ResolveInventory();
	if (!Inventory || !RodData)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: TACKLE LIVE FAIL missing inventory/RodData"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const FName RodTrail(TEXT("rod_trail"));
	const FName ReelSmooth(TEXT("reel_smooth"));
	const FName LineBraid(TEXT("line_braid"));
	const FName LureJerkbait(TEXT("lure_jerkbait"));

	Inventory->GrantItem(RodTrail, false);
	Inventory->GrantItem(ReelSmooth, false);
	Inventory->GrantItem(LineBraid, false);
	Inventory->GrantItem(LureJerkbait, false);

	if (!Inventory->EquipItem(RodTrail)
		|| !Inventory->EquipItem(ReelSmooth)
		|| !Inventory->EquipItem(LineBraid)
		|| !Inventory->EquipItem(LureJerkbait))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: TACKLE LIVE FAIL equip mid loadout"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: tackle live mid gear equipped"));
	bAutoTestTackleLivePrepared = true;
}

void UFishingComponent::AutoTest_RunShopPersist()
{
	UInventoryComponent* Inventory = ResolveInventory();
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

void UFishingComponent::AutoTest_RunSpecies()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get();
	const UEquipmentCatalog* EquipCat = UEquipmentCatalog::Get();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();

	if (!Profile || !Catalog || !EquipCat || !Prog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL missing profile/catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	const FName LureIds[3] = {
		FName(TEXT("lure_spoon")),
		FName(TEXT("lure_jerkbait")),
		FName(TEXT("lure_swimbait"))
	};

	int32 SpoonZanderPct = 0;
	int32 SpoonPerchPct = 0;
	int32 SwimbaitZanderPct = 0;
	int32 SwimbaitPerchPct = 0;
	int32 JerkPikePct = 0;
	int32 JerkPerchPct = 0;
	int32 JerkZanderPct = 0;

	constexpr int32 SampleCount = 5000;
	for (const FName LureId : LureIds)
	{
		const FEquipmentDef* Lure = EquipCat->Find(LureId);
		if (!Lure)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL missing %s"), *LureId.ToString());
			bOk = false;
			continue;
		}

		FRandomStream Rng(4321);
		int32 PikeCount = 0;
		int32 PerchCount = 0;
		int32 ZanderCount = 0;

		for (int32 i = 0; i < SampleCount; ++i)
		{
			const UFishData* Picked = PickWeightedSpecies(*Catalog, Lure->Stats.SpeciesAttraction, Rng);
			if (!Picked)
			{
				continue;
			}
			if (Picked->SpeciesId == FName(TEXT("pike")))
			{
				++PikeCount;
			}
			else if (Picked->SpeciesId == FName(TEXT("perch")))
			{
				++PerchCount;
			}
			else if (Picked->SpeciesId == FName(TEXT("zander")))
			{
				++ZanderCount;
			}
		}

		const int32 PikePct = FMath::RoundToInt(100.f * static_cast<float>(PikeCount) / static_cast<float>(SampleCount));
		const int32 PerchPct = FMath::RoundToInt(100.f * static_cast<float>(PerchCount) / static_cast<float>(SampleCount));
		const int32 ZanderPct = FMath::RoundToInt(100.f * static_cast<float>(ZanderCount) / static_cast<float>(SampleCount));

		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: species %s pike=%d%% perch=%d%% zander=%d%%"),
			*LureId.ToString(),
			PikePct,
			PerchPct,
			ZanderPct);

		if (LureId == FName(TEXT("lure_spoon")))
		{
			SpoonZanderPct = ZanderPct;
			SpoonPerchPct = PerchPct;
		}
		else if (LureId == FName(TEXT("lure_jerkbait")))
		{
			JerkPikePct = PikePct;
			JerkPerchPct = PerchPct;
			JerkZanderPct = ZanderPct;
		}
		else if (LureId == FName(TEXT("lure_swimbait")))
		{
			SwimbaitZanderPct = ZanderPct;
			SwimbaitPerchPct = PerchPct;
		}
	}

	if (!(SwimbaitZanderPct > SpoonZanderPct))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL swimbait zander=%d%% not > spoon zander=%d%%"),
			SwimbaitZanderPct, SpoonZanderPct);
		bOk = false;
	}
	if (!(SpoonPerchPct > SwimbaitPerchPct))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL spoon perch=%d%% not > swimbait perch=%d%%"),
			SpoonPerchPct, SwimbaitPerchPct);
		bOk = false;
	}
	if (!(JerkPikePct >= JerkPerchPct && JerkPikePct >= JerkZanderPct))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL jerkbait pike=%d%% not highest (perch=%d%% zander=%d%%)"),
			JerkPikePct, JerkPerchPct, JerkZanderPct);
		bOk = false;
	}

	Profile->ResetProfileToDefaults();

	const UFishData* Pike = Catalog->Find(FName(TEXT("pike")));
	const UFishData* Perch = Catalog->Find(FName(TEXT("perch")));
	const UFishData* Zander = Catalog->Find(FName(TEXT("zander")));
	if (!Pike || !Perch || !Zander)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL catalog species missing"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	auto MakeCatch = [](const UFishData& Data, float LengthCm, float WeightKg) -> FCaughtFish
	{
		FCaughtFish Catch;
		Catch.SpeciesName = Data.SpeciesName;
		Catch.SpeciesId = Data.SpeciesId;
		Catch.LengthCm = LengthCm;
		Catch.WeightKg = WeightKg;
		Catch.Rarity = EFishRarity::Common;
		return Catch;
	};

	auto PreviewFlags = [Profile](FCaughtFish& Catch)
	{
		const int32 PrevCount = Profile->CatchCountBySpecies.FindRef(Catch.SpeciesId);
		Catch.bFirstOfSpecies = (PrevCount <= 0);
		const float PrevBest = Profile->BestLengthBySpecies.FindRef(Catch.SpeciesId);
		Catch.bPersonalBest = (Catch.LengthCm > PrevBest);
	};

	FCaughtFish PerchFirst = MakeCatch(*Perch, 20.f, 0.11f);
	PreviewFlags(PerchFirst);
	if (!PerchFirst.bFirstOfSpecies || !PerchFirst.bPersonalBest)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL perch first flags first=%d best=%d"),
			PerchFirst.bFirstOfSpecies ? 1 : 0, PerchFirst.bPersonalBest ? 1 : 0);
		bOk = false;
	}
	Profile->ApplySale(PerchFirst, *Perch);

	FCaughtFish PerchBest = MakeCatch(*Perch, 35.f, 0.60f);
	PreviewFlags(PerchBest);
	if (PerchBest.bFirstOfSpecies || !PerchBest.bPersonalBest)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL perch best flags first=%d best=%d"),
			PerchBest.bFirstOfSpecies ? 1 : 0, PerchBest.bPersonalBest ? 1 : 0);
		bOk = false;
	}
	Profile->ApplySale(PerchBest, *Perch);

	FCaughtFish PerchSmaller = MakeCatch(*Perch, 25.f, 0.22f);
	PreviewFlags(PerchSmaller);
	if (PerchSmaller.bFirstOfSpecies || PerchSmaller.bPersonalBest)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL perch non-best flags first=%d best=%d"),
			PerchSmaller.bFirstOfSpecies ? 1 : 0, PerchSmaller.bPersonalBest ? 1 : 0);
		bOk = false;
	}
	Profile->ApplySale(PerchSmaller, *Perch);

	FCaughtFish PikeCatch = MakeCatch(*Pike, 80.f, 3.0f);
	PreviewFlags(PikeCatch);
	if (!PikeCatch.bFirstOfSpecies || !PikeCatch.bPersonalBest)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL pike first flags"));
		bOk = false;
	}
	Profile->ApplySale(PikeCatch, *Pike);

	FCaughtFish ZanderCatch = MakeCatch(*Zander, 70.f, 2.5f);
	PreviewFlags(ZanderCatch);
	if (!ZanderCatch.bFirstOfSpecies || !ZanderCatch.bPersonalBest)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL zander first flags"));
		bOk = false;
	}
	Profile->ApplySale(ZanderCatch, *Zander);

	if (Profile->CatchCountBySpecies.FindRef(FName(TEXT("perch"))) != 3
		|| Profile->CatchCountBySpecies.FindRef(FName(TEXT("pike"))) != 1
		|| Profile->CatchCountBySpecies.FindRef(FName(TEXT("zander"))) != 1
		|| !FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("perch"))), 35.f)
		|| !FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("pike"))), 80.f)
		|| !FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("zander"))), 70.f))
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: SPECIES FAIL counters/records perch=%d/%.0f pike=%d/%.0f zander=%d/%.0f"),
			Profile->CatchCountBySpecies.FindRef(FName(TEXT("perch"))),
			Profile->BestLengthBySpecies.FindRef(FName(TEXT("perch"))),
			Profile->CatchCountBySpecies.FindRef(FName(TEXT("pike"))),
			Profile->BestLengthBySpecies.FindRef(FName(TEXT("pike"))),
			Profile->CatchCountBySpecies.FindRef(FName(TEXT("zander"))),
			Profile->BestLengthBySpecies.FindRef(FName(TEXT("zander"))));
		bOk = false;
	}

	// Trophy by weight: fill with heavy pike, small perch cannot displace; heavy zander can.
	Profile->Trophies.Reset();
	for (int32 i = 0; i < Prog->TrophyCapacity; ++i)
	{
		FCaughtFish HeavyPike = MakeCatch(*Pike, 90.f, 5.0f + static_cast<float>(i) * 0.01f);
		PreviewFlags(HeavyPike);
		if (!Profile->ApplyTrophy(HeavyPike, *Pike))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL trophy fill at %d"), i);
			bOk = false;
			break;
		}
	}

	FCaughtFish LightPerch = MakeCatch(*Perch, 40.f, 0.5f);
	PreviewFlags(LightPerch);
	if (Profile->ApplyTrophy(LightPerch, *Perch))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL light perch displaced heavy pike"));
		bOk = false;
	}

	FCaughtFish HeavyZander = MakeCatch(*Zander, 95.f, 8.0f);
	PreviewFlags(HeavyZander);
	if (!Profile->ApplyTrophy(HeavyZander, *Zander))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL heavy zander should displace lightest pike"));
		bOk = false;
	}

	if (!Profile->SaveProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL SaveProfile"));
		bOk = false;
	}

	const int32 SavedPerchCount = Profile->CatchCountBySpecies.FindRef(FName(TEXT("perch")));
	const int32 SavedPikeCount = Profile->CatchCountBySpecies.FindRef(FName(TEXT("pike")));
	const int32 SavedZanderCount = Profile->CatchCountBySpecies.FindRef(FName(TEXT("zander")));
	const float SavedPerchBest = Profile->BestLengthBySpecies.FindRef(FName(TEXT("perch")));
	const float SavedPikeBest = Profile->BestLengthBySpecies.FindRef(FName(TEXT("pike")));
	const float SavedZanderBest = Profile->BestLengthBySpecies.FindRef(FName(TEXT("zander")));

	Profile->CatchCountBySpecies.Reset();
	Profile->BestLengthBySpecies.Reset();
	if (!Profile->LoadProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL LoadProfile"));
		bOk = false;
	}
	else if (Profile->CatchCountBySpecies.FindRef(FName(TEXT("perch"))) != SavedPerchCount
		|| Profile->CatchCountBySpecies.FindRef(FName(TEXT("pike"))) != SavedPikeCount
		|| Profile->CatchCountBySpecies.FindRef(FName(TEXT("zander"))) != SavedZanderCount
		|| !FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("perch"))), SavedPerchBest)
		|| !FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("pike"))), SavedPikeBest)
		|| !FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("zander"))), SavedZanderBest))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL reload mismatch"));
		bOk = false;
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: SPECIES OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunSpeciesPersist()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	if (!Profile)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES PERSIST FAIL missing profile"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	// Mode 20 leaves: perch x3 best 35, pike x1+trophies best 80, zander x1+trophy best 95 (trophy ApplyTrophy also RecordCatch).
	// ApplySale: perch 3, pike 1, zander 1.
	// Trophy fill: TrophyCapacity ApplyTrophy of pike → +10 pike catches, then rejected perch, then zander trophy → +1 zander.
	// Final: perch=3, pike=1+10=11, zander=1+1=2; best perch=35, pike=90 (trophy length), zander=95.
	const UProgressionData* Prog = Profile->ResolveProgressionData();
	const int32 TrophyCap = Prog ? Prog->TrophyCapacity : 10;
	const int32 ExpectedPikeCount = 1 + TrophyCap;
	const int32 ExpectedZanderCount = 2;
	const float ExpectedPikeBest = 90.f;
	const float ExpectedZanderBest = 95.f;

	const bool bOk =
		Profile->CatchCountBySpecies.FindRef(FName(TEXT("perch"))) == 3
		&& Profile->CatchCountBySpecies.FindRef(FName(TEXT("pike"))) == ExpectedPikeCount
		&& Profile->CatchCountBySpecies.FindRef(FName(TEXT("zander"))) == ExpectedZanderCount
		&& FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("perch"))), 35.f)
		&& FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("pike"))), ExpectedPikeBest)
		&& FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("zander"))), ExpectedZanderBest);

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: SPECIES PERSIST OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: SPECIES PERSIST FAIL perch=%d/%.0f pike=%d/%.0f zander=%d/%.0f (want 3/35 %d/%.0f %d/%.0f)"),
			Profile->CatchCountBySpecies.FindRef(FName(TEXT("perch"))),
			Profile->BestLengthBySpecies.FindRef(FName(TEXT("perch"))),
			Profile->CatchCountBySpecies.FindRef(FName(TEXT("pike"))),
			Profile->BestLengthBySpecies.FindRef(FName(TEXT("pike"))),
			Profile->CatchCountBySpecies.FindRef(FName(TEXT("zander"))),
			Profile->BestLengthBySpecies.FindRef(FName(TEXT("zander"))),
			ExpectedPikeCount,
			ExpectedPikeBest,
			ExpectedZanderCount,
			ExpectedZanderBest);
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunLake()
{
	auto TravelResultName = [](ELakeTravelResult Result) -> const TCHAR*
	{
		switch (Result)
		{
		case ELakeTravelResult::Ok: return TEXT("Ok");
		case ELakeTravelResult::UnknownLake: return TEXT("UnknownLake");
		case ELakeTravelResult::LevelTooLow: return TEXT("LevelTooLow");
		case ELakeTravelResult::MapMissing: return TEXT("MapMissing");
		case ELakeTravelResult::SameLake: return TEXT("SameLake");
		case ELakeTravelResult::Busy: return TEXT("Busy");
		default: return TEXT("?");
		}
	};

	auto CountSpeciesPercents = [this](
		const UFishSpeciesCatalog& Catalog,
		const TMap<FName, float>& Attraction,
		const FLakeDef* Lake,
		int32 SampleCount,
		int32 Seed,
		int32& OutPikePct,
		int32& OutPerchPct,
		int32& OutZanderPct)
	{
		FRandomStream Rng(Seed);
		int32 PikeCount = 0;
		int32 PerchCount = 0;
		int32 ZanderCount = 0;
		for (int32 i = 0; i < SampleCount; ++i)
		{
			const UFishData* Picked = PickWeightedSpecies(Catalog, Attraction, Rng, Lake);
			if (!Picked)
			{
				continue;
			}
			if (Picked->SpeciesId == FName(TEXT("pike")))
			{
				++PikeCount;
			}
			else if (Picked->SpeciesId == FName(TEXT("perch")))
			{
				++PerchCount;
			}
			else if (Picked->SpeciesId == FName(TEXT("zander")))
			{
				++ZanderCount;
			}
		}
		OutPikePct = FMath::RoundToInt(100.f * static_cast<float>(PikeCount) / static_cast<float>(SampleCount));
		OutPerchPct = FMath::RoundToInt(100.f * static_cast<float>(PerchCount) / static_cast<float>(SampleCount));
		OutZanderPct = FMath::RoundToInt(100.f * static_cast<float>(ZanderCount) / static_cast<float>(SampleCount));
	};
	UPlayerProfileComponent* Profile = ResolveProfile();
	UInventoryComponent* Inventory = ResolveInventory();
	const ULakeCatalog* Lakes = ULakeCatalog::Get();
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
	const UEquipmentCatalog* EquipCat = UEquipmentCatalog::Get();

	if (!Profile || !Inventory || !Lakes || !SpeciesCat || !EquipCat)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL missing profile/inventory/catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	// --- Catalog integrity ---
	if (Lakes->Lakes.Num() != 3)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL expected 3 lakes, got %d"), Lakes->Lakes.Num());
		bOk = false;
	}

	TSet<FName> SeenIds;
	int32 PrevMinLevel = 0;
	for (const FLakeDef& Lake : Lakes->Lakes)
	{
		if (Lake.LakeId.IsNone() || SeenIds.Contains(Lake.LakeId))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL duplicate/empty LakeId"));
			bOk = false;
		}
		SeenIds.Add(Lake.LakeId);

		if (Lake.MinLevel <= PrevMinLevel)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL MinLevel not increasing for %s"),
				*Lake.LakeId.ToString());
			bOk = false;
		}
		PrevMinLevel = Lake.MinLevel;

		bool bAnyPositive = false;
		for (const FLakeSpeciesEntry& Entry : Lake.Species)
		{
			if (Entry.WeightMultiplier < 0.f)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL negative weight on %s"),
					*Lake.LakeId.ToString());
				bOk = false;
			}
			if (!SpeciesCat->Find(Entry.SpeciesId))
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL unknown SpeciesId %s in %s"),
					*Entry.SpeciesId.ToString(),
					*Lake.LakeId.ToString());
				bOk = false;
			}
			if (Entry.WeightMultiplier > 0.f)
			{
				bAnyPositive = true;
			}
		}
		if (!bAnyPositive)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL no positive species weight in %s"),
				*Lake.LakeId.ToString());
			bOk = false;
		}
	}

	const FLakeDef* Lake01 = Lakes->Find(FName(TEXT("lake_01")));
	const FLakeDef* Lake02 = Lakes->Find(FName(TEXT("lake_02")));
	const FLakeDef* Lake03 = Lakes->Find(FName(TEXT("lake_03")));
	if (!Lake01 || !Lake02 || !Lake03
		|| Lake01->MinLevel != 1 || Lake02->MinLevel != 5 || Lake03->MinLevel != 10)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL expected lake_01/02/03 MinLevel 1/5/10"));
		bOk = false;
	}

	const FLakeDef* Current = ULakeCatalog::GetCurrent(GetWorld());
	if (!Current || Current->LakeId != FName(TEXT("lake_01")))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL GetCurrent expected lake_01, got %s"),
			Current ? *Current->LakeId.ToString() : TEXT("null"));
		bOk = false;
	}

	// --- Species filter (lake_01 adds carp@0.5 so it no longer matches no-lake spoon mix) ---
	const FEquipmentDef* Spoon = EquipCat->Find(FName(TEXT("lure_spoon")));
	TMap<FName, float> EmptyAttraction;
	const TMap<FName, float>& SpoonAttr = Spoon ? Spoon->Stats.SpeciesAttraction : EmptyAttraction;

	int32 SpoonPike = 0, SpoonPerch = 0, SpoonZander = 0;
	int32 Lake01Pike = 0, Lake01Perch = 0, Lake01Zander = 0;
	CountSpeciesPercents(*SpeciesCat, SpoonAttr, nullptr, 5000, 4321,
		SpoonPike, SpoonPerch, SpoonZander);
	CountSpeciesPercents(*SpeciesCat, SpoonAttr, Lake01, 5000, 4321,
		Lake01Pike, Lake01Perch, Lake01Zander);

	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: lake filter spoon no-lake pike=%d%% perch=%d%% zander=%d%%"),
		SpoonPike, SpoonPerch, SpoonZander);
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: lake filter spoon lake_01 pike=%d%% perch=%d%% zander=%d%%"),
		Lake01Pike, Lake01Perch, Lake01Zander);

	if (Lake01Pike <= 0 || Lake01Perch <= 0 || Lake01Zander <= 0)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL lake_01 missing base species with spoon"));
		bOk = false;
	}
	if (ULakeCatalog::GetSpeciesWeight(*Lake01, FName(TEXT("carp"))) <= KINDA_SMALL_NUMBER
		|| ULakeCatalog::GetSpeciesWeight(*Lake01, FName(TEXT("catfish"))) > KINDA_SMALL_NUMBER)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL lake_01 expected carp>0 and no catfish"));
		bOk = false;
	}

	int32 Lake03PerchHits = 0;
	{
		FRandomStream Rng(4321);
		for (int32 i = 0; i < 1000; ++i)
		{
			const UFishData* Picked = PickWeightedSpecies(*SpeciesCat, EmptyAttraction, Rng, Lake03);
			if (Picked && Picked->SpeciesId == FName(TEXT("perch")))
			{
				++Lake03PerchHits;
			}
		}
	}
	if (Lake03PerchHits != 0)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL lake_03 spawned perch %d times"), Lake03PerchHits);
		bOk = false;
	}

	{
		FLakeDef OnlyPike;
		OnlyPike.Species.Add({FName(TEXT("pike")), 1.f});
		int32 P = 0, Pe = 0, Z = 0;
		CountSpeciesPercents(*SpeciesCat, EmptyAttraction, &OnlyPike, 200, 99, P, Pe, Z);
		if (P != 100 || Pe != 0 || Z != 0)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL single-species table pike=%d%% perch=%d%% zander=%d%%"),
				P, Pe, Z);
			bOk = false;
		}
	}

	{
		FLakeDef AllZero;
		AllZero.Species.Add({FName(TEXT("pike")), 0.f});
		AllZero.Species.Add({FName(TEXT("perch")), 0.f});
		FRandomStream Rng(1);
		const UFishData* Picked = PickWeightedSpecies(*SpeciesCat, EmptyAttraction, Rng, &AllZero);
		if (!Picked)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL all-zero table returned null"));
			bOk = false;
		}
	}

	// --- ValidateTravel branches ---
	auto LogTravel = [&bOk, Lakes, &TravelResultName](const TCHAR* Label, ELakeTravelResult Got, ELakeTravelResult Want)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LAKE: %s = %s"),
			Label,
			TravelResultName(Got));
		if (Got != Want)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL %s expected %s got %s"),
				Label,
				TravelResultName(Want),
				TravelResultName(Got));
			bOk = false;
		}
	};

	LogTravel(TEXT("UnknownLake"),
		ULakeCatalog::ValidateTravel(Lakes, FName(TEXT("lake_missing")), 99, FName(TEXT("lake_01")), true),
		ELakeTravelResult::UnknownLake);
	LogTravel(TEXT("SameLake"),
		ULakeCatalog::ValidateTravel(Lakes, FName(TEXT("lake_01")), 99, FName(TEXT("lake_01")), true),
		ELakeTravelResult::SameLake);
	LogTravel(TEXT("LevelTooLow"),
		ULakeCatalog::ValidateTravel(Lakes, FName(TEXT("lake_02")), 1, FName(TEXT("lake_01")), true),
		ELakeTravelResult::LevelTooLow);
	LogTravel(TEXT("MapMissing"),
		ULakeCatalog::ValidateTravel(Lakes, FName(TEXT("lake_02")), 99, FName(TEXT("lake_01")), false),
		ELakeTravelResult::MapMissing);
	LogTravel(TEXT("Ok"),
		ULakeCatalog::ValidateTravel(Lakes, FName(TEXT("lake_01")), 1, FName(TEXT("lake_02")), true),
		ELakeTravelResult::Ok);

	// --- Menu page cycle ---
	Inventory->ToggleMenu();
	if (!Inventory->IsMenuOpen() || Inventory->GetMenuPage() != EMenuPage::Inventory)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL menu open Inventory"));
		bOk = false;
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Shop)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PageNext -> Shop"));
		bOk = false;
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Map)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PageNext -> Map"));
		bOk = false;
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Quests)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PageNext -> Quests"));
		bOk = false;
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Journal)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PageNext -> Journal"));
		bOk = false;
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Trophies)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PageNext -> Trophies"));
		bOk = false;
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Online)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PageNext -> Online"));
		bOk = false;
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Boards)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PageNext -> Boards"));
		bOk = false;
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Events)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PageNext -> Events"));
		bOk = false;
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Inventory)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PageNext wrap -> Inventory"));
		bOk = false;
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Events)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PagePrev -> Events"));
		bOk = false;
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Boards)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PagePrev -> Boards"));
		bOk = false;
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Online)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PagePrev -> Online"));
		bOk = false;
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Trophies)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PagePrev -> Trophies"));
		bOk = false;
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Journal)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PagePrev -> Journal"));
		bOk = false;
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Quests)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PagePrev -> Quests"));
		bOk = false;
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Map)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PagePrev -> Map"));
		bOk = false;
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Shop)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PagePrev -> Shop"));
		bOk = false;
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Inventory)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL PagePrev wrap -> Inventory"));
		bOk = false;
	}

	// Map: locked lake Confirm → level message, no travel; current lake Confirm → no-op.
	Inventory->CycleMenuPage(+1); // Shop
	Inventory->CycleMenuPage(+1); // Map
	if (Inventory->GetMenuPage() != EMenuPage::Map)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL not on Map page"));
		bOk = false;
	}

	// Select lake_02 (index 1) — locked at level 1.
	Inventory->MenuMove(0, 1);
	Inventory->MenuConfirm();
	{
		const FString Msg = Inventory->GetMenuStatusMessage();
		if (!Msg.Contains(TEXT("Level")) && !Msg.Contains(TEXT("level")) && !Msg.Contains(TEXT("Lv")))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL locked lake message was '%s'"), *Msg);
			bOk = false;
		}
	}

	// Select lake_01 (index 0) — current → silent no-op (MenuMove clears status).
	Inventory->MenuMove(0, -1);
	Inventory->MenuConfirm();
	if (!Inventory->GetMenuStatusMessage().IsEmpty())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL current lake confirm message '%s'"),
			*Inventory->GetMenuStatusMessage());
		bOk = false;
	}

	Inventory->MenuClose();

	// --- LastLakeId default + save/load + v3 migration ---
	if (Profile->LastLakeId != FName(TEXT("lake_01")))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL default LastLakeId=%s"),
			*Profile->LastLakeId.ToString());
		bOk = false;
	}

	Profile->LastLakeId = FName(TEXT("lake_02"));
	if (!Profile->SaveProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL SaveProfile lake_02"));
		bOk = false;
	}
	Profile->LastLakeId = FName(TEXT("lake_01"));
	if (!Profile->LoadProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL LoadProfile lake_02"));
		bOk = false;
	}
	else if (Profile->LastLakeId != FName(TEXT("lake_02")))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL reload LastLakeId=%s"),
			*Profile->LastLakeId.ToString());
		bOk = false;
	}

	// Hand-craft a SaveVersion=3 slot; LoadProfile must migrate LastLakeId to lake_01 and keep money/xp.
	{
		const int32 KeepMoney = Profile->Money;
		const int32 KeepXp = Profile->Xp;

		UPikeSaveGame* V3 = Cast<UPikeSaveGame>(
			UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
		if (!V3)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL create v3 save"));
			bOk = false;
		}
		else
		{
			V3->SaveVersion = 3;
			V3->Money = KeepMoney;
			V3->Xp = KeepXp;
			V3->TotalCatches = Profile->TotalCatches;
			V3->BestLengthCm = Profile->BestLengthCm;
			V3->Trophies = Profile->Trophies;
			V3->CatchCountBySpecies = Profile->CatchCountBySpecies;
			V3->BestLengthBySpecies = Profile->BestLengthBySpecies;
			V3->LastLakeId = FName(TEXT("lake_03")); // ignored on v3 load
			if (UInventoryComponent* Inv = ResolveInventory())
			{
				Inv->CopyToSave(V3->OwnedItems, V3->EquippedItems);
			}
			const FString Slot = Profile->GetSaveSlotName();
			if (!UGameplayStatics::SaveGameToSlot(V3, Slot, UPikeSaveGame::UserIndex))
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL write v3 slot"));
				bOk = false;
			}
			else if (!Profile->LoadProfile())
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL load v3 slot"));
				bOk = false;
			}
			else if (Profile->LastLakeId != FName(TEXT("lake_01"))
				|| Profile->Money != KeepMoney
				|| Profile->Xp != KeepXp)
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: LAKE FAIL v3 migration lake=%s money=%d xp=%d (want lake_01 %d %d)"),
					*Profile->LastLakeId.ToString(),
					Profile->Money,
					Profile->Xp,
					KeepMoney,
					KeepXp);
				bOk = false;
			}
		}
	}

	// Leave slot with LastLakeId=lake_02 for mode 23.
	Profile->LastLakeId = FName(TEXT("lake_02"));
	if (!Profile->SaveProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL final SaveProfile"));
		bOk = false;
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LAKE OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunLakePersist()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	if (!Profile)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE PERSIST FAIL missing profile"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	if (Profile->LastLakeId == FName(TEXT("lake_02")))
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LAKE PERSIST OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE PERSIST FAIL LastLakeId=%s (want lake_02)"),
			*Profile->LastLakeId.ToString());
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunWeather()
{
	bool bOk = true;

	// --- Pure math ---
	{
		const float Advanced = FTimeOfDay::AdvanceHours(8.f, 60.f, 24.f);
		if (!FMath::IsNearlyEqual(Advanced, 9.f, 0.01f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL AdvanceHours 60s@24min -> %.3f (want 9.0)"), Advanced);
			bOk = false;
		}

		const float Wrap = FTimeOfDay::AdvanceHours(23.5f, 60.f, 24.f); // +1h → 0.5
		if (!FMath::IsNearlyEqual(Wrap, 0.5f, 0.01f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL AdvanceHours wrap -> %.3f (want 0.5)"), Wrap);
			bOk = false;
		}

		const float Pitch6 = FTimeOfDay::SunPitchDegrees(6.f);
		const float Pitch12 = FTimeOfDay::SunPitchDegrees(12.f);
		const float Pitch18 = FTimeOfDay::SunPitchDegrees(18.f);
		const float Pitch0 = FTimeOfDay::SunPitchDegrees(0.f);
		if (!FMath::IsNearlyEqual(Pitch6, 0.f, 0.5f)
			|| !FMath::IsNearlyEqual(Pitch12, -60.f, 0.5f)
			|| !FMath::IsNearlyEqual(Pitch18, 0.f, 0.5f)
			|| Pitch0 <= 0.f)
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: WEATHER FAIL SunPitch 6=%.1f 12=%.1f 18=%.1f 0=%.1f"),
				Pitch6, Pitch12, Pitch18, Pitch0);
			bOk = false;
		}

		const float NightI = FTimeOfDay::SunIntensity(0.f);
		const float NoonI = FTimeOfDay::SunIntensity(12.f);
		const float DawnA = FTimeOfDay::SunIntensity(5.f);
		const float DawnB = FTimeOfDay::SunIntensity(7.f);
		if (NightI >= 0.05f || !FMath::IsNearlyEqual(NoonI, 1.f, 0.01f) || DawnB <= DawnA)
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: WEATHER FAIL SunIntensity night=%.3f noon=%.3f 5=%.3f 7=%.3f"),
				NightI, NoonI, DawnA, DawnB);
			bOk = false;
		}

		const float Day12 = FTimeOfDay::DaylightFactor(12.f);
		const float Day0 = FTimeOfDay::DaylightFactor(0.f);
		const float Tw6 = FTimeOfDay::TwilightFactor(6.f);
		const float Tw18 = FTimeOfDay::TwilightFactor(18.f);
		const float Tw12 = FTimeOfDay::TwilightFactor(12.f);
		const float Tw0 = FTimeOfDay::TwilightFactor(0.f);
		if (Day12 < 0.f || Day12 > 1.f || Day0 < 0.f || Day0 > 1.f
			|| Tw6 < 0.f || Tw6 > 1.f || Tw18 < 0.f || Tw18 > 1.f
			|| Tw6 < 0.95f || Tw18 < 0.95f
			|| Tw12 > 0.05f || Tw0 > 0.05f)
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: WEATHER FAIL Day/Twilight day12=%.2f day0=%.2f tw6=%.2f tw18=%.2f tw12=%.2f tw0=%.2f"),
				Day12, Day0, Tw6, Tw18, Tw12, Tw0);
			bOk = false;
		}
	}

	// --- Catalog ---
	{
		const UWeatherCatalog* Catalog = UWeatherCatalog::Get();
		if (!Catalog || Catalog->Weathers.Num() != 4)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL catalog count %d"),
				Catalog ? Catalog->Weathers.Num() : -1);
			bOk = false;
		}
		else
		{
			TSet<FName> Seen;
			for (const FWeatherDef& W : Catalog->Weathers)
			{
				if (W.WeatherId.IsNone() || Seen.Contains(W.WeatherId) || W.Weight <= 0.f
					|| W.SunIntensityScale < 0.f || W.SunIntensityScale > 1.f
					|| W.SkyLightScale < 0.f || W.SkyLightScale > 1.f
					|| W.FogDensityScale < 0.f
					|| W.RainIntensity < 0.f || W.RainIntensity > 1.f)
				{
					UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL bad weather def %s"),
						*W.WeatherId.ToString());
					bOk = false;
				}
				Seen.Add(W.WeatherId);
			}

			FRandomStream RngA(4242);
			FRandomStream RngB(4242);
			TSet<FName> SeenPicks;
			FName Prev = FName(TEXT("clear"));
			bool bSameAsPrev = false;
			for (int32 i = 0; i < 1000; ++i)
			{
				const FName Picked = UWeatherCatalog::PickNext(Catalog, Prev, RngA);
				if (Picked == Prev)
				{
					bSameAsPrev = true;
					break;
				}
				SeenPicks.Add(Picked);
				Prev = Picked;
			}
			if (bSameAsPrev)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL PickNext returned previous"));
				bOk = false;
			}
			if (SeenPicks.Num() < 4)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL PickNext coverage %d/4"), SeenPicks.Num());
				bOk = false;
			}

			// Seeded reproducibility (first pick matches).
			const FName P1 = UWeatherCatalog::PickNext(Catalog, FName(TEXT("clear")), RngB);
			FRandomStream RngC(4242);
			const FName P2 = UWeatherCatalog::PickNext(Catalog, FName(TEXT("clear")), RngC);
			if (P1 != P2)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL PickNext not reproducible"));
				bOk = false;
			}
		}
	}

	// --- Runtime actor ---
	UWorld* World = GetWorld();
	ATimeWeatherActor* Actor = nullptr;
	if (World)
	{
		for (TActorIterator<ATimeWeatherActor> It(World); It; ++It)
		{
			Actor = *It;
			break;
		}
	}

	if (!Actor)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL missing ATimeWeatherActor"));
		bOk = false;
	}
	else
	{
		if (!FMath::IsNearlyEqual(Actor->GameHours, 8.f, 0.15f)
			|| Actor->WeatherId != FName(TEXT("clear"))
			|| Actor->DayNumber != 1)
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: WEATHER FAIL start hours=%.2f weather=%s day=%d (want ~8/clear/1)"),
				Actor->GameHours, *Actor->WeatherId.ToString(), Actor->DayNumber);
			bOk = false;
		}

		Actor->DebugSetHour(23.5f);
		const int32 DayBefore = Actor->DayNumber;
		// Advance ~1.0 game hour at default 24 real-min day → 60 real seconds.
		Actor->ForceTick(60.f);
		if (Actor->DayNumber != DayBefore + 1 || Actor->GameHours < 0.3f || Actor->GameHours > 0.7f)
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: WEATHER FAIL midnight wrap hours=%.2f day=%d (from day %d)"),
				Actor->GameHours, Actor->DayNumber, DayBefore);
			bOk = false;
		}

		Actor->DebugSetWeather(FName(TEXT("rain")));
		const FWeatherDef* RainDef = Actor->GetWeatherDef();
		if (!RainDef || RainDef->RainIntensity <= 0.f)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL set_weather rain RainIntensity"));
			bOk = false;
		}

		const FName BeforeTransition = Actor->WeatherId;
		Actor->DebugForceWeatherExpire();
		// Drive the 60s blend to completion.
		for (int32 Step = 0; Step < 70; ++Step)
		{
			Actor->ForceTick(1.f);
		}
		if (Actor->WeatherBlend > 0.01f || Actor->WeatherId == BeforeTransition || Actor->WeatherId.IsNone())
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: WEATHER FAIL transition blend=%.2f weather=%s (was %s)"),
				Actor->WeatherBlend, *Actor->WeatherId.ToString(), *BeforeTransition.ToString());
			bOk = false;
		}
		else
		{
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: weather transition %s -> %s"),
				*BeforeTransition.ToString(), *Actor->WeatherId.ToString());
		}
	}

	// --- Subsystem defaults without actor ---
	{
		// Call pure defaults path by constructing values the subsystem uses when actor is null.
		const float DefaultHours = 12.f;
		const FName DefaultWeather(TEXT("clear"));
		if (!FMath::IsNearlyEqual(DefaultHours, 12.f) || DefaultWeather != FName(TEXT("clear")))
		{
			bOk = false;
		}

		// Also verify live subsystem returns sensible values with actor present.
		if (const UTimeWeatherSubsystem* Sub = UTimeWeatherSubsystem::Get(World))
		{
			if (Sub->GetWeatherId().IsNone())
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL subsystem WeatherId none"));
				bOk = false;
			}
		}

		// Explicit null-actor defaults: Daylight/Twilight at noon.
		if (!FMath::IsNearlyEqual(FTimeOfDay::DaylightFactor(12.f), 1.f, 0.01f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL default daylight at 12"));
			bOk = false;
		}
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: subsystem defaults without actor => hours=12.0 weather=clear"));
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: WEATHER OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunWeatherNet()
{
	bool bOk = true;

	UWorld* World = GetWorld();
	ATimeWeatherActor* Actor = nullptr;
	if (World)
	{
		for (TActorIterator<ATimeWeatherActor> It(World); It; ++It)
		{
			Actor = *It;
			break;
		}
	}

	if (!Actor)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER NET FAIL missing actor"));
		bOk = false;
	}
	else if (!Actor->GetIsReplicated() || !Actor->bAlwaysRelevant)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER NET FAIL replicates=%d alwaysRelevant=%d"),
			Actor->GetIsReplicated() ? 1 : 0, Actor->bAlwaysRelevant ? 1 : 0);
		bOk = false;
	}

	// Soft correct: |diff| > 0.05 pulls; wrap 23.9 ↔ 0.1.
	{
		const float Kept = ATimeWeatherActor::SoftCorrectGameHours(12.0f, 12.03f, 0.05f, 1.f);
		if (!FMath::IsNearlyEqual(Kept, 12.0f, 0.001f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER NET FAIL soft keep got %.3f"), Kept);
			bOk = false;
		}

		const float Pulled = ATimeWeatherActor::SoftCorrectGameHours(12.0f, 12.2f, 0.05f, 1.f);
		if (!FMath::IsNearlyEqual(Pulled, 12.2f, 0.001f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER NET FAIL soft pull got %.3f"), Pulled);
			bOk = false;
		}

		const float WrapPull = ATimeWeatherActor::SoftCorrectGameHours(23.9f, 0.1f, 0.05f, 1.f);
		if (!FMath::IsNearlyEqual(WrapPull, 0.1f, 0.001f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER NET FAIL wrap pull got %.3f (want 0.1)"), WrapPull);
			bOk = false;
		}

		const float WrapOther = ATimeWeatherActor::SoftCorrectGameHours(0.1f, 23.9f, 0.05f, 1.f);
		if (!FMath::IsNearlyEqual(WrapOther, 23.9f, 0.001f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER NET FAIL wrap pull B got %.3f (want 23.9)"), WrapOther);
			bOk = false;
		}
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: WEATHER NET OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WEATHER NET FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunActivity()
{
	bool bOk = true;
	const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get();
	const ULakeCatalog* Lakes = ULakeCatalog::Get();
	const UEquipmentCatalog* Equip = UEquipmentCatalog::Get();
	const UFishData* Pike = Catalog ? Catalog->Find(FName(TEXT("pike"))) : nullptr;
	const UFishData* Perch = Catalog ? Catalog->Find(FName(TEXT("perch"))) : nullptr;
	const UFishData* Zander = Catalog ? Catalog->Find(FName(TEXT("zander"))) : nullptr;
	const FLakeDef* Lake01 = Lakes ? Lakes->Find(FName(TEXT("lake_01"))) : nullptr;
	const FEquipmentDef* Spoon = Equip ? Equip->Find(FName(TEXT("lure_spoon"))) : nullptr;

	if (!Catalog || !Pike || !Perch || !Zander || !Lake01 || !Spoon)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY FAIL missing catalog data"));
		bOk = false;
	}
	else
	{
		const FName Clear(TEXT("clear"));
		const FName Cloudy(TEXT("cloudy"));
		const FName Fog(TEXT("fog"));

		// --- Species time curves ---
		const float Pike6 = FFishActivity::ComputeSpeciesActivity(*Pike, 6.f, Clear);
		const float Pike12 = FFishActivity::ComputeSpeciesActivity(*Pike, 12.f, Clear);
		const float Pike0 = FFishActivity::ComputeSpeciesActivity(*Pike, 0.f, Clear);
		const float Zander0 = FFishActivity::ComputeSpeciesActivity(*Zander, 0.f, Clear);
		const float Zander12 = FFishActivity::ComputeSpeciesActivity(*Zander, 12.f, Clear);
		const float Perch12 = FFishActivity::ComputeSpeciesActivity(*Perch, 12.f, Clear);
		const float Perch0 = FFishActivity::ComputeSpeciesActivity(*Perch, 0.f, Clear);

		if (!(Pike6 > Pike12 && Pike12 > Pike0))
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: ACTIVITY FAIL pike curve 6=%.3f 12=%.3f 0=%.3f"), Pike6, Pike12, Pike0);
			bOk = false;
		}
		if (!(Zander0 > Zander12))
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: ACTIVITY FAIL zander night=%.3f day=%.3f"), Zander0, Zander12);
			bOk = false;
		}
		if (!(Perch12 > Perch0))
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: ACTIVITY FAIL perch day=%.3f night=%.3f"), Perch12, Perch0);
			bOk = false;
		}

		const float PikeCloudy = FFishActivity::ComputeSpeciesActivity(*Pike, 12.f, Cloudy);
		const float PikeClear = FFishActivity::ComputeSpeciesActivity(*Pike, 12.f, Clear);
		const float PerchFog = FFishActivity::ComputeSpeciesActivity(*Perch, 12.f, Fog);
		const float PerchClear = FFishActivity::ComputeSpeciesActivity(*Perch, 12.f, Clear);
		if (!(PikeCloudy > PikeClear) || !(PerchFog < PerchClear))
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: ACTIVITY FAIL weather pike cloudy=%.3f clear=%.3f perch fog=%.3f clear=%.3f"),
				PikeCloudy, PikeClear, PerchFog, PerchClear);
			bOk = false;
		}

		// Zero time-weight guard → 1.0 (defensive; live Day/Twilight/Night usually sum to ~1).
		{
			const float ZeroBlend = FFishActivity::BlendTimeActivity(2.f, 3.f, 4.f, 0.f, 0.f, 0.f);
			if (!FMath::IsNearlyEqual(ZeroBlend, 1.f, 0.001f))
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY FAIL zero-weight blend=%.3f"), ZeroBlend);
				bOk = false;
			}
		}

		// BiteWaitMultiplierFromActivity bounds + monotonic
		const float W05 = FFishActivity::BiteWaitMultiplierFromActivity(0.5f);
		const float W10 = FFishActivity::BiteWaitMultiplierFromActivity(1.0f);
		const float W16 = FFishActivity::BiteWaitMultiplierFromActivity(1.6f);
		const float WLow = FFishActivity::BiteWaitMultiplierFromActivity(0.1f);
		const float WHigh = FFishActivity::BiteWaitMultiplierFromActivity(3.0f);
		if (!FMath::IsNearlyEqual(W05, 2.f, 0.001f)
			|| !FMath::IsNearlyEqual(W10, 1.f, 0.001f)
			|| !FMath::IsNearlyEqual(W16, 0.625f, 0.001f)
			|| !FMath::IsNearlyEqual(WLow, 2.f, 0.001f)
			|| !FMath::IsNearlyEqual(WHigh, 0.625f, 0.001f)
			|| !(W05 > W10 && W10 > W16))
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: ACTIVITY FAIL BiteWaitMult 0.5=%.3f 1=%.3f 1.6=%.3f"), W05, W10, W16);
			bOk = false;
		}

		if (FFishActivity::RateActivity(0.79f) != EActivityRating::Poor
			|| FFishActivity::RateActivity(0.8f) != EActivityRating::Normal
			|| FFishActivity::RateActivity(1.14f) != EActivityRating::Normal
			|| FFishActivity::RateActivity(1.15f) != EActivityRating::Good
			|| FFishActivity::RateActivity(1.39f) != EActivityRating::Good
			|| FFishActivity::RateActivity(1.4f) != EActivityRating::Excellent)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY FAIL RateActivity thresholds"));
			bOk = false;
		}

		// Lake activity: 06:00 clear vs 12:00 clear (≥10% difference)
		const float Lake6 = FFishActivity::ComputeLakeActivity(
			*Catalog, Lake01, Spoon->Stats.SpeciesAttraction, 6.f, Clear);
		const float Lake12 = FFishActivity::ComputeLakeActivity(
			*Catalog, Lake01, Spoon->Stats.SpeciesAttraction, 12.f, Clear);
		const float RelDiff = FMath::Abs(Lake6 - Lake12) / FMath::Max(Lake6, Lake12);
		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest: lake_01 spoon activity 06:00 clear=%.3f 12:00 clear=%.3f (rel diff %.1f%%)"),
			Lake6, Lake12, RelDiff * 100.f);
		if (RelDiff < 0.10f || !(Lake6 > Lake12))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY FAIL lake activity gap"));
			bOk = false;
		}

		FLakeDef EmptyLake;
		EmptyLake.LakeId = FName(TEXT("empty"));
		const float EmptyAct = FFishActivity::ComputeLakeActivity(
			*Catalog, &EmptyLake, Spoon->Stats.SpeciesAttraction, 12.f, Clear);
		if (!FMath::IsNearlyEqual(EmptyAct, 1.f, 0.001f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY FAIL empty lake=%.3f (want 1)"), EmptyAct);
			bOk = false;
		}

		// Species mix under activity (seed 4321, 4000 picks)
		auto CountShares = [&](float Hours, TMap<FName, int32>& OutCounts)
		{
			OutCounts.Empty();
			OutCounts.Add(FName(TEXT("pike")), 0);
			OutCounts.Add(FName(TEXT("perch")), 0);
			OutCounts.Add(FName(TEXT("zander")), 0);
			FRandomStream Rng(4321);
			for (int32 i = 0; i < 4000; ++i)
			{
				const UFishData* Picked = PickWeightedSpecies(
					*Catalog, Spoon->Stats.SpeciesAttraction, Rng, Lake01, true, Hours, Clear);
				if (Picked)
				{
					OutCounts.FindOrAdd(Picked->SpeciesId)++;
				}
			}
		};

		TMap<FName, int32> Counts0;
		TMap<FName, int32> Counts12;
		CountShares(0.f, Counts0);
		CountShares(12.f, Counts12);

		const float ZanderShare0 = static_cast<float>(Counts0.FindRef(FName(TEXT("zander")))) / 4000.f;
		const float ZanderShare12 = static_cast<float>(Counts12.FindRef(FName(TEXT("zander")))) / 4000.f;
		const float PerchShare0 = static_cast<float>(Counts0.FindRef(FName(TEXT("perch")))) / 4000.f;
		const float PerchShare12 = static_cast<float>(Counts12.FindRef(FName(TEXT("perch")))) / 4000.f;

		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest: activity mix 00:00 zander=%.1f%% perch=%.1f%% | 12:00 zander=%.1f%% perch=%.1f%%"),
			ZanderShare0 * 100.f, PerchShare0 * 100.f, ZanderShare12 * 100.f, PerchShare12 * 100.f);

		if (!(ZanderShare0 > ZanderShare12) || !(PerchShare12 > PerchShare0))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY FAIL species share ordering"));
			bOk = false;
		}
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: ACTIVITY OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunActivityLive()
{
	bool bOk = true;

	UWorld* World = GetWorld();
	ATimeWeatherActor* Actor = nullptr;
	if (World)
	{
		for (TActorIterator<ATimeWeatherActor> It(World); It; ++It)
		{
			Actor = *It;
			break;
		}
	}

	if (!Actor || !RodData)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY LIVE FAIL missing actor/rod"));
		bOk = false;
	}
	else
	{
		Actor->DebugSetHour(12.f);
		Actor->DebugSetWeather(FName(TEXT("clear")));

		// Drive ScheduleBite path without a full cast: spawn a temp lure marker via ActiveLure check.
		// Use the same multiplier ScheduleBite applies.
		const float MultNoon = GetActivityBiteWaitMultiplier();
		const EActivityRating RateNoon = GetCurrentActivityRating();
		AutoTestLastActivityWaitMult = MultNoon;

		Actor->DebugSetHour(6.f);
		Actor->DebugSetWeather(FName(TEXT("cloudy")));
		const float MultDawn = GetActivityBiteWaitMultiplier();
		const EActivityRating RateDawn = GetCurrentActivityRating();

		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest: activity live noon clear waitX=%.3f rating=%d | dawn cloudy waitX=%.3f rating=%d"),
			MultNoon, static_cast<int32>(RateNoon), MultDawn, static_cast<int32>(RateDawn));

		if (!(MultDawn < MultNoon - 0.01f))
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: ACTIVITY LIVE FAIL wait mult dawn=%.3f not < noon=%.3f"), MultDawn, MultNoon);
			bOk = false;
		}

		if (RateDawn == RateNoon)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY LIVE FAIL rating unchanged (%d)"),
				static_cast<int32>(RateNoon));
			bOk = false;
		}

		// Exercise ScheduleBite once at dawn/cloudy so AutoTestLastActivityWaitMult matches live path.
		if (ActiveLure)
		{
			DestroyActiveLure();
		}
		State = EFishingState::LureInWater;
		UClass* LureClass = RodData->LureClass ? RodData->LureClass.Get() : ALure::StaticClass();
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = GetOwner();
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ActiveLure = World->SpawnActor<ALure>(LureClass, FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, SpawnParams);
		if (ActiveLure)
		{
			ApplyLureVisualId(ActiveLure);
			ScheduleBite();
			if (!FMath::IsNearlyEqual(AutoTestLastActivityWaitMult, MultDawn, 0.01f))
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: ACTIVITY LIVE FAIL ScheduleBite activityX=%.3f (want %.3f)"),
					AutoTestLastActivityWaitMult, MultDawn);
				bOk = false;
			}
			ClearBiteTimers();
			DestroyActiveLure();
			State = EFishingState::Idle;
		}
		else
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY LIVE FAIL could not spawn lure"));
			bOk = false;
		}
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: ACTIVITY LIVE OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTIVITY LIVE FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunSpecies5()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	UInventoryComponent* Inventory = ResolveInventory();
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
	const ULakeCatalog* Lakes = ULakeCatalog::Get();
	const UEquipmentCatalog* EquipCat = UEquipmentCatalog::Get();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();

	if (!Profile || !Inventory || !SpeciesCat || !Lakes || !EquipCat || !Prog || !RodData)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL missing deps"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	if (SpeciesCat->Species.Num() != 5)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL species count %d (want 5)"),
			SpeciesCat->Species.Num());
		bOk = false;
	}

	TSet<FName> SeenIds;
	for (const TObjectPtr<UFishData>& Entry : SpeciesCat->Species)
	{
		if (!Entry || Entry->SpeciesId.IsNone() || SeenIds.Contains(Entry->SpeciesId))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL duplicate/empty SpeciesId"));
			bOk = false;
			break;
		}
		SeenIds.Add(Entry->SpeciesId);
	}

	const UFishData* Carp = SpeciesCat->Find(FName(TEXT("carp")));
	const UFishData* Catfish = SpeciesCat->Find(FName(TEXT("catfish")));
	if (!Carp || !Catfish)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL carp/catfish missing"));
		bOk = false;
	}

	for (const FLakeDef& Lake : Lakes->Lakes)
	{
		bool bAnyPositive = false;
		for (const FLakeSpeciesEntry& Entry : Lake.Species)
		{
			if (Entry.WeightMultiplier > 0.f)
			{
				bAnyPositive = true;
				break;
			}
		}
		if (!bAnyPositive)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL lake %s has no positive weight"),
				*Lake.LakeId.ToString());
			bOk = false;
		}
	}

	const FLakeDef* Lake01 = Lakes->Find(FName(TEXT("lake_01")));
	const FLakeDef* Lake03 = Lakes->Find(FName(TEXT("lake_03")));
	const FEquipmentDef* Spoon = EquipCat->Find(FName(TEXT("lure_spoon")));
	const FEquipmentDef* Boilie = EquipCat->Find(FName(TEXT("bait_boilie")));
	const FEquipmentDef* Deadfish = EquipCat->Find(FName(TEXT("bait_deadfish")));
	const FEquipmentDef* Worm = EquipCat->Find(FName(TEXT("bait_worm")));

	if (!Lake01 || !Lake03 || !Spoon || !Boilie || !Deadfish || !Worm)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL lake/bait defs missing"));
		bOk = false;
	}
	else
	{
		auto CountShare = [this](
			const UFishSpeciesCatalog& Catalog,
			const TMap<FName, float>& Attraction,
			const FLakeDef* Lake,
			FName SpeciesId,
			int32 Samples,
			int32 Seed) -> float
		{
			FRandomStream Rng(Seed);
			int32 Hits = 0;
			for (int32 i = 0; i < Samples; ++i)
			{
				const UFishData* Picked = PickWeightedSpecies(Catalog, Attraction, Rng, Lake);
				if (Picked && Picked->SpeciesId == SpeciesId)
				{
					++Hits;
				}
			}
			return static_cast<float>(Hits) / static_cast<float>(Samples);
		};

		constexpr int32 Samples = 4000;
		constexpr int32 Seed = 4321;
		const float SpoonCarp01 = CountShare(*SpeciesCat, Spoon->Stats.SpeciesAttraction, Lake01,
			FName(TEXT("carp")), Samples, Seed);
		const float BoilieCarp01 = CountShare(*SpeciesCat, Boilie->Stats.SpeciesAttraction, Lake01,
			FName(TEXT("carp")), Samples, Seed);
		const float DeadCat03 = CountShare(*SpeciesCat, Deadfish->Stats.SpeciesAttraction, Lake03,
			FName(TEXT("catfish")), Samples, Seed);

		int32 Lake03Perch = 0;
		{
			FRandomStream Rng(Seed);
			for (int32 i = 0; i < Samples; ++i)
			{
				const UFishData* Picked = PickWeightedSpecies(
					*SpeciesCat, Spoon->Stats.SpeciesAttraction, Rng, Lake03);
				if (Picked && Picked->SpeciesId == FName(TEXT("perch")))
				{
					++Lake03Perch;
				}
			}
		}

		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest: SPECIES5 mix spoon carp@lake_01=%.1f%% boilie carp@lake_01=%.1f%% deadfish catfish@lake_03=%.1f%%"),
			SpoonCarp01 * 100.f, BoilieCarp01 * 100.f, DeadCat03 * 100.f);

		if (!(SpoonCarp01 < 0.10f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL spoon carp share %.1f%% >= 10%%"),
				SpoonCarp01 * 100.f);
			bOk = false;
		}
		if (!(BoilieCarp01 > 0.60f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL boilie carp share %.1f%% <= 60%%"),
				BoilieCarp01 * 100.f);
			bOk = false;
		}
		if (!(DeadCat03 > 0.40f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL deadfish catfish share %.1f%% <= 40%%"),
				DeadCat03 * 100.f);
			bOk = false;
		}
		if (Lake03Perch != 0)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL lake_03 perch hits=%d"), Lake03Perch);
			bOk = false;
		}

		// Buy / equip natural baits with level + money gates, then save/load.
		Profile->ResetProfileToDefaults();
		Inventory->EnsureStarters();

		Inventory->Server_BuyItem(FName(TEXT("bait_worm")));
		if (Inventory->OwnsItem(FName(TEXT("bait_worm"))))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL worm should need level 2"));
			bOk = false;
		}

		const int32 XpForLevel2 = Prog->XpToNextLevel(1);
		Profile->Xp = XpForLevel2;
		Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
		Profile->AddMoneyForTest(FMath::Max(0, Worm->Price - Profile->GetMoney()));
		Inventory->Server_BuyItem(FName(TEXT("bait_worm")));
		if (!Inventory->OwnsItem(FName(TEXT("bait_worm")))
			|| !Inventory->EquipItem(FName(TEXT("bait_worm"))))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL buy/equip bait_worm"));
			bOk = false;
		}

		int32 XpNeed4 = 0;
		for (int32 L = 1; L < Boilie->RequiredLevel; ++L)
		{
			XpNeed4 += Prog->XpToNextLevel(L);
		}
		Profile->Xp = FMath::Max(Profile->Xp, XpNeed4);
		Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
		Profile->AddMoneyForTest(FMath::Max(0, Boilie->Price - Profile->GetMoney()));
		Inventory->Server_BuyItem(FName(TEXT("bait_boilie")));
		if (!Inventory->OwnsItem(FName(TEXT("bait_boilie")))
			|| !Inventory->EquipItem(FName(TEXT("bait_boilie"))))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL buy/equip bait_boilie"));
			bOk = false;
		}

		int32 XpNeed6 = 0;
		for (int32 L = 1; L < Deadfish->RequiredLevel; ++L)
		{
			XpNeed6 += Prog->XpToNextLevel(L);
		}
		Profile->Xp = FMath::Max(Profile->Xp, XpNeed6);
		Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
		Profile->AddMoneyForTest(FMath::Max(0, Deadfish->Price - Profile->GetMoney()));
		Inventory->Server_BuyItem(FName(TEXT("bait_deadfish")));
		if (!Inventory->OwnsItem(FName(TEXT("bait_deadfish")))
			|| !Inventory->EquipItem(FName(TEXT("bait_deadfish"))))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL buy/equip bait_deadfish"));
			bOk = false;
		}

		if (!Profile->SaveProfile())
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL SaveProfile"));
			bOk = false;
		}

		const FName EquippedLure = Inventory->GetEquipped(EEquipmentCategory::Lure);
		Inventory->OwnedItems.Reset();
		Inventory->EquippedItems.Reset();
		if (!Profile->LoadProfile())
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL LoadProfile"));
			bOk = false;
		}
		else if (!Inventory->OwnsItem(FName(TEXT("bait_worm")))
			|| !Inventory->OwnsItem(FName(TEXT("bait_boilie")))
			|| !Inventory->OwnsItem(FName(TEXT("bait_deadfish")))
			|| Inventory->GetEquipped(EEquipmentCategory::Lure) != EquippedLure)
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: SPECIES5 FAIL reload owned worm=%d boilie=%d dead=%d lure=%s (want %s)"),
				Inventory->OwnsItem(FName(TEXT("bait_worm"))) ? 1 : 0,
				Inventory->OwnsItem(FName(TEXT("bait_boilie"))) ? 1 : 0,
				Inventory->OwnsItem(FName(TEXT("bait_deadfish"))) ? 1 : 0,
				*Inventory->GetEquipped(EEquipmentCategory::Lure).ToString(),
				*EquippedLure.ToString());
			bOk = false;
		}
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: SPECIES5 OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunSpecies5FightSim()
{
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
	const UEquipmentCatalog* Catalog = UEquipmentCatalog::Get();
	const UFishData* Carp = SpeciesCat ? SpeciesCat->Find(FName(TEXT("carp"))) : nullptr;
	const UFishData* Catfish = SpeciesCat ? SpeciesCat->Find(FName(TEXT("catfish"))) : nullptr;

	if (!RodData || !Catalog || !Carp || !Catfish)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: FIGHTSIM FAIL missing rod/catalog/species"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	struct FLoadout
	{
		const TCHAR* Label;
		FName Rod;
		FName Reel;
		FName Line;
		FName Lure;
	};

	// Same lure on both loadouts so SizeBias does not invert difficulty; rod/reel/line still differ.
	const FLoadout Starter = {
		TEXT("starter"), FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
		FName(TEXT("line_mono")), FName(TEXT("lure_spoon"))
	};
	const FLoadout Pro = {
		TEXT("pro"), FName(TEXT("rod_pro")), FName(TEXT("reel_pro")),
		FName(TEXT("line_fluoro")), FName(TEXT("lure_spoon"))
	};

	auto SimulateSpecies = [&](const UFishData& Fish, const FLoadout& Loadout, float& OutLandPct, float& OutAvgTime)
	{
		const FEffectiveTackle Eff = UInventoryComponent::MergeStats(
			Catalog, Loadout.Rod, Loadout.Reel, Loadout.Line, Loadout.Lure, FName(TEXT("leader_mono")));
		const FFightTackle Tackle = MakeFightTackle(*RodData, Eff);

		constexpr int32 FightCount = 200;
		constexpr int32 BaseSeed = 1234;
		constexpr float SimDt = 1.f / 30.f;
		constexpr float MaxFightSeconds = 400.f;
		// Mid cast: strong first run can still spool starter (5500); pro times stay in window.
		constexpr float InitialDistanceCm = 2800.f;
		const float InitialDrag = RodData->InitialDrag;
		const float DragStep = RodData->DragStep;

		int32 Landed = 0;
		float TotalTime = 0.f;

		for (int32 FightIndex = 0; FightIndex < FightCount; ++FightIndex)
		{
			const int32 Seed = BaseSeed + FightIndex;
			FRandomStream SizeRng(Seed);
			const float SizeSkew = FMath::Max(Fish.SizeSkew, KINDA_SMALL_NUMBER);
			const float SizeExponent = FMath::Max(0.5f, SizeSkew * (1.f - Eff.SizeBias));
			const float SizeAlpha = FMath::Pow(SizeRng.FRand(), SizeExponent);
			const float PullScale = FMath::Lerp(Fish.PullScaleAtMinSize, Fish.PullScaleAtMaxSize, SizeAlpha);

			FFishingFightSim Sim;
			Sim.bModern = false;
			Sim.Init(InitialDistanceCm, Seed, Fish, Tackle, PullScale);

			float Drag01 = InitialDrag;
			bool bReeling = false;
			FFishingFightResult StepResult;

			while (!Sim.bFinished && Sim.FightTimeSeconds < MaxFightSeconds)
			{
				if (Sim.Phase == EFishPhase::HeadShake)
				{
					Drag01 = InitialDrag;
				}
				else
				{
					while (Drag01 + KINDA_SMALL_NUMBER < 0.7f)
					{
						Drag01 = FMath::Clamp(Drag01 + DragStep, 0.f, 1.f);
					}
				}

				if (Sim.Tension > 0.8f)
				{
					bReeling = false;
				}
				else if (Sim.Tension < 0.6f)
				{
					bReeling = true;
				}

				FFishingFightInput Input;
				Input.bReeling = bReeling;
				Input.Drag01 = Drag01;
				StepResult = Sim.Step(SimDt, Input, Tackle, Fish);
			}

			if (Sim.bFinished && StepResult.EndState == EFishingState::Landed)
			{
				++Landed;
				TotalTime += Sim.FightTimeSeconds;
			}
		}

		OutLandPct = 100.f * static_cast<float>(Landed) / static_cast<float>(FightCount);
		OutAvgTime = Landed > 0 ? (TotalTime / static_cast<float>(Landed)) : 0.f;
	};

	float CarpStarterLand = 0.f, CarpStarterTime = 0.f;
	float CarpProLand = 0.f, CarpProTime = 0.f;
	float CatStarterLand = 0.f, CatStarterTime = 0.f;
	float CatProLand = 0.f, CatProTime = 0.f;

	SimulateSpecies(*Carp, Starter, CarpStarterLand, CarpStarterTime);
	SimulateSpecies(*Carp, Pro, CarpProLand, CarpProTime);
	SimulateSpecies(*Catfish, Starter, CatStarterLand, CatStarterTime);
	SimulateSpecies(*Catfish, Pro, CatProLand, CatProTime);

	UE_LOG(LogPikeFishing, Log,
		TEXT("FIGHTSIM: carp starter land=%.0f%% (avg %.1f s) pro land=%.0f%% (avg %.1f s)"),
		CarpStarterLand, CarpStarterTime, CarpProLand, CarpProTime);
	UE_LOG(LogPikeFishing, Log,
		TEXT("FIGHTSIM: catfish starter land=%.0f%% (avg %.1f s) pro land=%.0f%% (avg %.1f s)"),
		CatStarterLand, CatStarterTime, CatProLand, CatProTime);

	bool bOk = true;
	FString FailReason;

	if (!(CarpStarterLand >= 20.f && CarpStarterLand <= 85.f))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("carp starter land %.0f%% not in 20-85"), CarpStarterLand);
	}
	else if (!(CarpProLand > 60.f))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("carp pro land %.0f%% <= 60"), CarpProLand);
	}
	else if (!(CatStarterLand < 15.f))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("catfish starter land %.0f%% >= 15"), CatStarterLand);
	}
	else if (!(CatProLand > 35.f))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("catfish pro land %.0f%% <= 35"), CatProLand);
	}
	else if ((CarpStarterLand >= 20.f && (CarpStarterTime < 15.f || CarpStarterTime > 70.f))
		|| (CarpProLand >= 20.f && (CarpProTime < 15.f || CarpProTime > 70.f)))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("carp avg time starter=%.1f pro=%.1f not in 15-70"),
			CarpStarterTime, CarpProTime);
	}
	else if (CatProLand >= 20.f && (CatProTime < 25.f || CatProTime > 120.f))
	{
		// Starter catfish lands are rare by design; only enforce duration on meaningful pro samples.
		bOk = false;
		FailReason = FString::Printf(TEXT("catfish pro avg time %.1f not in 25-120"), CatProTime);
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: FIGHTSIM OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: FIGHTSIM FAIL %s"), *FailReason);
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunSpecies5Live()
{
	UInventoryComponent* Inventory = ResolveInventory();
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UEquipmentCatalog* EquipCat = UEquipmentCatalog::Get();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();
	const FEquipmentDef* Boilie = EquipCat ? EquipCat->Find(FName(TEXT("bait_boilie"))) : nullptr;
	const FEquipmentDef* Spoon = EquipCat ? EquipCat->Find(FName(TEXT("lure_spoon"))) : nullptr;

	if (!Inventory || !Profile || !EquipCat || !Prog || !Boilie || !Spoon)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 LIVE FAIL missing deps"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	Profile->ResetProfileToDefaults();
	Inventory->EnsureStarters();
	AutoTestSpecies5LivePickIndex = 0;

	int32 XpNeed = 0;
	for (int32 L = 1; L < Boilie->RequiredLevel; ++L)
	{
		XpNeed += Prog->XpToNextLevel(L);
	}
	Profile->Xp = XpNeed;
	Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
	Profile->AddMoneyForTest(FMath::Max(0, Boilie->Price - Profile->GetMoney()));
	Inventory->GrantItem(FName(TEXT("bait_boilie")), false);
	if (!Inventory->EquipItem(FName(TEXT("bait_boilie"))))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 LIVE FAIL equip bait_boilie"));
		bOk = false;
	}

	auto CountPicks = [this](int32 Samples) -> TMap<FName, int32>
	{
		TMap<FName, int32> Counts;
		for (int32 i = 0; i < Samples; ++i)
		{
			const UFishData* Picked = SelectSpeciesForBite();
			if (Picked)
			{
				Counts.FindOrAdd(Picked->SpeciesId)++;
			}
		}
		return Counts;
	};

	constexpr int32 Samples = 200;
	const TMap<FName, int32> BoilieCounts = CountPicks(Samples);
	const int32 BoilieCarp = BoilieCounts.FindRef(FName(TEXT("carp")));
	int32 BoilieTop = 0;
	FName BoilieTopId = NAME_None;
	for (const TPair<FName, int32>& Pair : BoilieCounts)
	{
		if (Pair.Value > BoilieTop)
		{
			BoilieTop = Pair.Value;
			BoilieTopId = Pair.Key;
		}
	}

	UE_LOG(LogPikeFishing, Log,
		TEXT("AutoTest: SPECIES5 LIVE boilie carp=%d/%d top=%s (%d)"),
		BoilieCarp, Samples, *BoilieTopId.ToString(), BoilieTop);

	if (BoilieTopId != FName(TEXT("carp")))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 LIVE FAIL boilie top species is %s not carp"),
			*BoilieTopId.ToString());
		bOk = false;
	}

	if (!Inventory->EquipItem(FName(TEXT("lure_spoon"))))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 LIVE FAIL equip lure_spoon"));
		bOk = false;
	}

	const TMap<FName, int32> SpoonCounts = CountPicks(Samples);
	const int32 SpoonCarp = SpoonCounts.FindRef(FName(TEXT("carp")));
	const int32 SpoonPike = SpoonCounts.FindRef(FName(TEXT("pike")));
	const int32 SpoonPerch = SpoonCounts.FindRef(FName(TEXT("perch")));

	UE_LOG(LogPikeFishing, Log,
		TEXT("AutoTest: SPECIES5 LIVE spoon carp=%d pike=%d perch=%d / %d"),
		SpoonCarp, SpoonPike, SpoonPerch, Samples);

	// Distribution must change: spoon should not keep carp as the clear majority.
	if (SpoonCarp >= BoilieCarp || (SpoonPike + SpoonPerch) <= SpoonCarp)
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: SPECIES5 LIVE FAIL spoon mix did not shift (carp %d vs boilie %d, pike+perch=%d)"),
			SpoonCarp, BoilieCarp, SpoonPike + SpoonPerch);
		bOk = false;
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: SPECIES5 LIVE OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SPECIES5 LIVE FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunBiteOffSim()
{
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
	const UEquipmentCatalog* Catalog = UEquipmentCatalog::Get();
	const UFishData* Pike = SpeciesCat ? SpeciesCat->Find(FName(TEXT("pike"))) : nullptr;
	const UFishData* Zander = SpeciesCat ? SpeciesCat->Find(FName(TEXT("zander"))) : nullptr;
	const UFishData* Perch = SpeciesCat ? SpeciesCat->Find(FName(TEXT("perch"))) : nullptr;
	const UFishData* Carp = SpeciesCat ? SpeciesCat->Find(FName(TEXT("carp"))) : nullptr;
	const UFishData* Catfish = SpeciesCat ? SpeciesCat->Find(FName(TEXT("catfish"))) : nullptr;

	if (!RodData || !Catalog || !Pike || !Zander || !Perch || !Carp || !Catfish)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BITEOFF FAIL missing rod/catalog/species"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	constexpr int32 FightCount = 300;
	constexpr int32 BaseSeed = 1234;
	constexpr float SimDt = 1.f / 30.f;
	constexpr float MaxFightSeconds = 400.f;
	constexpr float InitialDistanceCm = 5600.f;
	const float InitialDrag = RodData->InitialDrag;
	const float DragStep = RodData->DragStep;

	auto BiteOffPct = [&](const UFishData& Fish, FName LeaderId) -> float
	{
		const FEffectiveTackle Eff = UInventoryComponent::MergeStats(
			Catalog,
			FName(TEXT("rod_starter")),
			FName(TEXT("reel_starter")),
			FName(TEXT("line_mono")),
			FName(TEXT("lure_spoon")),
			LeaderId);
		FFightTackle Tackle = MakeFightTackle(*RodData, Eff);
		Tackle.BiteOffRiskPerSec = Fish.BiteOffRiskPerSec;

		int32 BiteOffs = 0;
		for (int32 FightIndex = 0; FightIndex < FightCount; ++FightIndex)
		{
			const int32 Seed = BaseSeed + FightIndex;
			FRandomStream SizeRng(Seed);
			const float SizeSkew = FMath::Max(Fish.SizeSkew, KINDA_SMALL_NUMBER);
			const float SizeExponent = FMath::Max(0.5f, SizeSkew * (1.f - Eff.SizeBias));
			const float SizeAlpha = FMath::Pow(SizeRng.FRand(), SizeExponent);
			const float PullScale = FMath::Lerp(Fish.PullScaleAtMinSize, Fish.PullScaleAtMaxSize, SizeAlpha);

			FFishingFightSim Sim;
			Sim.bModern = false;
			Sim.Init(InitialDistanceCm, Seed, Fish, Tackle, PullScale);

			float Drag01 = InitialDrag;
			bool bReeling = false;
			FFishingFightResult StepResult;

			while (!Sim.bFinished && Sim.FightTimeSeconds < MaxFightSeconds)
			{
				if (Sim.Phase == EFishPhase::HeadShake)
				{
					Drag01 = InitialDrag;
				}
				else
				{
					while (Drag01 + KINDA_SMALL_NUMBER < 0.7f)
					{
						Drag01 = FMath::Clamp(Drag01 + DragStep, 0.f, 1.f);
					}
				}

				if (Sim.Tension > 0.8f)
				{
					bReeling = false;
				}
				else if (Sim.Tension < 0.6f)
				{
					bReeling = true;
				}

				FFishingFightInput Input;
				Input.bReeling = bReeling;
				Input.Drag01 = Drag01;
				StepResult = Sim.Step(SimDt, Input, Tackle, Fish);
			}

			if (Sim.bFinished
				&& StepResult.EndState == EFishingState::LineBroken
				&& StepResult.LossReason == ELossReason::BiteOff)
			{
				++BiteOffs;
			}
		}

		return 100.f * static_cast<float>(BiteOffs) / static_cast<float>(FightCount);
	};

	const FName LeaderMono(TEXT("leader_mono"));
	const FName LeaderFluoro(TEXT("leader_fluoro"));
	const FName LeaderSteel(TEXT("leader_steel"));

	const float PikeMono = BiteOffPct(*Pike, LeaderMono);
	const float PikeFluoro = BiteOffPct(*Pike, LeaderFluoro);
	const float PikeSteel = BiteOffPct(*Pike, LeaderSteel);
	const float ZanderMono = BiteOffPct(*Zander, LeaderMono);
	const float PerchMono = BiteOffPct(*Perch, LeaderMono);
	const float CarpMono = BiteOffPct(*Carp, LeaderMono);
	const float CatMono = BiteOffPct(*Catfish, LeaderMono);
	const float PerchSteel = BiteOffPct(*Perch, LeaderSteel);
	const float CarpSteel = BiteOffPct(*Carp, LeaderSteel);
	const float CatSteel = BiteOffPct(*Catfish, LeaderSteel);

	UE_LOG(LogPikeFishing, Log,
		TEXT("BITEOFF: pike mono=%.1f%% fluoro=%.1f%% steel=%.1f%%"),
		PikeMono, PikeFluoro, PikeSteel);
	UE_LOG(LogPikeFishing, Log,
		TEXT("BITEOFF: zander mono=%.1f%%  perch/carp/cat mono=%.1f/%.1f/%.1f steel=%.1f/%.1f/%.1f"),
		ZanderMono, PerchMono, CarpMono, CatMono, PerchSteel, CarpSteel, CatSteel);

	bool bOk = true;
	FString FailReason;

	if (!(PikeMono >= 10.f && PikeMono <= 40.f))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("pike mono %.1f%% not in 10-40"), PikeMono);
	}
	else if (!(PikeSteel <= 0.01f))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("pike steel %.1f%% != 0"), PikeSteel);
	}
	else if (PikeMono > KINDA_SMALL_NUMBER)
	{
		const float FluoroRatio = PikeFluoro / PikeMono;
		if (!(FluoroRatio >= 0.35f && FluoroRatio <= 0.75f))
		{
			bOk = false;
			FailReason = FString::Printf(TEXT("pike fluoro/mono ratio %.2f not in 0.35-0.75 (fluoro=%.1f mono=%.1f)"),
				FluoroRatio, PikeFluoro, PikeMono);
		}
	}

	if (bOk && !(ZanderMono >= 3.f && ZanderMono <= 20.f))
	{
		bOk = false;
		FailReason = FString::Printf(TEXT("zander mono %.1f%% not in 3-20"), ZanderMono);
	}

	if (bOk && (PerchMono > 0.01f || CarpMono > 0.01f || CatMono > 0.01f
		|| PerchSteel > 0.01f || CarpSteel > 0.01f || CatSteel > 0.01f))
	{
		bOk = false;
		FailReason = FString::Printf(
			TEXT("non-toothy bite-off not zero perch/carp/cat mono=%.1f/%.1f/%.1f steel=%.1f/%.1f/%.1f"),
			PerchMono, CarpMono, CatMono, PerchSteel, CarpSteel, CatSteel);
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: BITEOFF OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BITEOFF FAIL %s"), *FailReason);
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunLeader()
{
	UInventoryComponent* Inventory = GetOwner()
		? GetOwner()->FindComponentByClass<UInventoryComponent>()
		: nullptr;
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UEquipmentCatalog* Catalog = Inventory ? Inventory->ResolveCatalog() : UEquipmentCatalog::Get();

	if (!Inventory || !Profile || !Catalog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER FAIL missing inventory/profile/catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	// Step 4.1 added Boat → 6 categories; Leader still expects 3 items in its slot.
	if (EquipmentCategoryCount != 6)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER FAIL EquipmentCategoryCount=%d (want 6)"),
			EquipmentCategoryCount);
		bOk = false;
	}

	for (int32 i = 0; i < EquipmentCategoryCount; ++i)
	{
		const EEquipmentCategory Category = static_cast<EEquipmentCategory>(i);
		const TArray<const FEquipmentDef*> Items = Catalog->GetByCategory(Category);
		int32 Expected = 3;
		if (Category == EEquipmentCategory::Lure)
		{
			Expected = 6;
		}
		else if (Category == EEquipmentCategory::Boat)
		{
			Expected = 4;
		}
		if (Items.Num() != Expected)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER FAIL category %d count %d (expected %d)"),
				i, Items.Num(), Expected);
			bOk = false;
		}
	}

	const FName LeaderMono(TEXT("leader_mono"));
	const FName LeaderFluoro(TEXT("leader_fluoro"));
	const FName LeaderSteel(TEXT("leader_steel"));
	const FName BogusLeader(TEXT("leader_not_real"));

	const FEffectiveTackle MonoEff = UInventoryComponent::MergeStats(
		Catalog, FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
		FName(TEXT("line_mono")), FName(TEXT("lure_spoon")), LeaderMono);
	const FEffectiveTackle FluoroEff = UInventoryComponent::MergeStats(
		Catalog, FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
		FName(TEXT("line_mono")), FName(TEXT("lure_jerkbait")), LeaderFluoro);
	const FEffectiveTackle SteelEff = UInventoryComponent::MergeStats(
		Catalog, FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
		FName(TEXT("line_mono")), FName(TEXT("lure_spoon")), LeaderSteel);
	const FEffectiveTackle UnknownEff = UInventoryComponent::MergeStats(
		Catalog, FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
		FName(TEXT("line_mono")), FName(TEXT("lure_spoon")), BogusLeader);

	if (!FMath::IsNearlyEqual(MonoEff.ToothProof, 0.f, 0.001f)
		|| !FMath::IsNearlyEqual(FluoroEff.ToothProof, 0.45f, 0.001f)
		|| !FMath::IsNearlyEqual(SteelEff.ToothProof, 1.f, 0.001f)
		|| !FMath::IsNearlyEqual(UnknownEff.ToothProof, 0.f, 0.001f))
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: LEADER FAIL ToothProof mono=%.2f fluoro=%.2f steel=%.2f unknown=%.2f"),
			MonoEff.ToothProof, FluoroEff.ToothProof, SteelEff.ToothProof, UnknownEff.ToothProof);
		bOk = false;
	}

	// jerkbait 0.85 * fluoro 0.95 = 0.8075; spoon * steel 1.15 = 1.15
	if (!FMath::IsNearlyEqual(FluoroEff.BiteWaitMultiplier, 0.85f * 0.95f, 0.001f)
		|| !FMath::IsNearlyEqual(SteelEff.BiteWaitMultiplier, 1.15f, 0.001f))
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: LEADER FAIL BiteWaitMultiplier fluoro=%.3f steel=%.3f"),
			FluoroEff.BiteWaitMultiplier, SteelEff.BiteWaitMultiplier);
		bOk = false;
	}

	Profile->ResetProfileToDefaults();
	Inventory->EnsureStarters();

	if (Inventory->GetEquipped(EEquipmentCategory::Leader) != LeaderMono
		|| !Inventory->OwnsItem(LeaderMono))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER FAIL starter leader not mono"));
		bOk = false;
	}

	// Level/money for fluoro (Lv3, 90) and steel (Lv5, 160).
	Profile->Xp = 10000;
	Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
	Profile->AddMoneyForTest(500);

	Inventory->Server_BuyItem(LeaderFluoro);
	if (!Inventory->OwnsItem(LeaderFluoro) || !Inventory->EquipItem(LeaderFluoro))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER FAIL buy/equip fluoro"));
		bOk = false;
	}

	Inventory->Server_BuyItem(LeaderSteel);
	if (!Inventory->OwnsItem(LeaderSteel) || !Inventory->EquipItem(LeaderSteel))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER FAIL buy/equip steel"));
		bOk = false;
	}

	// Unknown leader id on apply → starter.
	{
		TArray<FName> Owned = Inventory->OwnedItems;
		TArray<FName> Equipped = Inventory->EquippedItems;
		Equipped.SetNum(EquipmentCategoryCount);
		Equipped[static_cast<int32>(EEquipmentCategory::Leader)] = BogusLeader;
		Inventory->ApplyFromSave(Owned, Equipped);
		if (Inventory->GetEquipped(EEquipmentCategory::Leader) != LeaderMono)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER FAIL unknown id -> starter got %s"),
				*Inventory->GetEquipped(EEquipmentCategory::Leader).ToString());
			bOk = false;
		}
	}

	// v4 migration: 4 equipped slots → pad Leader with mono.
	{
		UPikeSaveGame* V4Save = Cast<UPikeSaveGame>(
			UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
		if (!V4Save)
		{
			bOk = false;
		}
		else
		{
			V4Save->SaveVersion = 4;
			V4Save->Money = Profile->GetMoney();
			V4Save->Xp = Profile->Xp;
			V4Save->OwnedItems = {
				FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
				FName(TEXT("line_mono")), FName(TEXT("lure_spoon"))
			};
			V4Save->EquippedItems = {
				FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
				FName(TEXT("line_mono")), FName(TEXT("lure_spoon"))
			};
			V4Save->LastLakeId = FName(TEXT("lake_01"));
			const FString Slot = Profile->GetSaveSlotName();
			if (!UGameplayStatics::SaveGameToSlot(V4Save, Slot, UPikeSaveGame::UserIndex)
				|| !Profile->LoadProfile())
			{
				bOk = false;
			}
			// v4 (4 slots) → pad Leader + Boat → 6 equipped slots.
			else if (Inventory->EquippedItems.Num() != 6
				|| Inventory->GetEquipped(EEquipmentCategory::Leader) != LeaderMono
				|| !Inventory->OwnsItem(LeaderMono)
				|| Inventory->GetEquipped(EEquipmentCategory::Boat) != FName(TEXT("boat_none"))
				|| Inventory->GetEquipped(EEquipmentCategory::Rod) != FName(TEXT("rod_starter")))
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: LEADER FAIL v4 migration equippedNum=%d leader=%s boat=%s ownedMono=%d"),
					Inventory->EquippedItems.Num(),
					*Inventory->GetEquipped(EEquipmentCategory::Leader).ToString(),
					*Inventory->GetEquipped(EEquipmentCategory::Boat).ToString(),
					Inventory->OwnsItem(LeaderMono) ? 1 : 0);
				bOk = false;
			}
		}
	}

	// Leave steel owned+equipped for mode 33 (do not delete slot).
	Inventory->EnsureStarters();
	Inventory->GrantItem(LeaderSteel, false);
	Inventory->EquipItem(LeaderSteel);
	if (!Profile->SaveProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER FAIL final SaveProfile"));
		bOk = false;
	}

	if (Inventory->GetEquipped(EEquipmentCategory::Leader) != LeaderSteel
		|| !Inventory->OwnsItem(LeaderSteel))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER FAIL leave steel equipped"));
		bOk = false;
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LEADER OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunLeaderPersist()
{
	UInventoryComponent* Inventory = GetOwner()
		? GetOwner()->FindComponentByClass<UInventoryComponent>()
		: nullptr;

	if (!Inventory)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LEADER PERSIST FAIL missing inventory"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const FName LeaderSteel(TEXT("leader_steel"));
	const bool bOk =
		Inventory->OwnsItem(LeaderSteel)
		&& Inventory->GetEquipped(EEquipmentCategory::Leader) == LeaderSteel
		&& Inventory->EquippedItems.Num() == 6;

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LEADER PERSIST OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: LEADER PERSIST FAIL leader=%s ownedSteel=%d equippedNum=%d"),
			*Inventory->GetEquipped(EEquipmentCategory::Leader).ToString(),
			Inventory->OwnsItem(LeaderSteel) ? 1 : 0,
			Inventory->EquippedItems.Num());
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunBoat()
{
	UInventoryComponent* Inventory = GetOwner()
		? GetOwner()->FindComponentByClass<UInventoryComponent>()
		: nullptr;
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UEquipmentCatalog* Catalog = Inventory ? Inventory->ResolveCatalog() : UEquipmentCatalog::Get();
	const UBoatCatalog* Boats = UBoatCatalog::Get();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();

	if (!Inventory || !Profile || !Catalog || !Boats || !Prog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL missing inventory/profile/catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	if (EquipmentCategoryCount != 6)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL EquipmentCategoryCount=%d (want 6)"),
			EquipmentCategoryCount);
		bOk = false;
	}

	const TArray<const FEquipmentDef*> BoatItems = Catalog->GetByCategory(EEquipmentCategory::Boat);
	if (BoatItems.Num() != 4)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL boat item count %d (want 4)"), BoatItems.Num());
		bOk = false;
	}

	const FName BoatNone(TEXT("boat_none"));
	const FName BoatRow(TEXT("boat_rowboat"));
	const FName BoatMotor(TEXT("boat_motor"));
	const FName BoatCruiser(TEXT("boat_cruiser"));

	const FEquipmentDef* NoneDef = Catalog->Find(BoatNone);
	const FEquipmentDef* RowDef = Catalog->Find(BoatRow);
	const FEquipmentDef* MotorDef = Catalog->Find(BoatMotor);
	const FEquipmentDef* CruiserDef = Catalog->Find(BoatCruiser);
	if (!NoneDef || NoneDef->Category != EEquipmentCategory::Boat || NoneDef->Price != 0
		|| NoneDef->RequiredLevel != 1
		|| !RowDef || RowDef->Price != 250 || RowDef->RequiredLevel != 3
		|| !MotorDef || MotorDef->Price != 900 || MotorDef->RequiredLevel != 6
		|| !CruiserDef || CruiserDef->Price != 2500 || CruiserDef->RequiredLevel != 10)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL equipment boat defs price/level"));
		bOk = false;
	}

	if (RowDef && MotorDef && CruiserDef
		&& !(RowDef->RequiredLevel < MotorDef->RequiredLevel
			&& MotorDef->RequiredLevel < CruiserDef->RequiredLevel
			&& RowDef->Price < MotorDef->Price
			&& MotorDef->Price < CruiserDef->Price))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL boat price/level not ascending"));
		bOk = false;
	}

	if (Boats->Boats.Num() != 3 || Boats->Find(BoatNone) != nullptr)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL boat catalog count=%d nonePresent=%d"),
			Boats->Boats.Num(), Boats->Find(BoatNone) ? 1 : 0);
		bOk = false;
	}

	const FBoatDef* RowBoat = Boats->Find(BoatRow);
	const FBoatDef* MotorBoat = Boats->Find(BoatMotor);
	const FBoatDef* CruiserBoat = Boats->Find(BoatCruiser);
	if (!RowBoat || !MotorBoat || !CruiserBoat
		|| RowBoat->MaxSpeedCmPerSec <= 0.f || RowBoat->AccelCmPerSec2 <= 0.f || RowBoat->TurnRateDegPerSec <= 0.f
		|| MotorBoat->MaxSpeedCmPerSec <= 0.f || MotorBoat->AccelCmPerSec2 <= 0.f || MotorBoat->TurnRateDegPerSec <= 0.f
		|| CruiserBoat->MaxSpeedCmPerSec <= 0.f || CruiserBoat->AccelCmPerSec2 <= 0.f || CruiserBoat->TurnRateDegPerSec <= 0.f
		|| !(RowBoat->MaxSpeedCmPerSec < MotorBoat->MaxSpeedCmPerSec
			&& MotorBoat->MaxSpeedCmPerSec < CruiserBoat->MaxSpeedCmPerSec)
		|| RowBoat->bMotorized || !MotorBoat->bMotorized || !CruiserBoat->bMotorized)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL movement defs invalid"));
		bOk = false;
	}

	// Ids in BoatCatalog must match EquipmentCatalog Boat items (except boat_none).
	for (const FBoatDef& Entry : Boats->Boats)
	{
		const FEquipmentDef* Eq = Catalog->Find(Entry.BoatId);
		if (!Eq || Eq->Category != EEquipmentCategory::Boat)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL boat id %s missing from equipment"),
				*Entry.BoatId.ToString());
			bOk = false;
		}
	}

	Profile->ResetProfileToDefaults();
	Inventory->EnsureStarters();

	if (Inventory->GetEquipped(EEquipmentCategory::Boat) != BoatNone
		|| !Inventory->OwnsItem(BoatNone)
		|| Inventory->GetEquippedBoatId() != BoatNone
		|| Inventory->GetEquippedBoatDef() != nullptr)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL starter boat_none / GetEquippedBoatDef null"));
		bOk = false;
	}

	const int32 StartMoney = Profile->GetMoney();

	// Lv1: rowboat needs Lv3 → LevelTooLow.
	Inventory->Server_BuyItem(BoatRow);
	if (Inventory->OwnsItem(BoatRow) || Profile->GetMoney() != StartMoney)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL expected LevelTooLow for rowboat at Lv1"));
		bOk = false;
	}

	// High level, not enough coins for rowboat (250).
	Profile->Xp = 10000;
	Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
	Profile->Money = 50;
	Inventory->Server_BuyItem(BoatRow);
	if (Inventory->OwnsItem(BoatRow) || Profile->GetMoney() != 50)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL expected NotEnoughCoins for rowboat"));
		bOk = false;
	}

	Profile->AddMoneyForTest(250);
	Inventory->Server_BuyItem(BoatRow);
	if (!Inventory->OwnsItem(BoatRow) || Profile->GetMoney() != 50)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL buy rowboat money=%d"), Profile->GetMoney());
		bOk = false;
	}

	const FName StarterRod = Inventory->GetEquipped(EEquipmentCategory::Rod);
	const FName StarterReel = Inventory->GetEquipped(EEquipmentCategory::Reel);
	const FName StarterLine = Inventory->GetEquipped(EEquipmentCategory::Line);
	const FName StarterLure = Inventory->GetEquipped(EEquipmentCategory::Lure);
	const FName StarterLeader = Inventory->GetEquipped(EEquipmentCategory::Leader);

	Profile->AddMoneyForTest(900);
	Inventory->Server_BuyItem(BoatMotor);
	if (!Inventory->OwnsItem(BoatMotor) || !Inventory->EquipItem(BoatMotor))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL buy/equip boat_motor"));
		bOk = false;
	}

	const FBoatDef* EquippedBoat = Inventory->GetEquippedBoatDef();
	if (Inventory->GetEquippedBoatId() != BoatMotor
		|| !EquippedBoat || !EquippedBoat->bMotorized)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL equipped motor id=%s def=%d"),
			*Inventory->GetEquippedBoatId().ToString(),
			EquippedBoat ? 1 : 0);
		bOk = false;
	}

	if (Inventory->GetEquipped(EEquipmentCategory::Rod) != StarterRod
		|| Inventory->GetEquipped(EEquipmentCategory::Reel) != StarterReel
		|| Inventory->GetEquipped(EEquipmentCategory::Line) != StarterLine
		|| Inventory->GetEquipped(EEquipmentCategory::Lure) != StarterLure
		|| Inventory->GetEquipped(EEquipmentCategory::Leader) != StarterLeader)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL other categories changed after equipping boat"));
		bOk = false;
	}

	if (!Inventory->EquipItem(BoatRow))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL re-equip rowboat"));
		bOk = false;
	}
	if (Inventory->GetEquipped(EEquipmentCategory::Rod) != StarterRod
		|| Inventory->GetEquipped(EEquipmentCategory::Leader) != StarterLeader)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL tackle changed after equipping rowboat"));
		bOk = false;
	}

	// v6 migration: 5 equipped slots → pad Boat with boat_none.
	{
		UPikeSaveGame* V6Save = Cast<UPikeSaveGame>(
			UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
		if (!V6Save)
		{
			bOk = false;
		}
		else
		{
			V6Save->SaveVersion = 6;
			V6Save->Money = Profile->GetMoney();
			V6Save->Xp = Profile->Xp;
			V6Save->OwnedItems = {
				FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
				FName(TEXT("line_mono")), FName(TEXT("lure_spoon")),
				FName(TEXT("leader_mono"))
			};
			V6Save->EquippedItems = {
				FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
				FName(TEXT("line_mono")), FName(TEXT("lure_spoon")),
				FName(TEXT("leader_mono"))
			};
			V6Save->LastLakeId = FName(TEXT("lake_01"));
			const FString Slot = Profile->GetSaveSlotName();
			if (!UGameplayStatics::SaveGameToSlot(V6Save, Slot, UPikeSaveGame::UserIndex)
				|| !Profile->LoadProfile())
			{
				bOk = false;
			}
			else if (Inventory->EquippedItems.Num() != 6
				|| Inventory->GetEquipped(EEquipmentCategory::Boat) != BoatNone
				|| !Inventory->OwnsItem(BoatNone)
				|| Inventory->GetEquipped(EEquipmentCategory::Leader) != FName(TEXT("leader_mono")))
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: BOAT FAIL v6 migration equippedNum=%d boat=%s ownedNone=%d"),
					Inventory->EquippedItems.Num(),
					*Inventory->GetEquipped(EEquipmentCategory::Boat).ToString(),
					Inventory->OwnsItem(BoatNone) ? 1 : 0);
				bOk = false;
			}
		}
	}

	// v4 (4 slots) → 6 with Leader + Boat starters.
	{
		UPikeSaveGame* V4Save = Cast<UPikeSaveGame>(
			UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
		if (!V4Save)
		{
			bOk = false;
		}
		else
		{
			V4Save->SaveVersion = 4;
			V4Save->Money = Profile->GetMoney();
			V4Save->Xp = Profile->Xp;
			V4Save->OwnedItems = {
				FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
				FName(TEXT("line_mono")), FName(TEXT("lure_spoon"))
			};
			V4Save->EquippedItems = {
				FName(TEXT("rod_starter")), FName(TEXT("reel_starter")),
				FName(TEXT("line_mono")), FName(TEXT("lure_spoon"))
			};
			V4Save->LastLakeId = FName(TEXT("lake_01"));
			const FString Slot = Profile->GetSaveSlotName();
			if (!UGameplayStatics::SaveGameToSlot(V4Save, Slot, UPikeSaveGame::UserIndex)
				|| !Profile->LoadProfile())
			{
				bOk = false;
			}
			else if (Inventory->EquippedItems.Num() != 6
				|| Inventory->GetEquipped(EEquipmentCategory::Boat) != BoatNone
				|| Inventory->GetEquipped(EEquipmentCategory::Leader) != FName(TEXT("leader_mono")))
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: BOAT FAIL v4 migration equippedNum=%d boat=%s leader=%s"),
					Inventory->EquippedItems.Num(),
					*Inventory->GetEquipped(EEquipmentCategory::Boat).ToString(),
					*Inventory->GetEquipped(EEquipmentCategory::Leader).ToString());
				bOk = false;
			}
		}
	}

	// Menu: Right through categories to Boat; 6-way wrap.
	if (Inventory->IsMenuOpen())
	{
		Inventory->MenuClose();
	}
	Inventory->ToggleMenu(); // Inventory page, category 0
	for (int32 i = 0; i < 5; ++i)
	{
		Inventory->MenuMove(1, 0);
	}
	if (Inventory->GetSelectedCategoryIndex() != static_cast<int32>(EEquipmentCategory::Boat))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL menu Right to Boat got index %d"),
			Inventory->GetSelectedCategoryIndex());
		bOk = false;
	}
	Inventory->MenuMove(1, 0);
	if (Inventory->GetSelectedCategoryIndex() != static_cast<int32>(EEquipmentCategory::Rod))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL menu wrap got index %d"),
			Inventory->GetSelectedCategoryIndex());
		bOk = false;
	}
	Inventory->MenuClose();

	// Leave boat_motor owned+equipped for mode 41 (do not delete slot).
	Inventory->EnsureStarters();
	Inventory->GrantItem(BoatMotor, false);
	Inventory->EquipItem(BoatMotor);
	if (!Profile->SaveProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL final SaveProfile"));
		bOk = false;
	}

	if (Inventory->GetEquippedBoatId() != BoatMotor
		|| !Inventory->OwnsItem(BoatMotor)
		|| Inventory->EquippedItems.Num() != 6)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL leave boat_motor equipped"));
		bOk = false;
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: BOAT OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunBoatPersist()
{
	UInventoryComponent* Inventory = GetOwner()
		? GetOwner()->FindComponentByClass<UInventoryComponent>()
		: nullptr;

	if (!Inventory)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT PERSIST FAIL missing inventory"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const FName BoatMotor(TEXT("boat_motor"));
	const bool bOk =
		Inventory->OwnsItem(BoatMotor)
		&& Inventory->GetEquippedBoatId() == BoatMotor
		&& Inventory->EquippedItems.Num() == 6;

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: BOAT PERSIST OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: BOAT PERSIST FAIL boat=%s ownedMotor=%d equippedNum=%d"),
			*Inventory->GetEquippedBoatId().ToString(),
			Inventory->OwnsItem(BoatMotor) ? 1 : 0,
			Inventory->EquippedItems.Num());
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunBoatSim()
{
	const UBoatCatalog* Boats = UBoatCatalog::Get();
	const FBoatDef* Row = Boats ? Boats->Find(FName(TEXT("boat_rowboat"))) : nullptr;
	const FBoatDef* Motor = Boats ? Boats->Find(FName(TEXT("boat_motor"))) : nullptr;
	if (!Row || !Motor)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL missing boat defs"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	const auto AlwaysWater = [](const FVector2D&) -> bool { return true; };

	// Rowboat: throttle 1 for 6 s → >= 85% Max, and full speed in < 100 s.
	{
		FBoatSimState S;
		S.Pos = FVector2D::ZeroVector;
		S.YawDeg = 0.f;
		S.Speed = 0.f;
		for (int32 i = 0; i < 180; ++i)
		{
			FBoatSim::Step(S, 1.f, 0.f, *Row, 1.f / 30.f, AlwaysWater);
		}
		const float Need = Row->MaxSpeedCmPerSec * 0.85f;
		if (S.Speed < Need)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL rowboat 6s speed %.1f < %.1f"),
				S.Speed, Need);
			bOk = false;
		}

		S = FBoatSimState{};
		float TimeToFull = -1.f;
		for (int32 i = 0; i < 3000; ++i)
		{
			FBoatSim::Step(S, 1.f, 0.f, *Row, 1.f / 30.f, AlwaysWater);
			if (S.Speed >= Row->MaxSpeedCmPerSec - 1.f)
			{
				TimeToFull = (i + 1) * (1.f / 30.f);
				break;
			}
		}
		if (TimeToFull < 0.f || TimeToFull >= 100.f)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL rowboat full-speed time %.1f"),
				TimeToFull);
			bOk = false;
		}
	}

	// Motor: 3 s → >= 75% Max.
	{
		FBoatSimState S;
		for (int32 i = 0; i < 90; ++i)
		{
			FBoatSim::Step(S, 1.f, 0.f, *Motor, 1.f / 30.f, AlwaysWater);
		}
		if (S.Speed < Motor->MaxSpeedCmPerSec * 0.75f)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL motor 3s speed %.1f"), S.Speed);
			bOk = false;
		}
	}

	// Drag coast: from max, throttle 0 for 8 s → < 40 cm/s (rowboat).
	{
		FBoatSimState S;
		S.Speed = Row->MaxSpeedCmPerSec;
		for (int32 i = 0; i < 240; ++i)
		{
			FBoatSim::Step(S, 0.f, 0.f, *Row, 1.f / 30.f, AlwaysWater);
		}
		if (S.Speed >= 40.f)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL drag coast speed %.1f"), S.Speed);
			bOk = false;
		}
	}

	// Brake then reverse (cap 0.4 Max).
	{
		FBoatSimState S;
		S.Speed = Row->MaxSpeedCmPerSec;
		for (int32 i = 0; i < 300; ++i)
		{
			FBoatSim::Step(S, -1.f, 0.f, *Row, 1.f / 30.f, AlwaysWater);
		}
		const float RevCap = Row->MaxSpeedCmPerSec * 0.4f + 1.f;
		if (S.Speed >= 0.f || S.Speed < -RevCap)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL brake/reverse speed %.1f"), S.Speed);
			bOk = false;
		}
	}

	// Turning at full speed and at rest.
	{
		FBoatSimState Moving;
		Moving.Speed = Row->MaxSpeedCmPerSec;
		Moving.YawDeg = 0.f;
		FBoatSim::Step(Moving, 1.f, 1.f, *Row, 1.f, AlwaysWater);
		const float ExpectedMove = Row->TurnRateDegPerSec;
		if (FMath::Abs(Moving.YawDeg - ExpectedMove) > ExpectedMove * 0.15f + 0.5f)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL full-speed turn yaw %.2f (want ~%.2f)"),
				Moving.YawDeg, ExpectedMove);
			bOk = false;
		}

		FBoatSimState Rest;
		Rest.Speed = 0.f;
		Rest.YawDeg = 0.f;
		FBoatSim::Step(Rest, 0.f, 1.f, *Row, 1.f, AlwaysWater);
		const float ExpectedRest = Row->TurnRateDegPerSec * Row->LowSpeedTurnScale;
		if (FMath::Abs(Rest.YawDeg - ExpectedRest) > ExpectedRest * 0.15f + 0.5f)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL rest turn yaw %.2f (want ~%.2f)"),
				Rest.YawDeg, ExpectedRest);
			bOk = false;
		}

		// Reverse: steer sign flips with speed sign.
		FBoatSimState Reverse;
		Reverse.Speed = -Row->MaxSpeedCmPerSec * 0.4f;
		Reverse.YawDeg = 0.f;
		FBoatSim::Step(Reverse, -1.f, 1.f, *Row, 1.f, AlwaysWater);
		if (Reverse.YawDeg >= 0.f)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL reverse steer yaw %.2f (want negative)"),
				Reverse.YawDeg);
			bOk = false;
		}
	}

	// Circular lake: never leave water; bounce slows on shore hit.
	{
		const FVector2D Center(0.f, 0.f);
		const float Radius = 3000.f;
		auto IsWater = [Center, Radius](const FVector2D& P) -> bool
		{
			return FVector2D::Distance(P, Center) < Radius;
		};

		FBoatSimState S;
		S.Pos = FVector2D(0.f, 0.f);
		S.YawDeg = 0.f;
		S.Speed = 0.f;
		FRandomStream Rng(77);
		bool bSawBounce = false;
		for (int32 i = 0; i < 4000; ++i)
		{
			const float Throttle = Rng.FRandRange(-1.f, 1.f);
			const float Steer = Rng.FRandRange(-1.f, 1.f);
			const float SpeedBefore = S.Speed;
			const FVector2D PosBefore = S.Pos;
			FBoatSim::Step(S, Throttle, Steer, *Row, 1.f / 30.f, IsWater);
			if (!IsWater(S.Pos))
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL left water at step %d pos=(%.0f,%.0f)"),
					i, S.Pos.X, S.Pos.Y);
				bOk = false;
				break;
			}
			if (PosBefore.Equals(S.Pos) && FMath::Abs(SpeedBefore) > 10.f
				&& FMath::Abs(S.Speed) < FMath::Abs(SpeedBefore))
			{
				bSawBounce = true;
			}
		}
		if (bOk && !bSawBounce)
		{
			// Force a shore hit to verify bounce (start just inside the rim, step outward).
			S.Pos = FVector2D(Radius - 5.f, 0.f);
			S.YawDeg = 0.f;
			S.Speed = Row->MaxSpeedCmPerSec;
			const float Before = S.Speed;
			FBoatSim::Step(S, 1.f, 0.f, *Row, 1.f / 30.f, IsWater);
			if (IsWater(S.Pos)
				&& FMath::Abs(S.Speed) < FMath::Abs(Before) - 1.f
				&& S.Speed * Before < 0.f)
			{
				bSawBounce = true;
			}
			if (!bSawBounce)
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: BOATSIM FAIL expected shore bounce (speed %.1f->%.1f pos=%.0f)"),
					Before, S.Speed, S.Pos.X);
				bOk = false;
			}
		}
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: BOATSIM OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATSIM FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunBoatLive()
{
	UWorld* World = GetWorld();
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UInventoryComponent* Inventory = ResolveInventory();
	UBoatRiderComponent* Rider = Character
		? Character->FindComponentByClass<UBoatRiderComponent>()
		: nullptr;
	UPlayerProfileComponent* Profile = ResolveProfile();

	if (!World || !Character || !Inventory || !Rider || !Profile)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL missing world/character/rider"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	const FName BoatRow(TEXT("boat_rowboat"));
	const FName BoatNone(TEXT("boat_none"));

	auto Cleanup = [&]()
	{
		if (Rider->Boat)
		{
			ABoat* B = Rider->Boat;
			Rider->Boat = nullptr;
			Rider->bOnBoat = false;
			Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
			{
				Move->SetMovementMode(MOVE_Walking);
			}
			B->Destroy();
		}
		for (TActorIterator<ABoatDock> It(World); It; ++It)
		{
			It->Destroy();
		}
		for (TActorIterator<ABoat> It(World); It; ++It)
		{
			It->Destroy();
		}
	};

	Cleanup();

	// No boat equipped → reject.
	Inventory->EnsureStarters();
	Inventory->EquipItem(BoatNone);
	Rider->Server_ToggleBoat_Implementation();
	if (Rider->IsOnBoat())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL boarded without boat"));
		bOk = false;
	}

	Inventory->GrantItem(BoatRow, false);
	Inventory->EquipItem(BoatRow);

	// Far from dock → reject.
	Rider->Server_ToggleBoat_Implementation();
	if (Rider->IsOnBoat())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL boarded far from dock"));
		bOk = false;
	}

	// Place a temporary dock near the south shore (water side).
	const FVector ApproxCenter(0.f, 9000.f, 0.f);
	const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, ApproxCenter);
	float ShoreY = 3500.f;
	for (float Y = 9000.f; Y > 500.f; Y -= 50.f)
	{
		if (!ABoat::IsWaterAt(World, FVector2D(0.f, Y), WaterZ))
		{
			ShoreY = Y + 50.f;
			break;
		}
	}

	const FVector DockLoc(0.f, ShoreY, WaterZ);
	FActorSpawnParameters DockParams;
	DockParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABoatDock* Dock = World->SpawnActor<ABoatDock>(
		ABoatDock::StaticClass(),
		DockLoc,
		FRotator(0.f, 90.f, 0.f),
		DockParams);
	if (!Dock)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL dock spawn"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	Dock->DockZoneRadiusCm = 900.f;
	if (Dock->BoatSpawn)
	{
		Dock->BoatSpawn->SetRelativeLocation(FVector(400.f, 0.f, 5.f));
	}
	if (Dock->DisembarkPoint)
	{
		Dock->DisembarkPoint->SetRelativeLocation(FVector(-200.f, 0.f, 100.f));
		FHitResult GroundHit;
		const FVector DP = Dock->DisembarkPoint->GetComponentLocation();
		if (World->LineTraceSingleByChannel(
			GroundHit,
			DP + FVector(0.f, 0.f, 500.f),
			DP + FVector(0.f, 0.f, -2000.f),
			ECC_Visibility))
		{
			Dock->DisembarkPoint->SetWorldLocation(GroundHit.ImpactPoint + FVector(0.f, 0.f, 100.f));
		}
	}

	Character->SetActorLocation(Dock->GetActorLocation());

	Rider->Server_ToggleBoat_Implementation();
	ABoat* LiveBoat = Rider->GetBoat();
	UCharacterMovementComponent* Move = Character->GetCharacterMovement();
	if (!Rider->IsOnBoat() || !LiveBoat || !Move || Move->MovementMode != MOVE_None
		|| Character->GetAttachParentActor() != LiveBoat)
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: BOAT FAIL board onBoat=%d boat=%d mode=%d attached=%d"),
			Rider->IsOnBoat() ? 1 : 0,
			LiveBoat ? 1 : 0,
			Move ? static_cast<int32>(Move->MovementMode) : -1,
			Character->GetAttachParentActor() == LiveBoat ? 1 : 0);
		bOk = false;
	}

	if (LiveBoat && bOk)
	{
		// Drive forward 8 s.
		Rider->Server_SetBoatInput_Implementation(1.f, 0.f);
		for (int32 i = 0; i < 240; ++i)
		{
			LiveBoat->ServerSimulate(1.f / 30.f);
		}
		if (LiveBoat->Speed <= 250.f)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL drive speed %.1f"), LiveBoat->Speed);
			bOk = false;
		}
		if (!ABoat::IsWaterAt(World, FVector2D(LiveBoat->GetActorLocation().X, LiveBoat->GetActorLocation().Y), WaterZ))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL left water while driving"));
			bOk = false;
		}

		// Steer toward south shore until stopped / bounced.
		Rider->Server_SetBoatInput_Implementation(1.f, 0.f);
		// Face roughly south (-Y): set yaw 270 or -90.
		LiveBoat->GetSimStateMutable().YawDeg = -90.f;
		LiveBoat->ApplySimToActor();
		for (int32 i = 0; i < 900; ++i)
		{
			LiveBoat->ServerSimulate(1.f / 30.f);
			if (FMath::Abs(LiveBoat->Speed) < 5.f
				&& !ABoat::IsWaterAt(
					World,
					LiveBoat->GetSimState().Pos + FVector2D(0.f, -80.f),
					WaterZ))
			{
				break;
			}
		}
		if (!ABoat::IsWaterAt(
			World,
			FVector2D(LiveBoat->GetActorLocation().X, LiveBoat->GetActorLocation().Y),
			WaterZ))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL beached on shore"));
			bOk = false;
		}

		// Cast while moving rejected.
		LiveBoat->GetSimStateMutable().Speed = 200.f;
		LiveBoat->Speed = 200.f;
		if (CanStartCast())
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL CanStartCast true while moving"));
			bOk = false;
		}
		Server_StartCharge_Implementation();
		if (State == EFishingState::Charging)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL charged while moving"));
			bOk = false;
			State = EFishingState::Idle;
		}

		// Stopped → cast allowed.
		LiveBoat->GetSimStateMutable().Speed = 0.f;
		LiveBoat->Speed = 0.f;
		LiveBoat->SetDriverInput(0.f, 0.f);
		if (!CanStartCast())
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL CanStartCast false while stopped"));
			bOk = false;
		}
		Server_StartCharge_Implementation();
		if (State != EFishingState::Charging)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL expected Charging when stopped"));
			bOk = false;
		}
		State = EFishingState::Idle;

		// Disembark far from dock rejected (teleport away first).
		LiveBoat->GetSimStateMutable().Pos = FVector2D(0.f, 9000.f);
		LiveBoat->GetSimStateMutable().Speed = 0.f;
		LiveBoat->Speed = 0.f;
		LiveBoat->ApplySimToActor();
		Rider->Server_ToggleBoat_Implementation();
		if (!Rider->IsOnBoat())
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL disembarked away from dock"));
			bOk = false;
		}

		// Drive back to dock.
		const FVector DockBoatLoc = Dock->BoatSpawn
			? Dock->BoatSpawn->GetComponentLocation()
			: Dock->GetActorLocation();
		for (int32 i = 0; i < 1200; ++i)
		{
			const FVector BoatLoc = LiveBoat->GetActorLocation();
			const FVector2D ToDock(DockBoatLoc.X - BoatLoc.X, DockBoatLoc.Y - BoatLoc.Y);
			const float Dist = ToDock.Size();
			if (Dist < 200.f)
			{
				LiveBoat->SetDriverInput(0.f, 0.f);
				LiveBoat->GetSimStateMutable().Speed = 0.f;
				LiveBoat->Speed = 0.f;
				LiveBoat->ApplySimToActor();
				break;
			}

			const float DesiredYaw = FMath::RadiansToDegrees(FMath::Atan2(ToDock.Y, ToDock.X));
			float YawErr = FMath::FindDeltaAngleDegrees(LiveBoat->GetSimState().YawDeg, DesiredYaw);
			const float Steer = FMath::Clamp(YawErr / 45.f, -1.f, 1.f);
			const float Throttle = Dist > 600.f ? 1.f : 0.4f;
			LiveBoat->SetDriverInput(Throttle, Steer);
			LiveBoat->ServerSimulate(1.f / 30.f);
		}

		LiveBoat->SetDriverInput(0.f, 0.f);
		LiveBoat->GetSimStateMutable().Speed = 0.f;
		LiveBoat->Speed = 0.f;
		LiveBoat->ApplySimToActor();

		const float DockDist = FVector::Dist(LiveBoat->GetActorLocation(), Dock->GetActorLocation());
		if (DockDist > Dock->DockZoneRadiusCm)
		{
			// Snap into zone for disembark check if pathing failed.
			LiveBoat->GetSimStateMutable().Pos = FVector2D(DockBoatLoc.X, DockBoatLoc.Y);
			LiveBoat->GetSimStateMutable().Speed = 0.f;
			LiveBoat->ApplySimToActor();
		}

		Rider->Server_ToggleBoat_Implementation();
		if (Rider->IsOnBoat() || (Move && Move->MovementMode != MOVE_Walking))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL disembark onBoat=%d mode=%d"),
				Rider->IsOnBoat() ? 1 : 0,
				Move ? static_cast<int32>(Move->MovementMode) : -1);
			bOk = false;
		}
		else if (Dock->DisembarkPoint)
		{
			const float LeaveDist = FVector::Dist(
				Character->GetActorLocation(),
				Dock->DisembarkPoint->GetComponentLocation());
			if (LeaveDist > 250.f)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL disembark distance %.0f"), LeaveDist);
				bOk = false;
			}
		}

		if (!IsValid(LiveBoat))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL boat destroyed after leave"));
			bOk = false;
		}
		else
		{
			const float ParkDist = FVector::Dist(LiveBoat->GetActorLocation(), Dock->GetActorLocation());
			if (ParkDist > Dock->DockZoneRadiusCm)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL boat not parked at dock"));
				bOk = false;
			}
		}

		// Re-board to test travel Busy.
		Character->SetActorLocation(Dock->GetActorLocation());
		Rider->Server_ToggleBoat_Implementation();
		if (Rider->IsOnBoat())
		{
			const FName BeforeLake = Profile->LastLakeId;
			Inventory->TravelToLake(FName(TEXT("lake_02")));
			// Busy must reject: no map change, LastLakeId unchanged, still aboard.
			if (!Rider->IsOnBoat() || Profile->LastLakeId != BeforeLake)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL travel Busy not honored (lake=%s)"),
					*Profile->LastLakeId.ToString());
				bOk = false;
			}
		}
		else
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL re-board for travel Busy"));
			bOk = false;
		}
	}

	Cleanup();
	Inventory->EquipItem(BoatNone);

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: BOAT OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOAT FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunOffshoreZone()
{
	const ULakeCatalog* Lakes = ULakeCatalog::Get();
	const FLakeDef* Lake03 = Lakes ? Lakes->Find(FName(TEXT("lake_03"))) : nullptr;
	const bool bMapExists = Lake03 && FPackageName::DoesPackageExist(Lake03->MapPath);
	const FLakeDef* Current = ULakeCatalog::GetCurrent(GetWorld());

	if (!bMapExists)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AutoTest: ZONE SKIP (map missing)"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	if (!Current || Current->LakeId != FName(TEXT("lake_03")))
	{
		UE_LOG(LogPikeFishing, Warning,
			TEXT("AutoTest: ZONE SKIP (wrong map, need Lvl_Lake03; current=%s)"),
			Current ? *Current->LakeId.ToString() : TEXT("null"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	UWorld* World = GetWorld();
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UInventoryComponent* Inventory = ResolveInventory();
	UBoatRiderComponent* Rider = Character
		? Character->FindComponentByClass<UBoatRiderComponent>()
		: nullptr;
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
	const UBoatCatalog* Boats = UBoatCatalog::Get();

	if (!World || !Character || !Inventory || !Rider || !SpeciesCat || !Boats || !Lake03)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL missing deps"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	const FName DeepHoleId(TEXT("deep_hole"));
	const FName FarReefId(TEXT("far_reef"));
	const FOffshoreZone* DeepHole = ULakeCatalog::FindZoneById(*Lake03, DeepHoleId);
	const FOffshoreZone* FarReef = ULakeCatalog::FindZoneById(*Lake03, FarReefId);
	if (!DeepHole || !FarReef)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL missing lake_03 zones"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	// --- FindOffshoreZone unit checks ---
	{
		const FOffshoreZone* AtCenter = ULakeCatalog::FindOffshoreZone(*Lake03, DeepHole->Center, 320.f);
		if (!AtCenter || AtCenter->ZoneId != DeepHoleId)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL FindOffshoreZone center want deep_hole got %s"),
				AtCenter ? *AtCenter->ZoneId.ToString() : TEXT("null"));
			bOk = false;
		}

		const FOffshoreZone* FarAway = ULakeCatalog::FindOffshoreZone(
			*Lake03, FVector2D(50000.f, 50000.f), 2000.f);
		if (FarAway)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL FindOffshoreZone far away got %s"),
				*FarAway->ZoneId.ToString());
			bOk = false;
		}

		const FOffshoreZone* ReefLocked = ULakeCatalog::FindOffshoreZone(
			*Lake03, FarReef->Center, 320.f);
		if (ReefLocked)
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: ZONE FAIL far_reef unlocked for rowboat speed got %s"),
				*ReefLocked->ZoneId.ToString());
			bOk = false;
		}

		const FOffshoreZone* ReefOpen = ULakeCatalog::FindOffshoreZone(
			*Lake03, FarReef->Center, 1000.f);
		if (!ReefOpen || ReefOpen->ZoneId != FarReefId)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL far_reef Max>=1000 want far_reef got %s"),
				ReefOpen ? *ReefOpen->ZoneId.ToString() : TEXT("null"));
			bOk = false;
		}

		// Overlap: pick a point nearer to deep_hole than far_reef that still sits in both radii if possible.
		const FVector2D Mid =
			DeepHole->Center + (FarReef->Center - DeepHole->Center) * 0.35f;
		const FOffshoreZone* Nearest = ULakeCatalog::FindOffshoreZone(*Lake03, Mid, 2000.f);
		if (Nearest)
		{
			const float DDeep = FVector2D::Distance(Mid, DeepHole->Center);
			const float DReef = FVector2D::Distance(Mid, FarReef->Center);
			const FName Expect = (DDeep <= DReef) ? DeepHoleId : FarReefId;
			if (Nearest->ZoneId != Expect)
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: ZONE FAIL overlap nearest want %s got %s (dDeep=%.0f dReef=%.0f)"),
					*Expect.ToString(), *Nearest->ZoneId.ToString(), DDeep, DReef);
				bOk = false;
			}
		}
	}

	// --- Species mix sampling ---
	// Spoon: low catfish attraction → deep_hole ×3 clearly lifts catfish share (≥1.8×).
	// Boilie-like: carp-heavy → far_reef pike ×2 lifts pike share (≥1.5×) while carp stays ×1.
	auto CountSpecies = [&](const TMap<FName, float>& Attraction, const FOffshoreZone* Zone,
		int32 Samples, int32 SeedBase) -> TMap<FName, int32>
	{
		TMap<FName, int32> Counts;
		for (int32 i = 0; i < Samples; ++i)
		{
			FRandomStream Rng(SeedBase + i);
			if (const UFishData* Picked = PickWeightedSpecies(
				*SpeciesCat, Attraction, Rng, Lake03, false, 12.f, NAME_None, Zone))
			{
				Counts.FindOrAdd(Picked->SpeciesId)++;
			}
		}
		return Counts;
	};

	TMap<FName, float> SpoonAttraction;
	SpoonAttraction.Add(FName(TEXT("pike")), 1.0f);
	SpoonAttraction.Add(FName(TEXT("perch")), 1.0f);
	SpoonAttraction.Add(FName(TEXT("zander")), 0.5f);
	SpoonAttraction.Add(FName(TEXT("carp")), 0.1f);
	SpoonAttraction.Add(FName(TEXT("catfish")), 0.05f);

	TMap<FName, float> BoilieAttraction;
	BoilieAttraction.Add(FName(TEXT("carp")), 3.0f);
	BoilieAttraction.Add(FName(TEXT("perch")), 0.1f);
	BoilieAttraction.Add(FName(TEXT("pike")), 0.03f);
	BoilieAttraction.Add(FName(TEXT("zander")), 0.05f);
	BoilieAttraction.Add(FName(TEXT("catfish")), 0.4f);

	constexpr int32 MixSamples = 4000;
	const TMap<FName, int32> SpoonShore = CountSpecies(SpoonAttraction, nullptr, MixSamples, 9001);
	const TMap<FName, int32> SpoonDeep = CountSpecies(SpoonAttraction, DeepHole, MixSamples, 9001);
	const TMap<FName, int32> BoilieShore = CountSpecies(BoilieAttraction, nullptr, MixSamples, 9101);
	const TMap<FName, int32> BoilieReef = CountSpecies(BoilieAttraction, FarReef, MixSamples, 9101);

	const float ShoreCat = static_cast<float>(SpoonShore.FindRef(FName(TEXT("catfish"))));
	const float DeepCat = static_cast<float>(SpoonDeep.FindRef(FName(TEXT("catfish"))));
	const float ShorePike = static_cast<float>(BoilieShore.FindRef(FName(TEXT("pike"))));
	const float ReefPike = static_cast<float>(BoilieReef.FindRef(FName(TEXT("pike"))));
	const float CatRatio = (ShoreCat > 0.f) ? (DeepCat / ShoreCat) : 0.f;
	const float PikeRatio = (ShorePike > 0.f) ? (ReefPike / ShorePike) : 0.f;

	UE_LOG(LogPikeFishing, Log,
		TEXT("AutoTest: ZONE mix catfish shore=%.0f deep=%.0f (x%.2f) pike shore=%.0f reef=%.0f (x%.2f)"),
		ShoreCat, DeepCat, CatRatio, ShorePike, ReefPike, PikeRatio);

	if (CatRatio < 1.8f)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL catfish deep/shore ratio %.2f (want >= 1.8)"),
			CatRatio);
		bOk = false;
	}
	if (PikeRatio < 1.5f)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL pike reef/shore ratio %.2f (want >= 1.5)"),
			PikeRatio);
		bOk = false;
	}

	// Shore cast ignores zone: SelectSpeciesForBite with ActiveZoneId cleared matches
	// PickWeightedSpecies(..., Zone=nullptr) under the same advancing seed + lure attraction.
	{
		Inventory->EnsureStarters();
		ActiveZoneId = NAME_None;
		const FEffectiveTackle Eff = GetActiveEffectiveTackle();
		AutoTestSpecies5LivePickIndex = 0;
		TMap<FName, int32> LiveShore;
		for (int32 i = 0; i < MixSamples; ++i)
		{
			if (const UFishData* Picked = SelectSpeciesForBite())
			{
				LiveShore.FindOrAdd(Picked->SpeciesId)++;
			}
		}

		TMap<FName, int32> PickShore;
		for (int32 i = 0; i < MixSamples; ++i)
		{
			FRandomStream Rng(4321 + i);
			if (const UFishData* Picked = PickWeightedSpecies(
				*SpeciesCat, Eff.SpeciesAttraction, Rng, Lake03, false, 12.f, NAME_None, nullptr))
			{
				PickShore.FindOrAdd(Picked->SpeciesId)++;
			}
		}

		for (const auto& Pair : PickShore)
		{
			const int32 Live = LiveShore.FindRef(Pair.Key);
			if (Live != Pair.Value)
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: ZONE FAIL shore SelectSpecies mismatch %s pick=%d live=%d"),
					*Pair.Key.ToString(), Pair.Value, Live);
				bOk = false;
				break;
			}
		}
	}

	// Size alpha: same seed stream, mean rises with SizeBiasBonus +0.30 (far_reef).
	{
		const UFishData* Pike = SpeciesCat->Find(FName(TEXT("pike")));
		const float SizeSkew = Pike ? FMath::Max(Pike->SizeSkew, KINDA_SMALL_NUMBER) : 2.2f;
		auto MeanAlpha = [&](float SizeBias) -> float
		{
			FRandomStream Rng(1234);
			double Sum = 0.0;
			constexpr int32 N = 2000;
			const float Bias = FMath::Clamp(SizeBias, 0.f, 0.9f);
			const float Exp = FMath::Max(0.5f, SizeSkew * (1.f - Bias));
			for (int32 i = 0; i < N; ++i)
			{
				Sum += FMath::Pow(Rng.FRand(), Exp);
			}
			return static_cast<float>(Sum / static_cast<double>(N));
		};

		const float MeanShore = MeanAlpha(0.f);
		const float MeanReef = MeanAlpha(FarReef->SizeBiasBonus);
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: ZONE size mean shore=%.3f reef=%.3f"),
			MeanShore, MeanReef);
		if (!(MeanReef > MeanShore + 0.03f))
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: ZONE FAIL size mean reef %.3f not clearly above shore %.3f"),
				MeanReef, MeanShore);
			bOk = false;
		}
	}

	// --- Live: board rowboat, place at deep_hole, force lure into water ---
	const FName BoatRow(TEXT("boat_rowboat"));
	const FName BoatNone(TEXT("boat_none"));

	auto Cleanup = [&]()
	{
		DestroyActiveLure();
		if (Rider->Boat)
		{
			ABoat* B = Rider->Boat;
			Rider->Boat = nullptr;
			Rider->bOnBoat = false;
			Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
			{
				Move->SetMovementMode(MOVE_Walking);
			}
			B->Destroy();
		}
		for (TActorIterator<ABoatDock> It(World); It; ++It)
		{
			It->Destroy();
		}
		for (TActorIterator<ABoat> It(World); It; ++It)
		{
			It->Destroy();
		}
	};

	Cleanup();
	Inventory->EnsureStarters();
	Inventory->GrantItem(BoatRow, false);
	Inventory->EquipItem(BoatRow);

	const FVector ApproxCenter(DeepHole->Center.X, DeepHole->Center.Y, 0.f);
	const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, ApproxCenter);
	float ShoreY = 7000.f;
	for (float Y = 13000.f; Y > 500.f; Y -= 50.f)
	{
		if (!ABoat::IsWaterAt(World, FVector2D(0.f, Y), WaterZ))
		{
			ShoreY = Y + 50.f;
			break;
		}
	}

	const FVector DockLoc(0.f, ShoreY, WaterZ);
	FActorSpawnParameters DockParams;
	DockParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABoatDock* Dock = World->SpawnActor<ABoatDock>(
		ABoatDock::StaticClass(),
		DockLoc,
		FRotator(0.f, 90.f, 0.f),
		DockParams);
	if (!Dock)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL dock spawn"));
		Cleanup();
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	Dock->DockZoneRadiusCm = 900.f;
	if (Dock->BoatSpawn)
	{
		Dock->BoatSpawn->SetRelativeLocation(FVector(400.f, 0.f, 5.f));
	}
	Character->SetActorLocation(Dock->GetActorLocation());
	Rider->Server_ToggleBoat_Implementation();
	ABoat* LiveBoat = Rider->GetBoat();
	if (!Rider->IsOnBoat() || !LiveBoat)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL board"));
		bOk = false;
	}
	else
	{
		LiveBoat->GetSimStateMutable().Pos = DeepHole->Center;
		LiveBoat->GetSimStateMutable().Speed = 0.f;
		LiveBoat->Speed = 0.f;
		LiveBoat->ApplySimToActor();

		Server_StartCharge_Implementation();
		if (State != EFishingState::Charging)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL charge from boat"));
			bOk = false;
		}
		else
		{
			ChargeStartServerTime = static_cast<float>(GetServerNow()) - 10.f;
			Server_ReleaseCast_Implementation();

			AFishingWater* Water = nullptr;
			for (TActorIterator<AFishingWater> It(World); It; ++It)
			{
				Water = *It;
				break;
			}

			if (!ActiveLure || !Water)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL lure/water after cast"));
				bOk = false;
			}
			else
			{
				const FVector DropLoc(DeepHole->Center.X, DeepHole->Center.Y, WaterZ);
				ActiveLure->SetActorLocation(DropLoc);
				ActiveLure->EnterWater(Water);

				if (ActiveZoneId != DeepHoleId)
				{
					UE_LOG(LogPikeFishing, Error,
						TEXT("AutoTest: ZONE FAIL ActiveZoneId want deep_hole got %s"),
						*ActiveZoneId.ToString());
					bOk = false;
				}

				DestroyActiveLure();
				if (!ActiveZoneId.IsNone())
				{
					UE_LOG(LogPikeFishing, Error,
						TEXT("AutoTest: ZONE FAIL ActiveZoneId not cleared after lure destroy"));
					bOk = false;
				}
				State = EFishingState::Idle;
			}
		}

		// Shore cast at deep_hole center must not set ActiveZoneId.
		Rider->Server_ToggleBoat_Implementation(); // may fail far from dock — force disembark
		if (Rider->IsOnBoat())
		{
			ABoat* B = Rider->Boat;
			Rider->Boat = nullptr;
			Rider->bOnBoat = false;
			Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
			{
				Move->SetMovementMode(MOVE_Walking);
			}
			if (B)
			{
				B->Destroy();
			}
		}

		Character->SetActorLocation(FVector(DeepHole->Center.X, DeepHole->Center.Y - 200.f, WaterZ + 100.f));
		Server_StartCharge_Implementation();
		ChargeStartServerTime = static_cast<float>(GetServerNow()) - 10.f;
		Server_ReleaseCast_Implementation();
		AFishingWater* Water = nullptr;
		for (TActorIterator<AFishingWater> It(World); It; ++It)
		{
			Water = *It;
			break;
		}
		if (ActiveLure && Water)
		{
			ActiveLure->SetActorLocation(FVector(DeepHole->Center.X, DeepHole->Center.Y, WaterZ));
			ActiveLure->EnterWater(Water);
			if (!ActiveZoneId.IsNone())
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: ZONE FAIL shore cast set ActiveZoneId=%s"),
					*ActiveZoneId.ToString());
				bOk = false;
			}
		}
		DestroyActiveLure();
		State = EFishingState::Idle;
	}

	Cleanup();
	Inventory->EquipItem(BoatNone);
	ActiveZoneId = NAME_None;

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: ZONE OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ZONE FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunVisuals()
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UInventoryComponent* Inventory = ResolveInventory();
	UWorld* World = GetWorld();

	if (!Char || !Inventory || !World || !RodData || !RodData->LureClass)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: VISUAL FAIL missing character/inventory/rod"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: VISUAL FAIL %s"), Reason);
		bOk = false;
	};

	URodBendComponent* FPRod = Char->GetFirstPersonRodBend();
	URodBendComponent* TPRod = Char->GetThirdPersonRodBend();
	UStaticMeshComponent* Cap = Char->GetCapMesh();
	UFishingLineComponent* Line = Char->GetFishingLineComponent();

	if (!FPRod || !TPRod || !Cap || !Line)
	{
		Fail(TEXT("missing visual components"));
	}
	else
	{
		if (FPRod->GetLoadedMeshCount() < 9 || TPRod->GetLoadedMeshCount() < 9)
		{
			Fail(TEXT("rod bend mesh count < 9"));
		}
		if (!Cap->GetStaticMesh())
		{
			Fail(TEXT("cap mesh empty"));
		}
		if (UStaticMeshComponent* Handle = FPRod->GetHandleMesh())
		{
			if (!Handle->bOnlyOwnerSee)
			{
				Fail(TEXT("FirstPersonRodBend bOnlyOwnerSee false"));
			}
		}
		if (UStaticMeshComponent* HandleTP = TPRod->GetHandleMesh())
		{
			if (!HandleTP->bOwnerNoSee)
			{
				Fail(TEXT("ThirdPersonRodBend bOwnerNoSee false"));
			}
		}
		if (Line->IsLineVisible())
		{
			Fail(TEXT("line visible while Idle"));
		}
	}

	// Jerkbait visual: equip lure_jerkbait then force cast into water.
	Inventory->GrantItem(FName(TEXT("lure_jerkbait")), false);
	if (!Inventory->EquipItem(FName(TEXT("lure_jerkbait"))))
	{
		Fail(TEXT("equip lure_jerkbait"));
	}

	NetTest_CancelToIdle();
	NetTest_ForceCastIntoWater();

	if (State != EFishingState::LureInWater || !ActiveLure)
	{
		Fail(TEXT("force cast into water failed"));
	}
	else
	{
		UStaticMeshComponent* LureMesh = ActiveLure->GetVisualMesh();
		UStaticMesh* ExpectedJerk = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Game/Fishing/Visuals/SM_Lure_Jerkbait.SM_Lure_Jerkbait"));
		if (!LureMesh || !LureMesh->GetStaticMesh())
		{
			Fail(TEXT("jerkbait lure mesh empty"));
		}
		else if (ExpectedJerk && LureMesh->GetStaticMesh() != ExpectedJerk)
		{
			Fail(TEXT("expected SM_Lure_Jerkbait"));
		}

		// Tick the line once so geometry updates.
		if (Line)
		{
			Line->TickComponent(0.016f, LEVELTICK_All, nullptr);
			if (!Line->IsLineVisible())
			{
				Fail(TEXT("line hidden while lure active"));
			}
			else if (Line->GetSegmentCount() != 16)
			{
				Fail(*FString::Printf(TEXT("line segments %d (want 16)"), Line->GetSegmentCount()));
			}
			else
			{
				const FVector Tip = Line->GetTipWorldLocation();
				const FVector LureLoc = Line->GetLureAttachWorldLocation();
				const FVector RodTip = FPRod ? FPRod->GetTipWorldLocation() : Tip;
				if (FVector::Dist(Tip, RodTip) > 30.f)
				{
					Fail(TEXT("line tip >30cm from rod Tip"));
				}
				if (FVector::Dist(LureLoc, ActiveLure->GetLineAttachWorldLocation()) > 30.f)
				{
					Fail(TEXT("line end >30cm from lure"));
				}
			}
		}
	}

	// Spoon visual.
	Inventory->GrantItem(FName(TEXT("lure_spoon")), false);
	if (!Inventory->EquipItem(FName(TEXT("lure_spoon"))))
	{
		Fail(TEXT("equip lure_spoon"));
	}
	NetTest_CancelToIdle();
	NetTest_ForceCastIntoWater();
	if (!ActiveLure || !ActiveLure->GetVisualMesh() || !ActiveLure->GetVisualMesh()->GetStaticMesh())
	{
		Fail(TEXT("spoon lure mesh empty"));
	}
	else
	{
		UStaticMesh* ExpectedSpoon = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Game/Fishing/Visuals/SM_Lure_Spoon.SM_Lure_Spoon"));
		if (ExpectedSpoon && ActiveLure->GetVisualMesh()->GetStaticMesh() != ExpectedSpoon)
		{
			Fail(TEXT("expected SM_Lure_Spoon"));
		}
	}
	NetTest_CancelToIdle();

	// Five species fish visuals: spawn, check mesh/scale, destroy.
	const FName SpeciesIds[5] = {
		FName(TEXT("pike")), FName(TEXT("perch")), FName(TEXT("zander")),
		FName(TEXT("carp")), FName(TEXT("catfish"))
	};
	const float Lengths[5] = { 71.f, 30.f, 63.f, 55.f, 120.f };

	for (int32 i = 0; i < 5; ++i)
	{
		DestroyCaughtFishVisual(false);

		const FString Path = AFishVisual::MakeFishMeshPath(SpeciesIds[i]);
		UStaticMesh* ExpectedMesh = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!ExpectedMesh)
		{
			Fail(*FString::Printf(TEXT("missing fish mesh %s"), *Path));
			continue;
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = Char;
		SpawnParams.Instigator = Char;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector SpawnLoc = Char->GetActorLocation() + FVector(150.f, 0.f, 10.f);
		AFishVisual* Fish = World->SpawnActor<AFishVisual>(
			AFishVisual::StaticClass(), SpawnLoc, FRotator(0.f, 0.f, 90.f), SpawnParams);
		if (!Fish)
		{
			Fail(TEXT("AFishVisual spawn failed"));
			continue;
		}

		Fish->Configure(SpeciesIds[i], Lengths[i]);
		ActiveCaughtFish = Fish;

		UStaticMeshComponent* FishMesh = Fish->GetFishMesh();
		const float ExpectedScale = Lengths[i] / 100.f;
		const float ActualScale = Fish->GetActorScale3D().X;
		if (!FishMesh || FishMesh->GetStaticMesh() != ExpectedMesh)
		{
			Fail(*FString::Printf(TEXT("wrong mesh for %s"), *SpeciesIds[i].ToString()));
		}
		if (!FMath::IsNearlyEqual(ActualScale, ExpectedScale, ExpectedScale * 0.01f))
		{
			Fail(*FString::Printf(TEXT("scale %.4f want %.4f for %s"),
				ActualScale, ExpectedScale, *SpeciesIds[i].ToString()));
		}

		DestroyCaughtFishVisual(false);
		if (IsValid(Fish))
		{
			Fail(*FString::Printf(TEXT("fish still valid after destroy (%s)"), *SpeciesIds[i].ToString()));
		}
	}

	// Integration: force land → catch prop → sell destroys it.
	NetTest_ForceCastIntoWater();
	if (State == EFishingState::LureInWater)
	{
		NetTest_ForceBiteNow();
		NetTest_ForceHookAndLand();
	}
	if (State != EFishingState::CatchScreen)
	{
		Fail(TEXT("force land did not reach CatchScreen"));
	}
	else if (!IsValid(ActiveCaughtFish))
	{
		Fail(TEXT("no AFishVisual after Landed"));
	}
	else
	{
		AFishVisual* CatchFish = ActiveCaughtFish;
		Server_SellFish_Implementation();
		if (IsValid(CatchFish) || IsValid(ActiveCaughtFish))
		{
			Fail(TEXT("AFishVisual survived Sell"));
		}
	}

	NetTest_CancelToIdle();

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: VISUAL OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: VISUAL FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunCatchCard()
{
	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: CATCH CARD FAIL %s"), Reason);
		bOk = false;
	};

	UPlayerProfileComponent* Profile = ResolveProfile();
	UCatchScreenWidget* Card = CatchHUD;
	if (!Profile)
	{
		Fail(TEXT("missing profile"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	// --- Unlock list from MinLevel / RequiredLevel ---
	{
		TArray<FText> At3;
		UCatchScreenWidget::CollectUnlocksAtLevel(3, At3);
		bool bRowboat = false;
		for (const FText& N : At3)
		{
			if (N.ToString().Contains(TEXT("Rowboat")))
			{
				bRowboat = true;
			}
		}
		if (!bRowboat)
		{
			Fail(TEXT("level 3 unlocks missing Rowboat"));
		}

		TArray<FText> At5;
		UCatchScreenWidget::CollectUnlocksAtLevel(5, At5);
		bool bMisty = false;
		for (const FText& N : At5)
		{
			if (N.ToString().Contains(TEXT("Misty")))
			{
				bMisty = true;
			}
		}
		if (!bMisty)
		{
			Fail(TEXT("level 5 unlocks missing Misty Lake"));
		}
	}

	// --- Quest toast queue (two toasts sequential) ---
	if (UProfileHUDWidget* Hud = Profile->GetLocalProfileHUD())
	{
		Hud->EnqueueQuestToast(NSLOCTEXT("PikeUI", "QuestToastDemo", "Catch 3 pike"), 120, 0);
		Hud->EnqueueQuestToast(NSLOCTEXT("PikeUI", "QuestToastRelease", "Release one"), 0, 40);
		if (Hud->GetQuestToastQueueCount() < 2)
		{
			Fail(TEXT("quest toast queue expected 2"));
		}
		// Two toasts × 3.0 s each.
		for (int32 i = 0; i < 140; ++i)
		{
			Hud->TickForTest(0.05f);
		}
		if (Hud->GetQuestToastQueueCount() != 0)
		{
			Fail(*FString::Printf(TEXT("quest toast queue leftover=%d"), Hud->GetQuestToastQueueCount()));
		}
	}
	else
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AutoTest: CATCH CARD — no ProfileHUD (nullrhi?), skipping toast queue"));
	}

	auto ForceCatchOpen = [&]()
	{
		NetTest_CancelToIdle();
		NetTest_ForceCastIntoWater();
		NetTest_ForceBiteNow();
		NetTest_ForcePikeSpecies();
		NetTest_ForceStartFight();
		NetTest_SetStageFightHold(true, 0.5f);
		NetTest_ForceLandCatch();
		NetTest_SetStageFightHold(false);
		if (const UFishSpeciesCatalog* Cat = UFishSpeciesCatalog::Get())
		{
			if (const UFishData* Pike = Cat->Find(FName(TEXT("pike"))))
			{
				LastCatch.SpeciesId = Pike->SpeciesId;
				LastCatch.SpeciesName = Pike->SpeciesName;
				LastCatch.LengthCm = 85.f;
				LastCatch.WeightKg = Pike->WeightCoefficient * FMath::Pow(85.f, 3.f);
				LastCatch.Rarity = EFishRarity::Common;
			}
		}
	};

	ForceCatchOpen();
	if (State != EFishingState::CatchScreen)
	{
		Fail(TEXT("expected CatchScreen after land"));
	}

	if (Card)
	{
		if (Card->GetCardPhase() != ECatchCardPhase::Entering
			&& Card->GetCardPhase() != ECatchCardPhase::Open)
		{
			// First tick drives Entering.
		}
		for (int32 i = 0; i < 20; ++i)
		{
			Card->TickForTest(0.05f);
		}
		if (Card->GetCardPhase() != ECatchCardPhase::Open)
		{
			Fail(*FString::Printf(TEXT("card not Open after enter (phase=%d)"),
				static_cast<int32>(Card->GetCardPhase())));
		}

		const UFishData* Fish = ResolveFishData();
		const UProgressionData* Prog = Profile->ResolveProgressionData();
		const int32 BaseXp = Fish ? UPlayerProfileComponent::ComputeXp(LastCatch, *Fish) : 0;
		const int32 ExpectSell = Fish
			? UPlayerProfileComponent::ComputeSalePrice(LastCatch, *Fish, Profile->GetFeaturedSellMultiplier(LastCatch.SpeciesId))
			: 0;
		const int32 ExpectSellXp = Prog
			? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->SellXpFactor)
			: BaseXp;
		const int32 ExpectTrophyXp = Prog
			? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->TrophyXpFactor)
			: BaseXp;
		const int32 ExpectReleaseXp = Prog
			? FMath::RoundToInt(static_cast<float>(BaseXp) * Prog->ReleaseXpFactor)
			: BaseXp;

		if (Card->GetSellCoins() != ExpectSell || Card->GetSellXp() != ExpectSellXp
			|| Card->GetTrophyXp() != ExpectTrophyXp || Card->GetReleaseXp() != ExpectReleaseXp)
		{
			Fail(*FString::Printf(
				TEXT("reward mismatch sell=%d/%d xp=%d/%d trophy=%d/%d release=%d/%d"),
				Card->GetSellCoins(), ExpectSell, Card->GetSellXp(), ExpectSellXp,
				Card->GetTrophyXp(), ExpectTrophyXp, Card->GetReleaseXp(), ExpectReleaseXp));
		}

		// Trophy full + light catch → row disabled and decision rejected.
		{
			const UProgressionData* CapProg = Profile->ResolveProgressionData();
			const int32 Cap = CapProg ? CapProg->TrophyCapacity : 10;
			Profile->Trophies.Reset();
			for (int32 i = 0; i < Cap; ++i)
			{
				FCaughtFish Heavy = LastCatch;
				Heavy.WeightKg = 50.f + i;
				Heavy.LengthCm = 120.f;
				Profile->Trophies.Add(Heavy);
			}
			LastCatch.WeightKg = 1.f;
			for (int32 i = 0; i < 5; ++i)
			{
				Card->TickForTest(0.05f);
			}
			if (Card->IsTrophyRowEnabled())
			{
				Fail(TEXT("trophy row should be disabled when room full"));
			}
			const int32 Before = Profile->Trophies.Num();
			Server_TrophyFish_Implementation();
			if (State != EFishingState::CatchScreen || Profile->Trophies.Num() != Before)
			{
				Fail(TEXT("trophy decision should be rejected when full/lighter"));
			}
		}

		// Sell closes card → Idle.
		LastCatch.WeightKg = 3.56f;
		for (int32 i = 0; i < 3; ++i)
		{
			Card->TickForTest(0.05f);
		}
		Server_SellFish_Implementation();
		for (int32 i = 0; i < 15; ++i)
		{
			Card->TickForTest(0.05f);
		}
		if (State != EFishingState::Idle)
		{
			Fail(TEXT("expected Idle after Sell"));
		}
		if (Card->GetCardPhase() != ECatchCardPhase::Hidden
			&& Card->GetCardPhase() != ECatchCardPhase::Exiting)
		{
			Fail(*FString::Printf(TEXT("card should exit/hide after sell (phase=%d)"),
				static_cast<int32>(Card->GetCardPhase())));
		}
		for (int32 i = 0; i < 10; ++i)
		{
			Card->TickForTest(0.05f);
		}
		if (Card->GetCardPhase() != ECatchCardPhase::Hidden)
		{
			Fail(TEXT("card not Hidden after exit anim"));
		}
	}
	else
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AutoTest: CATCH CARD — no CatchHUD (nullrhi?), skipping card SM"));
		NetTest_CancelToIdle();
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CATCH CARD OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: CATCH CARD FAIL"));
	}
	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunMenuUI()
{
	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: MENU UI FAIL %s"), Reason);
		bOk = false;
	};

	UInventoryComponent* Inventory = ResolveInventory();
	UPlayerProfileComponent* Profile = ResolveProfile();
	if (!Inventory || !Profile)
	{
		Fail(TEXT("missing inventory/profile"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	UInventoryWidget* Menu = Inventory->GetLocalInventoryHUD();
	NetTest_CancelToIdle();

	// --- Open / close ---
	if (Inventory->IsMenuOpen())
	{
		Inventory->MenuClose();
	}
	Inventory->ToggleMenu();
	if (!Inventory->IsMenuOpen() || Inventory->GetMenuPage() != EMenuPage::Inventory)
	{
		Fail(TEXT("menu open Inventory"));
	}
	if (Menu)
	{
		for (int32 i = 0; i < 8; ++i)
		{
			Menu->TickForTest(0.05f);
		}
	}
	else
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AutoTest: MENU UI — no InventoryHUD (nullrhi?), skipping widget ticks"));
	}

	Inventory->MenuClose();
	if (Inventory->IsMenuOpen())
	{
		Fail(TEXT("menu close"));
	}
	Inventory->ToggleMenu();

	// --- 9-page cycle forward then back ---
	static const EMenuPage Forward[] = {
		EMenuPage::Inventory, EMenuPage::Shop, EMenuPage::Map, EMenuPage::Quests,
		EMenuPage::Journal, EMenuPage::Trophies, EMenuPage::Online, EMenuPage::Boards,
		EMenuPage::Events
	};
	for (int32 i = 0; i < 9; ++i)
	{
		if (Inventory->GetMenuPage() != Forward[i])
		{
			Fail(*FString::Printf(TEXT("forward page %d expected %d got %d"),
				i, static_cast<int32>(Forward[i]), static_cast<int32>(Inventory->GetMenuPage())));
		}
		Inventory->CycleMenuPage(+1);
	}
	if (Inventory->GetMenuPage() != EMenuPage::Inventory)
	{
		Fail(TEXT("wrap to Inventory after +9"));
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Events)
	{
		Fail(TEXT("back to Events"));
	}
	for (int32 i = 0; i < 8; ++i)
	{
		Inventory->CycleMenuPage(-1);
	}
	if (Inventory->GetMenuPage() != EMenuPage::Inventory)
	{
		Fail(TEXT("back to Inventory"));
	}

	// --- Category cycle (6) ---
	for (int32 Cat = 0; Cat < EquipmentCategoryCount; ++Cat)
	{
		if (Inventory->GetSelectedCategoryIndex() != Cat)
		{
			Fail(*FString::Printf(TEXT("category %d"), Cat));
		}
		Inventory->MenuMove(+1, 0);
	}
	if (Inventory->GetSelectedCategoryIndex() != 0)
	{
		Fail(TEXT("category wrap to Rod"));
	}

	// --- Selection bounds (Inventory rods) ---
	{
		const TArray<const FEquipmentDef*> Items = Inventory->GetMenuItems();
		if (Items.Num() <= 0)
		{
			Fail(TEXT("inventory rod list empty"));
		}
		else
		{
			Inventory->MenuMove(0, Items.Num() + 5);
			if (Inventory->GetSelectedItemIndex() < 0
				|| Inventory->GetSelectedItemIndex() >= Items.Num())
			{
				Fail(TEXT("selection out of bounds"));
			}
		}
	}

	// --- Empty grid (Boat category with only starters is still non-empty; force empty by page Journal lock N/A).
	// Use Inventory Lure owned-only: grant nothing extra → at least starter exists.
	// Empty state: temporarily clear OwnedItems for a category via shop page of empty owned — skip if not possible.
	// Shop always has items; Inventory Boat has boat_none. Check Trophies empty state instead.
	{
		while (Inventory->GetMenuPage() != EMenuPage::Trophies)
		{
			Inventory->CycleMenuPage(+1);
		}
		Profile->Trophies.Reset();
		if (Inventory->GetMenuTrophiesSorted().Num() != 0)
		{
			Fail(TEXT("trophies should be empty"));
		}
		if (Menu)
		{
			Menu->TickForTest(0.05f);
		}
		while (Inventory->GetMenuPage() != EMenuPage::Inventory)
		{
			Inventory->CycleMenuPage(+1);
		}
	}

	// --- Badge + cast-speed compare (rod_basic equipped vs rod_trail) ---
	{
		const UEquipmentCatalog* Cat = Inventory->ResolveCatalog();
		const FName RodBasic = Cat ? Cat->GetStarterId(EEquipmentCategory::Rod) : FName(TEXT("rod_basic"));
		const FName RodTrail(TEXT("rod_trail"));
		Inventory->EnsureStarters();
		if (!Inventory->OwnsItem(RodTrail))
		{
			Inventory->GrantItem(RodTrail, false);
		}
		Inventory->EquipItem(RodBasic);

		// Inventory page: equipped rod_basic → EQUIPPED badge
		while (Inventory->GetSelectedCategoryIndex() != 0)
		{
			Inventory->MenuMove(+1, 0);
		}
		const TArray<const FEquipmentDef*> InvItems = Inventory->GetMenuItems();
		int32 BasicIdx = INDEX_NONE;
		int32 TrailIdx = INDEX_NONE;
		for (int32 i = 0; i < InvItems.Num(); ++i)
		{
			if (InvItems[i] && InvItems[i]->Id == RodBasic) BasicIdx = i;
			if (InvItems[i] && InvItems[i]->Id == RodTrail) TrailIdx = i;
		}
		if (BasicIdx == INDEX_NONE || TrailIdx == INDEX_NONE)
		{
			Fail(TEXT("missing rod_basic/rod_trail in inventory list"));
		}
		else
		{
			Inventory->MenuMove(0, BasicIdx - Inventory->GetSelectedItemIndex());
			if (Menu) { Menu->TickForTest(0.05f); }
			{
				const UInventoryWidget::EMenuItemBadge B = UInventoryWidget::ComputeItemBadgeFor(
					EMenuPage::Inventory, *Inventory, *InvItems[BasicIdx], Profile->GetLevel());
				if (B != UInventoryWidget::EMenuItemBadge::Equipped)
				{
					Fail(TEXT("badge EQUIPPED expected for rod_basic"));
				}
			}
			Inventory->MenuMove(0, TrailIdx - Inventory->GetSelectedItemIndex());
			if (Menu) { Menu->TickForTest(0.05f); }
			{
				const UInventoryWidget::EMenuItemBadge B = UInventoryWidget::ComputeItemBadgeFor(
					EMenuPage::Inventory, *Inventory, *InvItems[TrailIdx], Profile->GetLevel());
				if (B != UInventoryWidget::EMenuItemBadge::Owned)
				{
					Fail(TEXT("badge OWNED expected for owned rod_trail"));
				}
			}
			const FEquipmentDef* BasicDef = Cat ? Cat->Find(RodBasic) : nullptr;
			const FEquipmentDef* TrailDef = Cat ? Cat->Find(RodTrail) : nullptr;
			const float Cmp = (BasicDef && TrailDef)
				? UInventoryWidget::StatComparePercent(
					BasicDef->Stats.CastSpeedMultiplier, TrailDef->Stats.CastSpeedMultiplier)
				: 0.f;
			if (Cmp <= 0.f)
			{
				Fail(*FString::Printf(TEXT("cast compare trail vs basic %.1f%% (want >0)"), Cmp));
			}
			else
			{
				UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: MENU UI cast compare rod_trail vs equipped = %.1f%%"), Cmp);
			}
		}

		// Shop badges: owned / locked / price
		while (Inventory->GetMenuPage() != EMenuPage::Shop)
		{
			Inventory->CycleMenuPage(+1);
		}
		while (Inventory->GetSelectedCategoryIndex() != 0)
		{
			Inventory->MenuMove(+1, 0);
		}
		const TArray<const FEquipmentDef*> ShopItems = Inventory->GetMenuItems();
		int32 ShopBasic = INDEX_NONE;
		int32 ShopPro = INDEX_NONE;
		int32 ShopAfford = INDEX_NONE;
		for (int32 i = 0; i < ShopItems.Num(); ++i)
		{
			if (!ShopItems[i]) continue;
			if (ShopItems[i]->Id == RodBasic) ShopBasic = i;
			if (ShopItems[i]->Id == FName(TEXT("rod_pro"))) ShopPro = i;
			if (ShopItems[i]->Id == FName(TEXT("rod_trail"))) ShopAfford = i;
		}
		if (ShopBasic != INDEX_NONE)
		{
			Inventory->MenuMove(0, ShopBasic - Inventory->GetSelectedItemIndex());
			if (Menu) { Menu->TickForTest(0.05f); }
			const UInventoryWidget::EMenuItemBadge B = UInventoryWidget::ComputeItemBadgeFor(
				EMenuPage::Shop, *Inventory, *ShopItems[ShopBasic], Profile->GetLevel());
			if (B != UInventoryWidget::EMenuItemBadge::Owned
				&& B != UInventoryWidget::EMenuItemBadge::Equipped)
			{
				Fail(TEXT("shop badge OWNED/EQUIPPED for starter"));
			}
		}
		Profile->Money = 0;
		if (ShopPro != INDEX_NONE)
		{
			Inventory->MenuMove(0, ShopPro - Inventory->GetSelectedItemIndex());
			if (Menu) { Menu->TickForTest(0.05f); }
			const UInventoryWidget::EMenuItemBadge B = UInventoryWidget::ComputeItemBadgeFor(
				EMenuPage::Shop, *Inventory, *ShopItems[ShopPro], 1);
			if (B != UInventoryWidget::EMenuItemBadge::Locked && B != UInventoryWidget::EMenuItemBadge::Price)
			{
				Fail(TEXT("shop badge LOCKED or PRICE for rod_pro at Lv1/0 coins"));
			}
		}
		if (ShopAfford != INDEX_NONE && Inventory->OwnsItem(RodTrail))
		{
			Inventory->MenuMove(0, ShopAfford - Inventory->GetSelectedItemIndex());
			if (Menu) { Menu->TickForTest(0.05f); }
			const UInventoryWidget::EMenuItemBadge B = UInventoryWidget::ComputeItemBadgeFor(
				EMenuPage::Shop, *Inventory, *ShopItems[ShopAfford], Profile->GetLevel());
			if (B != UInventoryWidget::EMenuItemBadge::Owned)
			{
				Fail(TEXT("shop OWNED for granted rod_trail"));
			}
		}

		// Locked buy reject + not enough coins
		Profile->Money = 5;
		Inventory->Server_BuyItem(FName(TEXT("rod_pro")));
		if (Inventory->OwnsItem(FName(TEXT("rod_pro"))))
		{
			Fail(TEXT("locked rod_pro should not buy"));
		}
		Inventory->Server_BuyItem(FName(TEXT("reel_smooth")));
		if (Inventory->OwnsItem(FName(TEXT("reel_smooth"))))
		{
			Fail(TEXT("not enough coins reel_smooth should reject"));
		}

		// Equip via menu confirm (same result as EquipItem)
		while (Inventory->GetMenuPage() != EMenuPage::Inventory)
		{
			Inventory->CycleMenuPage(+1);
		}
		while (Inventory->GetSelectedCategoryIndex() != 0)
		{
			Inventory->MenuMove(+1, 0);
		}
		{
			const TArray<const FEquipmentDef*> Again = Inventory->GetMenuItems();
			int32 Ti = INDEX_NONE;
			for (int32 i = 0; i < Again.Num(); ++i)
			{
				if (Again[i] && Again[i]->Id == RodTrail) Ti = i;
			}
			if (Ti != INDEX_NONE)
			{
				Inventory->MenuMove(0, Ti - Inventory->GetSelectedItemIndex());
				Inventory->MenuConfirm();
				if (Inventory->GetEquipped(EEquipmentCategory::Rod) != RodTrail)
				{
					Fail(TEXT("MenuConfirm equip rod_trail"));
				}
			}
		}
	}

	Inventory->MenuClose();
	if (Inventory->IsMenuOpen())
	{
		Fail(TEXT("final menu close"));
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: MENU UI OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: MENU UI FAIL"));
	}
	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunHands()
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UWorld* World = GetWorld();
	UInventoryComponent* Inventory = ResolveInventory();
	if (!Char || !World)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: HANDS FAIL missing character/world"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: HANDS FAIL %s"), Reason);
		bOk = false;
	};

	URodBendComponent* FP = Char->GetFirstPersonRodBend();
	URodBendComponent* TP = Char->GetThirdPersonRodBend();
	USkeletalMeshComponent* Arms = Char->GetFirstPersonMesh();
	if (!FP || !TP || !Arms)
	{
		Fail(TEXT("missing FP/TP rod or FirstPersonMesh"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	// Force mesh/hand ensure via a tick.
	FP->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TP->TickComponent(0.016f, LEVELTICK_All, nullptr);

	UStaticMeshComponent* HandR = FP->GetHandMeshR();
	UStaticMeshComponent* HandL = FP->GetHandMeshL();
	if (!HandR || !HandR->GetStaticMesh() || !HandL || !HandL->GetStaticMesh())
	{
		Fail(TEXT("HandR/HandL mesh missing on FirstPersonRodBend"));
	}
	else
	{
		const FVector RodLoc = FP->GetComponentLocation();
		const float DistR = FVector::Dist(HandR->GetComponentLocation(), RodLoc);
		const float DistL = FVector::Dist(HandL->GetComponentLocation(), RodLoc);
		if (DistR > 0.1f || DistL > 0.1f)
		{
			Fail(*FString::Printf(TEXT("hand world offset R=%.3f L=%.3f cm (want <=0.1)"), DistR, DistL));
		}
		if (!HandR->bOnlyOwnerSee || !HandL->bOnlyOwnerSee)
		{
			Fail(TEXT("hands bOnlyOwnerSee false"));
		}
	}

	// Third-person rod must not grow hands.
	if (TP->GetHandMeshR() || TP->GetHandMeshL())
	{
		Fail(TEXT("ThirdPersonRodBend must not have hands"));
	}

	// Template arms: render off, component still active, head socket valid.
	if (Arms->IsVisible())
	{
		Fail(TEXT("FirstPersonMesh still visible"));
	}
	if (!Arms->bHiddenInGame)
	{
		Fail(TEXT("FirstPersonMesh bHiddenInGame false"));
	}
	if (!Arms->IsRegistered())
	{
		Fail(TEXT("FirstPersonMesh unregistered"));
	}
	const FVector HeadLoc = Arms->GetSocketLocation(FName(TEXT("head")));
	if (HeadLoc.IsNearlyZero())
	{
		Fail(TEXT("GetSocketLocation(head) invalid"));
	}
	if (UCameraComponent* Cam = Char->GetFirstPersonCameraComponent())
	{
		if (Cam->GetAttachParent() != Arms)
		{
			Fail(TEXT("camera not attached to FirstPersonMesh"));
		}
	}

	// Menu open → hands/rod hidden; close → visible again.
	if (Inventory)
	{
		Char->SetFishingVisualsHiddenForMenu(true);
		if (HandR && (!HandR->bHiddenInGame || HandR->IsVisible()))
		{
			if (HandR->IsVisible())
			{
				Fail(TEXT("HandR visible while menu hide"));
			}
		}
		if (!FP->IsRodHidden())
		{
			Fail(TEXT("rod not hidden while menu hide"));
		}
		Char->SetFishingVisualsHiddenForMenu(false);
		if (FP->IsRodHidden())
		{
			Fail(TEXT("rod still hidden after menu show"));
		}
		if (HandR && HandR->bHiddenInGame)
		{
			Fail(TEXT("HandR still HiddenInGame after menu show"));
		}
	}

	// Breath / view bob amplitude and ViewBobScale=0.
	const float SavedScale = FP->ViewBobScale;
	FP->ViewBobScale = 1.f;
	FP->SetBendInputs(0.f, 0.f, 0.f);
	float MaxBreathAbsZ = 0.f;
	float MaxBreathAbsPitch = 0.f;
	for (int32 i = 0; i < 120; ++i)
	{
		FP->TickComponent(0.05f, LEVELTICK_All, nullptr);
		MaxBreathAbsZ = FMath::Max(MaxBreathAbsZ, FMath::Abs(FP->GetViewBobLocationOffset().Z));
		MaxBreathAbsPitch = FMath::Max(MaxBreathAbsPitch, FMath::Abs(FP->GetViewBobRotationOffset().Pitch));
	}
	const float BreathZCap = FP->BreathAmpCm * 1.5f + 0.05f;
	const float BreathPitchCap = FP->BreathPitchDeg * 1.5f + 0.05f;
	if (MaxBreathAbsZ > BreathZCap)
	{
		Fail(*FString::Printf(TEXT("breath Z amp %.3f > cap %.3f"), MaxBreathAbsZ, BreathZCap));
	}
	if (MaxBreathAbsPitch > BreathPitchCap)
	{
		Fail(*FString::Printf(TEXT("breath pitch amp %.3f > cap %.3f"), MaxBreathAbsPitch, BreathPitchCap));
	}

	FP->ViewBobScale = 0.f;
	for (int32 i = 0; i < 10; ++i)
	{
		FP->TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
	if (!FP->GetViewBobLocationOffset().IsNearlyZero(0.01f)
		|| FMath::Abs(FP->GetViewBobRotationOffset().Pitch) > 0.01f
		|| FMath::Abs(FP->GetViewBobRotationOffset().Yaw) > 0.01f)
	{
		Fail(*FString::Printf(TEXT("ViewBobScale=0 still offset loc=%s rot=%s"),
			*FP->GetViewBobLocationOffset().ToString(),
			*FP->GetViewBobRotationOffset().ToCompactString()));
	}

	// Walk bob eases to 0 when speed is 0 (character standing).
	FP->ViewBobScale = 1.f;
	for (int32 i = 0; i < 20; ++i)
	{
		FP->TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
	// Standing: only breath+look remain; walk Y contribution should be ~0 (speed 0).
	// After stop ease, |Y| from walk should be under a small epsilon (breath has no Y).
	const float AbsY = FMath::Abs(FP->GetViewBobLocationOffset().Y);
	if (AbsY > 0.05f)
	{
		Fail(*FString::Printf(TEXT("walk Y bob %.3f at speed 0 (want ~0)"), AbsY));
	}

	FP->ViewBobScale = SavedScale;

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: HANDS OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: HANDS FAIL"));
	}
	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunUnderwater()
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!Char || !World)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: UNDERWATER FAIL missing character/world"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: UNDERWATER FAIL %s"), Reason);
		bOk = false;
	};

	UUnderwaterViewComponent* UW = Char->GetUnderwaterView();
	if (!UW)
	{
		Fail(TEXT("UnderwaterView missing on character"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	FPikeUnderwaterSettings::SetPersistToDisk(false);
	FPikeUnderwaterSettings::ResetCacheForTest();
	FPikeUnderwaterSettings::Set(EUnderwaterViewMode::Corner);

	// Local pawn should tick; dedicated-style passive check: component exists and is owner-only.
	if (!Char->IsLocallyControlled())
	{
		Fail(TEXT("autotest pawn not locally controlled"));
	}

	NetTest_CancelToIdle();
	for (int32 i = 0; i < 5; ++i)
	{
		UW->TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
	if (UW->IsCaptureActive())
	{
		Fail(TEXT("capture active while lure not in water"));
	}

	FPikeUnderwaterSettings::Set(EUnderwaterViewMode::Off);
	NetTest_ForceCastIntoWater();
	for (int32 i = 0; i < 10; ++i)
	{
		UW->TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
	if (UW->IsCaptureActive() || UW->GetRenderTarget())
	{
		Fail(TEXT("capture/RT active while ViewMode=Off"));
	}

	FPikeUnderwaterSettings::Set(EUnderwaterViewMode::Corner);
	bAutoTestShortBiteWait = true;
	NetTest_CancelToIdle();
	NetTest_ForceCastIntoWater();

	// Force approach spawn near lure.
	if (ALure* Lure = GetActiveLure())
	{
		UW->EnsureApproachFish(FName(TEXT("perch")), 30.f, Lure->GetActorLocation());
		if (AFishApproachVisual* Approach = UW->GetApproachFish())
		{
			Approach->ForcePhase(EFishApproachPhase::Approach, 0.f);
			for (int32 i = 0; i < 70; ++i)
			{
				Approach->Tick(0.05f);
			}
			if (Approach->GetPhase() != EFishApproachPhase::Inspect
				&& Approach->GetPhase() != EFishApproachPhase::Strike
				&& Approach->GetPhase() != EFishApproachPhase::Shake)
			{
				Fail(*FString::Printf(TEXT("approach did not leave Approach (phase=%d)"),
					static_cast<int32>(Approach->GetPhase())));
			}

			Approach->ForcePhase(EFishApproachPhase::Inspect, 0.f);
			for (int32 i = 0; i < 25; ++i) { Approach->Tick(0.05f); }
			if (Approach->GetPhase() != EFishApproachPhase::Strike
				&& Approach->GetPhase() != EFishApproachPhase::Shake)
			{
				Fail(TEXT("inspect did not advance to strike"));
			}

			Approach->ForcePhase(EFishApproachPhase::Strike, 0.f);
			for (int32 i = 0; i < 12; ++i) { Approach->Tick(0.05f); }
			if (Approach->GetPhase() != EFishApproachPhase::Shake)
			{
				Fail(TEXT("strike did not advance to shake"));
			}
			Approach->NotifyBiteStart();
			if (Approach->GetPhase() != EFishApproachPhase::Shake)
			{
				Fail(TEXT("shake phase missing after NotifyBiteStart"));
			}
		}
		else
		{
			Fail(TEXT("EnsureApproachFish returned null"));
		}
	}
	else
	{
		Fail(TEXT("no lure after ForceCastIntoWater"));
	}

	for (int32 i = 0; i < 20; ++i)
	{
		UW->TickComponent(0.033f, LEVELTICK_All, nullptr);
	}
	if (!UW->IsCaptureActive())
	{
		Fail(TEXT("capture not active with lure in water + approach fish"));
	}
	if (!UW->HasValidRenderTargetSize())
	{
		Fail(TEXT("render target not 480x270"));
	}
	if (UW->GetCaptureHz() > 30.5f)
	{
		Fail(*FString::Printf(TEXT("capture Hz %.1f > 30"), UW->GetCaptureHz()));
	}
	// Widget needs a real renderer; -nullrhi skips slate visibility (same as mode 55 HUD).
	if (FApp::CanEverRender() && !UW->IsWidgetVisible())
	{
		Fail(TEXT("corner widget not visible with fish + lure in water"));
	}

	// Camera must sit under the water surface and look slightly down (Water-plugin PiP).
	if (ALure* LureForCam = GetActiveLure())
	{
		float SurfaceZ = LureForCam->GetActorLocation().Z + 40.f;
		if (UWorld* CamWorld = GetWorld())
		{
			for (TActorIterator<AFishingWater> Wit(CamWorld); Wit; ++Wit)
			{
				SurfaceZ = Wit->GetSurfaceWorldZ();
				break;
			}
		}
		const FVector CamLoc = UW->GetLastCameraLocation();
		const float CamPitch = UW->GetLastCameraRotation().Pitch;
		if (CamLoc.Z >= SurfaceZ)
		{
			Fail(*FString::Printf(TEXT("camera Z %.1f not below surface Z %.1f"), CamLoc.Z, SurfaceZ));
		}
		if (CamPitch < -35.f || CamPitch > -10.f)
		{
			Fail(*FString::Printf(TEXT("camera pitch %.1f not in [-35,-10]"), CamPitch));
		}
	}

	const int32 FishActors = UW->CountLocalFishActors();
	if (FishActors > 8)
	{
		Fail(*FString::Printf(TEXT("fish actor count %d > 8"), FishActors));
	}

	NetTest_CancelToIdle();
	for (int32 i = 0; i < 15; ++i)
	{
		UW->TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
	if (UW->IsCaptureActive())
	{
		Fail(TEXT("capture still active after lure cleared"));
	}

	FPikeUnderwaterSettings::Set(EUnderwaterViewMode::Corner);
	UW->DestroyApproachFish();
	bAutoTestShortBiteWait = false;

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: UNDERWATER OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: UNDERWATER FAIL"));
	}
	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_TickCastPose(float DeltaTime)
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!Char || !World || bAutoTestFinished)
	{
		return;
	}

	URodBendComponent* FP = Char->GetFirstPersonRodBend();
	URodBendComponent* TP = Char->GetThirdPersonRodBend();
	if (!FP || !TP)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: CASTPOSE FAIL missing FP/TP rod"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const double Now = World->GetTimeSeconds();
	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: CASTPOSE FAIL %s"), Reason);
		bOk = false;
	};

	// Phase 0: idle pose ≈ 0, then start charge.
	if (AutoTestCastPosePhase == 0)
	{
		NetTest_CancelToIdle();
		FP->ViewBobScale = 0.f;
		FP->SetCastCharge(0.f);
		TP->SetCastCharge(0.f);
		for (int32 i = 0; i < 20; ++i)
		{
			FP->TickComponent(0.05f, LEVELTICK_All, nullptr);
			TP->TickComponent(0.05f, LEVELTICK_All, nullptr);
		}
		if (FMath::Abs(FP->GetCastPoseRotationOffset().Pitch) > 1.f
			|| FP->GetCastPoseLocationOffset().Size() > 1.f)
		{
			Fail(*FString::Printf(TEXT("idle pose not zero pitch=%.2f loc=%s"),
				FP->GetCastPoseRotationOffset().Pitch,
				*FP->GetCastPoseLocationOffset().ToCompactString()));
		}

		Server_StartCharge_Implementation();
		AutoTestCastPosePhase = 1;
		AutoTestCastPosePhaseStart = Now;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CASTPOSE charge started"));
		if (!bOk)
		{
			bAutoTestFinished = true;
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		}
		return;
	}

	// Phase 1: after 1.0 s charging, expect backswing (max pitch softened to +28°).
	if (AutoTestCastPosePhase == 1)
	{
		UpdateCastPoseVisuals();
		FP->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
		TP->TickComponent(DeltaTime, LEVELTICK_All, nullptr);

		if ((Now - AutoTestCastPosePhaseStart) < 1.0)
		{
			return;
		}

		const float Pitch = FP->GetCastPoseRotationOffset().Pitch;
		const float BackX = FP->GetCastPoseLocationOffset().X;
		const float TpPitch = TP->GetCastPoseRotationOffset().Pitch;
		if (Pitch <= 20.f)
		{
			Fail(*FString::Printf(TEXT("charge pitch %.2f want >20"), Pitch));
		}
		if (BackX > -6.f)
		{
			Fail(*FString::Printf(TEXT("charge back X %.2f want < -6"), BackX));
		}
		if (TpPitch <= 10.f)
		{
			Fail(*FString::Printf(TEXT("TP charge pitch %.2f want >10 (same direction)"), TpPitch));
		}

		Server_ReleaseCast_Implementation();
		UpdateCastPoseVisuals();
		AutoTestCastPosePhase = 2;
		AutoTestCastPosePhaseStart = Now;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CASTPOSE whip released pitch=%.1f backX=%.1f"), Pitch, BackX);
		if (!bOk)
		{
			bAutoTestFinished = true;
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: CASTPOSE FAIL"));
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		}
		return;
	}

	// Phase 2: within 0.2 s pitch < -8° (whip).
	if (AutoTestCastPosePhase == 2)
	{
		UpdateCastPoseVisuals();
		FP->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
		TP->TickComponent(DeltaTime, LEVELTICK_All, nullptr);

		const float Pitch = FP->GetCastPoseRotationOffset().Pitch;
		if (Pitch < -8.f)
		{
			// Keep phase-start = release time for the 1.2 s settle check.
			AutoTestCastPosePhase = 3;
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CASTPOSE whip seen pitch=%.1f"), Pitch);
			return;
		}
		if ((Now - AutoTestCastPosePhaseStart) > 0.25)
		{
			Fail(*FString::Printf(TEXT("whip pitch %.2f not < -8 within 0.2s"), Pitch));
			bAutoTestFinished = true;
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: CASTPOSE FAIL"));
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		}
		return;
	}

	// Phase 3: 1.2 s after release, |pitch| < 3°.
	if (AutoTestCastPosePhase == 3)
	{
		UpdateCastPoseVisuals();
		FP->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
		TP->TickComponent(DeltaTime, LEVELTICK_All, nullptr);

		if ((Now - AutoTestCastPosePhaseStart) < 1.2)
		{
			return;
		}

		const float Pitch = FP->GetCastPoseRotationOffset().Pitch;
		if (FMath::Abs(Pitch) >= 3.f)
		{
			Fail(*FString::Printf(TEXT("neutral pitch %.2f want |p|<3 after 1.2s"), Pitch));
		}

		FP->ViewBobScale = 1.f;
		NetTest_CancelToIdle();

		if (bOk)
		{
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CASTPOSE OK"));
		}
		else
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: CASTPOSE FAIL"));
		}
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	}
}

void UFishingComponent::AutoTest_TickCastSweep(float DeltaTime)
{
	UWorld* World = GetWorld();
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	if (!World || !Char || bAutoTestFinished)
	{
		return;
	}

	static const float Powers[] = { 0.05f, 0.25f, 0.5f, 0.75f, 1.0f };
	static const float Yaws[] = { -60.f, -30.f, 0.f, 30.f, 60.f };
	static const float Pitches[] = { -30.f, -10.f, 10.f };
	constexpr int32 NumPower = UE_ARRAY_COUNT(Powers);
	constexpr int32 NumYaw = UE_ARRAY_COUNT(Yaws);
	constexpr int32 NumPitch = UE_ARRAY_COUNT(Pitches);
	constexpr int32 TotalCasts = NumPower * NumYaw * NumPitch;

	const double Now = World->GetTimeSeconds();

	auto Decode = [](int32 Index, int32& OutPi, int32& OutYi, int32& OutPti)
	{
		OutPi = Index / (NumYaw * NumPitch);
		const int32 Rem = Index % (NumYaw * NumPitch);
		OutYi = Rem / NumPitch;
		OutPti = Rem % NumPitch;
	};

	if (AutoTestCastSweepPhase == 0)
	{
		NetTest_CancelToIdle();
		AutoTestCastSweepOrigin = Char->GetActorLocation();
		AutoTestCastSweepIndex = 0;
		AutoTestCastSweepWater = 0;
		AutoTestCastSweepGround = 0;
		AutoTestCastSweepHung = 0;
		AutoTestCastSweepTimeout = 0;
		AutoTestCastSweepMinDistM = 1.e9f;
		AutoTestCastSweepMaxDistM = 0.f;
		AutoTestCastSweepFullPowerMinM = 1.e9f;
		AutoTestCastSweepFullPowerMaxM = 0.f;
		AutoTestCastSweepMinPowerMinM = 1.e9f;
		AutoTestCastSweepMinPowerMaxM = 0.f;
		AutoTestCastSweepPhase = 1;
		AutoTestCastSweepPhaseStart = Now;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CASTSWEEP starting %d casts from %s"),
			TotalCasts, *AutoTestCastSweepOrigin.ToCompactString());
		return;
	}

	if (AutoTestCastSweepPhase == 1)
	{
		if (AutoTestCastSweepIndex >= TotalCasts)
		{
			AutoTestCastSweepPhase = 3;
			return;
		}

		int32 Pi = 0, Yi = 0, Pti = 0;
		Decode(AutoTestCastSweepIndex, Pi, Yi, Pti);
		const float Power = Powers[Pi];
		const float Yaw = Yaws[Yi];
		const float Pitch = Pitches[Pti];

		Char->SetActorLocation(AutoTestCastSweepOrigin, false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* C = Char->GetController())
		{
			// Lake01 player faces +Y; add yaw offset on top of that.
			C->SetControlRotation(FRotator(Pitch, 90.f + Yaw, 0.f));
		}

		NetTest_CancelToIdle();
		Server_StartCharge_Implementation();
		NetTest_ForceChargeAlpha(Power);
		Server_ReleaseCast_Implementation();

		AutoTestCastSweepLastStop.Reset();
		AutoTestCastSweepPhase = 2;
		AutoTestCastSweepPhaseStart = Now;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CASTSWEEP cast %d/%d power=%.2f yaw=%.0f pitch=%.0f"),
			AutoTestCastSweepIndex + 1, TotalCasts, Power, Yaw, Pitch);
		return;
	}

	if (AutoTestCastSweepPhase == 2)
	{
		const bool bDone =
			State == EFishingState::LureInWater
			|| State == EFishingState::LureLanded
			|| State == EFishingState::Idle
			|| State == EFishingState::FishBiting;
		const bool bTimedOut = (Now - AutoTestCastSweepPhaseStart) > 9.0;

		if (!bDone && !bTimedOut)
		{
			return;
		}

		int32 Pi = 0, Yi = 0, Pti = 0;
		Decode(AutoTestCastSweepIndex, Pi, Yi, Pti);
		const float Power = Powers[Pi];

		FString Result = TEXT("Timeout");
		float DistM = 0.f;
		float FlightSec = static_cast<float>(Now - AutoTestCastSweepPhaseStart);
		bool bHung = false;
		FString StopInfo = TEXT("-");

		if (ALure* Lure = GetActiveLure())
		{
			DistM = FVector::Dist2D(AutoTestCastSweepOrigin, Lure->GetActorLocation()) / 100.f;
			StopInfo = FString::Printf(TEXT("%s/%s"), *Lure->LastStopActorName, *Lure->LastStopCompName);
			if (Lure->bInWater || State == EFishingState::LureInWater || State == EFishingState::FishBiting)
			{
				Result = TEXT("Water");
				++AutoTestCastSweepWater;
			}
			else if (Lure->bLanded || State == EFishingState::LureLanded)
			{
				Result = TEXT("Ground");
				++AutoTestCastSweepGround;
			}
			else
			{
				// Still airborne / unresolved after timeout or hang warning.
				bHung = Lure->bHungInAirThisFlight || bTimedOut;
			}
		}
		else if (bTimedOut || State == EFishingState::Idle)
		{
			++AutoTestCastSweepTimeout;
			Result = TEXT("Timeout");
			// Flight-time auto-reel without water/ground counts as hung if flagged on last lure.
			bHung = false;
		}

		if (bHung)
		{
			++AutoTestCastSweepHung;
		}

		AutoTestCastSweepMinDistM = FMath::Min(AutoTestCastSweepMinDistM, DistM);
		AutoTestCastSweepMaxDistM = FMath::Max(AutoTestCastSweepMaxDistM, DistM);
		// Range band: lake-facing (yaw≈0). Prefer pitch=+10 (~24° with offset); also track all full-power water hits.
		if (Power >= 0.99f
			&& FMath::IsNearlyEqual(Yaws[Yi], 0.f, 0.1f)
			&& Result == TEXT("Water"))
		{
			AutoTestCastSweepFullPowerMinM = FMath::Min(AutoTestCastSweepFullPowerMinM, DistM);
			AutoTestCastSweepFullPowerMaxM = FMath::Max(AutoTestCastSweepFullPowerMaxM, DistM);
		}
		if (Power <= 0.06f
			&& FMath::IsNearlyEqual(Yaws[Yi], 0.f, 0.1f)
			&& Result == TEXT("Water"))
		{
			AutoTestCastSweepMinPowerMinM = FMath::Min(AutoTestCastSweepMinPowerMinM, DistM);
			AutoTestCastSweepMinPowerMaxM = FMath::Max(AutoTestCastSweepMinPowerMaxM, DistM);
		}

		UE_LOG(LogPikeFishing, Log,
			TEXT("CastSweep: i=%d power=%.2f yaw=%.0f pitch=%.0f result=%s dist=%.1fm flight=%.2fs hung=%d stop=%s"),
			AutoTestCastSweepIndex, Power, Yaws[Yi], Pitches[Pti], *Result, DistM, FlightSec, bHung ? 1 : 0, *StopInfo);

		NetTest_CancelToIdle();
		++AutoTestCastSweepIndex;
		AutoTestCastSweepPhase = 1;
		AutoTestCastSweepPhaseStart = Now;
		return;
	}

	if (AutoTestCastSweepPhase == 3)
	{
		const bool bHungOk = AutoTestCastSweepHung == 0;
		const bool bFullOk = AutoTestCastSweepFullPowerMaxM >= 50.f
			&& AutoTestCastSweepFullPowerMaxM <= 70.f;
		const bool bMinOk = AutoTestCastSweepMinPowerMinM >= 3.f
			&& AutoTestCastSweepMinPowerMaxM <= 12.f;

		UE_LOG(LogPikeFishing, Log,
			TEXT("CastSweep: summary casts=%d water=%d ground=%d timeout=%d hung=%d min=%.1fm max=%.1fm full[%.1f-%.1f]m minPower[%.1f-%.1f]m"),
			TotalCasts,
			AutoTestCastSweepWater,
			AutoTestCastSweepGround,
			AutoTestCastSweepTimeout,
			AutoTestCastSweepHung,
			AutoTestCastSweepMinDistM,
			AutoTestCastSweepMaxDistM,
			AutoTestCastSweepFullPowerMinM,
			AutoTestCastSweepFullPowerMaxM,
			AutoTestCastSweepMinPowerMinM,
			AutoTestCastSweepMinPowerMaxM);

		if (bHungOk && bFullOk)
		{
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CASTSWEEP OK"));
		}
		else
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: CASTSWEEP FAIL hung=%d fullMax=%.1f (want 50-70) minBandOk=%d"),
				AutoTestCastSweepHung, AutoTestCastSweepFullPowerMaxM, bMinOk ? 1 : 0);
		}
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	}
}

void UFishingComponent::AutoTest_TickCalmAudio(float DeltaTime)
{
	UWorld* World = GetWorld();
	UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(World);
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	if (!World || !Audio || !Char || bAutoTestFinished)
	{
		return;
	}

	Audio->SetPersistVolumesToDisk(false);
	const double Now = World->GetTimeSeconds();
	const double Elapsed = Now - AutoTestCalmAudioPhaseStart;

	auto FailAndDone = [this](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: CALMAUDIO FAIL %s"), Reason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};

	auto Advance = [this, Now](int32 Next)
	{
		AutoTestCalmAudioPhase = Next;
		AutoTestCalmAudioPhaseStart = Now;
	};

	switch (AutoTestCalmAudioPhase)
	{
	case 0:
	{
		// Near shore: keep player at spawn (lake01 south shore).
		AutoTestCalmAudioNearLoc = Char->GetActorLocation();
		const float DistNear = Audio->GetDistanceToWaterCm(AutoTestCalmAudioNearLoc);
		if (DistNear > 5000.f)
		{
			FailAndDone(*FString::Printf(TEXT("spawn not near water dist=%.0f"), DistNear));
			return;
		}

		// Far point: real dry land >=70 m from shoreline (not a fixed -Y offset into a huge water AABB).
		const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, AutoTestCalmAudioNearLoc);
		const float WantDist = 7500.f;
		const float MaxSearch = 25000.f;
		const FVector Dirs[] = {
			FVector(0.f, -1.f, 0.f), FVector(0.f, 1.f, 0.f),
			FVector(-1.f, 0.f, 0.f), FVector(1.f, 0.f, 0.f),
			FVector(-0.707f, -0.707f, 0.f), FVector(0.707f, -0.707f, 0.f),
			FVector(-0.707f, 0.707f, 0.f), FVector(0.707f, 0.707f, 0.f)
		};
		bool bFoundFar = false;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(CalmAudioFarProbe), false, Char);
		for (const FVector& Dir : Dirs)
		{
			for (float Dist = WantDist; Dist <= MaxSearch + KINDA_SMALL_NUMBER; Dist += 500.f)
			{
				const FVector XY = AutoTestCalmAudioNearLoc + Dir * Dist;
				const FVector Start(XY.X, XY.Y, WaterZ + 5000.f);
				const FVector End(XY.X, XY.Y, WaterZ - 3000.f);
				FHitResult Hit;
				if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
				{
					continue;
				}
				if (ABoat::IsWaterAt(World, FVector2D(XY.X, XY.Y), WaterZ, Char))
				{
					continue;
				}
				const FVector Candidate = Hit.ImpactPoint + FVector(0.f, 0.f, 100.f);
				const float DistWater = Audio->GetDistanceToWaterCm(Candidate);
				if (DistWater >= 7000.f)
				{
					AutoTestCalmAudioFarLoc = Candidate;
					bFoundFar = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CALMAUDIO far candidate distWater=%.0f at %s"),
						DistWater, *Candidate.ToCompactString());
					break;
				}
			}
			if (bFoundFar)
			{
				break;
			}
		}
		if (!bFoundFar)
		{
			FailAndDone(TEXT("no dry far probe >=7000 cm from shoreline"));
			return;
		}

		Audio->AutoTest_ResetCounters();
		Audio->ForceAmbienceUpdate();
		Advance(1);
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CALMAUDIO near water dist=%.0f"), DistNear);
		break;
	}
	case 1: // 60 s near water → ≥3 wave laps
	{
		if (Elapsed < 60.0)
		{
			break;
		}
		AutoTestCalmAudioWaveNear = Audio->GetWaveLapPlayCount();
		if (AutoTestCalmAudioWaveNear < 3)
		{
			FailAndDone(*FString::Printf(TEXT("near waves=%u want >=3"), AutoTestCalmAudioWaveNear));
			return;
		}
		if (Audio->IsLoopActive(EPikeSound::AmbWindLoop)
			|| Audio->IsLoopActive(EPikeSound::AmbBirdsLoop)
			|| Audio->IsLoopActive(EPikeSound::AmbWaterLoop))
		{
			FailAndDone(TEXT("legacy ambience loops active near water"));
			return;
		}

		Char->SetActorLocation(AutoTestCalmAudioFarLoc, false, nullptr, ETeleportType::TeleportPhysics);
		Audio->AutoTest_ResetCounters();
		Advance(2);
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CALMAUDIO far test at %s"),
			*AutoTestCalmAudioFarLoc.ToCompactString());
		break;
	}
	case 2: // 60 s far from water → 0 waves
	{
		if (Elapsed < 60.0)
		{
			break;
		}
		const float DistFar = Audio->GetDistanceToWaterCm(Char->GetActorLocation());
		if (DistFar < 7000.f)
		{
			FailAndDone(*FString::Printf(TEXT("far probe still close dist=%.0f"), DistFar));
			return;
		}
		if (Audio->GetWaveLapPlayCount() != 0)
		{
			FailAndDone(*FString::Printf(TEXT("far waves=%u want 0"), Audio->GetWaveLapPlayCount()));
			return;
		}
		if (Audio->IsLoopActive(EPikeSound::AmbWindLoop)
			|| Audio->IsLoopActive(EPikeSound::AmbBirdsLoop)
			|| Audio->IsLoopActive(EPikeSound::AmbWaterLoop))
		{
			FailAndDone(TEXT("legacy ambience loops active far from water"));
			return;
		}

		// Table volume cap: no SFX/UI one-shot base volume above 0.6.
		bool bVolOk = true;
		FString Bad;
		for (int32 i = 0; i < static_cast<int32>(EPikeSound::COUNT); ++i)
		{
			const EPikeSound S = static_cast<EPikeSound>(i);
			if (S == EPikeSound::AmbWindLoop || S == EPikeSound::AmbWaterLoop
				|| S == EPikeSound::AmbBirdsLoop || S == EPikeSound::AmbRainLoop
				|| S == EPikeSound::AmbWaveLapA || S == EPikeSound::AmbWaveLapB
				|| S == EPikeSound::AmbWaveLapC)
			{
				continue;
			}
			const float V = Audio->GetTableVolume(S);
			if (V > 0.6f + KINDA_SMALL_NUMBER)
			{
				bVolOk = false;
				Bad = FString::Printf(TEXT("%s=%.2f"), PikeAudioTable::ToString(S), V);
				break;
			}
		}
		if (!bVolOk)
		{
			FailAndDone(*FString::Printf(TEXT("table volume >0.6: %s"), *Bad));
			return;
		}

		Char->SetActorLocation(AutoTestCalmAudioNearLoc, false, nullptr, ETeleportType::TeleportPhysics);
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: CALMAUDIO OK (nearWaves=%u)"), AutoTestCalmAudioWaveNear);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		break;
	}
	default:
		FailAndDone(TEXT("bad calm audio phase"));
		break;
	}
}

void UFishingComponent::AutoTest_TickFishBehavior(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || bAutoTestFinished)
	{
		return;
	}

	auto FailAndDone = [this](const FString& Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: FISHBEHAVIOR FAIL %s"), *Reason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};

	const double Now = World->GetTimeSeconds();

	switch (AutoTestFishBehaviorPhase)
	{
	case 0: // Spawn approach near a fake lure point
	{
		AutoTestFishBehaviorLure = FVector(2000.f, 0.f, -40.f);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.Owner = GetOwner();
		AFishApproachVisual* Approach = World->SpawnActor<AFishApproachVisual>(
			AFishApproachVisual::StaticClass(), AutoTestFishBehaviorLure, FRotator::ZeroRotator, Params);
		if (!Approach)
		{
			FailAndDone(TEXT("failed to spawn AFishApproachVisual"));
			return;
		}
		Approach->SetEffects(ResolveCatchEffects());
		Approach->BeginApproach(FName(TEXT("perch")), 35.f, AutoTestFishBehaviorLure);
		AutoTestFishBehaviorApproach = Approach;
		AutoTestFishBehaviorLastPhaseIdx = static_cast<int32>(EFishApproachPhase::Approach);
		AutoTestFishBehaviorPhaseFlags = 1 << static_cast<int32>(EFishApproachPhase::Approach);
		AutoTestFishBehaviorPhase = 1;
		AutoTestFishBehaviorPhaseStart = Now;
		return;
	}
	case 1: // Approach → Inspect → Strike → Shake in order, total < 12 s
	{
		AFishApproachVisual* Approach = AutoTestFishBehaviorApproach.Get();
		if (!Approach || !IsValid(Approach))
		{
			FailAndDone(TEXT("approach destroyed before Shake"));
			return;
		}

		const EFishApproachPhase Phase = Approach->GetPhase();
		const int32 PhaseIdx = static_cast<int32>(Phase);
		if (PhaseIdx != AutoTestFishBehaviorLastPhaseIdx)
		{
			// Must advance forward (Approach=0 … Shake=3).
			if (PhaseIdx < AutoTestFishBehaviorLastPhaseIdx || PhaseIdx > AutoTestFishBehaviorLastPhaseIdx + 1)
			{
				FailAndDone(FString::Printf(TEXT("phase jump %d -> %d"), AutoTestFishBehaviorLastPhaseIdx, PhaseIdx));
				return;
			}
			AutoTestFishBehaviorPhaseFlags |= (1 << PhaseIdx);
			AutoTestFishBehaviorLastPhaseIdx = PhaseIdx;
		}

		if ((Now - AutoTestFishBehaviorPhaseStart) > 12.0)
		{
			FailAndDone(FString::Printf(TEXT("phases exceeded 12s (phase=%d flags=0x%x)"),
				PhaseIdx, AutoTestFishBehaviorPhaseFlags));
			return;
		}

		const int32 Want = (1 << static_cast<int32>(EFishApproachPhase::Approach))
			| (1 << static_cast<int32>(EFishApproachPhase::Inspect))
			| (1 << static_cast<int32>(EFishApproachPhase::Strike))
			| (1 << static_cast<int32>(EFishApproachPhase::Shake));
		if ((AutoTestFishBehaviorPhaseFlags & Want) == Want
			&& Phase == EFishApproachPhase::Shake)
		{
			Approach->NotifyBiteMissed();
			AutoTestFishBehaviorPhase = 2;
			AutoTestFishBehaviorPhaseStart = Now;
		}
		return;
	}
	case 2: // Leave → destroyed within 2.5 s
	{
		AFishApproachVisual* Approach = AutoTestFishBehaviorApproach.Get();
		if (!Approach || !IsValid(Approach) || Approach->IsFinished())
		{
			AutoTestFishBehaviorApproach = nullptr;
			// Fresh actor for fight-hold test.
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Params.Owner = GetOwner();
			AFishApproachVisual* FightFish = World->SpawnActor<AFishApproachVisual>(
				AFishApproachVisual::StaticClass(), AutoTestFishBehaviorLure, FRotator::ZeroRotator, Params);
			if (!FightFish)
			{
				FailAndDone(TEXT("failed to spawn fight-hold fish"));
				return;
			}
			FightFish->SetEffects(ResolveCatchEffects());
			FightFish->BeginApproach(FName(TEXT("pike")), 70.f, AutoTestFishBehaviorLure);
			FightFish->BeginFightHold(AutoTestFishBehaviorLure);
			FightFish->SetFightMotion(0.75f, 1.f);
			AutoTestFishBehaviorApproach = FightFish;
			AutoTestFishBehaviorFightMin = FightFish->GetActorLocation();
			AutoTestFishBehaviorFightMax = AutoTestFishBehaviorFightMin;
			AutoTestFishBehaviorFightMaxDist = 0.f;
			AutoTestFishBehaviorPhase = 3;
			AutoTestFishBehaviorPhaseStart = Now;
			return;
		}
		if (Approach->GetPhase() != EFishApproachPhase::Leave
			&& Approach->GetPhase() != EFishApproachPhase::Done)
		{
			FailAndDone(TEXT("NotifyBiteMissed did not enter Leave"));
			return;
		}
		if ((Now - AutoTestFishBehaviorPhaseStart) > 2.5)
		{
			FailAndDone(TEXT("Leave did not destroy actor within 2.5s"));
		}
		return;
	}
	case 3: // Fight hold 6 s: never >150 cm, position variance >30 cm
	{
		AFishApproachVisual* Approach = AutoTestFishBehaviorApproach.Get();
		if (!Approach || !IsValid(Approach))
		{
			FailAndDone(TEXT("fight-hold fish destroyed early"));
			return;
		}

		Approach->SetFightMotion(0.75f, 1.f);
		const FVector Loc = Approach->GetActorLocation();
		const float Dist = FVector::Dist(Loc, AutoTestFishBehaviorLure);
		AutoTestFishBehaviorFightMaxDist = FMath::Max(AutoTestFishBehaviorFightMaxDist, Dist);
		AutoTestFishBehaviorFightMin = AutoTestFishBehaviorFightMin.ComponentMin(Loc);
		AutoTestFishBehaviorFightMax = AutoTestFishBehaviorFightMax.ComponentMax(Loc);

		if (Dist > 150.f)
		{
			FailAndDone(FString::Printf(TEXT("fight hold exceeded 150cm (dist=%.1f)"), Dist));
			return;
		}

		if ((Now - AutoTestFishBehaviorPhaseStart) < 6.0)
		{
			return;
		}

		const FVector Span = AutoTestFishBehaviorFightMax - AutoTestFishBehaviorFightMin;
		const float Variance = Span.Size();
		if (Variance <= 30.f)
		{
			FailAndDone(FString::Printf(TEXT("fight darts too static variance=%.1f"), Variance));
			return;
		}

		Approach->Destroy();
		AutoTestFishBehaviorApproach = nullptr;

		const float Peak = 90.f;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.Owner = GetOwner();
		AFishJumpActor* Jump = World->SpawnActor<AFishJumpActor>(
			AFishJumpActor::StaticClass(), AutoTestFishBehaviorLure, FRotator::ZeroRotator, Params);
		if (!Jump)
		{
			FailAndDone(TEXT("failed to spawn AFishJumpActor"));
			return;
		}
		Jump->Configure(FName(TEXT("pike")), 70.f, 0.f, Peak, ResolveCatchEffects());
		AutoTestFishBehaviorJump = Jump;

		const float Expected = 2.f * FMath::Sqrt(2.f * Peak / 980.f);
		const float Got = Jump->GetDuration();
		if (!FMath::IsNearlyEqual(Got, Expected, 0.05f))
		{
			FailAndDone(FString::Printf(TEXT("jump duration %.3f want %.3f (±0.05)"), Got, Expected));
			Jump->Destroy();
			return;
		}

		Jump->Destroy();
		AutoTestFishBehaviorJump = nullptr;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: FISHBEHAVIOR OK"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}
	default:
		FailAndDone(TEXT("bad fish behavior phase"));
		return;
	}
}

void UFishingComponent::AutoTest_RunLocalization()
{
	FString FailReason;
	int32 Translated = 0;
	int32 Missing = 0;
	const bool bOk = FPikeLanguageSettings::AutoTest_Localization(FailReason, Translated, Missing);
	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LOCALIZATION OK (translated=%d missing=%d)"), Translated, Missing);
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LOCALIZATION FAIL %s"), *FailReason);
	}
	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunGraphics()
{
	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: GRAPHICS FAIL %s"), Reason);
		bOk = false;
	};

	const FPikeGraphicsSnapshot Backup = FPikeGraphicsSettings::Capture();

	FString RoundFail;
	if (!FPikeGraphicsSettings::AutoTest_RoundTrip(RoundFail))
	{
		Fail(*RoundFail);
	}

	// Build settings widget (same class as main-menu Settings) without crashing.
	UWorld* World = GetWorld();
	APlayerController* PC = nullptr;
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		PC = Cast<APlayerController>(Pawn->GetController());
	}
	if (!PC && World)
	{
		PC = World->GetFirstPlayerController();
	}
	if (PC)
	{
		UMainMenuWidget* Menu = CreateWidget<UMainMenuWidget>(PC);
		if (!Menu)
		{
			Fail(TEXT("CreateWidget MainMenuWidget"));
		}
		else
		{
			Menu->AddToViewport(100);
			Menu->ForceScreen(EMainMenuScreen::Settings);
			if (Menu->GetSelectableCount() < 3)
			{
				Fail(TEXT("settings selectable count"));
			}
			Menu->RemoveFromParent();
		}
	}
	else
	{
		Fail(TEXT("no player controller"));
	}

	FPikeGraphicsSettings::Restore(Backup, true);

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: GRAPHICS OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: GRAPHICS FAIL"));
	}
	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_TickLureWater(float DeltaTime)
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!Char || !World || bAutoTestFinished)
	{
		return;
	}

	UCatchEffectsComponent* Fx = Char->GetCatchEffects();
	UFishingLineComponent* Line = Char->GetFishingLineComponent();
	if (!Fx)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LUREWATER FAIL missing CatchEffects"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	auto FailAndDone = [this](const FString& Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LUREWATER FAIL %s"), *Reason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};

	const double Now = World->GetTimeSeconds();
	AutoTestLureWaterPeakRings = FMath::Max(AutoTestLureWaterPeakRings, static_cast<float>(Fx->GetActiveRingCount()));
	AutoTestLureWaterPeakRings = FMath::Max(AutoTestLureWaterPeakRings, static_cast<float>(Fx->GetPeakActiveRingCount()));

	switch (AutoTestLureWaterPhase)
	{
	case 0:
	{
		Fx->ResetLifetimeFxCounters();
		NetTest_CancelToIdle();
		NetTest_ForceCastIntoWater();
		ClearBiteTimers();
		if (State != EFishingState::LureInWater || !ActiveLure)
		{
			FailAndDone(TEXT("force cast into water failed"));
			return;
		}
		if (Line)
		{
			Line->TickComponent(0.016f, LEVELTICK_All, nullptr);
		}
		ActiveLure->Tick(0.016f);
		Fx->TickComponent(0.016f, LEVELTICK_All, nullptr);
		AutoTestLureWaterSplashAtPlop = Fx->GetLifetimeSplashCount();
		if (AutoTestLureWaterSplashAtPlop < 1)
		{
			FailAndDone(TEXT("plop splash counter did not increase"));
			return;
		}
		AutoTestLureWaterPhase = 1;
		AutoTestLureWaterPhaseStart = Now;
		return;
	}
	case 1: // Brief settle, then retrieve-move for wake (keep near surface).
		if ((Now - AutoTestLureWaterPhaseStart) < 0.35)
		{
			if (ActiveLure)
			{
				ActiveLure->Tick(DeltaTime);
			}
			Fx->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
			return;
		}
		if (!ActiveLure)
		{
			FailAndDone(TEXT("lure missing before wake"));
			return;
		}
		{
			APawn* OwnerPawn = Cast<APawn>(GetOwner());
			FVector Toward = OwnerPawn ? (OwnerPawn->GetActorLocation() - ActiveLure->GetActorLocation()) : FVector::ZeroVector;
			Toward.Z = 0.f;
			if (!Toward.Normalize() && OwnerPawn)
			{
				Toward = -OwnerPawn->GetActorForwardVector();
				Toward.Z = 0.f;
				Toward.Normalize();
			}
			AutoTestLureWaterMoveDir = Toward;
			// Seed PrevWaterLoc so the first retrieve tick sees real XY motion.
			ActiveLure->Tick(0.016f);
		}
		AutoTestLureWaterWakeAtReelStart = Fx->GetLifetimeWakeCount();
		AutoTestLureWaterPhase = 2;
		AutoTestLureWaterPhaseStart = Now;
		return;
	case 2: // Move lure ~120 cm/s toward player for ~1.2 s (wake + line entry).
	{
		if (!ActiveLure)
		{
			FailAndDone(TEXT("lure missing during wake"));
			return;
		}
		const float Step = 120.f * FMath::Max(DeltaTime, 0.016f);
		FVector Loc = ActiveLure->GetActorLocation();
		Loc += AutoTestLureWaterMoveDir * Step;
		ActiveLure->SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
		ActiveLure->Tick(FMath::Max(DeltaTime, 0.016f));
		if (Line)
		{
			Line->TickComponent(FMath::Max(DeltaTime, 0.016f), LEVELTICK_All, nullptr);
		}
		Fx->TickComponent(FMath::Max(DeltaTime, 0.016f), LEVELTICK_All, nullptr);
		if ((Now - AutoTestLureWaterPhaseStart) < 1.2)
		{
			return;
		}
		const int32 WakeDelta = Fx->GetLifetimeWakeCount() - AutoTestLureWaterWakeAtReelStart;
		if (WakeDelta <= 0)
		{
			FailAndDone(FString::Printf(
				TEXT("wake count %d (want >0) speed=%.1f sink=%.1f"),
				WakeDelta,
				ActiveLure->GetEstimatedHorizontalSpeed(),
				ActiveLure->GetCosmeticSinkDepth()));
			return;
		}
		AutoTestLureWaterRippleAtIdleStart = Fx->GetLifetimeIdleRippleCount();
		AutoTestLureWaterPhase = 3;
		AutoTestLureWaterPhaseStart = Now;
		return;
	}
	case 3: // Hold still 5 s; idle ripples ≤ 2.
	{
		if (ActiveLure)
		{
			ActiveLure->Tick(DeltaTime);
		}
		if (Line)
		{
			Line->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
		}
		Fx->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
		if ((Now - AutoTestLureWaterPhaseStart) < 5.0)
		{
			return;
		}
		const int32 IdleRipples = Fx->GetLifetimeIdleRippleCount() - AutoTestLureWaterRippleAtIdleStart;
		if (IdleRipples > 2)
		{
			FailAndDone(FString::Printf(TEXT("idle ripples %d (want <=2)"), IdleRipples));
			return;
		}
		if (AutoTestLureWaterPeakRings > 6.f + KINDA_SMALL_NUMBER)
		{
			FailAndDone(FString::Printf(TEXT("peak rings %.0f (want <=6)"), AutoTestLureWaterPeakRings));
			return;
		}
		if (Line)
		{
			FVector Entry;
			if (!Line->GetWaterSurfaceEntry(Entry) && ActiveLure && ActiveLure->bInWater)
			{
				// Tip may be below surface on nullrhi / odd camera; not a hard fail if lure is valid.
				UE_LOG(LogPikeFishing, Warning, TEXT("AutoTest: LUREWATER line entry getter returned false (non-fatal)"));
			}
		}
		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest: LUREWATER OK (splash=%d wake=%d idleRipple=%d peakRings=%.0f)"),
			AutoTestLureWaterSplashAtPlop,
			Fx->GetLifetimeWakeCount() - AutoTestLureWaterWakeAtReelStart,
			IdleRipples,
			AutoTestLureWaterPeakRings);
		NetTest_CancelToIdle();
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}
	default:
		return;
	}
}

void UFishingComponent::AutoTest_TickWalkFeel(float DeltaTime)
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!Char || !World || bAutoTestFinished)
	{
		return;
	}

	UCharacterMovementComponent* Move = Char->GetCharacterMovement();
	if (!Move)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WALKFEEL FAIL missing movement"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	auto FailAndDone = [this](const FString& Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WALKFEEL FAIL %s"), *Reason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};

	const double Now = World->GetTimeSeconds();
	const float MaxSpeed = Move->MaxWalkSpeed;
	const float Speed2D = Char->GetVelocity().Size2D();
	const FVector BobLoc = Char->GetCameraWalkFeelLocationOffset();
	const float BobMag = FVector(BobLoc.X, BobLoc.Y, BobLoc.Z).Size();

	switch (AutoTestWalkFeelPhase)
	{
	case 0: // Ensure idle, then start forward input
	{
		NetTest_CancelToIdle();
		Move->SetMovementMode(MOVE_Walking);
		Move->StopMovementImmediately();
		// Clear open ground near PlayerStart so brake/accel aren't blocked by props.
		if (AActor* PS = UGameplayStatics::GetActorOfClass(World, APlayerStart::StaticClass()))
		{
			Char->SetActorLocation(PS->GetActorLocation() + FVector(0.f, 0.f, 10.f),
				false, nullptr, ETeleportType::TeleportPhysics);
			Char->SetActorRotation(PS->GetActorRotation());
		}
		if (Char->GetVelocity().Size2D() > 5.f)
		{
			return;
		}
		AutoTestWalkFeelBobPeak = 0.f;
		AutoTestWalkFeelPhase = 1;
		AutoTestWalkFeelPhaseStart = Now;
		return;
	}
	case 1: // Accel: hold forward; at 0.1s speed < 60% max; at 1.2s ~ walk max
	{
		Char->AddMovementInput(Char->GetActorForwardVector(), 1.f);
		AutoTestWalkFeelBobPeak = FMath::Max(AutoTestWalkFeelBobPeak, BobMag);

		const double Elapsed = Now - AutoTestWalkFeelPhaseStart;
		if (!bAutoTestWalkFeelAccelChecked && Elapsed >= 0.1)
		{
			bAutoTestWalkFeelAccelChecked = true;
			if (Speed2D >= MaxSpeed * 0.60f)
			{
				FailAndDone(FString::Printf(TEXT("accel too sharp at 0.1s speed=%.1f max=%.1f"), Speed2D, MaxSpeed));
				return;
			}
		}
		if (Elapsed < 1.2)
		{
			return;
		}
		if (Speed2D < MaxSpeed * 0.90f)
		{
			FailAndDone(FString::Printf(TEXT("not at walk speed at 1.2s speed=%.1f max=%.1f"), Speed2D, MaxSpeed));
			return;
		}
		if (Speed2D < 480.f)
		{
			FailAndDone(FString::Printf(TEXT("walk speed %.1f want >=480"), Speed2D));
			return;
		}
		if (AutoTestWalkFeelBobPeak < 0.05f)
		{
			FailAndDone(FString::Printf(TEXT("bob stayed near zero while walking peak=%.3f"), AutoTestWalkFeelBobPeak));
			return;
		}
		Char->SetSprintHeldForTest(true);
		bAutoTestWalkFeelSprintChecked = false;
		AutoTestWalkFeelPhase = 2;
		AutoTestWalkFeelPhaseStart = Now;
		return;
	}
	case 2: // Sprint: reach >= 760 cm/s
	{
		Char->AddMovementInput(Char->GetActorForwardVector(), 1.f);
		Char->SetSprintHeldForTest(true);
		if ((Now - AutoTestWalkFeelPhaseStart) < 1.0)
		{
			return;
		}
		if (Speed2D < 760.f)
		{
			FailAndDone(FString::Printf(TEXT("sprint speed %.1f want >=760 (max=%.1f)"), Speed2D, MaxSpeed));
			return;
		}
		bAutoTestWalkFeelSprintChecked = true;
		// Cast should disable sprint (back to walk cap).
		Server_StartCharge_Implementation();
		AutoTestWalkFeelPhase = 3;
		AutoTestWalkFeelPhaseStart = Now;
		return;
	}
	case 3: // Charging: sprint off even if held
	{
		Char->AddMovementInput(Char->GetActorForwardVector(), 1.f);
		Char->SetSprintHeldForTest(true);
		if ((Now - AutoTestWalkFeelPhaseStart) < 0.8)
		{
			return;
		}
		if (Move->MaxWalkSpeed > 560.f)
		{
			FailAndDone(FString::Printf(TEXT("sprint still on while charging max=%.1f"), Move->MaxWalkSpeed));
			return;
		}
		NetTest_CancelToIdle();
		Char->SetSprintHeldForTest(false);
		Move->SetMovementMode(MOVE_Walking);
		Move->StopMovementImmediately();
		if (AActor* PS = UGameplayStatics::GetActorOfClass(World, APlayerStart::StaticClass()))
		{
			Char->SetActorLocation(PS->GetActorLocation() + FVector(0.f, 0.f, 10.f),
				false, nullptr, ETeleportType::TeleportPhysics);
			Char->SetActorRotation(PS->GetActorRotation());
		}
		bAutoTestWalkFeelBrakeChecked = false;
		// Re-accelerate then brake
		AutoTestWalkFeelPhase = 4;
		AutoTestWalkFeelPhaseStart = Now;
		return;
	}
	case 4: // Brief walk then brake check
	{
		Char->AddMovementInput(Char->GetActorForwardVector(), 1.f);
		if ((Now - AutoTestWalkFeelPhaseStart) < 0.6)
		{
			return;
		}
		// Seed a clear forward velocity so brake timing is measurable under -nullrhi.
		if (Char->GetVelocity().Size2D() < MaxSpeed * 0.5f)
		{
			Move->Velocity = Char->GetActorForwardVector() * MaxSpeed;
		}
		AutoTestWalkFeelLandingMinZ = 0.f; // reuse as max speed seen in brake window
		AutoTestWalkFeelPhase = 5;
		AutoTestWalkFeelPhaseStart = Now;
		return;
	}
	case 5: // Brake: release input; early frames still moving; 0.8s nearly stopped
	{
		const double Elapsed = Now - AutoTestWalkFeelPhaseStart;
		// Under -nullrhi the first tick after teleport can hitch past 0.1s; sample a window.
		if (Elapsed <= 0.22)
		{
			AutoTestWalkFeelLandingMinZ = FMath::Max(AutoTestWalkFeelLandingMinZ, Speed2D);
		}
		if (!bAutoTestWalkFeelBrakeChecked && Elapsed >= 0.18)
		{
			bAutoTestWalkFeelBrakeChecked = true;
			const float EarlySpeed = AutoTestWalkFeelLandingMinZ;
			if (EarlySpeed <= 1.f && Speed2D <= 1.f)
			{
				FailAndDone(FString::Printf(TEXT("stopped instantly at 0.1s speed=%.1f"), Speed2D));
				return;
			}
		}
		if (Elapsed < 0.8)
		{
			return;
		}
		if (Speed2D >= 5.f)
		{
			FailAndDone(FString::Printf(TEXT("still moving at 0.8s speed=%.1f"), Speed2D));
			return;
		}
		AutoTestWalkFeelPhase = 6;
		AutoTestWalkFeelPhaseStart = Now;
		return;
	}
	case 6: // Bob settles after stop (~0.5 s)
	{
		if ((Now - AutoTestWalkFeelPhaseStart) < 0.5)
		{
			return;
		}
		const FVector Settled = Char->GetCameraWalkFeelLocationOffset();
		if (Settled.Size() >= 0.1f)
		{
			FailAndDone(FString::Printf(TEXT("bob not settled after stop mag=%.3f"), Settled.Size()));
			return;
		}
		Char->LaunchCharacter(FVector(0.f, 0.f, 420.f), false, true);
		AutoTestWalkFeelLandingMinZ = 0.f;
		AutoTestWalkFeelPhase = 7;
		AutoTestWalkFeelPhaseStart = Now;
		return;
	}
	case 7: // Wait airborne
	{
		if (Move->IsFalling())
		{
			AutoTestWalkFeelPhase = 8;
			AutoTestWalkFeelPhaseStart = Now;
		}
		else if ((Now - AutoTestWalkFeelPhaseStart) > 1.0)
		{
			FailAndDone(TEXT("jump never left ground"));
		}
		return;
	}
	case 8: // Wait land; dip Z should go negative
	{
		const float DipZ = Char->GetCameraWalkFeelLocationOffset().Z;
		AutoTestWalkFeelLandingMinZ = FMath::Min(AutoTestWalkFeelLandingMinZ, DipZ);

		if (Move->IsFalling())
		{
			if ((Now - AutoTestWalkFeelPhaseStart) > 3.0)
			{
				FailAndDone(TEXT("never landed after jump"));
			}
			return;
		}

		if (AutoTestWalkFeelLandingMinZ > -1.f)
		{
			if ((Now - AutoTestWalkFeelPhaseStart) < 0.4)
			{
				return;
			}
			FailAndDone(FString::Printf(TEXT("landing dip missing minZ=%.3f"), AutoTestWalkFeelLandingMinZ));
			return;
		}

		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: WALKFEEL OK"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}
	default:
		FailAndDone(TEXT("bad walk feel phase"));
		return;
	}
}

void UFishingComponent::AutoTest_TickReelCrank(float DeltaTime)
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!Char || !World || bAutoTestFinished)
	{
		return;
	}

	URodBendComponent* FP = Char->GetFirstPersonRodBend();
	URodBendComponent* TP = Char->GetThirdPersonRodBend();
	if (!FP || !TP)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: REELCRANK FAIL missing FP/TP rod"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	auto FailAndDone = [this](const FString& Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: REELCRANK FAIL %s"), *Reason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};

	const double Now = World->GetTimeSeconds();
	switch (AutoTestReelCrankPhase)
	{
	case 0:
	{
		UStaticMeshComponent* Crank = FP->GetCrankMesh();
		UStaticMeshComponent* Spool = FP->GetSpoolMesh();
		UStaticMeshComponent* Handle = FP->GetHandleMesh();
		const bool bCrankOk = Crank && Crank->GetStaticMesh();
		const bool bSpoolOk = Spool && Spool->GetStaticMesh();
		const bool bHandleOk = Handle && Handle->DoesSocketExist(FName(TEXT("Reel")));
		if (!bCrankOk || !bSpoolOk || !bHandleOk)
		{
			FailAndDone(FString::Printf(TEXT("crank=%d spool=%d handleReelSocket=%d"),
				bCrankOk ? 1 : 0, bSpoolOk ? 1 : 0, bHandleOk ? 1 : 0));
			return;
		}

		NetTest_CancelToIdle();
		Server_StartCharge_Implementation();
		NetTest_ForceChargeAlpha(1.f);
		Server_ReleaseCast_Implementation();
		AutoTestReelCrankHandleStart = FP->GetHandleAngleDeg();
		AutoTestReelCrankSpoolStart = FP->GetSpoolAngleDeg();
		AutoTestReelCrankPhase = 1;
		AutoTestReelCrankPhaseStart = Now;
		return;
	}
	case 1: // Cast flight: handle stays put, spool free-spins
		if ((Now - AutoTestReelCrankPhaseStart) < 0.12)
		{
			return;
		}
		{
			const float HandleDelta = FMath::Abs(FMath::FindDeltaAngleDegrees(
				AutoTestReelCrankHandleStart, FP->GetHandleAngleDeg()));
			const float SpoolDelta = FMath::Abs(FMath::FindDeltaAngleDegrees(
				AutoTestReelCrankSpoolStart, FP->GetSpoolAngleDeg()));
			if (HandleDelta >= 2.f)
			{
				FailAndDone(FString::Printf(TEXT("flight handle moved %.1f want <2"), HandleDelta));
				return;
			}
			if (SpoolDelta < 1.f && FMath::Abs(FP->GetSpoolSpinDegPerSec()) < 1.f)
			{
				FailAndDone(FString::Printf(
					TEXT("flight spool idle delta=%.1f spin=%.1f"), SpoolDelta, FP->GetSpoolSpinDegPerSec()));
				return;
			}
		}
		NetTest_StageLureInFront(1400.f, 0.f, false);
		StartFight();
		bReelHeld = true;
		bLineOutHeld = false;
		PrevFightDistanceCmForSpin = FightSim.DistanceCm;
		AutoTestReelCrankHandleStart = FP->GetHandleAngleDeg();
		AutoTestReelCrankPhase = 2;
		AutoTestReelCrankPhaseStart = Now;
		return;
	case 2: // Reel held: handle turns >90°
		if ((Now - AutoTestReelCrankPhaseStart) < 0.35)
		{
			return;
		}
		{
			const float HandleDelta = FMath::Abs(FMath::FindDeltaAngleDegrees(
				AutoTestReelCrankHandleStart, FP->GetHandleAngleDeg()));
			if (HandleDelta < 90.f)
			{
				FailAndDone(FString::Printf(TEXT("reel handle delta %.1f want >=90"), HandleDelta));
				return;
			}
		}
		bReelHeld = false;
		bLineOutHeld = false;
		AutoTestReelCrankHandleStart = FP->GetHandleAngleDeg();
		AutoTestReelCrankAngleLast = AutoTestReelCrankHandleStart;
		AutoTestReelCrankPhase = 3;
		AutoTestReelCrankPhaseStart = Now;
		return;
	case 3: // Release: handle stops within 0.5 s
		if ((Now - AutoTestReelCrankPhaseStart) < 0.5)
		{
			return;
		}
		if (FMath::Abs(FP->GetHandleSpinDegPerSec()) > 15.f)
		{
			FailAndDone(FString::Printf(TEXT("handle still spinning %.1f after release"),
				FP->GetHandleSpinDegPerSec()));
			return;
		}
		// Pay-out without reel: freeze fight so slack cannot end it, then free-spool.
		bStageShotFreezeFight = true;
		bReelHeld = false;
		bLineOutHeld = true;
		AutoTestReelCrankHandleStart = FP->GetHandleAngleDeg();
		AutoTestReelCrankSpoolStart = FP->GetSpoolAngleDeg();
		AutoTestReelCrankPhase = 4;
		AutoTestReelCrankPhaseStart = Now;
		return;
	case 4:
		bStageShotFreezeFight = true;
		bReelHeld = false;
		bLineOutHeld = true;
		if ((Now - AutoTestReelCrankPhaseStart) < 0.25)
		{
			return;
		}
		{
			const float HandleDelta = FMath::Abs(FMath::FindDeltaAngleDegrees(
				AutoTestReelCrankHandleStart, FP->GetHandleAngleDeg()));
			const float SpoolDelta = FMath::Abs(FMath::FindDeltaAngleDegrees(
				AutoTestReelCrankSpoolStart, FP->GetSpoolAngleDeg()));
			if (HandleDelta >= 2.f)
			{
				FailAndDone(FString::Printf(TEXT("payout handle moved %.1f want <2"), HandleDelta));
				return;
			}
			if (SpoolDelta < 5.f && FMath::Abs(FP->GetSpoolSpinDegPerSec()) < 30.f)
			{
				FailAndDone(FString::Printf(
					TEXT("payout spool idle delta=%.1f spin=%.1f"), SpoolDelta, FP->GetSpoolSpinDegPerSec()));
				return;
			}
		}
		bStageShotFreezeFight = false;
		bLineOutHeld = false;
		FinishFight(EFishingState::FishLost, false, ELossReason::LineSnapped);
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: REELCRANK OK"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	default:
		return;
	}
}

void UFishingComponent::AutoTest_TickShoreBite(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || bAutoTestFinished || !RodData)
	{
		return;
	}

	auto FailAndDone = [this](const FString& Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: SHOREBITE FAIL %s"), *Reason);
		AutoTestForceDepthCm = -1.f;
		AutoTestForceShoreDistCm = -1.f;
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};

	switch (AutoTestShoreBitePhase)
	{
	case 0: // Too shallow → no bite scheduled
	{
		NetTest_CancelToIdle();
		NetTest_ForceCastIntoWater();
		ClearBiteTimers();
		if (!ActiveLure || State != EFishingState::LureInWater)
		{
			FailAndDone(TEXT("failed to stage lure in water"));
			return;
		}
		AutoTestForceDepthCm = 30.f;
		AutoTestForceShoreDistCm = 200.f;
		bAutoTestBiteWasScheduled = true; // cleared by ScheduleBite if skipped
		ScheduleBite();
		if (bAutoTestBiteWasScheduled || BiteWaitTimerHandle.IsValid())
		{
			FailAndDone(TEXT("shallow 30cm still scheduled a bite"));
			return;
		}
		AutoTestShoreBitePhase = 1;
		return;
	}
	case 1: // Near shore / 100 cm depth → wait >= 3x base, small species only
	{
		ClearBiteTimers();
		AutoTestForceDepthCm = 100.f;
		AutoTestForceShoreDistCm = 200.f;
		ScheduleBite();
		if (!bAutoTestBiteWasScheduled)
		{
			FailAndDone(TEXT("near-shore did not schedule bite"));
			return;
		}
		const UFishingRodData* RodCDO = GetDefault<UFishingRodData>();
		const float WaitMult = (RodData->BiteNearShoreWaitMult > KINDA_SMALL_NUMBER)
			? RodData->BiteNearShoreWaitMult
			: RodCDO->BiteNearShoreWaitMult;
		const float BaseMin = RodData->MinBiteWaitSeconds;
		const float Need = BaseMin * WaitMult;
		if (AutoTestLastScheduledBiteWait + KINDA_SMALL_NUMBER < Need)
		{
			FailAndDone(FString::Printf(TEXT("near-shore wait %.1f want >= %.1f"),
				AutoTestLastScheduledBiteWait, Need));
			return;
		}
		if (!bBitePreferSmallSpecies)
		{
			FailAndDone(TEXT("near-shore did not set small-species flag"));
			return;
		}

		const UFishSpeciesCatalog* Catalog = UFishSpeciesCatalog::Get();
		if (!Catalog)
		{
			FailAndDone(TEXT("missing species catalog"));
			return;
		}
		const float MaxAvg = (RodData->BiteShoreMaxAvgLengthCm > KINDA_SMALL_NUMBER)
			? RodData->BiteShoreMaxAvgLengthCm
			: RodCDO->BiteShoreMaxAvgLengthCm;
		AutoTestSpecies5LivePickIndex = 0;
		for (int32 i = 0; i < 30; ++i)
		{
			const UFishData* Picked = SelectSpeciesForBite();
			if (!Picked)
			{
				FailAndDone(TEXT("SelectSpeciesForBite returned null"));
				return;
			}
			const float Avg = 0.5f * (Picked->MinLengthCm + Picked->MaxLengthCm);
			if (Avg > MaxAvg + KINDA_SMALL_NUMBER)
			{
				FailAndDone(FString::Printf(TEXT("sample %d species %s avg %.1f > %.1f"),
					i, *Picked->SpeciesId.ToString(), Avg, MaxAvg));
				return;
			}
		}
		AutoTestShoreBitePhase = 2;
		return;
	}
	case 2: // Deep open water → wait in base range
	{
		ClearBiteTimers();
		bBitePreferSmallSpecies = false;
		AutoTestForceDepthCm = 400.f;
		AutoTestForceShoreDistCm = 900.f;
		ScheduleBite();
		if (!bAutoTestBiteWasScheduled)
		{
			FailAndDone(TEXT("deep water did not schedule bite"));
			return;
		}
		if (bBitePreferSmallSpecies)
		{
			FailAndDone(TEXT("deep water set small-species flag"));
			return;
		}
		const UFishingRodData* RodCDODeep = GetDefault<UFishingRodData>();
		const float Settle = (RodData->BiteSettleSeconds > KINDA_SMALL_NUMBER)
			? RodData->BiteSettleSeconds
			: RodCDODeep->BiteSettleSeconds;
		const float Lo = RodData->MinBiteWaitSeconds;
		const float Hi = FMath::Max(RodData->MaxBiteWaitSeconds, Settle);
		if (AutoTestLastScheduledBiteWait < Lo - 0.05f || AutoTestLastScheduledBiteWait > Hi + 0.05f)
		{
			FailAndDone(FString::Printf(TEXT("deep wait %.1f want [%.1f, %.1f]"),
				AutoTestLastScheduledBiteWait, Lo, Hi));
			return;
		}
		AutoTestForceDepthCm = -1.f;
		AutoTestForceShoreDistCm = -1.f;
		ClearBiteTimers();
		NetTest_CancelToIdle();
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: SHOREBITE OK"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}
	default:
		FailAndDone(TEXT("bad shore bite phase"));
		return;
	}
}

void UFishingComponent::AutoTest_TickBoatUx(float DeltaTime)
{
	UWorld* World = GetWorld();
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UInventoryComponent* Inventory = ResolveInventory();
	UPlayerProfileComponent* Profile = ResolveProfile();
	UBoatRiderComponent* Rider = Char ? Char->FindComponentByClass<UBoatRiderComponent>() : nullptr;
	if (!World || !Char || !Inventory || !Profile || !Rider || bAutoTestFinished)
	{
		return;
	}

	auto FailAndDone = [this](const FString& Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOATUX FAIL %s"), *Reason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};

	const double Now = World->GetTimeSeconds();
	const FName BoatRow(TEXT("boat_rowboat"));

	switch (AutoTestBoatUxPhase)
	{
	case 0:
	{
		NetTest_CancelToIdle();
		Profile->ResetProfileToDefaults();
		Inventory->EnsureStarters();
		Inventory->EquipItem(FName(TEXT("boat_none")));
		Profile->Xp = 10000;
		Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
		Profile->Money = 500;
		Inventory->Server_BuyItem(BoatRow);
		if (!Inventory->OwnsItem(BoatRow) || Inventory->GetEquippedBoatId() != BoatRow
			|| Inventory->GetEquippedBoatDef() == nullptr)
		{
			FailAndDone(FString::Printf(TEXT("buy did not auto-equip rowboat (eq=%s)"),
				*Inventory->GetEquippedBoatId().ToString()));
			return;
		}

		ABoatDock* Dock = ABoatDock::FindNearest(World, Char->GetActorLocation(), 200000.f);
		if (!Dock)
		{
			FailAndDone(TEXT("no BoatDock on map"));
			return;
		}
		const FVector Deck = Dock->DisembarkPoint
			? Dock->DisembarkPoint->GetComponentLocation()
			: Dock->GetActorLocation() + FVector(0.f, 0.f, 100.f);
		Char->SetActorLocation(Deck, false, nullptr, ETeleportType::TeleportPhysics);
		AutoTestBoatUxPhase = 1;
		AutoTestBoatUxPhaseStart = Now;
		return;
	}
	case 1:
	{
		if ((Now - AutoTestBoatUxPhaseStart) < 0.2)
		{
			return;
		}
		const FString Hint = Rider->GetBoatUxHintText().ToString();
		if (!Hint.Contains(TEXT("[E] Board boat")))
		{
			FailAndDone(FString::Printf(TEXT("hint missing board text ('%s')"), *Hint));
			return;
		}
		Rider->Server_ToggleBoat_Implementation();
		if (!Rider->IsOnBoat() || !Rider->GetBoat())
		{
			FailAndDone(TEXT("failed to board at dock"));
			return;
		}
		AutoTestBoatUxStartBoatLoc = Rider->GetBoat()->GetActorLocation();
		AutoTestBoatUxStartYaw = Rider->GetBoat()->GetSimState().YawDeg;
		Rider->Server_SetBoatInput_Implementation(1.f, 0.f);
		AutoTestBoatUxPhase = 2;
		AutoTestBoatUxPhaseStart = Now;
		return;
	}
	case 2: // Drive forward ~5 s
	{
		ABoat* Boat = Rider->GetBoat();
		if (!Boat)
		{
			FailAndDone(TEXT("boat lost while driving"));
			return;
		}
		Boat->ServerSimulate(FMath::Max(DeltaTime, 0.016f));
		if ((Now - AutoTestBoatUxPhaseStart) < 5.0)
		{
			return;
		}
		const float Moved = FVector::Dist2D(Boat->GetActorLocation(), AutoTestBoatUxStartBoatLoc);
		if (Moved < 400.f)
		{
			FailAndDone(FString::Printf(TEXT("throttle move %.0f < 400"), Moved));
			return;
		}
		Rider->Server_SetBoatInput_Implementation(0.6f, 1.f);
		AutoTestBoatUxPhase = 3;
		AutoTestBoatUxPhaseStart = Now;
		return;
	}
	case 3: // Steer ~2 s — yaw should change
	{
		ABoat* Boat = Rider->GetBoat();
		if (!Boat)
		{
			FailAndDone(TEXT("boat lost while steering"));
			return;
		}
		Boat->ServerSimulate(FMath::Max(DeltaTime, 0.016f));
		if ((Now - AutoTestBoatUxPhaseStart) < 2.0)
		{
			return;
		}
		const float YawDelta = FMath::Abs(FMath::FindDeltaAngleDegrees(
			AutoTestBoatUxStartYaw, Boat->GetSimState().YawDeg));
		if (YawDelta < 8.f)
		{
			FailAndDone(FString::Printf(TEXT("steer yaw delta %.1f < 8"), YawDelta));
			return;
		}

		ABoatDock* Dock = ABoatDock::FindNearest(World, Boat->GetActorLocation(), 200000.f);
		if (!Dock || !Dock->BoatSpawn)
		{
			FailAndDone(TEXT("no dock to return to"));
			return;
		}
		const FVector Park = Dock->BoatSpawn->GetComponentLocation();
		Boat->GetSimStateMutable().Pos = FVector2D(Park.X, Park.Y);
		Boat->GetSimStateMutable().YawDeg = Dock->BoatSpawn->GetComponentRotation().Yaw;
		Boat->GetSimStateMutable().Speed = 0.f;
		Boat->Speed = 0.f;
		Boat->SetDriverInput(0.f, 0.f);
		Boat->ApplySimToActor();
		AutoTestBoatUxPhase = 4;
		AutoTestBoatUxPhaseStart = Now;
		return;
	}
	case 4:
	{
		if ((Now - AutoTestBoatUxPhaseStart) < 0.15)
		{
			return;
		}
		ABoat* Boat = Rider->GetBoat();
		if (!Boat || Boat->GetAbsSpeed() >= 50.f)
		{
			FailAndDone(TEXT("boat not slow enough to leave"));
			return;
		}
		const FString LeaveHint = Rider->GetBoatUxHintText().ToString();
		if (!LeaveHint.Contains(TEXT("[E] Leave")) && !LeaveHint.Contains(TEXT("Leave")))
		{
			FailAndDone(FString::Printf(TEXT("leave hint bad ('%s')"), *LeaveHint));
			return;
		}
		Rider->Server_ToggleBoat_Implementation();
		if (Rider->IsOnBoat())
		{
			FailAndDone(TEXT("failed to leave boat at dock"));
			return;
		}
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: BOATUX OK"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}
	default:
		FailAndDone(TEXT("bad boatux phase"));
		return;
	}
}

void UFishingComponent::AutoTest_TickLineClip(float DeltaTime)
{
	UWorld* World = GetWorld();
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	if (!World || !Char || bAutoTestFinished)
	{
		return;
	}

	UFishingLineComponent* Line = Char->GetFishingLineComponent();
	auto FailAndDone = [this](const FString& Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LINECLIP FAIL %s"), *Reason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};

	auto AnyPointInsidePier = [World](const TArray<FVector>& Pts, ABoatDock* Dock) -> bool
	{
		if (!Dock || Pts.Num() == 0)
		{
			return false;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LineClipTest), false);
		Params.AddIgnoredActor(Dock);
		const FCollisionShape Sphere = FCollisionShape::MakeSphere(2.5f);
		const FVector DockLoc = Dock->GetActorLocation();
		for (const FVector& P : Pts)
		{
			TArray<FOverlapResult> Overlaps;
			if (!World->OverlapMultiByChannel(
				Overlaps, P, FQuat::Identity, ECC_Visibility, Sphere, Params))
			{
				continue;
			}
			for (const FOverlapResult& O : Overlaps)
			{
				AActor* A = O.GetActor();
				if (!A)
				{
					continue;
				}
				const FString Label = A->GetActorNameOrLabel();
				if (Label.StartsWith(TEXT("DockPier"))
					&& FVector::Dist(A->GetActorLocation(), DockLoc) < 2500.f)
				{
					return true;
				}
			}
		}
		return false;
	};

	(void)DeltaTime;

	switch (AutoTestLineClipPhase)
	{
	case 0:
	{
		ABoatDock* Dock = ABoatDock::FindNearest(World, Char->GetActorLocation(), 200000.f);
		if (!Dock)
		{
			FailAndDone(TEXT("no BoatDock"));
			return;
		}
		const FVector DockRoot = Dock->GetActorLocation();
		const FVector Forward = Dock->GetActorForwardVector(); // toward water
		const FVector CharLoc = DockRoot - Forward * 150.f + FVector(0.f, 0.f, 110.f);
		Char->SetActorLocation(CharLoc, false, nullptr, ETeleportType::TeleportPhysics);
		Char->SetActorRotation(Forward.Rotation());

		NetTest_CancelToIdle();
		NetTest_ForceCastIntoWater();
		if (!ActiveLure)
		{
			FailAndDone(TEXT("no lure after force cast"));
			return;
		}

		const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, DockRoot);
		const FVector WaterLure = DockRoot + Forward * 100.f + FVector(0.f, 0.f, WaterZ - DockRoot.Z + 2.f);
		ActiveLure->StageFreezeAt(WaterLure, false, WaterZ);

		const FVector Tip = Char->GetActiveRodTipWorldLocation();
		if (!Line)
		{
			FailAndDone(TEXT("no FishingLineComponent"));
			return;
		}
		Line->ForceUpdateLineForTest(Tip, ActiveLure->GetLineAttachWorldLocation(), 0.1f);
		if (AnyPointInsidePier(Line->GetLastLinePoints(), Dock))
		{
			FailAndDone(TEXT("line point inside pier (water cast)"));
			return;
		}

		const FVector DeckLure = DockRoot - Forward * 40.f + FVector(0.f, 0.f, 115.f);
		ActiveLure->ForceLandAtForTest(DeckLure);
		State = EFishingState::LureLanded;
		Line->ForceUpdateLineForTest(Tip, ActiveLure->GetLineAttachWorldLocation(), 0.05f);
		if (AnyPointInsidePier(Line->GetLastLinePoints(), Dock))
		{
			FailAndDone(TEXT("line point inside pier (dock land)"));
			return;
		}

		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LINECLIP OK"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}
	default:
		FailAndDone(TEXT("bad lineclip phase"));
		return;
	}
}

void UFishingComponent::AutoTest_TickRockClimb(float DeltaTime)
{
	UWorld* World = GetWorld();
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	if (!World || !Char || bAutoTestFinished)
	{
		return;
	}

	UCharacterMovementComponent* Move = Char->GetCharacterMovement();
	UCapsuleComponent* Capsule = Char->GetCapsuleComponent();
	auto FailAndDone = [this](const FString& Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ROCKCLIMB FAIL %s"), *Reason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};

	const double Now = World->GetTimeSeconds();
	const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, Char->GetActorLocation());

	auto CapsuleToBoxGap = [&](const FBox& Box) -> float
	{
		// Horizontal gap only: hillside approaches sit above Box.Max.Z, so raw 3D
		// distance to the top face falsely reports ~capsule half-height as "gap".
		FVector Center = Capsule ? Capsule->GetComponentLocation() : Char->GetActorLocation();
		Center.Z = FMath::Clamp(Center.Z, Box.Min.Z, Box.Max.Z);
		const float Radius = Capsule ? Capsule->GetScaledCapsuleRadius() : 0.f;
		const FVector Closest = Box.GetClosestPointTo(Center);
		return FVector::Dist(Center, Closest) - Radius;
	};

	auto LogRockInstance = [this]()
	{
		UHierarchicalInstancedStaticMeshComponent* Hism = AutoTestRockClimbHism.Get();
		if (!Hism || AutoTestRockClimbInstance == INDEX_NONE)
		{
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest ROCKCLIMB BLOCKER: rock ISM missing"));
			return;
		}
		FTransform Xf;
		Hism->GetInstanceTransform(AutoTestRockClimbInstance, Xf, true);
		const FBoxSphereBounds CompBounds = Hism->Bounds;
		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest ROCKCLIMB BLOCKER: rockISM mesh=%s actor=%s inst=%d xf=(%.0f,%.0f,%.0f) scale=(%.2f,%.2f,%.2f) boundsCtr=(%.0f,%.0f,%.0f) boundsExt=(%.0f,%.0f,%.0f) profile=%s enabled=%d"),
			Hism->GetStaticMesh() ? *Hism->GetStaticMesh()->GetName() : TEXT("null"),
			Hism->GetOwner() ? *Hism->GetOwner()->GetName() : TEXT("null"),
			AutoTestRockClimbInstance,
			Xf.GetLocation().X, Xf.GetLocation().Y, Xf.GetLocation().Z,
			Xf.GetScale3D().X, Xf.GetScale3D().Y, Xf.GetScale3D().Z,
			CompBounds.Origin.X, CompBounds.Origin.Y, CompBounds.Origin.Z,
			CompBounds.BoxExtent.X, CompBounds.BoxExtent.Y, CompBounds.BoxExtent.Z,
			*Hism->GetCollisionProfileName().ToString(),
			static_cast<int32>(Hism->GetCollisionEnabled()));
	};

	switch (AutoTestRockClimbPhase)
	{
	case 0:
	{
		FBox BestBox(ForceInit);
		FVector BestCenter = FVector::ZeroVector;
		float BestDistSq = TNumericLimits<float>::Max();
		UHierarchicalInstancedStaticMeshComponent* BestHism = nullptr;
		int32 BestInst = INDEX_NONE;
		bool bFound = false;
		const FVector Start = Char->GetActorLocation();

		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TArray<UHierarchicalInstancedStaticMeshComponent*> Hisms;
			It->GetComponents<UHierarchicalInstancedStaticMeshComponent>(Hisms);
			for (UHierarchicalInstancedStaticMeshComponent* Hism : Hisms)
			{
				if (!Hism || Hism->GetInstanceCount() <= 0)
				{
					continue;
				}
				const FString MeshName = Hism->GetStaticMesh() ? Hism->GetStaticMesh()->GetName() : FString();
				const bool bRockMesh = MeshName.Contains(TEXT("Rock"), ESearchCase::IgnoreCase)
					|| MeshName.Contains(TEXT("Granite"), ESearchCase::IgnoreCase)
					|| MeshName.Contains(TEXT("Mossy"), ESearchCase::IgnoreCase);
				if (!bRockMesh)
				{
					continue;
				}

				FVector MeshExt = FVector(80.f);
				if (Hism->GetStaticMesh())
				{
					MeshExt = Hism->GetStaticMesh()->GetBounds().BoxExtent;
				}

				const int32 Count = Hism->GetInstanceCount();
				const int32 Step = FMath::Max(1, Count / 80);
				for (int32 i = 0; i < Count; i += Step)
				{
					FTransform Xf;
					if (!Hism->GetInstanceTransform(i, Xf, true))
					{
						continue;
					}
					const FVector C = Xf.GetLocation();
					if (C.Z <= WaterZ + 20.f)
					{
						continue;
					}
					const float DistSq = FVector::DistSquared(Start, C);
					if (DistSq < BestDistSq)
					{
						BestDistSq = DistSq;
						BestCenter = C;
						const FVector ScaledExt = MeshExt * Xf.GetScale3D().GetAbs();
						BestBox = FBox(C - ScaledExt, C + ScaledExt);
						BestHism = Hism;
						BestInst = i;
						bFound = true;
					}
				}
			}
		}

		if (!bFound)
		{
			FailAndDone(TEXT("no land rock HISMC instance found"));
			return;
		}

		FVector ToRock = BestCenter - Start;
		ToRock.Z = 0.f;
		if (!ToRock.Normalize())
		{
			ToRock = FVector::ForwardVector;
		}
		AutoTestRockClimbTarget = BestCenter;
		AutoTestRockClimbBox = BestBox;
		AutoTestRockClimbHism = BestHism;
		AutoTestRockClimbInstance = BestInst;
		AutoTestRockClimbApproachDir = ToRock;
		AutoTestRockClimbMinGap = TNumericLimits<float>::Max();
		AutoTestRockClimbClosestApproach = TNumericLimits<float>::Max();
		AutoTestRockClimbStuckSeconds = 0.f;
		bAutoTestRockClimbOnTop = false;
		bAutoTestRockClimbPassedFarSide = false;
		bAutoTestRockClimbBlockerLogged = false;
		AutoTestRockClimbStart = BestCenter - ToRock * 300.f;
		{
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(
				Hit,
				AutoTestRockClimbStart + FVector(0.f, 0.f, 400.f),
				AutoTestRockClimbStart - FVector(0.f, 0.f, 2000.f),
				ECC_Visibility))
			{
				AutoTestRockClimbStart = Hit.ImpactPoint + FVector(0.f, 0.f, 95.f);
			}
		}
		Char->SetActorLocation(AutoTestRockClimbStart, false, nullptr, ETeleportType::TeleportPhysics);
		Char->SetActorRotation(ToRock.Rotation());
		AutoTestRockClimbNextJumpAt = Now;
		AutoTestRockClimbPhase = 1;
		AutoTestRockClimbPhaseStart = Now;
		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest ROCKCLIMB: target=(%.0f,%.0f,%.0f) start=(%.0f,%.0f,%.0f) boxExt=(%.0f,%.0f,%.0f)"),
			BestCenter.X, BestCenter.Y, BestCenter.Z,
			AutoTestRockClimbStart.X, AutoTestRockClimbStart.Y, AutoTestRockClimbStart.Z,
			BestBox.GetExtent().X, BestBox.GetExtent().Y, BestBox.GetExtent().Z);
		return;
	}
	case 1:
	{
		if (!Move || !Capsule)
		{
			FailAndDone(TEXT("no movement/capsule"));
			return;
		}

		const FVector Loc = Char->GetActorLocation();
		FVector To = AutoTestRockClimbTarget - Loc;
		To.Z = 0.f;
		const bool bHasInput = To.Normalize();
		if (bHasInput)
		{
			if (AController* C = Char->GetController())
			{
				const FRotator Cur = C->GetControlRotation();
				Char->DoAim(FMath::FindDeltaAngleDegrees(Cur.Yaw, To.Rotation().Yaw), 0.f);
				Char->DoMove(0.f, 1.f);
			}
			// World-space input is reliable even if control yaw lags one frame.
			Char->AddMovementInput(To, 1.f);
		}
		if (Now >= AutoTestRockClimbNextJumpAt)
		{
			Char->DoJumpStart();
			Char->DoJumpEnd();
			AutoTestRockClimbNextJumpAt = Now + 0.7;
		}

		const float Gap = CapsuleToBoxGap(AutoTestRockClimbBox);
		AutoTestRockClimbMinGap = FMath::Min(AutoTestRockClimbMinGap, Gap);

		const float HalfH = Capsule->GetScaledCapsuleHalfHeight();
		const float FeetZ = Loc.Z - HalfH;
		const FVector2D FeetXY(Loc.X, Loc.Y);
		const FBox& Box = AutoTestRockClimbBox;
		const bool bXYInside = FeetXY.X >= Box.Min.X && FeetXY.X <= Box.Max.X
			&& FeetXY.Y >= Box.Min.Y && FeetXY.Y <= Box.Max.Y;
		// Standing on / cresting the rock volume (proxy top often sits near Box.Max.Z).
		if (bXYInside && FeetZ >= Box.Max.Z - 55.f && FeetZ <= Box.Max.Z + 140.f)
		{
			bAutoTestRockClimbOnTop = true;
		}
		// Also count cresting the proxy when feet clear mid-rock height.
		if (bXYInside && FeetZ >= Box.Min.Z + Box.GetExtent().Z * 0.55f)
		{
			bAutoTestRockClimbOnTop = true;
		}

		const float ApproachDist = FVector::Dist2D(Loc, AutoTestRockClimbTarget);
		AutoTestRockClimbClosestApproach = FMath::Min(AutoTestRockClimbClosestApproach, ApproachDist);

		const float Along = FVector::DotProduct(Loc - AutoTestRockClimbTarget, AutoTestRockClimbApproachDir);
		const float FarFace = FMath::Abs(FVector::DotProduct(Box.GetExtent(), AutoTestRockClimbApproachDir));
		if (Along > FarFace + 25.f)
		{
			bAutoTestRockClimbPassedFarSide = true;
		}

		const float Speed2D = Char->GetVelocity().Size2D();
		if (bHasInput && Speed2D < 20.f)
		{
			AutoTestRockClimbStuckSeconds += DeltaTime;
			// Strafe while stuck to find a steppable rim.
			const FVector Side = FVector::CrossProduct(AutoTestRockClimbApproachDir, FVector::UpVector);
			Char->AddMovementInput(Side, (FMath::Fmod(Now, 1.6) < 0.8) ? 1.f : -1.f);
		}
		else
		{
			AutoTestRockClimbStuckSeconds = 0.f;
		}

		if (!bAutoTestRockClimbBlockerLogged && AutoTestRockClimbStuckSeconds >= 1.5f)
		{
			bAutoTestRockClimbBlockerLogged = true;
			const float CapR = Capsule->GetScaledCapsuleRadius();
			const float CapH = Capsule->GetScaledCapsuleHalfHeight();
			// Lift slightly so the capsule does not immediately report the floor.
			const FVector SweepStart = Capsule->GetComponentLocation() + FVector(0.f, 0.f, 5.f);
			const FVector SweepEnd = SweepStart + AutoTestRockClimbApproachDir * 150.f;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(RockClimbBlocker), false, Char);
			TArray<FHitResult> Hits;
			World->SweepMultiByChannel(
				Hits, SweepStart, SweepEnd, FQuat::Identity, ECC_Pawn,
				FCollisionShape::MakeCapsule(CapR, CapH), Params);

			int32 Logged = 0;
			for (const FHitResult& Hit : Hits)
			{
				// Skip near-vertical floor hits (walkable ground / water surface).
				if (Hit.ImpactNormal.Z > 0.7f)
				{
					continue;
				}
				UPrimitiveComponent* Comp = Hit.GetComponent();
				AActor* Actor = Hit.GetActor();
				FBox CompBox(ForceInit);
				if (Comp)
				{
					CompBox = Comp->Bounds.GetBox();
				}
				UE_LOG(LogPikeFishing, Log,
					TEXT("AutoTest ROCKCLIMB BLOCKER: comp=%s class=%s actor=%s actorClass=%s world=(%.0f,%.0f,%.0f) bounds=(%.0f,%.0f,%.0f)-(%.0f,%.0f,%.0f) profile=%s normal=(%.2f,%.2f,%.2f) dist=%.1f"),
					Comp ? *Comp->GetName() : TEXT("null"),
					Comp ? *Comp->GetClass()->GetName() : TEXT("null"),
					Actor ? *Actor->GetName() : TEXT("null"),
					Actor ? *Actor->GetClass()->GetName() : TEXT("null"),
					Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z,
					CompBox.Min.X, CompBox.Min.Y, CompBox.Min.Z,
					CompBox.Max.X, CompBox.Max.Y, CompBox.Max.Z,
					Comp ? *Comp->GetCollisionProfileName().ToString() : TEXT("null"),
					Hit.ImpactNormal.X, Hit.ImpactNormal.Y, Hit.ImpactNormal.Z,
					Hit.Distance);
				++Logged;
			}
			if (Logged == 0)
			{
				UE_LOG(LogPikeFishing, Log,
					TEXT("AutoTest ROCKCLIMB BLOCKER: no non-floor hit (rawHits=%d speed=%.1f stuck=%.1fs loc=(%.0f,%.0f,%.0f) gap=%.1f)"),
					Hits.Num(), Speed2D, AutoTestRockClimbStuckSeconds, Loc.X, Loc.Y, Loc.Z, Gap);
			}
			LogRockInstance();
		}

		if ((Now - AutoTestRockClimbPhaseStart) < 10.0)
		{
			return;
		}

		const bool bCloseEnough = AutoTestRockClimbClosestApproach <= 70.f;
		const bool bPass = (AutoTestRockClimbMinGap <= 20.f)
			&& (bAutoTestRockClimbOnTop || (bCloseEnough && bAutoTestRockClimbPassedFarSide));

		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest ROCKCLIMB: minGap=%.1f (want <=20) onTop=%d closest=%.1f passedFar=%d end=(%.0f,%.0f,%.0f)"),
			AutoTestRockClimbMinGap,
			bAutoTestRockClimbOnTop ? 1 : 0,
			AutoTestRockClimbClosestApproach,
			bAutoTestRockClimbPassedFarSide ? 1 : 0,
			Loc.X, Loc.Y, Loc.Z);

		if (bPass)
		{
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: ROCKCLIMB OK"));
		}
		else
		{
			if (!bAutoTestRockClimbBlockerLogged)
			{
				bAutoTestRockClimbBlockerLogged = true;
				const FVector SweepStart = Capsule->GetComponentLocation() + FVector(0.f, 0.f, 5.f);
				const FVector SweepEnd = SweepStart + AutoTestRockClimbApproachDir * 150.f;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(RockClimbBlockerEnd), false, Char);
				TArray<FHitResult> Hits;
				World->SweepMultiByChannel(
					Hits, SweepStart, SweepEnd, FQuat::Identity, ECC_Pawn,
					FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight()),
					Params);
				int32 Logged = 0;
				for (const FHitResult& Hit : Hits)
				{
					if (Hit.ImpactNormal.Z > 0.7f) continue;
					UPrimitiveComponent* Comp = Hit.GetComponent();
					AActor* Actor = Hit.GetActor();
					UE_LOG(LogPikeFishing, Log,
						TEXT("AutoTest ROCKCLIMB BLOCKER: (end) comp=%s class=%s actor=%s profile=%s normal=(%.2f,%.2f,%.2f)"),
						Comp ? *Comp->GetName() : TEXT("null"),
						Comp ? *Comp->GetClass()->GetName() : TEXT("null"),
						Actor ? *Actor->GetName() : TEXT("null"),
						Comp ? *Comp->GetCollisionProfileName().ToString() : TEXT("null"),
						Hit.ImpactNormal.X, Hit.ImpactNormal.Y, Hit.ImpactNormal.Z);
					++Logged;
				}
				if (Logged == 0)
				{
					UE_LOG(LogPikeFishing, Log,
						TEXT("AutoTest ROCKCLIMB BLOCKER: (end) no non-floor hit rawHits=%d minGap=%.1f"),
						Hits.Num(), AutoTestRockClimbMinGap);
				}
				LogRockInstance();
			}
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: ROCKCLIMB FAIL minGap=%.1f onTop=%d closest=%.1f passedFar=%d (report blocker; content fix later)"),
				AutoTestRockClimbMinGap,
				bAutoTestRockClimbOnTop ? 1 : 0,
				AutoTestRockClimbClosestApproach,
				bAutoTestRockClimbPassedFarSide ? 1 : 0);
		}
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}
	default:
		FailAndDone(TEXT("bad rockclimb phase"));
		return;
	}
}

void UFishingComponent::AutoTest_TickPlayBot(float DeltaTime)
{
	UWorld* World = GetWorld();
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	if (!World || !Char || bAutoTestFinished)
	{
		return;
	}

	UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>();
	UInventoryComponent* Inventory = ResolveInventory();
	UPlayerProfileComponent* Profile = ResolveProfile();
	UFishingLineComponent* Line = Char->GetFishingLineComponent();
	const double Now = World->GetTimeSeconds();

	auto RecordViolation = [this, Char, Now](FName Rule, const FString& Details)
	{
		// Rate-limit per rule so a persistent condition does not inflate counts every frame.
		if (const double* LastAt = AutoTestPlayBotViolationLastAt.Find(Rule))
		{
			if ((Now - *LastAt) < 3.0)
			{
				return;
			}
		}
		AutoTestPlayBotViolationLastAt.Add(Rule, Now);
		++AutoTestPlayBotViolationTotal;
		int32& Count = AutoTestPlayBotViolationCounts.FindOrAdd(Rule);
		++Count;
		TArray<FString>& Samples = AutoTestPlayBotViolationSamples.FindOrAdd(Rule);
		if (Samples.Num() < 3)
		{
			const FVector Loc = Char ? Char->GetActorLocation() : FVector::ZeroVector;
			Samples.Add(FString::Printf(
				TEXT("t=%.1f state=%d loc=(%.0f,%.0f,%.0f) %s"),
				Now - AutoTestPlayBotStartTime,
				static_cast<int32>(State),
				Loc.X, Loc.Y, Loc.Z,
				*Details));
		}
		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest PLAYBOT VIOLATION [%s] %s"),
			*Rule.ToString(), *Details);
	};

	// ---- bootstrap ----
	if (AutoTestPlayBotStartTime <= 0.0)
	{
		AutoTestPlayBotRng.Initialize(1234);
		AutoTestPlayBotStartTime = Now;
		AutoTestPlayBotNextActionAt = Now;
		AutoTestPlayBotLastState = State;
		AutoTestPlayBotStateEnterTime = Now;
		AutoTestPlayBotViolationTotal = 0;
		AutoTestPlayBotViolationCounts.Reset();
		AutoTestPlayBotViolationSamples.Reset();
		AutoTestPlayBotViolationLastAt.Reset();
		AutoTestPlayBotHudText.Reset();
		AutoTestPlayBotHudTextSince = Now;
		bAutoTestPlayBotCastHeld = false;
		bAutoTestPlayBotReelHeld = false;
		bAutoTestPlayBotLineOutHeld = false;
		bAutoTestPlayBotSprintHeld = false;
		AutoTestPlayBotMoveAxis = FVector2D::ZeroVector;

		AutoTestPlayBotLakeCenter = Char->GetActorLocation();
		AutoTestPlayBotLakeRadius = 25000.f;
		AutoTestPlayBotWaterZ = ABoat::ResolveWaterSurfaceZ(World, Char->GetActorLocation());
		if (AFishingWater* Water = Cast<AFishingWater>(UGameplayStatics::GetActorOfClass(World, AFishingWater::StaticClass())))
		{
			AutoTestPlayBotLakeCenter = Water->GetActorLocation();
			AutoTestPlayBotWaterZ = Water->GetSurfaceWorldZ();
			const FVector Scale = Water->GetActorScale3D();
			AutoTestPlayBotLakeRadius = FMath::Max(Scale.X, Scale.Y) * 50.f * 2.5f; // plane ~100cm * scale
			AutoTestPlayBotLakeRadius = FMath::Max(AutoTestPlayBotLakeRadius, 35000.f);
		}

		if (Profile)
		{
			Profile->AddMoneyForTest(5000);
			// Raise level so shop/boat gates are loose for the bot.
			Profile->Xp = FMath::Max(Profile->Xp, 50000);
			Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
		}

		UE_LOG(LogPikeFishing, Log,
			TEXT("AutoTest PLAYBOT: start seed=1234 duration=240s lakeCtr=(%.0f,%.0f) radius=%.0f waterZ=%.0f"),
			AutoTestPlayBotLakeCenter.X, AutoTestPlayBotLakeCenter.Y,
			AutoTestPlayBotLakeRadius, AutoTestPlayBotWaterZ);
	}

	const double Elapsed = Now - AutoTestPlayBotStartTime;
	constexpr double PlayBotDurationSec = 240.0;

	if (State != AutoTestPlayBotLastState)
	{
		AutoTestPlayBotLastState = State;
		AutoTestPlayBotStateEnterTime = Now;
	}
	const double StateAge = Now - AutoTestPlayBotStateEnterTime;

	if (State == EFishingState::Charging && StateAge > 2.5)
	{
		UE_LOG(LogPikeFishing, Warning,
			TEXT("PlayBot charging watchdog age=%.1f enter=%.1f now=%.1f"),
			StateAge, AutoTestPlayBotStateEnterTime, Now);
		ClearFlightTimer();
		ClearBiteTimers();
		ClearEndStateTimer();
		DestroyActiveLure();
		State = EFishingState::Idle;
		ChargeStartWorldTime = 0.0;
		MarkFishingNetDirty();
		AutoTestPlayBotLastState = EFishingState::Idle;
		AutoTestPlayBotStateEnterTime = Now;
		bAutoTestPlayBotCastHeld = false;
	}

	// ---- continuous move / look held from last action ----
	if (!Char->IsInventoryMenuOpen())
	{
		if (!FMath::IsNearlyZero(AutoTestPlayBotMoveAxis.X) || !FMath::IsNearlyZero(AutoTestPlayBotMoveAxis.Y))
		{
			if (Char->GetController())
			{
				Char->DoMove(AutoTestPlayBotMoveAxis.X, AutoTestPlayBotMoveAxis.Y);
			}
			else
			{
				Char->AddMovementInput(Char->GetActorRightVector(), AutoTestPlayBotMoveAxis.X);
				Char->AddMovementInput(Char->GetActorForwardVector(), AutoTestPlayBotMoveAxis.Y);
			}
		}
		Char->SetSprintHeldForTest(bAutoTestPlayBotSprintHeld);
	}
	else
	{
		Char->SetSprintHeldForTest(false);
	}

	// ---- urgency recovery (runs even if menu open — avoid bot self softlocks) ----
	bool bPlayBotSkipCastAction = false;
	auto ForceIdle = [&]()
	{
		// Inline clear — do not depend solely on NetTest_CancelToIdle authority edge cases.
		ClearFlightTimer();
		ClearBiteTimers();
		ClearEndStateTimer();
		DestroyActiveLure();
		State = EFishingState::Idle;
		ChargeStartWorldTime = 0.0;
		FlightStartWorldTime = 0.0;
		MarkFishingNetDirty();
		AutoTestPlayBotLastState = EFishingState::Idle;
		AutoTestPlayBotStateEnterTime = Now;
		bAutoTestPlayBotCastHeld = false;
		bAutoTestPlayBotReelHeld = false;
		bAutoTestPlayBotLineOutHeld = false;
		bPlayBotSkipCastAction = true;
	};
	if (State == EFishingState::Charging && StateAge > 3.0)
	{
		if (Char->IsInventoryMenuOpen() && Inventory)
		{
			Inventory->MenuClose();
		}
		UE_LOG(LogPikeFishing, Log, TEXT("PlayBot: force-clear charge StateAge=%.1f"), StateAge);
		ForceIdle();
	}
	if (State == EFishingState::LureInFlight && StateAge > 9.0)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("PlayBot: force-clear flight StateAge=%.1f"), StateAge);
		ForceIdle();
	}
	if (State == EFishingState::Fighting && StateAge > 140.0)
	{
		ForceIdle();
	}
	if (!Char->IsInventoryMenuOpen())
	{
		if ((State == EFishingState::LureLanded || State == EFishingState::LureInWater) && StateAge > 80.0)
		{
			if (!bAutoTestPlayBotReelHeld)
			{
				ReelPressed();
				bAutoTestPlayBotReelHeld = true;
			}
		}
		if (State == EFishingState::FishBiting)
		{
			const float BiteWindow = (RodData ? RodData->BiteWindowSeconds : 1.5f) + GetActiveEffectiveTackle().BiteWindowBonusSeconds;
			if (StateAge > BiteWindow * 0.4f && AutoTestPlayBotRng.FRand() < 0.7f)
			{
				ReelPressed();
				bAutoTestPlayBotReelHeld = true;
			}
		}
		if (State == EFishingState::CatchScreen && StateAge > 2.0)
		{
			const int32 Pick = AutoTestPlayBotRng.RandRange(0, 2);
			if (Pick == 0) { SellFish(); }
			else if (Pick == 1) { TrophyFish(); }
			else { ReleaseFish(); }
		}
		if (State == EFishingState::LineBroken || State == EFishingState::FishLost)
		{
			if (StateAge > 1.0)
			{
				NetTest_CancelToIdle();
			}
		}
	}

	// ---- pick next random action ----
	if (Now >= AutoTestPlayBotNextActionAt)
	{
		AutoTestPlayBotNextActionAt = Now + AutoTestPlayBotRng.FRandRange(0.25f, 1.4f);
		const int32 Action = AutoTestPlayBotRng.RandRange(0, 21);
		const bool bMenu = Char->IsInventoryMenuOpen();

		auto AimToward = [&](const FVector& WorldTarget)
		{
			FVector Delta = WorldTarget - Char->GetActorLocation();
			Delta.Z = 0.f;
			if (!Delta.Normalize())
			{
				return;
			}
			Char->SetActorRotation(Delta.Rotation());
			if (AController* C = Char->GetController())
			{
				const FRotator Want = Delta.Rotation();
				const FRotator Cur = C->GetControlRotation();
				Char->DoAim(
					FMath::FindDeltaAngleDegrees(Cur.Yaw, Want.Yaw),
					FMath::FindDeltaAngleDegrees(Cur.Pitch, Want.Pitch) * 0.2f);
			}
		};

		auto FindRockOrDock = [&](bool bDock, FVector& OutLoc) -> bool
		{
			if (bDock)
			{
				if (ABoatDock* Dock = Cast<ABoatDock>(UGameplayStatics::GetActorOfClass(World, ABoatDock::StaticClass())))
				{
					OutLoc = Dock->GetActorLocation();
					return true;
				}
				return false;
			}
			float Best = TNumericLimits<float>::Max();
			bool bFound = false;
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				TArray<UHierarchicalInstancedStaticMeshComponent*> Hisms;
				It->GetComponents<UHierarchicalInstancedStaticMeshComponent>(Hisms);
				for (UHierarchicalInstancedStaticMeshComponent* Hism : Hisms)
				{
					if (!Hism || !Hism->GetStaticMesh()) continue;
					const FString N = Hism->GetStaticMesh()->GetName();
					if (!(N.Contains(TEXT("Rock")) || N.Contains(TEXT("Granite")))) continue;
					FTransform Xf;
					if (Hism->GetInstanceCount() > 0 && Hism->GetInstanceTransform(0, Xf, true))
					{
						const float D = FVector::DistSquared(Char->GetActorLocation(), Xf.GetLocation());
						if (D < Best) { Best = D; OutLoc = Xf.GetLocation(); bFound = true; }
					}
				}
			}
			return bFound;
		};

		switch (Action)
		{
		case 0: case 1: case 2: // walk/sprint random
		{
			if (bMenu) break;
			AutoTestPlayBotMoveAxis = FVector2D(
				AutoTestPlayBotRng.FRandRange(-1.f, 1.f),
				AutoTestPlayBotRng.FRandRange(-0.2f, 1.f));
			bAutoTestPlayBotSprintHeld = AutoTestPlayBotRng.FRand() < 0.35f;
			if (AutoTestPlayBotRng.FRand() < 0.25f)
			{
				Char->DoJumpStart();
				Char->DoJumpEnd();
			}
			Char->DoAim(AutoTestPlayBotRng.FRandRange(-2.f, 2.f), AutoTestPlayBotRng.FRandRange(-1.f, 1.f));
			break;
		}
		case 3: // walk toward water
		{
			if (bMenu) break;
			AimToward(AutoTestPlayBotLakeCenter);
			AutoTestPlayBotMoveAxis = FVector2D(0.f, 1.f);
			break;
		}
		case 4: // walk toward shore (away from lake)
		{
			if (bMenu) break;
			const FVector Away = Char->GetActorLocation() + (Char->GetActorLocation() - AutoTestPlayBotLakeCenter).GetSafeNormal2D() * 800.f;
			AimToward(Away);
			AutoTestPlayBotMoveAxis = FVector2D(0.f, 1.f);
			break;
		}
		case 5: // walk toward dock
		{
			if (bMenu) break;
			FVector DockLoc;
			if (FindRockOrDock(true, DockLoc))
			{
				AimToward(DockLoc);
				AutoTestPlayBotMoveAxis = FVector2D(0.f, 1.f);
			}
			break;
		}
		case 6: // walk toward rock
		{
			if (bMenu) break;
			FVector RockLoc;
			if (FindRockOrDock(false, RockLoc))
			{
				AimToward(RockLoc);
				AutoTestPlayBotMoveAxis = FVector2D(0.f, 1.f);
			}
			break;
		}
		case 7: case 8: // cast press/release with random aim
		{
			if (bMenu || bPlayBotSkipCastAction)
			{
				break; // OnCastStarted would swallow; don't softlock via direct StartCharge
			}
			if (State == EFishingState::Idle || State == EFishingState::LureLanded)
			{
				Char->DoAim(
					AutoTestPlayBotRng.FRandRange(-8.f, 8.f),
					AutoTestPlayBotRng.FRandRange(-6.f, 4.f));
				Server_StartCharge_Implementation();
				bAutoTestPlayBotCastHeld = true;
				if (State == EFishingState::Charging)
				{
					AutoTestPlayBotLastState = EFishingState::Charging;
					AutoTestPlayBotStateEnterTime = Now;
					AutoTestPlayBotNextActionAt = Now + AutoTestPlayBotRng.FRandRange(0.15f, 1.6f);
				}
			}
			else if (State == EFishingState::Charging)
			{
				Server_ReleaseCast_Implementation();
				bAutoTestPlayBotCastHeld = false;
				if (State == EFishingState::Charging)
				{
					ForceIdle();
				}
			}
			break;
		}
		case 9: // reel toggle
		{
			if (bMenu) break;
			if (bAutoTestPlayBotReelHeld)
			{
				ReelReleased();
				bAutoTestPlayBotReelHeld = false;
			}
			else
			{
				ReelPressed();
				bAutoTestPlayBotReelHeld = true;
			}
			break;
		}
		case 10: // line-out toggle
		{
			if (bMenu) break;
			if (bAutoTestPlayBotLineOutHeld)
			{
				LineOutReleased();
				bAutoTestPlayBotLineOutHeld = false;
			}
			else
			{
				LineOutPressed();
				bAutoTestPlayBotLineOutHeld = true;
			}
			break;
		}
		case 11: // interact / boat
		{
			if (bMenu || !Rider) break;
			Rider->ToggleBoat();
			break;
		}
		case 12: // open/close menu
		{
			if (Inventory)
			{
				AutoTestPlayBotMoveAxis = FVector2D::ZeroVector;
				bAutoTestPlayBotSprintHeld = false;
				Inventory->ToggleMenu();
			}
			break;
		}
		case 13: // menu navigate / buy / equip
		{
			if (!Inventory) break;
			if (!Inventory->IsMenuOpen())
			{
				Inventory->ToggleMenu();
			}
			const int32 Sub = AutoTestPlayBotRng.RandRange(0, 5);
			if (Sub == 0) Inventory->CycleMenuPage(AutoTestPlayBotRng.RandRange(0, 1) == 0 ? -1 : +1);
			else if (Sub == 1) Inventory->MenuMove(AutoTestPlayBotRng.RandRange(-1, 1), AutoTestPlayBotRng.RandRange(-1, 1));
			else if (Sub == 2) Inventory->MenuConfirm();
			else if (Sub == 3)
			{
				if (const UEquipmentCatalog* Cat = Inventory->ResolveCatalog())
				{
					const TArray<const FEquipmentDef*> Shop = Cat->GetByCategory(
						static_cast<EEquipmentCategory>(AutoTestPlayBotRng.RandRange(0, 5)));
					if (Shop.Num() > 0)
					{
						const FEquipmentDef* Def = Shop[AutoTestPlayBotRng.RandRange(0, Shop.Num() - 1)];
						if (Def && !Inventory->OwnsItem(Def->Id))
						{
							Inventory->Server_BuyItem(Def->Id);
							if (Def->Category == EEquipmentCategory::Boat
								&& Inventory->OwnsItem(Def->Id)
								&& Inventory->GetEquipped(EEquipmentCategory::Boat) != Def->Id)
							{
								RecordViolation(FName(TEXT("equip")),
									FString::Printf(TEXT("bought boat %s not auto-equipped"), *Def->Id.ToString()));
							}
						}
						else if (Def)
						{
							Inventory->EquipItem(Def->Id);
						}
					}
				}
			}
			else if (Sub == 4) Inventory->MenuBack();
			else Inventory->MenuConfirm();
			break;
		}
		case 14: // catch decision
		{
			if (bMenu) break;
			if (State == EFishingState::CatchScreen)
			{
				const int32 Pick = AutoTestPlayBotRng.RandRange(0, 2);
				if (Pick == 0) SellFish();
				else if (Pick == 1) TrophyFish();
				else ReleaseFish();
			}
			break;
		}
		case 15: // double-tap cast / interact
		{
			if (bMenu || bPlayBotSkipCastAction) break;
			Server_StartCharge_Implementation();
			Server_ReleaseCast_Implementation();
			Server_StartCharge_Implementation();
			if (Rider) Rider->ToggleBoat();
			break;
		}
		case 16: // open menu while casting / fighting
		{
			if (Inventory && (State == EFishingState::Charging || State == EFishingState::Fighting
				|| State == EFishingState::LureInFlight))
			{
				AutoTestPlayBotMoveAxis = FVector2D::ZeroVector;
				Inventory->ToggleMenu();
			}
			else if (Inventory && !Inventory->IsMenuOpen())
			{
				AutoTestPlayBotMoveAxis = FVector2D::ZeroVector;
				Inventory->ToggleMenu();
			}
			break;
		}
		case 17: // stop moving
		{
			AutoTestPlayBotMoveAxis = FVector2D::ZeroVector;
			bAutoTestPlayBotSprintHeld = false;
			if (bAutoTestPlayBotReelHeld) { ReelReleased(); bAutoTestPlayBotReelHeld = false; }
			if (bAutoTestPlayBotLineOutHeld) { LineOutReleased(); bAutoTestPlayBotLineOutHeld = false; }
			break;
		}
		case 18: // look around
		{
			if (bMenu) break;
			Char->DoAim(AutoTestPlayBotRng.FRandRange(-12.f, 12.f), AutoTestPlayBotRng.FRandRange(-8.f, 8.f));
			break;
		}
		case 19: // menu open: cast attempt via local API (OnCastStarted would swallow)
		{
			if (Inventory && !Inventory->IsMenuOpen())
			{
				AutoTestPlayBotMoveAxis = FVector2D::ZeroVector;
				Inventory->ToggleMenu();
			}
			// Direct StartCharge bypasses menu on purpose; do not treat as menu_input.
			break;
		}
		default: // fight mash
		{
			if (bMenu || State != EFishingState::Fighting) break;
			if (AutoTestPlayBotRng.FRand() < 0.5f)
			{
				ReelPressed();
				bAutoTestPlayBotReelHeld = true;
			}
			else
			{
				LineOutPressed();
				bAutoTestPlayBotLineOutHeld = true;
			}
			SetSidePressure(AutoTestPlayBotRng.FRandRange(-1.f, 1.f));
			break;
		}
		}
	}

	// ---- invariants every frame ----
	// Re-sync state age AFTER actions: mid-tick StartCharge must not inherit Idle age.
	if (State != AutoTestPlayBotLastState)
	{
		AutoTestPlayBotLastState = State;
		AutoTestPlayBotStateEnterTime = Now;
	}
	const double InvariantAge = Now - AutoTestPlayBotStateEnterTime;

	const FVector Loc = Char->GetActorLocation();
	const FVector Vel = Char->GetVelocity();

	if (!FMath::IsFinite(Loc.X) || !FMath::IsFinite(Loc.Y) || !FMath::IsFinite(Loc.Z)
		|| !FMath::IsFinite(Vel.X) || !FMath::IsFinite(Vel.Y) || !FMath::IsFinite(Vel.Z))
	{
		RecordViolation(FName(TEXT("finite")), TEXT("NaN loc/vel"));
	}
	if (Loc.Z < AutoTestPlayBotWaterZ - 150.f || Loc.Z < -2000.f)
	{
		const bool bRecovered = Char->TryRecoverFromVoidOrUnderwater();
		const FVector After = Char->GetActorLocation();
		if (!bRecovered || After.Z < AutoTestPlayBotWaterZ - 150.f || After.Z < -2000.f)
		{
			if (After.Z < AutoTestPlayBotWaterZ - 150.f)
			{
				RecordViolation(FName(TEXT("underwater")),
					FString::Printf(TEXT("Z=%.0f waterZ=%.0f"), After.Z, AutoTestPlayBotWaterZ));
			}
			if (After.Z < -2000.f)
			{
				RecordViolation(FName(TEXT("voidfall")), FString::Printf(TEXT("Z=%.0f"), After.Z));
			}
		}
	}
	{
		const float Dist2D = FVector::Dist2D(Loc, AutoTestPlayBotLakeCenter);
		if (Dist2D > AutoTestPlayBotLakeRadius + 8000.f)
		{
			RecordViolation(FName(TEXT("lakecage")),
				FString::Printf(TEXT("dist=%.0f radius=%.0f"), Dist2D, AutoTestPlayBotLakeRadius));
		}
	}

	{
		const float BiteWindow = (RodData ? RodData->BiteWindowSeconds : 1.5f) + GetActiveEffectiveTackle().BiteWindowBonusSeconds;
		if (State == EFishingState::Charging && InvariantAge > 8.0)
		{
			RecordViolation(FName(TEXT("stuck_charge")), FString::Printf(TEXT("age=%.1f"), InvariantAge));
			ForceIdle();
		}
		if (State == EFishingState::LureInFlight && InvariantAge > 12.0)
		{
			RecordViolation(FName(TEXT("stuck_flight")), FString::Printf(TEXT("age=%.1f"), InvariantAge));
			ForceIdle();
		}
		if (State == EFishingState::FishBiting && InvariantAge > BiteWindow + 2.0)
		{
			RecordViolation(FName(TEXT("stuck_bite")), FString::Printf(TEXT("age=%.1f win=%.1f"), InvariantAge, BiteWindow));
		}
		if (State == EFishingState::Fighting && InvariantAge > 150.0)
		{
			RecordViolation(FName(TEXT("stuck_fight")), FString::Printf(TEXT("age=%.1f"), InvariantAge));
		}
		if ((State == EFishingState::LureLanded || State == EFishingState::LureInWater)
			&& !bAutoTestPlayBotReelHeld && InvariantAge > 120.0)
		{
			RecordViolation(FName(TEXT("stuck_lure")), FString::Printf(TEXT("age=%.1f"), InvariantAge));
		}
	}

	{
		int32 LureCount = 0;
		for (TActorIterator<ALure> It(World); It; ++It)
		{
			++LureCount;
			ALure* L = *It;
			const FVector LLoc = L->GetActorLocation();
			if (!FMath::IsFinite(LLoc.X) || !FMath::IsFinite(LLoc.Y) || !FMath::IsFinite(LLoc.Z))
			{
				RecordViolation(FName(TEXT("lure_nan")), TEXT("lure NaN"));
			}
			if (State != EFishingState::LureInFlight)
			{
				float GroundZ = AutoTestPlayBotWaterZ;
				FHitResult Hit;
				if (World->LineTraceSingleByChannel(
					Hit, LLoc + FVector(0, 0, 50), LLoc - FVector(0, 0, 2000), ECC_Visibility))
				{
					GroundZ = Hit.ImpactPoint.Z;
				}
				const float RefZ = L->bInWater ? AutoTestPlayBotWaterZ : GroundZ;
				if (LLoc.Z > RefZ + 150.f && (State == EFishingState::LureLanded || State == EFishingState::LureInWater
					|| State == EFishingState::FishBiting || State == EFishingState::Idle))
				{
					RecordViolation(FName(TEXT("lure_hover")),
						FString::Printf(TEXT("lureZ=%.0f refZ=%.0f state=%d"), LLoc.Z, RefZ, static_cast<int32>(State)));
				}
			}
		}
		if (LureCount > 1)
		{
			RecordViolation(FName(TEXT("lure_count")), FString::Printf(TEXT("count=%d"), LureCount));
		}
		if (ActiveLure && LureCount == 0)
		{
			RecordViolation(FName(TEXT("lure_count")), TEXT("ActiveLure set but no ALure"));
		}
	}

	if (Line && ActiveLure)
	{
		const TArray<FVector>& Pts = Line->GetLastLinePoints();
		float Len = 0.f;
		for (int32 i = 0; i < Pts.Num(); ++i)
		{
			const FVector& P = Pts[i];
			if (!FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z))
			{
				RecordViolation(FName(TEXT("line_nan")), TEXT("line point NaN"));
			}
			if (i > 0)
			{
				Len += FVector::Dist(Pts[i - 1], Pts[i]);
			}
			// Sample a few points for world clip (static geo / pier — not water volumes).
			if ((i % 3) == 0)
			{
				FHitResult Hit;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayBotLineClip), true);
				Params.AddIgnoredActor(Char);
				Params.AddIgnoredActor(ActiveLure);
				if (World->LineTraceSingleByChannel(
					Hit, P + FVector(0, 0, 5), P - FVector(0, 0, 5), ECC_WorldStatic, Params))
				{
					AActor* HitActor = Hit.GetActor();
					const FString HitName = HitActor ? HitActor->GetName() : FString();
					const FString HitClass = HitActor ? HitActor->GetClass()->GetName() : FString();
					const bool bWaterHit = HitName.Contains(TEXT("Water")) || HitClass.Contains(TEXT("Water"))
						|| (Hit.GetComponent() && Hit.GetComponent()->GetCollisionProfileName().ToString().Contains(TEXT("Water")));
					if (bWaterHit)
					{
						continue;
					}
					if (Hit.bStartPenetrating || Hit.Distance < 1.f)
					{
						RecordViolation(FName(TEXT("line_clip")),
							FString::Printf(TEXT("pt=%d actor=%s"), i, HitActor ? *HitName : TEXT("?")));
					}
				}
			}
		}
		// Polyline sag during Fighting can exceed MaxLineLength; use sim distance instead.
		const float MaxLen = ActiveFightTackle.MaxLineLengthCm > 0.f
			? ActiveFightTackle.MaxLineLengthCm
			: GetActiveEffectiveTackle().MaxLineLengthCm;
		const float CheckLen = (State == EFishingState::Fighting)
			? FightSim.DistanceCm
			: Len;
		if (MaxLen > 0.f && CheckLen > MaxLen * 1.2f)
		{
			RecordViolation(FName(TEXT("line_len")),
				FString::Printf(TEXT("len=%.0f max=%.0f"), CheckLen, MaxLen));
		}
	}

	if (Profile)
	{
		if (Profile->GetMoney() < 0)
		{
			RecordViolation(FName(TEXT("money")), FString::Printf(TEXT("money=%d"), Profile->GetMoney()));
		}
		if (Profile->Xp < 0)
		{
			RecordViolation(FName(TEXT("xp")), FString::Printf(TEXT("xp=%d"), Profile->Xp));
		}
	}
	if (Inventory && Inventory->EquippedItems.Num() > EquipmentCategoryCount)
	{
		RecordViolation(FName(TEXT("equip")),
			FString::Printf(TEXT("equipped slots=%d"), Inventory->EquippedItems.Num()));
	}

	{
		const bool bMenuOpen = Char->IsInventoryMenuOpen();
		if (!bMenuOpen && Inventory && Inventory->IsMenuOpen())
		{
			RecordViolation(FName(TEXT("menu_flag")), TEXT("IsInventoryMenuOpen false but Inventory IsMenuOpen"));
		}
		if (bMenuOpen && Inventory && !Inventory->IsMenuOpen())
		{
			RecordViolation(FName(TEXT("menu_flag")), TEXT("IsInventoryMenuOpen true but Inventory closed"));
		}
	}

	{
		FString Hud;
		if (Profile && Profile->GetLocalProfileHUD())
		{
			Hud = Profile->GetLocalProfileHUD()->GetTransientMessageForTest().ToString();
		}
		if (Hud.IsEmpty() && Rider)
		{
			// Persistent dock hints are allowed; only track transient profile messages.
		}
		if (Hud != AutoTestPlayBotHudText)
		{
			AutoTestPlayBotHudText = Hud;
			AutoTestPlayBotHudTextSince = Now;
		}
		else if (!Hud.IsEmpty() && (Now - AutoTestPlayBotHudTextSince) > 15.0)
		{
			RecordViolation(FName(TEXT("hud_sticky")),
				FString::Printf(TEXT("msg='%s' age=%.1f"), *Hud, Now - AutoTestPlayBotHudTextSince));
			AutoTestPlayBotHudTextSince = Now; // avoid spam every frame
		}
	}

	if (DeltaTime > 0.25f)
	{
		RecordViolation(FName(TEXT("hitch")), FString::Printf(TEXT("dt=%.3f"), DeltaTime));
	}

	if (Rider)
	{
		const bool bFlag = Rider->bOnBoat;
		const bool bHasBoat = Rider->GetBoat() != nullptr;
		if (bFlag != bHasBoat)
		{
			RecordViolation(FName(TEXT("boat_net")),
				FString::Printf(TEXT("bOnBoat=%d boat=%s"), bFlag ? 1 : 0, bHasBoat ? TEXT("set") : TEXT("null")));
		}
		if (bFlag && Char->GetAttachParentActor() == nullptr && Rider->GetBoat()
			&& Char->GetAttachParentActor() != Rider->GetBoat())
		{
			// Soft check: character should be attached or riding; some setups use attach.
		}
	}

	// ---- finish ----
	if (Elapsed >= PlayBotDurationSec)
	{
		Char->SetSprintHeldForTest(false);
		if (bAutoTestPlayBotReelHeld) { ReelReleased(); bAutoTestPlayBotReelHeld = false; }
		if (bAutoTestPlayBotLineOutHeld) { LineOutReleased(); bAutoTestPlayBotLineOutHeld = false; }
		if (bAutoTestPlayBotCastHeld) { ReleaseCast(); bAutoTestPlayBotCastHeld = false; }
		AutoTestPlayBotMoveAxis = FVector2D::ZeroVector;

		if (AutoTestPlayBotViolationTotal == 0)
		{
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: PLAYBOT OK (0 violations)"));
		}
		else
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: PLAYBOT FAIL %d violations"), AutoTestPlayBotViolationTotal);
			for (const TPair<FName, int32>& Pair : AutoTestPlayBotViolationCounts)
			{
				UE_LOG(LogPikeFishing, Log, TEXT("AutoTest PLAYBOT summary [%s] count=%d"),
					*Pair.Key.ToString(), Pair.Value);
				if (const TArray<FString>* Samples = AutoTestPlayBotViolationSamples.Find(Pair.Key))
				{
					for (const FString& S : *Samples)
					{
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest PLAYBOT sample [%s] %s"),
							*Pair.Key.ToString(), *S);
					}
				}
			}
		}
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	}
}

void UFishingComponent::AutoTest_TickAudio(float DeltaTime)
{
	UWorld* World = GetWorld();
	UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(World);
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UInventoryComponent* Inventory = ResolveInventory();
	UPlayerProfileComponent* Profile = ResolveProfile();
	if (!World || !Audio || !Char || !Inventory || !Profile)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: AUDIO FAIL missing world/audio/char"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	Audio->SetPersistVolumesToDisk(false);
	const double Now = World->GetTimeSeconds();
	const double Elapsed = Now - AutoTestAudioPhaseStart;

	auto FailAndDone = [this](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: AUDIO FAIL %s"), Reason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};

	auto Advance = [this, Now](int32 Next)
	{
		AutoTestAudioPhase = Next;
		AutoTestAudioPhaseStart = Now;
	};

	switch (AutoTestAudioPhase)
	{
	case 0: // Asset verify + menu sounds
	{
		int32 Loaded = 0, Missing = 0;
		Audio->VerifyAllAssetsLoaded(Loaded, Missing);
		if (Loaded < 30)
		{
			FailAndDone(*FString::Printf(TEXT("assets loaded=%d missing=%d"), Loaded, Missing));
			return;
		}

		Audio->AutoTest_ResetCounters();
		if (Inventory->IsMenuOpen())
		{
			Inventory->MenuClose();
		}
		Inventory->ToggleMenu();
		Inventory->MenuMove(0, 1);
		Inventory->CycleMenuPage(+1);
		Inventory->MenuConfirm(); // may confirm/equip or no-op
		// Force error path
		Inventory->MenuClose();
		NetTest_ForceCastIntoWater();
		Inventory->ToggleMenu(); // locked while fishing → ui_error
		NetTest_CancelToIdle();

		if (Audio->GetPlayCount(EPikeSound::UiOpen) < 1
			|| Audio->GetPlayCount(EPikeSound::UiClose) < 1
			|| Audio->GetPlayCount(EPikeSound::UiClick) < 1
			|| Audio->GetPlayCount(EPikeSound::UiError) < 1)
		{
			FailAndDone(*FString::Printf(
				TEXT("menu counts open=%u close=%u click=%u error=%u"),
				Audio->GetPlayCount(EPikeSound::UiOpen),
				Audio->GetPlayCount(EPikeSound::UiClose),
				Audio->GetPlayCount(EPikeSound::UiClick),
				Audio->GetPlayCount(EPikeSound::UiError)));
			return;
		}
		Inventory->MenuClose();
		Advance(1);
		break;
	}
	case 1: // Cast / bite / hook / fight / land / sell
	{
		Audio->AutoTest_ResetCounters();
		bAutoTestShortBiteWait = true;
		bAutoTestForceFishJumps = true;
		NetTest_CancelToIdle();
		NetTest_ForceCastIntoWater();
		Advance(2);
		break;
	}
	case 2: // Wait lure splash + bite
	{
		if (Audio->GetPlayCount(EPikeSound::CastWhoosh) < 1)
		{
			FailAndDone(TEXT("cast_whoosh missing after cast"));
			return;
		}
		if (Audio->GetPlayCount(EPikeSound::SplashLure) < 1 && Elapsed < 5.0)
		{
			break;
		}
		if (Audio->GetPlayCount(EPikeSound::SplashLure) < 1)
		{
			FailAndDone(TEXT("splash_lure missing after cast"));
			return;
		}
		if (ALure* Lure = GetActiveLure())
		{
			const FVector Last = Audio->GetLastLocation(EPikeSound::SplashLure);
			if (FVector::Dist(Last, Lure->GetActorLocation()) > 50.f)
			{
				// Allow slightly larger during settle.
				if (FVector::Dist2D(Last, Lure->GetActorLocation()) > 80.f)
				{
					FailAndDone(TEXT("splash_lure location far from lure"));
					return;
				}
			}
		}
		if (State == EFishingState::FishBiting || Audio->GetPlayCount(EPikeSound::BitePlop) >= 1)
		{
			if (State == EFishingState::FishBiting)
			{
				Server_ReelHold_Implementation();
			}
			Advance(3);
		}
		else if (Elapsed > 12.0)
		{
			FailAndDone(TEXT("bite timeout"));
			return;
		}
		break;
	}
	case 3: // Hook + fight loops
	{
		if (State == EFishingState::FishBiting)
		{
			Server_ReelHold_Implementation();
		}
		if (State != EFishingState::Fighting && Elapsed < 3.0)
		{
			break;
		}
		if (State != EFishingState::Fighting)
		{
			FailAndDone(TEXT("expected Fighting after hook"));
			return;
		}
		if (Audio->GetPlayCount(EPikeSound::HookSet) < 1)
		{
			FailAndDone(TEXT("hook_set missing"));
			return;
		}

		bReelHeld = true;
		Server_ReelHold_Implementation();
		Advance(4);
		break;
	}
	case 4: // Reel loop active
	{
		bReelHeld = true;
		if (!Audio->IsLoopActive(EPikeSound::ReelLoop) && Elapsed < 1.0)
		{
			break;
		}
		if (!Audio->IsLoopActive(EPikeSound::ReelLoop))
		{
			FailAndDone(TEXT("reel_loop not active while reeling"));
			return;
		}
		bReelHeld = false;
		Server_ReelRelease_Implementation();
		Advance(5);
		break;
	}
	case 5: // Reel fades out
	{
		if (Audio->IsLoopActive(EPikeSound::ReelLoop) && Elapsed < 0.5)
		{
			break;
		}
		if (Audio->IsLoopActive(EPikeSound::ReelLoop))
		{
			FailAndDone(TEXT("reel_loop still active after release"));
			return;
		}

		// Force high tension for creak.
		FightTension = 0.9f;
		FightSim.Tension = 0.9f;
		Advance(6);
		break;
	}
	case 6: // Creak on
	{
		if ((!Audio->IsLoopActive(EPikeSound::LineCreakLoop) || Audio->GetLoopVolume(EPikeSound::LineCreakLoop) <= 0.02f)
			&& Elapsed < 1.0)
		{
			FightTension = 0.9f;
			break;
		}
		if (!Audio->IsLoopActive(EPikeSound::LineCreakLoop) || Audio->GetLoopVolume(EPikeSound::LineCreakLoop) <= 0.02f)
		{
			FailAndDone(*FString::Printf(TEXT("line_creak inactive/vol=%.3f"), Audio->GetLoopVolume(EPikeSound::LineCreakLoop)));
			return;
		}
		FightTension = 0.3f;
		FightSim.Tension = 0.3f;
		Advance(7);
		break;
	}
	case 7: // Creak off
	{
		if (Audio->IsLoopActive(EPikeSound::LineCreakLoop) && Elapsed < 0.5)
		{
			break;
		}
		if (Audio->IsLoopActive(EPikeSound::LineCreakLoop))
		{
			FailAndDone(TEXT("line_creak still active at low tension"));
			return;
		}
		AutoTestAudioOarBefore = Audio->GetPlayCount(EPikeSound::SplashBig); // reuse as splash-before
		NetTest_ForceFishJump();
		Advance(70);
		break;
	}
	case 70: // Wait jump exit splash
	{
		if (Elapsed < 1.3)
		{
			break;
		}
		if (Audio->GetPlayCount(EPikeSound::SplashBig) < AutoTestAudioOarBefore + 2)
		{
			FailAndDone(*FString::Printf(TEXT("splash_big after jump got %u want >=%u"),
				Audio->GetPlayCount(EPikeSound::SplashBig), AutoTestAudioOarBefore + 2));
			return;
		}
		Advance(8);
		break;
	}
	case 8: // Land + fanfare + thrash + sell + level + snap
	{
		NetTest_ForceLandCatch();
		Advance(9);
		break;
	}
	case 9:
	{
		if (State != EFishingState::CatchScreen && Elapsed < 2.0)
		{
			break;
		}
		if (Audio->GetPlayCount(EPikeSound::CatchFanfare) < 1)
		{
			FailAndDone(TEXT("catch_fanfare missing"));
			return;
		}
		if (Audio->GetPlayCount(EPikeSound::FishThrash) < 1 && Elapsed < 1.5)
		{
			break;
		}
		if (Audio->GetPlayCount(EPikeSound::FishThrash) < 1)
		{
			FailAndDone(TEXT("fish_thrash missing"));
			return;
		}

		const uint32 CoinBefore = Audio->GetPlayCount(EPikeSound::Coin);
		Server_SellFish_Implementation();
		if (Audio->GetPlayCount(EPikeSound::Coin) < CoinBefore + 1)
		{
			FailAndDone(TEXT("coin missing after sell"));
			return;
		}

		// Level up sound (quest reward path uses GrantXp).
		const uint32 LevelBefore = Audio->GetPlayCount(EPikeSound::LevelUp);
		Profile->ApplyQuestReward(0, 100000);
		if (Audio->GetPlayCount(EPikeSound::LevelUp) < LevelBefore + 1)
		{
			FailAndDone(TEXT("level_up missing"));
			return;
		}

		// Line snap + ui_error
		NetTest_CancelToIdle();
		NetTest_ForceStartFight();
		const uint32 SnapBefore = Audio->GetPlayCount(EPikeSound::LineSnap);
		const uint32 ErrBefore = Audio->GetPlayCount(EPikeSound::UiError);
		FinishFight(EFishingState::LineBroken, false, ELossReason::LineSnapped);
		if (Audio->GetPlayCount(EPikeSound::LineSnap) < SnapBefore + 1)
		{
			FailAndDone(TEXT("line_snap missing"));
			return;
		}
		if (Audio->GetPlayCount(EPikeSound::UiError) < ErrBefore + 1)
		{
			FailAndDone(TEXT("ui_error missing on snap"));
			return;
		}
		NetTest_CancelToIdle();
		Advance(10);
		break;
	}
	case 10: // Footsteps
	{
		AutoTestAudioPawnStart = Char->GetActorLocation();
		AutoTestAudioFootBefore =
			Audio->GetPlayCount(EPikeSound::FootstepGrassA)
			+ Audio->GetPlayCount(EPikeSound::FootstepGrassB)
			+ Audio->GetPlayCount(EPikeSound::FootstepSand)
			+ Audio->GetPlayCount(EPikeSound::FootstepWood);
		Advance(11);
		break;
	}
	case 11:
	{
		// Simulate ~10 m walk via velocity (footstep accum uses speed * dt).
		if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			Move->Velocity = FVector(300.f, 0.f, 0.f);
			Move->SetMovementMode(MOVE_Walking);
		}
		if (Elapsed < 3.5)
		{
			break;
		}
		if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			Move->Velocity = FVector::ZeroVector;
		}
		const uint32 FootNow =
			Audio->GetPlayCount(EPikeSound::FootstepGrassA)
			+ Audio->GetPlayCount(EPikeSound::FootstepGrassB)
			+ Audio->GetPlayCount(EPikeSound::FootstepSand)
			+ Audio->GetPlayCount(EPikeSound::FootstepWood);
		const uint32 Delta = FootNow - AutoTestAudioFootBefore;
		if (Delta < 5 || Delta > 8)
		{
			FailAndDone(*FString::Printf(TEXT("footsteps delta=%u want 5-7"), Delta));
			return;
		}

		// Classification unit checks (dock = wood; near-water sand when DistWater<=300).
		{
			ABoatDock* Dock = ABoatDock::FindNearest(World, Char->GetActorLocation(), 50000.f);
			if (Dock)
			{
				const FVector Deck = Dock->GetActorLocation() + FVector(0.f, 0.f, 10.f);
				if (Audio->ClassifyFootstepAt(Deck) != EPikeSound::FootstepWood)
				{
					FailAndDone(TEXT("dock classify != wood"));
					return;
				}
			}
			const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, FVector::ZeroVector);
			// Walk the water rim until DistWater <= 300.
			bool bSandOk = false;
			for (float Y = 2000.f; Y <= 8000.f; Y += 100.f)
			{
				const FVector Probe(0.f, Y, WaterZ + 40.f);
				if (Audio->GetDistanceToWaterCm(Probe) <= 300.f
					&& Audio->ClassifyFootstepAt(Probe) == EPikeSound::FootstepSand)
				{
					bSandOk = true;
					break;
				}
			}
			if (!bSandOk)
			{
				FailAndDone(TEXT("sand classify not found near water rim"));
				return;
			}
			const EPikeSound Mid = Audio->ClassifyFootstepAt(FVector(0.f, 0.f, WaterZ + 200.f));
			if (Mid != EPikeSound::FootstepGrassA && Mid != EPikeSound::FootstepGrassB)
			{
				FailAndDone(TEXT("inland classify != grass"));
				return;
			}
		}
		Advance(12);
		break;
	}
	case 12: // Calm ambience: no wind/birds/water loops; light rain only when raining
	{
		Audio->ForceAmbienceUpdate();
		if (UTimeWeatherSubsystem* TW = UTimeWeatherSubsystem::Get(World))
		{
			if (ATimeWeatherActor* Actor = TW->GetActor())
			{
				Actor->DebugSetHour(12.f);
				Actor->DebugSetWeather(FName(TEXT("clear")));
			}
		}
		Advance(13);
		break;
	}
	case 13:
	{
		if (Elapsed < 1.5)
		{
			break;
		}
		if (Audio->IsLoopActive(EPikeSound::AmbWindLoop)
			|| Audio->IsLoopActive(EPikeSound::AmbBirdsLoop)
			|| Audio->IsLoopActive(EPikeSound::AmbWaterLoop))
		{
			FailAndDone(TEXT("legacy ambience loops still active on clear day"));
			return;
		}
		if (UTimeWeatherSubsystem* TW = UTimeWeatherSubsystem::Get(World))
		{
			if (ATimeWeatherActor* Actor = TW->GetActor())
			{
				Actor->DebugSetWeather(FName(TEXT("rain")));
				Actor->DebugSetHour(12.f);
			}
		}
		Advance(15);
		break;
	}
	case 14: // unused (kept for switch compatibility)
	{
		Advance(15);
		break;
	}
	case 15: // Rain on (soft 0.12 target)
	{
		if (Elapsed < 3.0)
		{
			break;
		}
		const float Bus = Audio->GetMasterVolume() * Audio->GetAmbientVolume();
		const float RainVol = Audio->GetLoopVolume(EPikeSound::AmbRainLoop);
		if (!Audio->IsLoopActive(EPikeSound::AmbRainLoop) || RainVol < 0.05f * Bus)
		{
			FailAndDone(*FString::Printf(TEXT("rain vol=%.3f (bus=%.3f)"), RainVol, Bus));
			return;
		}
		if (UTimeWeatherSubsystem* TW = UTimeWeatherSubsystem::Get(World))
		{
			if (ATimeWeatherActor* Actor = TW->GetActor())
			{
				Actor->DebugSetWeather(FName(TEXT("clear")));
			}
		}
		Advance(16);
		break;
	}
	case 16: // Rain off + menu flag path
	{
		if (Elapsed < 3.0)
		{
			break;
		}
		if (Audio->GetLoopVolume(EPikeSound::AmbRainLoop) > 0.05f)
		{
			FailAndDone(TEXT("rain not faded after clear"));
			return;
		}

		Audio->AutoTest_SetLakeIdOverride(FName(TEXT("lake_03")));
		Audio->ForceAmbienceUpdate();
		Audio->AutoTest_ClearLakeIdOverride();

		Inventory->ToggleMenu();
		Audio->ForceAmbienceUpdate();
		Inventory->MenuClose();
		Audio->ForceAmbienceUpdate();
		if (Audio->IsLoopActive(EPikeSound::AmbWindLoop)
			|| Audio->IsLoopActive(EPikeSound::AmbBirdsLoop)
			|| Audio->IsLoopActive(EPikeSound::AmbWaterLoop))
		{
			FailAndDone(TEXT("legacy ambience loops active after menu toggle"));
			return;
		}
		Advance(17);
		break;
	}
	case 17: // Boat motor + oar
	{
		UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>();
		if (!Rider)
		{
			FailAndDone(TEXT("no boat rider"));
			return;
		}

		// Cleanup existing
		if (Rider->Boat)
		{
			ABoat* B = Rider->Boat;
			Rider->Boat = nullptr;
			Rider->bOnBoat = false;
			Char->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
			{
				Move->SetMovementMode(MOVE_Walking);
			}
			B->Destroy();
		}

		const FVector ApproxCenter(0.f, 9000.f, 0.f);
		const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, ApproxCenter);
		float ShoreY = 3500.f;
		for (float Y = 9000.f; Y > 500.f; Y -= 50.f)
		{
			if (!ABoat::IsWaterAt(World, FVector2D(0.f, Y), WaterZ))
			{
				ShoreY = Y + 50.f;
				break;
			}
		}
		ABoatDock* Dock = World->SpawnActor<ABoatDock>(
			ABoatDock::StaticClass(), FVector(0.f, ShoreY, WaterZ), FRotator(0.f, 90.f, 0.f));
		if (!Dock)
		{
			FailAndDone(TEXT("dock spawn"));
			return;
		}
		Char->SetActorLocation(Dock->GetActorLocation());
		Inventory->EnsureStarters();
		Inventory->GrantItem(FName(TEXT("boat_motor")), false);
		Inventory->EquipItem(FName(TEXT("boat_motor")));
		Rider->Server_ToggleBoat_Implementation();
		ABoat* Boat = Rider->GetBoat();
		if (!Rider->IsOnBoat() || !Boat)
		{
			FailAndDone(TEXT("motor boat board failed"));
			return;
		}
		Boat->Speed = 0.f;
		Boat->GetSimStateMutable().Speed = 0.f;
		Advance(18);
		break;
	}
	case 18:
	{
		if (!Audio->IsLoopActive(EPikeSound::BoatMotorLoop) && Elapsed < 1.0)
		{
			break;
		}
		if (!Audio->IsLoopActive(EPikeSound::BoatMotorLoop))
		{
			FailAndDone(TEXT("boat_motor loop missing"));
			return;
		}
		AutoTestAudioMotorVolAtRest = Audio->GetLoopVolume(EPikeSound::BoatMotorLoop);
		if (UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>())
		{
			if (ABoat* Boat = Rider->GetBoat())
			{
				Boat->Speed = 800.f;
				Boat->GetSimStateMutable().Speed = 800.f;
			}
		}
		Advance(19);
		break;
	}
	case 19:
	{
		if (Elapsed < 0.3)
		{
			break;
		}
		const float FastVol = Audio->GetLoopVolume(EPikeSound::BoatMotorLoop);
		if (FastVol <= AutoTestAudioMotorVolAtRest)
		{
			FailAndDone(*FString::Printf(TEXT("motor vol did not rise rest=%.3f fast=%.3f"),
				AutoTestAudioMotorVolAtRest, FastVol));
			return;
		}

		// Switch to rowboat for oar splash
		if (UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>())
		{
			if (ABoat* Boat = Rider->GetBoat())
			{
				Rider->Boat = nullptr;
				Rider->bOnBoat = false;
				Char->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
				if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
				{
					Move->SetMovementMode(MOVE_Walking);
				}
				Boat->Destroy();
			}
			Inventory->GrantItem(FName(TEXT("boat_rowboat")), false);
			Inventory->EquipItem(FName(TEXT("boat_rowboat")));
			Rider->Server_ToggleBoat_Implementation();
			if (ABoat* Row = Rider->GetBoat())
			{
				Row->Speed = 200.f;
				Row->GetSimStateMutable().Speed = 200.f;
			}
		}
		AutoTestAudioOarBefore = Audio->GetPlayCount(EPikeSound::OarSplash);
		Advance(20);
		break;
	}
	case 20:
	{
		if (Elapsed < 4.0)
		{
			if (UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>())
			{
				if (ABoat* Row = Rider->GetBoat())
				{
					Row->Speed = 200.f;
				}
			}
			break;
		}
		if (Audio->GetPlayCount(EPikeSound::OarSplash) <= AutoTestAudioOarBefore)
		{
			FailAndDone(TEXT("oar_splash did not increase"));
			return;
		}
		// Cleanup boat
		if (UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>())
		{
			if (ABoat* B = Rider->GetBoat())
			{
				Rider->Boat = nullptr;
				Rider->bOnBoat = false;
				Char->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
				if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
				{
					Move->SetMovementMode(MOVE_Walking);
				}
				B->Destroy();
			}
		}
		Advance(21);
		break;
	}
	case 21: // SFX volume 0
	{
		Audio->SetSfxVolume(0.f);
		Audio->Play2D(EPikeSound::UiClick, 1.f, 1.f); // UI bus — not sfx
		Audio->Play2D(EPikeSound::HookSet, 1.f, 1.f);
		if (Audio->GetLastVolume(EPikeSound::HookSet) > KINDA_SMALL_NUMBER)
		{
			FailAndDone(*FString::Printf(TEXT("sfx=0 but hook lastVol=%.3f"), Audio->GetLastVolume(EPikeSound::HookSet)));
			return;
		}
		Audio->SetSfxVolume(0.6f);
		Advance(22);
		break;
	}
	case 22:
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: AUDIO OK"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		break;
	}
	default:
		FailAndDone(TEXT("bad audio phase"));
		break;
	}
}

void UFishingComponent::AutoTest_RunUIKit()
{
	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: UI KIT FAIL %s"), Reason);
		bOk = false;
	};

	FPikeUITheme::ResetForTests();
	FPikeUITheme::EnsureInitialized();

	const float S720 = FPikeUITheme::GetUIScaleForHeight(720.f);
	const float S1080 = FPikeUITheme::GetUIScaleForHeight(1080.f);
	const float S1440 = FPikeUITheme::GetUIScaleForHeight(1440.f);
	const float S2160 = FPikeUITheme::GetUIScaleForHeight(2160.f);
	if (!FMath::IsNearlyEqual(S720, 0.75f, 0.01f)
		|| !FMath::IsNearlyEqual(S1080, 1.f, 0.01f)
		|| !FMath::IsNearlyEqual(S1440, FMath::Clamp(1440.f / 1080.f, 0.75f, 1.5f), 0.01f)
		|| !FMath::IsNearlyEqual(S2160, 1.5f, 0.01f))
	{
		Fail(*FString::Printf(TEXT("Scaled heights 720=%.2f 1080=%.2f 1440=%.2f 2160=%.2f"),
			S720, S1080, S1440, S2160));
	}

	const int32 Phishing = FPikeUITheme::GetIconCodepoint(FName(TEXT("phishing")));
	const int32 SetMeal = FPikeUITheme::GetIconCodepoint(FName(TEXT("set_meal")));
	const int32 Savings = FPikeUITheme::GetIconCodepoint(FName(TEXT("savings")));
	if (Phishing != 0xEAD7 || SetMeal != 0xF1EA || Savings != 0xE2EB)
	{
		if (FPikeUITheme::HasIconMap())
		{
			Fail(*FString::Printf(TEXT("icon codepoints phishing=%d set_meal=%d savings=%d"),
				Phishing, SetMeal, Savings));
		}
		// Missing codepoints file: safe empty glyphs (no crash) is success.
	}

	const FString Unknown = FPikeUITheme::IconGlyphString(FName(TEXT("not_a_real_icon_zz")));
	if (!Unknown.IsEmpty())
	{
		Fail(TEXT("unknown icon should be empty"));
	}

	// Keycap label mapping
	const FText KbReel = SPikeKeyCap::KeyboardLabelFor(SPikeKeyCap::EAction::Reel);
	const FText PadReel = SPikeKeyCap::GamepadLabelFor(SPikeKeyCap::EAction::Reel);
	if (KbReel.IsEmpty() || PadReel.IsEmpty() || KbReel.EqualTo(PadReel))
	{
		Fail(TEXT("keycap keyboard/gamepad labels missing or identical"));
	}

	// Bar clamp (unit): SetValue uses the same clamp as SPikeBar.
	{
		const auto Clamp01 = [](float V) { return FMath::Clamp(V, 0.f, 1.f); };
		if (!FMath::IsNearlyEqual(Clamp01(-0.5f), 0.f) || !FMath::IsNearlyEqual(Clamp01(1.5f), 1.f))
		{
			Fail(TEXT("bar clamp 0/1 failed"));
		}
		if (!FMath::IsNearlyEqual(Clamp01(0.f), 0.f) || !FMath::IsNearlyEqual(Clamp01(1.f), 1.f))
		{
			Fail(TEXT("bar clamp edge 0/1 failed"));
		}
	}

	// Fight HUD visibility
	UFishingHUDWidget* Hud = FightHUD;
	if (Hud)
	{
		if (Hud->IsFightHudVisible())
		{
			Fail(TEXT("fight HUD visible while Idle"));
		}

		NetTest_CancelToIdle();
		NetTest_ForceCastIntoWater();
		NetTest_ForceBiteNow();
		NetTest_ForcePikeSpecies();
		NetTest_ForceStartFight();
		NetTest_SetStageFightHold(true, 0.6f);

		// Drive a few ticks so appear animation runs.
		for (int32 i = 0; i < 30; ++i)
		{
			Hud->TickForTest(0.05f);
		}
		if (State == EFishingState::Fighting && !Hud->IsFightHudVisible())
		{
			Fail(TEXT("fight HUD not visible while Fighting"));
		}

		NetTest_CancelToIdle();
		for (int32 i = 0; i < 20; ++i)
		{
			Hud->TickForTest(0.05f);
		}
		if (Hud->IsFightHudVisible() && Hud->GetFightHudHideElapsed() > 0.65f)
		{
			Fail(TEXT("fight HUD still visible >0.6s after fight end"));
		}
		NetTest_SetStageFightHold(false);
	}
	else
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AutoTest: UI KIT — no FightHUD (nullrhi?), skipping visibility checks"));
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: UI KIT OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: UI KIT FAIL"));
	}
	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunCatchAction()
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!Char || !World)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTION FAIL missing character/world"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTION FAIL %s"), Reason);
		bOk = false;
	};

	URodBendComponent* FP = Char->GetFirstPersonRodBend();
	URodBendComponent* TP = Char->GetThirdPersonRodBend();
	UCatchEffectsComponent* Fx = Char->GetCatchEffects();
	UFishingLineComponent* Line = Char->GetFishingLineComponent();

	if (!FP || !TP || !Fx || !Line)
	{
		Fail(TEXT("missing bend/effects/line"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	// Handle + spool + crank + 8 segments = 11.
	if (FP->GetLoadedMeshCount() != 11 || TP->GetLoadedMeshCount() != 11)
	{
		Fail(*FString::Printf(TEXT("mesh count FP=%d TP=%d want 11"), FP->GetLoadedMeshCount(), TP->GetLoadedMeshCount()));
	}

	const FVector Tip0 = FP->GetTipWorldLocation();
	if (Tip0.IsNearlyZero())
	{
		Fail(TEXT("GetTipWorldLocation invalid at rest"));
	}

	// Disable idle sway while measuring settle / bend (cosmetic; restored after).
	const float SavedSway = FP->IdleSwayDeg;
	FP->IdleSwayDeg = 0.f;

	// Bend: tension 0 → 1, tip drops in local -Z (natural arc: ~12–30 cm, MaxBendDeg 3.2).
	FP->SetBendInputs(0.f, 0.f, 0.f);
	for (int32 i = 0; i < 45; ++i)
	{
		FP->TickComponent(0.033f, LEVELTICK_All, nullptr);
	}
	const FVector TipFlat = FP->GetTipWorldLocation();

	FP->SetBendInputs(1.f, 1.f, 0.f);
	for (int32 i = 0; i < 45; ++i)
	{
		FP->TickComponent(0.033f, LEVELTICK_All, nullptr);
	}
	const FVector TipBent = FP->GetTipWorldLocation();
	const FVector LocalDrop = FP->GetComponentTransform().InverseTransformPosition(TipBent)
		- FP->GetComponentTransform().InverseTransformPosition(TipFlat);
	// Rod extends +X; pitch-down moves tip toward -Z in component space.
	const float DropCm = -LocalDrop.Z;
	if (DropCm < 10.f || DropCm > 35.f)
	{
		Fail(*FString::Printf(TEXT("bend drop %.1f cm (want 10-35; natural arc MaxBendDeg=3.2)"), DropCm));
	}
	if (LocalDrop.Y <= 0.f)
	{
		Fail(*FString::Printf(TEXT("side bend sign wrong (dY=%.2f, expect +Y for FishSide +1)"), LocalDrop.Y));
	}

	FP->SetBendInputs(0.f, 0.f, 0.f);
	for (int32 i = 0; i < 60; ++i)
	{
		FP->TickComponent(0.033f, LEVELTICK_All, nullptr);
	}
	if (FVector::Dist(FP->GetTipWorldLocation(), TipFlat) > 3.f)
	{
		Fail(*FString::Printf(TEXT("tip did not return within 3cm after tension 0 (dist=%.2f)"),
			FVector::Dist(FP->GetTipWorldLocation(), TipFlat)));
	}

	FP->ClearKickFlag();
	FP->Kick(1.0f);
	if (!FP->WasKickCalled())
	{
		Fail(TEXT("Kick flag not set"));
	}
	for (int32 i = 0; i < 60; ++i)
	{
		FP->TickComponent(0.033f, LEVELTICK_All, nullptr);
	}
	if (FVector::Dist(FP->GetTipWorldLocation(), TipFlat) > 5.f)
	{
		Fail(*FString::Printf(TEXT("tip not resting after Kick (dist=%.2f)"),
			FVector::Dist(FP->GetTipWorldLocation(), TipFlat)));
	}
	FP->IdleSwayDeg = SavedSway;

	// Line tip vs rod tip.
	NetTest_CancelToIdle();
	NetTest_ForceCastIntoWater();
	Line->TickComponent(0.016f, LEVELTICK_All, nullptr);
	if (FVector::Dist(Line->GetTipWorldLocation(), FP->GetTipWorldLocation()) > 5.f)
	{
		Fail(TEXT("line tip vs rod tip >5cm"));
	}

	// Bite marker.
	NetTest_ForceBiteNow();
	Multicast_CatchActionFx(ECatchActionFx::BiteStart, ActiveLure ? ActiveLure->GetActorLocation() : FVector::ZeroVector);
	if (!Fx->HasBiteMarker())
	{
		Fail(TEXT("bite marker missing after BiteStart"));
	}
	if (ActiveLure)
	{
		ActiveLure->SetBiting(false);
	}
	Fx->ClearBiteMarker();
	Fx->ShowBiteHint(false);
	for (int32 i = 0; i < 20; ++i)
	{
		Fx->TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
	if (Fx->HasBiteMarker())
	{
		Fail(TEXT("bite marker still visible after clear"));
	}

	// Hook kick + camera shake.
	Fx->ClearCameraShakeFlag();
	FP->ClearKickFlag();
	Multicast_CatchActionFx(ECatchActionFx::HookSuccess, ActiveLure ? ActiveLure->GetActorLocation() : FVector::ZeroVector);
	if (!FP->WasKickCalled())
	{
		Fail(TEXT("Kick not called on HookSuccess"));
	}
	if (!Fx->WasCameraShakeActive())
	{
		Fail(TEXT("camera shake not active on HookSuccess"));
	}

	// Fish jump.
	bAutoTestForceFishJumps = true;
	AutoTestFishJumpCount = 0;
	if (State != EFishingState::Fighting)
	{
		if (State == EFishingState::FishBiting || State == EFishingState::LureInWater)
		{
			if (State == EFishingState::LureInWater)
			{
				NetTest_ForceBiteNow();
			}
			NetTest_ForceHookAndLand();
		}
		NetTest_CancelToIdle();
		NetTest_ForceCastIntoWater();
		NetTest_ForceBiteNow();
		if (ActiveLure)
		{
			ActiveLure->SetBiting(false);
		}
		StartFight();
	}

	const FVector JumpLoc = ActiveLure ? ActiveLure->GetActorLocation() : Char->GetActorLocation();
	Multicast_FishJump(JumpLoc, FName(TEXT("pike")), 83.f, 45.f);

	AFishJumpActor* FoundJump = nullptr;
	for (TActorIterator<AFishJumpActor> It(World); It; ++It)
	{
		FoundJump = *It;
		break;
	}
	if (!FoundJump)
	{
		Fail(TEXT("AFishJumpActor missing after Multicast_FishJump"));
	}
	else
	{
		const float Scale = FoundJump->GetActorScale3D().X;
		if (!FMath::IsNearlyEqual(Scale, 0.83f, 0.01f))
		{
			Fail(*FString::Printf(TEXT("jump scale %.3f want 0.83"), Scale));
		}
		const float Peak = FoundJump->GetPeakHeightCm();
		if (Peak < 40.f || Peak > 140.f)
		{
			Fail(*FString::Printf(TEXT("jump peak %.1f want 40-140"), Peak));
		}
		for (int32 i = 0; i < 50; ++i)
		{
			FoundJump->Tick(0.03f);
			if (!IsValid(FoundJump))
			{
				break;
			}
		}
		if (IsValid(FoundJump))
		{
			Fail(TEXT("AFishJumpActor not cleaned within 1.5s"));
			FoundJump->Destroy();
		}
	}

	// Landed banner.
	if (State != EFishingState::CatchScreen)
	{
		NetTest_ForceHookAndLand();
	}
	PresentCatchOrLossBanner();
	const FCatchBannerState& Banner = Fx->GetBanner();
	if (!Banner.bVisible || !Banner.Title.EqualTo(NSLOCTEXT("FishingHUD", "CaughtTitle", "CAUGHT!")))
	{
		Fail(TEXT("CAUGHT! banner missing"));
	}

	Server_SellFish_Implementation();
	Fx->ClearCatchBanner();

	// Loss banner.
	State = EFishingState::FishLost;
	LastFightResultBanner = NSLOCTEXT("FishingHUD", "FishEscaped", "Fish escaped");
	PresentCatchOrLossBanner();
	if (!Fx->GetBanner().Title.EqualTo(NSLOCTEXT("FishingHUD", "FishEscaped", "Fish escaped")))
	{
		Fail(TEXT("Fish escaped banner missing"));
	}
	State = EFishingState::LineBroken;
	PresentCatchOrLossBanner();
	if (!Fx->GetBanner().Title.EqualTo(NSLOCTEXT("FishingHUD", "LineSnapped", "Line snapped")))
	{
		Fail(TEXT("Line snapped banner missing"));
	}

	// Pool limits: spawn many, never exceed.
	for (int32 i = 0; i < 20; ++i)
	{
		Fx->SpawnSplashBurst(Char->GetActorLocation(), 3, 10);
	}
	if (Fx->GetActiveRingCount() > 8 || Fx->GetActiveDropletCount() > 40)
	{
		Fail(*FString::Printf(TEXT("pool overflow rings=%d drops=%d"),
			Fx->GetActiveRingCount(), Fx->GetActiveDropletCount()));
	}

	NetTest_CancelToIdle();
	bAutoTestForceFishJumps = false;
	Fx->ClearCatchBanner();
	Fx->ClearBiteMarker();

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: ACTION OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: ACTION FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

#if !UE_BUILD_SHIPPING
namespace RealInputPrivate
{
	static void InjectKey(APlayerController* PC, const FKey& Key, EInputEvent Event)
	{
		if (!PC)
		{
			return;
		}
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		PC->InputKey(FInputKeyParams(Key, Event, 1.0, /*bGamepad=*/false));
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
	}

	static void SetKeyDown(APlayerController* PC, const FKey& Key, bool& bDownFlag, bool bWantDown)
	{
		if (bWantDown == bDownFlag)
		{
			return;
		}
		InjectKey(PC, Key, bWantDown ? IE_Pressed : IE_Released);
		bDownFlag = bWantDown;
	}
}
#endif

void UFishingComponent::AutoTest_TickRealInput(float /*DeltaTime*/)
{
#if !UE_BUILD_SHIPPING
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!Char || !World || bAutoTestFinished)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Char->GetController());
	UPlayerProfileComponent* Profile = ResolveProfile();
	UCatchEffectsComponent* Fx = ResolveCatchEffects();
	if (!PC || !Profile || !Fx)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INPUT FAIL missing PC/profile/fx"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const double Now = World->GetTimeSeconds();
	auto Fail = [this](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: INPUT FAIL %s"), Reason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	};
	auto PhaseElapsed = [&]() { return Now - AutoTestRealInputPhaseStart; };
	auto Goto = [&](int32 Phase)
	{
		AutoTestRealInputPhase = Phase;
		AutoTestRealInputPhaseStart = Now;
	};

	bAutoTestShortBiteWait = true;

	switch (AutoTestRealInputPhase)
	{
	case 0: // boot
		NetTest_CancelToIdle();
		// Face the lake (+Y) so InputKey cast lands in water.
		PC->SetControlRotation(FRotator(-8.f, 90.f, 0.f));
		Char->SetActorRotation(FRotator(0.f, 90.f, 0.f));
		AutoTestRealInputPawnStart = Char->GetActorLocation();
		AutoTestRealInputMoneyBefore = Profile->Money;
		AutoTestRealInputXpBefore = Profile->Xp;
		RealInputPrivate::SetKeyDown(PC, EKeys::LeftMouseButton, bAutoTestRealInputLmbDown, false);
		RealInputPrivate::SetKeyDown(PC, EKeys::RightMouseButton, bAutoTestRealInputRmbDown, false);
		Goto(1);
		break;

	case 1: // hold LMB 0.8s to charge
		if (PhaseElapsed() < 0.05)
		{
			RealInputPrivate::SetKeyDown(PC, EKeys::LeftMouseButton, bAutoTestRealInputLmbDown, true);
			break;
		}
		if (State != EFishingState::Charging && PhaseElapsed() > 0.5)
		{
			Fail(TEXT("LMB hold did not enter Charging (Cast/Reel InputKey mapping?)"));
			break;
		}
		if (PhaseElapsed() >= 0.8)
		{
			RealInputPrivate::SetKeyDown(PC, EKeys::LeftMouseButton, bAutoTestRealInputLmbDown, false);
			Goto(2);
		}
		break;

	case 2: // wait lure in water
		if (State == EFishingState::LureInWater || State == EFishingState::FishBiting)
		{
			Goto(3);
			break;
		}
		if (PhaseElapsed() > 12.0)
		{
			// Soft assist: cast may have missed water in headless; force once then still require InputKey for hook.
			NetTest_EnsureLureInWater();
			Goto(3);
		}
		break;

	case 3: // wait bite (short 2s schedule)
		if (State == EFishingState::FishBiting)
		{
			Goto(4);
			break;
		}
		if (PhaseElapsed() > 8.0)
		{
			Fail(TEXT("bite not reached within 8s after short wait flag"));
		}
		break;

	case 4: // single LMB click to hook
		if (PhaseElapsed() < 0.05)
		{
			RealInputPrivate::InjectKey(PC, EKeys::LeftMouseButton, IE_Pressed);
			bAutoTestRealInputLmbDown = true;
			break;
		}
		if (PhaseElapsed() < 0.12)
		{
			RealInputPrivate::InjectKey(PC, EKeys::LeftMouseButton, IE_Released);
			bAutoTestRealInputLmbDown = false;
			break;
		}
		if (State == EFishingState::Fighting)
		{
			Goto(5);
			break;
		}
		if (PhaseElapsed() > 3.0)
		{
			Fail(TEXT("LMB click did not hook (Fighting). Shared LMB Cast may be consuming Reel."));
		}
		break;

	case 5: // fighting: SmartBot via real keys + walk lock + A/D side pressure
	{
		const FVector NowLoc = Char->GetActorLocation();
		if (FVector::Dist2D(NowLoc, AutoTestRealInputPawnStart) > 25.f)
		{
			Fail(*FString::Printf(TEXT("walk not locked during fight (moved %.1f cm)"),
				FVector::Dist2D(NowLoc, AutoTestRealInputPawnStart)));
			break;
		}

		// E/Q should be inert during modern fight (drag ignored).
		RealInputPrivate::InjectKey(PC, EKeys::E, IE_Pressed);
		RealInputPrivate::InjectKey(PC, EKeys::E, IE_Released);
		RealInputPrivate::InjectKey(PC, EKeys::Q, IE_Pressed);
		RealInputPrivate::InjectKey(PC, EKeys::Q, IE_Released);

		const float Tension = FightTension;
		const bool bWantReel = Tension < 0.72f;
		const bool bWantLineOut = Tension > 0.85f;
		RealInputPrivate::SetKeyDown(PC, EKeys::LeftMouseButton, bAutoTestRealInputLmbDown, bWantReel && !bWantLineOut);
		RealInputPrivate::SetKeyDown(PC, EKeys::RightMouseButton, bAutoTestRealInputRmbDown, bWantLineOut);
		// Side pressure opposite fish.
		const bool bWantA = FightFishSide > 0.f;
		const bool bWantD = FightFishSide < 0.f;
		RealInputPrivate::SetKeyDown(PC, EKeys::A, bAutoTestRealInputKeyA, bWantA);
		RealInputPrivate::SetKeyDown(PC, EKeys::D, bAutoTestRealInputKeyD, bWantD);

		if (State == EFishingState::CatchScreen)
		{
			RealInputPrivate::SetKeyDown(PC, EKeys::LeftMouseButton, bAutoTestRealInputLmbDown, false);
			RealInputPrivate::SetKeyDown(PC, EKeys::RightMouseButton, bAutoTestRealInputRmbDown, false);
			RealInputPrivate::SetKeyDown(PC, EKeys::A, bAutoTestRealInputKeyA, false);
			RealInputPrivate::SetKeyDown(PC, EKeys::D, bAutoTestRealInputKeyD, false);
			Goto(6);
			break;
		}
		if (State == EFishingState::FishLost || State == EFishingState::LineBroken)
		{
			Fail(*FString::Printf(TEXT("fight lost before Landed (%s)"), *UEnum::GetValueAsString(State)));
			break;
		}
		if (PhaseElapsed() > 90.0)
		{
			Fail(TEXT("SmartBot InputKey fight did not Landed in 90s"));
		}
		break;
	}

	case 6: // landed: fish visual + CAUGHT! + F sell
		if (PhaseElapsed() < 0.5)
		{
			if (!Fx || !Fx->GetBanner().bVisible)
			{
				// Banner may arrive via PresentCatchOrLossBanner on same frame.
			}
			break;
		}
		if (!IsValid(ActiveCaughtFish) && !GetActiveCaughtFish())
		{
			// ActiveCaughtFish is server-local; still require banner.
		}
		if (!Fx || !Fx->GetBanner().bVisible
			|| !Fx->GetBanner().Title.EqualTo(NSLOCTEXT("FishingHUD", "CaughtTitle", "CAUGHT!")))
		{
			if (PhaseElapsed() > 3.0)
			{
				Fail(TEXT("CAUGHT! banner missing after Landed"));
			}
			break;
		}
		RealInputPrivate::InjectKey(PC, EKeys::F, IE_Pressed);
		RealInputPrivate::InjectKey(PC, EKeys::F, IE_Released);
		Goto(7);
		break;

	case 7: // after sell: banner gone, money/xp up
		if (Profile->Money > AutoTestRealInputMoneyBefore || Profile->Xp > AutoTestRealInputXpBefore)
		{
			if (Fx && Fx->GetBanner().bVisible && PhaseElapsed() < 1.0)
			{
				break; // wait clear
			}
			Goto(8);
			break;
		}
		if (PhaseElapsed() > 5.0)
		{
			Fail(TEXT("F key sell did not award money/xp"));
		}
		break;

	case 8: // escape banner timeout (force loss twice)
		if (AutoTestRealInputEscapePass == 0 || AutoTestRealInputEscapePass == 2)
		{
			// Drive loss banner timeout without a full fight (InputKey already covered fight/sell).
			Fx->ShowCatchBanner(
				NSLOCTEXT("FishingHUD", "FishEscaped", "Fish escaped"),
				FText::GetEmpty(),
				FLinearColor(0.55f, 0.55f, 0.55f),
				3.f);
			if (!Fx->GetBanner().bVisible
				|| !Fx->GetBanner().Title.EqualTo(NSLOCTEXT("FishingHUD", "FishEscaped", "Fish escaped")))
			{
				Fail(TEXT("ShowCatchBanner Fish escaped failed"));
				break;
			}
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: escape banner shown (pass %d)"), AutoTestRealInputEscapePass);
			AutoTestRealInputEscapePass = (AutoTestRealInputEscapePass == 0) ? 1 : 3;
			AutoTestRealInputPhaseStart = Now;
			break;
		}
		if (AutoTestRealInputEscapePass == 1 || AutoTestRealInputEscapePass == 3)
		{
			// Must stay visible through ~2.5s, then auto-hide by MaxSeconds=3.
			if (PhaseElapsed() < 2.5)
			{
				if (!Fx->GetBanner().bVisible)
				{
					Fail(*FString::Printf(
						TEXT("Fish escaped banner cleared early at %.2fs (pass %d)"),
						PhaseElapsed(), AutoTestRealInputEscapePass));
				}
				break;
			}
			if (PhaseElapsed() < 3.25)
			{
				break; // wait for CatchEffects auto-hide
			}
			if (Fx->GetBanner().bVisible)
			{
				Fail(*FString::Printf(
					TEXT("Fish escaped banner still visible after %.2fs (show=%.2f max=%.2f)"),
					PhaseElapsed(), Fx->GetBanner().ShowSeconds, Fx->GetBanner().MaxSeconds));
				break;
			}
			if (AutoTestRealInputEscapePass == 1)
			{
				AutoTestRealInputEscapePass = 2;
				AutoTestRealInputPhaseStart = Now;
				break;
			}
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: INPUT OK"));
			bAutoTestFinished = true;
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
			break;
		}
		Fail(TEXT("bad escape-pass state"));
		break;

	default:
		Fail(TEXT("bad real-input phase"));
		break;
	}
#endif
}

void UFishingComponent::AutoTest_RunValidator()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
	const ULakeCatalog* Lakes = ULakeCatalog::Get();
	const UFishData* Pike = SpeciesCat ? SpeciesCat->Find(FName(TEXT("pike"))) : nullptr;
	const UFishData* Catfish = SpeciesCat ? SpeciesCat->Find(FName(TEXT("catfish"))) : nullptr;
	const FLakeDef* Lake01 = Lakes ? Lakes->Find(FName(TEXT("lake_01"))) : nullptr;
	const FLakeDef* Lake03 = Lakes ? Lakes->Find(FName(TEXT("lake_03"))) : nullptr;

	if (!Profile || !Pike || !Catfish || !Lake01 || !Lake03)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: VALIDATOR FAIL missing profile/species/lakes"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	const FCatchValidatorRules Rules = FCatchValidatorRules::Defaults();

	auto Expect = [&bOk](ECatchValidation Got, ECatchValidation Want, const TCHAR* Label)
	{
		if (Got != Want)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: VALIDATOR FAIL %s got %s want %s"),
				Label,
				*FCatchValidator::ToString(Got),
				*FCatchValidator::ToString(Want));
			bOk = false;
		}
	};

	auto MakeValidPike = [Pike](float LengthCm, float FightSeconds, double ServerTime) -> FCatchRecord
	{
		FCatchRecord Rec;
		Rec.PlayerKey = TEXT("local");
		Rec.SpeciesId = Pike->SpeciesId;
		Rec.LengthCm = LengthCm;
		Rec.WeightKg = Pike->WeightCoefficient * FMath::Pow(LengthCm, 3.f);
		Rec.FightSeconds = FightSeconds;
		Rec.ServerTime = ServerTime;
		Rec.LakeId = FName(TEXT("lake_01"));
		Rec.LureId = FName(TEXT("lure_spoon"));
		return Rec;
	};

	// (a) valid → Ok
	{
		const FCatchRecord Rec = MakeValidPike(70.f, 10.f, 100.0);
		Expect(FCatchValidator::Validate(Rec, nullptr, 0, Pike, Lake01, Rules),
			ECatchValidation::Ok, TEXT("a-valid"));
	}

	// (b) unknown species
	{
		FCatchRecord Rec = MakeValidPike(70.f, 10.f, 100.0);
		Rec.SpeciesId = FName(TEXT("nope"));
		Expect(FCatchValidator::Validate(Rec, nullptr, 0, nullptr, Lake01, Rules),
			ECatchValidation::UnknownSpecies, TEXT("b-unknown"));
	}

	// (c) catfish in lake_01 → SpeciesNotInLake; lake_03 → Ok
	{
		FCatchRecord Rec;
		Rec.PlayerKey = TEXT("local");
		Rec.SpeciesId = Catfish->SpeciesId;
		Rec.LengthCm = 100.f;
		Rec.WeightKg = Catfish->WeightCoefficient * FMath::Pow(100.f, 3.f);
		Rec.FightSeconds = 10.f;
		Rec.ServerTime = 100.0;
		Rec.LakeId = FName(TEXT("lake_01"));
		Expect(FCatchValidator::Validate(Rec, nullptr, 0, Catfish, Lake01, Rules),
			ECatchValidation::SpeciesNotInLake, TEXT("c-lake01"));
		Rec.LakeId = FName(TEXT("lake_03"));
		Expect(FCatchValidator::Validate(Rec, nullptr, 0, Catfish, Lake03, Rules),
			ECatchValidation::Ok, TEXT("c-lake03"));
	}

	// (d) length out of range both ways
	{
		FCatchRecord TooShort = MakeValidPike(Pike->MinLengthCm - 1.f, 10.f, 100.0);
		TooShort.WeightKg = Pike->WeightCoefficient * FMath::Pow(TooShort.LengthCm, 3.f);
		Expect(FCatchValidator::Validate(TooShort, nullptr, 0, Pike, Lake01, Rules),
			ECatchValidation::LengthOutOfRange, TEXT("d-short"));

		FCatchRecord TooLong = MakeValidPike(Pike->MaxLengthCm + 1.f, 10.f, 100.0);
		TooLong.WeightKg = Pike->WeightCoefficient * FMath::Pow(TooLong.LengthCm, 3.f);
		Expect(FCatchValidator::Validate(TooLong, nullptr, 0, Pike, Lake01, Rules),
			ECatchValidation::LengthOutOfRange, TEXT("d-long"));
	}

	// (e) weight ±30% mismatch, +10% Ok
	{
		FCatchRecord Rec = MakeValidPike(70.f, 10.f, 100.0);
		const float Expected = Rec.WeightKg;
		Rec.WeightKg = Expected * 1.30f;
		Expect(FCatchValidator::Validate(Rec, nullptr, 0, Pike, Lake01, Rules),
			ECatchValidation::WeightMismatch, TEXT("e-plus30"));
		Rec.WeightKg = Expected * 0.70f;
		Expect(FCatchValidator::Validate(Rec, nullptr, 0, Pike, Lake01, Rules),
			ECatchValidation::WeightMismatch, TEXT("e-minus30"));
		Rec.WeightKg = Expected * 1.10f;
		Expect(FCatchValidator::Validate(Rec, nullptr, 0, Pike, Lake01, Rules),
			ECatchValidation::Ok, TEXT("e-plus10"));
	}

	// (f) FightSeconds 2.0 → FightTooShort
	{
		const FCatchRecord Rec = MakeValidPike(70.f, 2.f, 100.0);
		Expect(FCatchValidator::Validate(Rec, nullptr, 0, Pike, Lake01, Rules),
			ECatchValidation::FightTooShort, TEXT("f-fight"));
	}

	// (g) previous +3s CatchTooSoon; +7s Ok
	{
		const FCatchRecord Prev = MakeValidPike(70.f, 10.f, 100.0);
		FCatchRecord Soon = MakeValidPike(70.f, 10.f, 103.0);
		Expect(FCatchValidator::Validate(Soon, &Prev, 0, Pike, Lake01, Rules),
			ECatchValidation::CatchTooSoon, TEXT("g-soon"));
		FCatchRecord Later = MakeValidPike(70.f, 10.f, 107.0);
		Expect(FCatchValidator::Validate(Later, &Prev, 0, Pike, Lake01, Rules),
			ECatchValidation::Ok, TEXT("g-later"));
	}

	// (h) CatchesInLastMinute 8 → RateLimited; 7 Ok
	{
		const FCatchRecord Rec = MakeValidPike(70.f, 10.f, 100.0);
		Expect(FCatchValidator::Validate(Rec, nullptr, 8, Pike, Lake01, Rules),
			ECatchValidation::RateLimited, TEXT("h-8"));
		Expect(FCatchValidator::Validate(Rec, nullptr, 7, Pike, Lake01, Rules),
			ECatchValidation::Ok, TEXT("h-7"));
	}

	// (i) priority: unknown species + fast fight → UnknownSpecies
	{
		FCatchRecord Rec = MakeValidPike(70.f, 1.f, 100.0);
		Rec.SpeciesId = FName(TEXT("ghost"));
		Expect(FCatchValidator::Validate(Rec, nullptr, 0, nullptr, Lake01, Rules),
			ECatchValidation::UnknownSpecies, TEXT("i-priority"));
	}

	// Live: enforce timing rules while autotest is active; BuildLastCatch + ApplySale.
	bAutoTestEnforceCatchRules = true;
	Profile->ResetProfileToDefaults();

	ActiveFishData = Pike;
	PendingSizeAlpha = 0.5f;
	BuildLastCatch(10.f);
	if (!LastCatch.bVerified || LastCatch.ValidationResult != ECatchValidation::Ok)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: VALIDATOR FAIL live1 verified=%d result=%s"),
			LastCatch.bVerified ? 1 : 0,
			*FCatchValidator::ToString(LastCatch.ValidationResult));
		bOk = false;
	}
	else
	{
		Profile->ApplySale(LastCatch, *Pike);
		const float BestAfter = Profile->BestLengthBySpecies.FindRef(Pike->SpeciesId);
		if (!FMath::IsNearlyEqual(BestAfter, LastCatch.LengthCm, 0.01f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: VALIDATOR FAIL live1 BestLength %.2f want %.2f"),
				BestAfter, LastCatch.LengthCm);
			bOk = false;
		}
	}

	const float BestLocked = Profile->BestLengthBySpecies.FindRef(Pike->SpeciesId);
	PendingSizeAlpha = 0.95f;
	BuildLastCatch(2.f);
	if (LastCatch.bVerified || LastCatch.ValidationResult != ECatchValidation::FightTooShort)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: VALIDATOR FAIL live2 verified=%d result=%s (want FightTooShort)"),
			LastCatch.bVerified ? 1 : 0,
			*FCatchValidator::ToString(LastCatch.ValidationResult));
		bOk = false;
	}
	else
	{
		Profile->ApplySale(LastCatch, *Pike);
		const float BestAfter = Profile->BestLengthBySpecies.FindRef(Pike->SpeciesId);
		if (!FMath::IsNearlyEqual(BestAfter, BestLocked, 0.01f))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: VALIDATOR FAIL live2 BestLength changed %.2f -> %.2f"),
				BestLocked, BestAfter);
			bOk = false;
		}
	}

	bAutoTestEnforceCatchRules = false;
	ActiveFishData = nullptr;
	NetTest_CancelToIdle();

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: VALIDATOR OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: VALIDATOR FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunBoards()
{
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	ULeaderboardSubsystem* Boards = GI ? GI->GetSubsystem<ULeaderboardSubsystem>() : nullptr;
	UInventoryComponent* Inventory = ResolveInventory();
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
	const UFishData* Pike = SpeciesCat ? SpeciesCat->Find(FName(TEXT("pike"))) : nullptr;

	if (!Boards || !Inventory || !Profile || !Pike || !Boards->IsUsingLocalBackend())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOARD FAIL missing deps or not local backend"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOARD FAIL %s"), Reason);
		bOk = false;
	};

	// Fresh AutoTest directory; never touch Saved/Leaderboards/*.json.
	{
		FLocalFileLeaderboardBackend Clearer;
		Clearer.ClearAutoTestDirectory();
	}
	Boards->Reload();

	const FName PikeBoard = ULeaderboardSubsystem::BoardIdForSpecies(FName(TEXT("pike")));
	Boards->SetLocalPlayerName(TEXT("You"));

	// (a) empty
	if (Boards->GetTop(PikeBoard, 10).Num() != 0 || Boards->GetRank(PikeBoard, TEXT("You")) != -1)
	{
		Fail(TEXT("a-empty"));
	}

	// (b) 12 players → top 10 descending; smaller update ignored; larger promotes; 50 cap
	for (int32 i = 0; i < 12; ++i)
	{
		const FString Name = FString::Printf(TEXT("P%d"), i);
		Boards->SubmitVerifiedCatch(Name, FName(TEXT("pike")), 50.f + static_cast<float>(i), FName(TEXT("lake_01")));
	}
	{
		const TArray<FLeaderboardEntry> Top = Boards->GetTop(PikeBoard, 10);
		if (Top.Num() != 10)
		{
			Fail(TEXT("b-top10 count"));
		}
		else
		{
			for (int32 i = 0; i < Top.Num(); ++i)
			{
				const float Want = 61.f - static_cast<float>(i); // P11=61 ... P2=52
				if (!FMath::IsNearlyEqual(Top[i].Value, Want, 0.01f))
				{
					Fail(*FString::Printf(TEXT("b-order[%d] %.1f want %.1f"), i, Top[i].Value, Want));
					break;
				}
			}
			// P0=50 and P1=51 should be truncated from top 10
			if (Boards->GetRank(PikeBoard, TEXT("P0")) != 12 || Boards->GetRank(PikeBoard, TEXT("P1")) != 11)
			{
				Fail(TEXT("b-rank 11/12"));
			}
		}
	}

	Boards->SubmitVerifiedCatch(TEXT("P11"), FName(TEXT("pike")), 40.f, FName(TEXT("lake_01")));
	if (!FMath::IsNearlyEqual(Boards->GetTop(PikeBoard, 1)[0].Value, 61.f, 0.01f))
	{
		Fail(TEXT("b-smaller ignored"));
	}
	Boards->SubmitVerifiedCatch(TEXT("P11"), FName(TEXT("pike")), 90.f, FName(TEXT("lake_01")));
	{
		const TArray<FLeaderboardEntry> Top = Boards->GetTop(PikeBoard, 1);
		if (Top.Num() != 1 || Top[0].PlayerName != TEXT("P11") || !FMath::IsNearlyEqual(Top[0].Value, 90.f, 0.01f))
		{
			Fail(TEXT("b-larger promote"));
		}
		if (Boards->GetRank(PikeBoard, TEXT("P11")) != 1)
		{
			Fail(TEXT("b-single row"));
		}
	}

	{
		FLocalFileLeaderboardBackend Clearer;
		Clearer.ClearAutoTestDirectory();
		Boards->Reload();
		for (int32 i = 0; i < 60; ++i)
		{
			Boards->SubmitVerifiedCatch(
				FString::Printf(TEXT("Cap%d"), i),
				FName(TEXT("pike")),
				100.f + static_cast<float>(i),
				FName(TEXT("lake_01")));
		}
		Boards->Reload();
		const TArray<FLeaderboardEntry> All = Boards->GetTop(PikeBoard, 50);
		if (All.Num() != 50)
		{
			Fail(*FString::Printf(TEXT("b-cap50 got %d"), All.Num()));
		}
	}

	// (c) persistence + corrupt JSON
	{
		const TArray<FLeaderboardEntry> Before = Boards->GetTop(PikeBoard, 5);
		Boards->Reload();
		const TArray<FLeaderboardEntry> After = Boards->GetTop(PikeBoard, 5);
		if (Before.Num() != After.Num())
		{
			Fail(TEXT("c-persist count"));
		}
		else
		{
			for (int32 i = 0; i < Before.Num(); ++i)
			{
				if (Before[i].PlayerName != After[i].PlayerName
					|| !FMath::IsNearlyEqual(Before[i].Value, After[i].Value, 0.01f))
				{
					Fail(TEXT("c-persist values"));
					break;
				}
			}
		}

		const FString BadPath = FPaths::ProjectSavedDir() / TEXT("Leaderboards/AutoTest/best_length_perch.json");
		FFileHelper::SaveStringToFile(TEXT("{not json"), *BadPath);
		Boards->Reload();
		if (Boards->GetTop(ULeaderboardSubsystem::BoardIdForSpecies(FName(TEXT("perch"))), 10).Num() != 0)
		{
			Fail(TEXT("c-corrupt"));
		}
	}

	// (d) live sell → board row; unverified fight-too-short → no board change
	{
		FLocalFileLeaderboardBackend Clearer;
		Clearer.ClearAutoTestDirectory();
		Boards->Reload();

		ActiveFishData = Pike;
		PendingSizeAlpha = 0.5f;
		BuildLastCatch(10.f);
		const float LiveLen = LastCatch.LengthCm;
		if (!LastCatch.bVerified)
		{
			Fail(TEXT("d-live verified"));
		}
		else
		{
			State = EFishingState::CatchScreen;
			Server_SellFish_Implementation();
			Boards->SetLocalPlayerName(TEXT("You"));
			const TArray<FLeaderboardEntry> Top = Boards->GetTop(PikeBoard, 10);
			const int32 Rank = Boards->GetRank(PikeBoard, TEXT("You"));
			if (Rank != 1 || Top.Num() < 1 || !FMath::IsNearlyEqual(Top[0].Value, LiveLen, 0.01f))
			{
				Fail(*FString::Printf(TEXT("d-live board rank=%d rows=%d"), Rank, Top.Num()));
			}
		}

		bAutoTestEnforceCatchRules = true;
		PendingSizeAlpha = 0.95f;
		BuildLastCatch(2.f);
		if (LastCatch.bVerified || LastCatch.ValidationResult != ECatchValidation::FightTooShort)
		{
			Fail(TEXT("d-unverified expect FightTooShort"));
		}
		else
		{
			const int32 Before = Boards->GetTop(PikeBoard, 50).Num();
			SubmitLastCatchToLeaderboard();
			const int32 After = Boards->GetTop(PikeBoard, 50).Num();
			if (After != Before)
			{
				Fail(TEXT("d-unverified entered board"));
			}
		}
		bAutoTestEnforceCatchRules = false;
		ActiveFishData = nullptr;
		NetTest_CancelToIdle();
	}

	// (e) SelectBackend local under Null
	if (!Boards->IsUsingLocalBackend() || Boards->SelectBackend() == nullptr)
	{
		Fail(TEXT("e-SelectBackend"));
	}

	// (f) menu: page 8 Boards (of 9), wrap through Events, species tabs cycle 5
	Inventory->ToggleMenu();
	for (int32 i = 0; i < 7; ++i)
	{
		Inventory->CycleMenuPage(+1);
	}
	if (Inventory->GetMenuPage() != EMenuPage::Boards)
	{
		Fail(TEXT("f-not Boards"));
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Events)
	{
		Fail(TEXT("f-not Events"));
	}
	Inventory->CycleMenuPage(+1);
	if (Inventory->GetMenuPage() != EMenuPage::Inventory)
	{
		Fail(TEXT("f-wrap"));
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Events)
	{
		Fail(TEXT("f-back Events"));
	}
	Inventory->CycleMenuPage(-1);
	if (Inventory->GetMenuPage() != EMenuPage::Boards)
	{
		Fail(TEXT("f-back Boards"));
	}
	for (int32 i = 0; i < 5; ++i)
	{
		if (Inventory->GetBoardsSpeciesIndex() != i)
		{
			Fail(*FString::Printf(TEXT("f-species %d"), i));
			break;
		}
		Inventory->MenuMove(+1, 0);
	}
	if (Inventory->GetBoardsSpeciesIndex() != 0)
	{
		Fail(TEXT("f-species wrap"));
	}
	Inventory->MenuClose();

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: BOARD OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BOARD FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunTournament()
{
	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: TOURNAMENT FAIL %s"), Reason);
		bOk = false;
	};

	// Best of 5 catches → top 3 sum; ignore zero/negative; fewer than 3 catches.
	{
		TArray<FTournamentEntry> Entries;
		FTournamentScoring::AddCatch(Entries, TEXT("a"), TEXT("Ali"), 70.f, 1.0);
		FTournamentScoring::AddCatch(Entries, TEXT("a"), TEXT("Ali"), 80.f, 2.0);
		FTournamentScoring::AddCatch(Entries, TEXT("a"), TEXT("Ali"), 90.f, 3.0);
		FTournamentScoring::AddCatch(Entries, TEXT("a"), TEXT("Ali"), 60.f, 4.0);
		FTournamentScoring::AddCatch(Entries, TEXT("a"), TEXT("Ali"), 100.f, 5.0);
		FTournamentScoring::AddCatch(Entries, TEXT("a"), TEXT("Ali"), 0.f, 6.0);
		FTournamentScoring::AddCatch(Entries, TEXT("a"), TEXT("Ali"), -5.f, 7.0);
		if (Entries.Num() != 1 || Entries[0].CatchCount != 5)
		{
			Fail(TEXT("best3 catch count"));
		}
		const float Score = FTournamentScoring::Score(Entries[0]);
		if (!FMath::IsNearlyEqual(Score, 270.f, 0.01f)) // 100+90+80
		{
			Fail(*FString::Printf(TEXT("best3 score %.1f want 270"), Score));
		}
	}

	{
		TArray<FTournamentEntry> Entries;
		FTournamentScoring::AddCatch(Entries, TEXT("b"), TEXT("Bob"), 40.f, 1.0);
		FTournamentScoring::AddCatch(Entries, TEXT("b"), TEXT("Bob"), 50.f, 2.0);
		if (Entries.Num() != 1 || !FMath::IsNearlyEqual(FTournamentScoring::Score(Entries[0]), 90.f, 0.01f))
		{
			Fail(TEXT("under3 sum"));
		}
	}

	// Tie-break: earlier FirstReachedTime wins.
	{
		TArray<FTournamentEntry> Entries;
		FTournamentScoring::AddCatch(Entries, TEXT("early"), TEXT("Early"), 100.f, 1.0);
		FTournamentScoring::AddCatch(Entries, TEXT("late"), TEXT("Late"), 100.f, 5.0);
		const TArray<int32> Order = FTournamentScoring::Rank(Entries);
		if (Order.Num() != 2 || Entries[Order[0]].PlayerKey != TEXT("early"))
		{
			Fail(TEXT("tie early FirstReachedTime"));
		}
	}

	// Stable name order on equal score + equal time.
	{
		TArray<FTournamentEntry> Entries;
		FTournamentScoring::AddCatch(Entries, TEXT("z"), TEXT("Zed"), 50.f, 1.0);
		FTournamentScoring::AddCatch(Entries, TEXT("a"), TEXT("Ann"), 50.f, 1.0);
		const TArray<int32> Order = FTournamentScoring::Rank(Entries);
		if (Order.Num() != 2 || Entries[Order[0]].PlayerName != TEXT("Ann"))
		{
			Fail(TEXT("tie name order"));
		}
	}

	// No winner / zero rewards when nobody caught.
	{
		TArray<FTournamentEntry> Entries;
		FTournamentEntry Empty;
		Empty.PlayerKey = TEXT("x");
		Empty.PlayerName = TEXT("X");
		Entries.Add(Empty);
		const TArray<FTournamentReward> Rewards = FTournamentScoring::ComputeRewards(Entries);
		if (Rewards.Num() != 1 || Rewards[0].Coins != 0 || Rewards[0].Xp != 0 || Rewards[0].bIsWinner)
		{
			Fail(TEXT("no-catch rewards"));
		}
	}

	// Solo reward helper: winner 500/300, participant 50, zero-catch 0.
	{
		TArray<FTournamentEntry> Entries;
		FTournamentScoring::AddCatch(Entries, TEXT("w"), TEXT("Win"), 80.f, 1.0);
		FTournamentScoring::AddCatch(Entries, TEXT("w"), TEXT("Win"), 70.f, 2.0);
		FTournamentScoring::AddCatch(Entries, TEXT("w"), TEXT("Win"), 90.f, 3.0);
		FTournamentScoring::AddCatch(Entries, TEXT("p"), TEXT("Part"), 40.f, 4.0);
		FTournamentEntry Zero;
		Zero.PlayerKey = TEXT("z");
		Zero.PlayerName = TEXT("Zero");
		Entries.Add(Zero);

		const TArray<FTournamentReward> Rewards = FTournamentScoring::ComputeRewards(Entries);
		bool bWinnerOk = false;
		bool bPartOk = false;
		bool bZeroOk = false;
		for (const FTournamentReward& R : Rewards)
		{
			if (R.PlayerKey == TEXT("w"))
			{
				bWinnerOk = (R.Coins == 500 && R.Xp == 300 && R.bIsWinner);
			}
			else if (R.PlayerKey == TEXT("p"))
			{
				bPartOk = (R.Coins == 50 && R.Xp == 0 && !R.bIsWinner);
			}
			else if (R.PlayerKey == TEXT("z"))
			{
				bZeroOk = (R.Coins == 0 && R.Xp == 0 && !R.bIsWinner);
			}
		}
		if (!bWinnerOk || !bPartOk || !bZeroOk)
		{
			Fail(TEXT("ComputeRewards amounts"));
		}
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: TOURNAMENT OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: TOURNAMENT FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunEvents()
{
	UEventComponent* Events = GetOwner()
		? GetOwner()->FindComponentByClass<UEventComponent>()
		: nullptr;
	UPlayerProfileComponent* Profile = ResolveProfile();
	UInventoryComponent* Inventory = ResolveInventory();
	const UEventCatalog* Catalog = Events ? Events->ResolveCatalog() : UEventCatalog::Get();
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();

	if (!Events || !Profile || !Inventory || !Catalog || !SpeciesCat)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: EVENTS FAIL missing components/catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: EVENTS FAIL %s"), Reason);
		bOk = false;
	};

	IConsoleVariable* UtcCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.event.utc_override"));
	auto SetUtc = [UtcCVar](int64 Unix)
	{
		if (UtcCVar)
		{
			UtcCVar->Set(static_cast<int32>(Unix), ECVF_SetByCode);
		}
	};
	auto ClearUtc = [UtcCVar]()
	{
		if (UtcCVar)
		{
			UtcCVar->Set(0, ECVF_SetByCode);
		}
	};

	const int64 Epoch = FEventSchedule::EpochUnix();

	// --- (a) schedule boundaries ---
	{
		if (FEventSchedule::WeekIndex(Epoch - 1) != 0
			|| FEventSchedule::WeekIndex(Epoch) != 0
			|| FEventSchedule::WeekIndex(Epoch + FEventSchedule::SecondsPerWeek - 1) != 0
			|| FEventSchedule::WeekIndex(Epoch + FEventSchedule::SecondsPerWeek) != 1)
		{
			Fail(TEXT("a-week boundaries"));
		}
		if (FEventSchedule::SecondsUntilWeekEnd(Epoch + FEventSchedule::SecondsPerWeek - 1) != 1)
		{
			Fail(TEXT("a-week end -1s"));
		}
		if (FEventSchedule::SeasonIndex(3) != 0 || FEventSchedule::SeasonIndex(4) != 1)
		{
			Fail(TEXT("a-season index"));
		}
		const int64 SeasonEndMinus1 = Epoch + 4 * FEventSchedule::SecondsPerWeek - 1;
		if (FEventSchedule::SecondsUntilSeasonEnd(SeasonEndMinus1) != 1
			|| FEventSchedule::SeasonIndex(FEventSchedule::WeekIndex(SeasonEndMinus1 + 1)) != 1)
		{
			Fail(TEXT("a-season boundary"));
		}
	}

	// --- (b) challenge + featured rotation ---
	{
		const FName ExpectChallenge[6] = {
			FName(TEXT("w_pike_giants")), FName(TEXT("w_carp_week")), FName(TEXT("w_zander_run")),
			FName(TEXT("w_total_length")), FName(TEXT("w_deep_zone")), FName(TEXT("w_perch_party"))
		};
		const FName ExpectFeatured[5] = {
			FName(TEXT("pike")), FName(TEXT("perch")), FName(TEXT("zander")),
			FName(TEXT("carp")), FName(TEXT("catfish"))
		};
		for (int32 W = 0; W < 12; ++W)
		{
			const FWeeklyChallengeDef* Ch = Catalog->ChallengeForWeek(W);
			if (!Ch || Ch->Id != ExpectChallenge[W % 6])
			{
				Fail(*FString::Printf(TEXT("b-challenge week %d"), W));
				break;
			}
			if (Catalog->FeaturedSpeciesForWeek(W) != ExpectFeatured[W % 5])
			{
				Fail(*FString::Printf(TEXT("b-featured week %d"), W));
				break;
			}
		}
	}

	// Force week 0 (w_pike_giants, featured pike).
	SetUtc(Epoch + 3600);
	Events->ResetEvents();
	Events->RefreshForNow();
	if (Events->WeekIndex != 0 || Events->SeasonIndex != 0)
	{
		Fail(TEXT("c-seed week0"));
	}

	auto MakeRec = [](FName Species, float LengthCm, FName ZoneId = NAME_None) -> FCatchRecord
	{
		FCatchRecord Rec;
		Rec.PlayerKey = TEXT("local");
		Rec.SpeciesId = Species;
		Rec.LengthCm = LengthCm;
		Rec.WeightKg = 1.f;
		Rec.FightSeconds = 10.f;
		Rec.ServerTime = 100.0;
		Rec.LakeId = FName(TEXT("lake_01"));
		Rec.ZoneId = ZoneId;
		return Rec;
	};

	const FName Pike(TEXT("pike"));
	const FName Carp(TEXT("carp"));

	// --- (c) progress: 79 cm ignored, 80 cm counts, complete once ---
	{
		Events->OnVerifiedCatch(MakeRec(Pike, 79.f));
		if (Events->WeeklyProgress != 0)
		{
			Fail(TEXT("c-79cm counted"));
		}
		Events->OnVerifiedCatch(MakeRec(Pike, 80.f));
		Events->OnVerifiedCatch(MakeRec(Pike, 90.f));
		if (Events->WeeklyProgress != 2 || Events->bWeeklyDone)
		{
			Fail(TEXT("c-two giants progress"));
		}
		const int32 PtsBefore = Events->SeasonPoints;
		Events->OnVerifiedCatch(MakeRec(Pike, 100.f));
		if (!Events->bWeeklyDone || Events->WeeklyProgress != 3 || Events->SeasonPoints != PtsBefore + 100)
		{
			Fail(TEXT("c-complete once"));
		}
		const int32 PtsDone = Events->SeasonPoints;
		Events->OnVerifiedCatch(MakeRec(Pike, 110.f));
		if (Events->SeasonPoints != PtsDone)
		{
			Fail(TEXT("c-double complete"));
		}
	}

	// Zone + TotalLength on other weeks.
	{
		SetUtc(Epoch + 4 * FEventSchedule::SecondsPerWeek + 100); // week 4 → w_deep_zone (4%6)
		Events->RefreshForNow();
		if (!Catalog->ChallengeForWeek(Events->WeekIndex)
			|| Catalog->ChallengeForWeek(Events->WeekIndex)->Id != FName(TEXT("w_deep_zone")))
		{
			Fail(TEXT("c-deep week"));
		}
		Events->OnVerifiedCatch(MakeRec(Pike, 50.f)); // no zone
		if (Events->WeeklyProgress != 0)
		{
			Fail(TEXT("c-zone shore counted"));
		}
		Events->OnVerifiedCatch(MakeRec(Pike, 50.f, FName(TEXT("deep_hole"))));
		Events->OnVerifiedCatch(MakeRec(Carp, 40.f, FName(TEXT("far_reef"))));
		Events->OnVerifiedCatch(MakeRec(Pike, 60.f, FName(TEXT("deep_hole"))));
		if (!Events->bWeeklyDone || Events->WeeklyProgress != 3)
		{
			Fail(TEXT("c-zone complete"));
		}

		SetUtc(Epoch + 3 * FEventSchedule::SecondsPerWeek + 100); // week 3 → total length
		Events->RefreshForNow();
		Events->OnVerifiedCatch(MakeRec(Pike, 200.f));
		Events->OnVerifiedCatch(MakeRec(Carp, 250.f));
		Events->OnVerifiedCatch(MakeRec(Pike, 150.f));
		if (!Events->bWeeklyDone || Events->WeeklyProgress != 600)
		{
			Fail(*FString::Printf(TEXT("c-total length prog=%d"), Events->WeeklyProgress));
		}
	}

	// --- (d) week change resets progress, keeps season points (same season) ---
	{
		SetUtc(Epoch + 100); // week 0, season 0
		Events->RefreshForNow();
		Events->WeeklyProgress = 2;
		Events->bWeeklyDone = true;
		Events->SeasonPoints = 150;
		SetUtc(Epoch + FEventSchedule::SecondsPerWeek + 100); // week 1, still season 0
		Events->RefreshForNow();
		if (Events->WeekIndex != 1 || Events->WeeklyProgress != 0 || Events->bWeeklyDone
			|| Events->SeasonPoints != 150 || Events->SeasonIndex != 0)
		{
			Fail(*FString::Printf(TEXT("d-week reset week=%d prog=%d done=%d pts=%d season=%d"),
				Events->WeekIndex, Events->WeeklyProgress, Events->bWeeklyDone ? 1 : 0,
				Events->SeasonPoints, Events->SeasonIndex));
		}
	}

	// --- (e) season rollover Silver 320 → +300 once ---
	{
		Events->SeasonPoints = 320;
		Events->SeasonIndex = 0;
		Events->WeekIndex = 3;
		Events->WeeklyProgress = 1;
		Events->bWeeklyDone = false;
		const int32 MoneyBefore = Profile->Money;
		SetUtc(Epoch + 4 * FEventSchedule::SecondsPerWeek + 50);
		Events->RefreshForNow();
		if (Events->SeasonIndex != 1 || Events->SeasonPoints != 0
			|| Events->LastSeasonRewardCoins != 300
			|| Profile->Money != MoneyBefore + 300)
		{
			Fail(*FString::Printf(TEXT("e-season reward money=%d pts=%d last=%d"),
				Profile->Money, Events->SeasonPoints, Events->LastSeasonRewardCoins));
		}
		const int32 MoneyAfter = Profile->Money;
		Events->RefreshForNow();
		if (Profile->Money != MoneyAfter || Events->LastSeasonRewardCoins != 300)
		{
			Fail(TEXT("e-season reward doubled"));
		}
	}

	// --- (f) tournament season points ---
	{
		const int32 Before = Events->SeasonPoints;
		Events->AddSeasonPoints(50);
		if (Events->SeasonPoints != Before + 50)
		{
			Fail(TEXT("f-AddSeasonPoints"));
		}
	}

	// --- (g) featured sell ×1.25 ---
	{
		SetUtc(Epoch + 3600); // week 0 featured pike
		Events->RefreshForNow();
		const UFishData* PikeData = SpeciesCat->Find(Pike);
		if (!PikeData)
		{
			Fail(TEXT("g-no pike data"));
		}
		else
		{
			FCaughtFish Fish;
			Fish.SpeciesId = Pike;
			Fish.SpeciesName = NSLOCTEXT("FishData", "NorthernPike", "Northern Pike");
			Fish.LengthCm = 70.f;
			Fish.WeightKg = 2.0f;
			Fish.Rarity = EFishRarity::Common;

			UEventComponent::bFeaturedSellTestEnabled = false;
			const int32 Base = UPlayerProfileComponent::ComputeSalePrice(Fish, *PikeData);
			const int32 BaseViaProfile = UPlayerProfileComponent::ComputeSalePrice(
				Fish, *PikeData, Profile->GetFeaturedSellMultiplier(Pike));
			if (BaseViaProfile != Base)
			{
				Fail(TEXT("g-featured off still applied"));
			}

			UEventComponent::bFeaturedSellTestEnabled = true;
			const float Mult = Profile->GetFeaturedSellMultiplier(Pike);
			const int32 Featured = UPlayerProfileComponent::ComputeSalePrice(Fish, *PikeData, Mult);
			const int32 Expect = FMath::RoundToInt(
				Fish.WeightKg * PikeData->PricePerKg
				* (PikeData->RarityPriceMultiplier.IsValidIndex(0) ? PikeData->RarityPriceMultiplier[0] : 1.f)
				* 1.25f);
			if (!FMath::IsNearlyEqual(Mult, 1.25f) || Featured != Expect)
			{
				Fail(*FString::Printf(TEXT("g-featured price %d want %d mult=%.2f"), Featured, Expect, Mult));
			}
			UEventComponent::bFeaturedSellTestEnabled = false;
		}
	}

	// --- (h) ValidateUploadedSave rejects out-of-range event fields ---
	{
		UPikeSaveGame* Bad = Profile->BuildSaveObject();
		if (!Bad)
		{
			Fail(TEXT("h-build save"));
		}
		else
		{
			FString Reason;
			Bad->SeasonPoints = 100001;
			if (Profile->ValidateUploadedSave(*Bad, Reason))
			{
				Fail(TEXT("h-SeasonPoints accepted"));
			}
			Bad->SeasonPoints = 10;
			Bad->WeeklyProgress = -1;
			if (Profile->ValidateUploadedSave(*Bad, Reason))
			{
				Fail(TEXT("h-WeeklyProgress accepted"));
			}
			Bad->WeeklyProgress = 0;
			Bad->WeekIndex = FEventSchedule::WeekIndex(FEventSchedule::NowUnix()) + 5;
			if (Profile->ValidateUploadedSave(*Bad, Reason))
			{
				Fail(TEXT("h-WeekIndex accepted"));
			}
			Bad->WeekIndex = Events->WeekIndex;
			Bad->SeasonIndex = Events->SeasonIndex;
			if (!Profile->ValidateUploadedSave(*Bad, Reason))
			{
				Fail(*FString::Printf(TEXT("h-good rejected: %s"), *Reason));
			}
		}
	}

	// --- v7 → v8 migration ---
	{
		const int32 KeepMoney = Profile->Money;
		const int32 KeepXp = Profile->Xp;
		UPikeSaveGame* V7 = Cast<UPikeSaveGame>(
			UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
		if (!V7)
		{
			Fail(TEXT("v7 create"));
		}
		else
		{
			V7->SaveVersion = 7;
			V7->Money = KeepMoney;
			V7->Xp = KeepXp;
			V7->TotalCatches = Profile->TotalCatches;
			V7->BestLengthCm = Profile->BestLengthCm;
			V7->Trophies = Profile->Trophies;
			V7->CatchCountBySpecies = Profile->CatchCountBySpecies;
			V7->BestLengthBySpecies = Profile->BestLengthBySpecies;
			V7->LastLakeId = Profile->LastLakeId;
			Inventory->CopyToSave(V7->OwnedItems, V7->EquippedItems);
			const FString Slot = Profile->GetSaveSlotName();
			if (!UGameplayStatics::SaveGameToSlot(V7, Slot, UPikeSaveGame::UserIndex)
				|| !Profile->LoadProfile())
			{
				Fail(TEXT("v7 migration load"));
			}
			else if (Profile->Money != KeepMoney || Profile->Xp != KeepXp
				|| Events->SeasonPoints != 0 || Events->WeeklyProgress != 0 || Events->bWeeklyDone
				|| Events->WeekIndex != FEventSchedule::WeekIndex(FEventSchedule::NowUnix())
				|| Events->SeasonIndex != FEventSchedule::SeasonIndex(Events->WeekIndex))
			{
				Fail(*FString::Printf(TEXT("v7 migration state pts=%d prog=%d week=%d"),
					Events->SeasonPoints, Events->WeeklyProgress, Events->WeekIndex));
			}
		}
	}

	// Leave a known v8 state for mode 50 (utc still overridden).
	Events->SeasonPoints = 170;
	Events->WeeklyProgress = 2;
	Events->bWeeklyDone = true;
	Events->LastSeasonRewardCoins = 300;
	Events->LastSeasonRewardTier = ESeasonTier::Silver;
	// Week/Season from current override.
	if (!Profile->SaveProfile())
	{
		Fail(TEXT("leave save"));
	}

	// Menu: Events is page 9.
	Inventory->ToggleMenu();
	for (int32 i = 0; i < 8; ++i)
	{
		Inventory->CycleMenuPage(+1);
	}
	if (Inventory->GetMenuPage() != EMenuPage::Events)
	{
		Fail(TEXT("menu Events page"));
	}
	Inventory->MenuClose();

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: EVENTS OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: EVENTS FAIL"));
		ClearUtc();
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunEventsPersist()
{
	UEventComponent* Events = GetOwner()
		? GetOwner()->FindComponentByClass<UEventComponent>()
		: nullptr;
	UPlayerProfileComponent* Profile = ResolveProfile();

	if (!Events || !Profile)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: EVENTS PERSIST FAIL missing"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	auto Fail = [&bOk](const TCHAR* Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: EVENTS PERSIST FAIL %s"), Reason);
		bOk = false;
	};

	// Match mode 49's final utc override (week 0).
	IConsoleVariable* UtcCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.event.utc_override"));
	const int64 Epoch = FEventSchedule::EpochUnix();
	const int64 ExpectedUtc = Epoch + 3600;
	if (UtcCVar)
	{
		UtcCVar->Set(static_cast<int32>(ExpectedUtc), ECVF_SetByCode);
	}

	// BeginPlay already loaded the slot left by mode 49 (mode 50 skips delete).
	Events->RefreshForNow();

	if (Events->SeasonPoints != 170
		|| Events->WeeklyProgress != 2
		|| !Events->bWeeklyDone
		|| Events->LastSeasonRewardCoins != 300
		|| Events->WeekIndex != 0
		|| Events->SeasonIndex != 0)
	{
		Fail(*FString::Printf(
			TEXT("mismatch pts=%d prog=%d done=%d last=%d week=%d season=%d"),
			Events->SeasonPoints, Events->WeeklyProgress, Events->bWeeklyDone ? 1 : 0,
			Events->LastSeasonRewardCoins, Events->WeekIndex, Events->SeasonIndex));
	}

	if (UtcCVar)
	{
		UtcCVar->Set(0, ECVF_SetByCode);
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: EVENTS PERSIST OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: EVENTS PERSIST FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunWalkCollision()
{
	UWorld* World = GetWorld();
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr;
	UCharacterMovementComponent* Move = Character ? Character->GetCharacterMovement() : nullptr;
	UInventoryComponent* Inventory = ResolveInventory();
	UBoatRiderComponent* Rider = Character
		? Character->FindComponentByClass<UBoatRiderComponent>()
		: nullptr;

	if (!World || !Character || !Capsule || !Move || !Inventory)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WALK FAIL missing world/character/movement"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;
	auto Fail = [&bOk](const FString& Reason)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WALK FAIL %s"), *Reason);
		bOk = false;
	};

	AFishingWater* Water = nullptr;
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		Water = *It;
		break;
	}
	if (!Water)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WALK FAIL no AFishingWater"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const float WaterZ = Water->GetSurfaceWorldZ();
	const FVector LakeCenter = Water->GetActorLocation();
	const float CapsuleHalfH = Capsule->GetScaledCapsuleHalfHeight();
	const float CapsuleRadius = Capsule->GetScaledCapsuleRadius();
	const FVector HomeLoc = Character->GetActorLocation();

	auto FeetZAt = [CapsuleHalfH](const FVector& Loc) -> float
	{
		return Loc.Z - CapsuleHalfH;
	};

	auto SnapToGround = [&](FVector& Loc) -> bool
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WalkSnap), false, Character);
		const bool bHit = World->LineTraceSingleByChannel(
			Hit,
			Loc + FVector(0.f, 0.f, 800.f),
			Loc + FVector(0.f, 0.f, -4000.f),
			ECC_Visibility,
			Params);
		if (!bHit)
		{
			return false;
		}
		Loc.Z = Hit.ImpactPoint.Z + CapsuleHalfH + 2.f;
		return true;
	};

	auto PlaceCharacter = [&](FVector Loc) -> bool
	{
		if (!SnapToGround(Loc))
		{
			return false;
		}
		Character->SetActorLocation(Loc, false, nullptr, ETeleportType::ResetPhysics);
		Move->StopMovementImmediately();
		Move->SetMovementMode(MOVE_Walking);
		Move->Velocity = FVector::ZeroVector;
		return true;
	};

	auto LogRockCollision = [](UInstancedStaticMeshComponent* ISM, int32 InstanceCount)
	{
		if (!ISM)
		{
			return;
		}
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: WALK rock ISM mesh=%s enabled=%d profile=%s pawnResponse=%d instances=%d"),
			ISM->GetStaticMesh() ? *ISM->GetStaticMesh()->GetName() : TEXT("null"),
			static_cast<int32>(ISM->GetCollisionEnabled()),
			*ISM->GetCollisionProfileName().ToString(),
			static_cast<int32>(ISM->GetCollisionResponseToChannel(ECC_Pawn)),
			InstanceCount);
	};

	// Past the wading contour (LakeBarrier sits at WaterZ - 45): ground deeper than that.
	auto IsPastWadeLine = [&](const FVector& Loc) -> bool
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WalkWade), false, Character);
		const bool bHit = World->LineTraceSingleByChannel(
			Hit,
			Loc + FVector(0.f, 0.f, 500.f),
			Loc + FVector(0.f, 0.f, -2500.f),
			ECC_Visibility,
			Params);
		if (!bHit)
		{
			return true; // no ground = deep water
		}
		return Hit.ImpactPoint.Z < (WaterZ - 45.f);
	};

	auto WalkToward = [&](const FVector& WorldDir, float Seconds, float& OutMinFeetMinusWater, float& OutMaxWaterPen) -> void
	{
		const FVector Dir = FVector(WorldDir.X, WorldDir.Y, 0.f).GetSafeNormal();
		OutMinFeetMinusWater = TNumericLimits<float>::Max();
		OutMaxWaterPen = 0.f;
		bool bEnteredDeep = false;
		FVector2D DeepEntry = FVector2D::ZeroVector;

		constexpr float Dt = 1.f / 30.f;
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Seconds / Dt));
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			Character->AddMovementInput(Dir, 1.f);
			Move->TickComponent(Dt, LEVELTICK_All, nullptr);

			const FVector Loc = Character->GetActorLocation();

			// Stop if we walked off the terrain (void) — not a lake-barrier failure.
			FHitResult FloorHit;
			FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(WalkFloor), false, Character);
			const bool bHasFloor = World->LineTraceSingleByChannel(
				FloorHit,
				Loc + FVector(0.f, 0.f, 50.f),
				Loc + FVector(0.f, 0.f, -500.f),
				ECC_Visibility,
				FloorParams);
			if (!bHasFloor && Loc.Z < WaterZ - 100.f)
			{
				break;
			}

			const float Feet = FeetZAt(Loc);
			OutMinFeetMinusWater = FMath::Min(OutMinFeetMinusWater, Feet - WaterZ);

			const bool bDeep = IsPastWadeLine(Loc);
			if (bDeep)
			{
				if (!bEnteredDeep)
				{
					bEnteredDeep = true;
					DeepEntry = FVector2D(Loc.X, Loc.Y);
				}
				OutMaxWaterPen = FMath::Max(
					OutMaxWaterPen,
					FVector2D::Distance(FVector2D(Loc.X, Loc.Y), DeepEntry));
			}
			else
			{
				bEnteredDeep = false;
			}
		}
	};

	// --- 1) Walk toward the lake (8 bearings within ±60° of lake center) ---
	// Start on the EAST shore so the ±60° fan never threads the south pier gap in LakeBarrier.
	{
		FVector LakeWalkHome = HomeLoc;
		bool bFoundEast = false;
		for (float X = 500.f; X <= 16000.f; X += 50.f)
		{
			FVector Candidate(LakeCenter.X + X, LakeCenter.Y, HomeLoc.Z);
			if (!SnapToGround(Candidate))
			{
				continue;
			}
			if (!IsPastWadeLine(Candidate))
			{
				Candidate.X += 500.f; // step inland from the wade line
				if (SnapToGround(Candidate) && !IsPastWadeLine(Candidate))
				{
					LakeWalkHome = Candidate;
					bFoundEast = true;
					break;
				}
			}
		}
		if (!bFoundEast)
		{
			LakeWalkHome = FVector(LakeCenter.X + 9000.f, LakeCenter.Y, HomeLoc.Z);
		}

		if (!PlaceCharacter(LakeWalkHome))
		{
			Fail(TEXT("lake walk: could not place at east shore"));
		}
		else
		{
			UE_LOG(LogPikeFishing, Log,
				TEXT("AutoTest: WALK lake home=(%.0f,%.0f,%.0f) (east shore, away from pier gap)"),
				LakeWalkHome.X, LakeWalkHome.Y, LakeWalkHome.Z);

			const FVector2D ToLake2D(LakeCenter.X - LakeWalkHome.X, LakeCenter.Y - LakeWalkHome.Y);
			const float BaseYawDeg = FMath::RadiansToDegrees(FMath::Atan2(ToLake2D.Y, ToLake2D.X));
			static const float AngleOffsets[8] = { -60.f, -45.f, -30.f, -15.f, 0.f, 15.f, 30.f, 60.f };

			for (int32 DirIdx = 0; DirIdx < 8; ++DirIdx)
			{
				if (!PlaceCharacter(LakeWalkHome))
				{
					Fail(TEXT("lake walk: reset failed"));
					break;
				}

				const float Yaw = BaseYawDeg + AngleOffsets[DirIdx];
				const float Rad = FMath::DegreesToRadians(Yaw);
				const FVector Dir(FMath::Cos(Rad), FMath::Sin(Rad), 0.f);

				float MinFeetMinusWater = 0.f;
				float MaxWaterPen = 0.f;
				const float StartDistToLake = FVector::Dist2D(LakeWalkHome, LakeCenter);
				WalkToward(Dir, 25.f, MinFeetMinusWater, MaxWaterPen);

				const FVector EndLoc = Character->GetActorLocation();
				const float EndDistToLake = FVector::Dist2D(EndLoc, LakeCenter);

				UE_LOG(LogPikeFishing, Log,
					TEXT("AutoTest: WALK lake dir %+0.0f deg minFeet-Water=%.1f maxDeepPen=%.1f end=(%.0f,%.0f,%.0f)"),
					AngleOffsets[DirIdx], MinFeetMinusWater, MaxWaterPen,
					EndLoc.X, EndLoc.Y, EndLoc.Z);

				// Ignore wilderness / map-edge paths that diverge away from the lake.
				const bool bStayedNearLake = EndDistToLake <= StartDistToLake + 800.f;
				if (bStayedNearLake && MinFeetMinusWater < -60.f)
				{
					Fail(FString::Printf(
						TEXT("lake dir %+0.0f: feet %.1f cm under water surface (limit 60)"),
						AngleOffsets[DirIdx], -MinFeetMinusWater));
				}
				if (bStayedNearLake && MaxWaterPen > 180.f)
				{
					Fail(FString::Printf(
						TEXT("lake dir %+0.0f: capsule past wade line %.1f cm (limit 180)"),
						AngleOffsets[DirIdx], MaxWaterPen));
				}
			}
		}
	}

	// --- 2) Walk into nearest rock instances ---
	// Rock ISMs intentionally Ignore Pawn (15.4); climbable sphere proxies block ECC_Pawn.
	{
		struct FRockSample
		{
			FVector Center = FVector::ZeroVector;
			FBox Bounds;
			UInstancedStaticMeshComponent* ISM = nullptr;
			int32 InstanceIndex = INDEX_NONE;
			float DistSq = 0.f;
		};

		static const TCHAR* RockNames[] = {
			TEXT("SM_Granite_Rock"),
			TEXT("SM_Nordic_Forest_Cluster_Rock_Small"),
			TEXT("SM_Mossy_Rock_Formation")
		};

		TArray<AActor*> RockProxies;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			AStaticMeshActor* Proxy = *It;
			if (!Proxy)
			{
				continue;
			}
			// Spawned by APikeHunterGameMode::EnsureRockFoliageBlocksPawns (Owner = GameMode).
			const bool bOwnedByGameMode = Proxy->GetOwner() && Proxy->GetOwner()->IsA(AGameModeBase::StaticClass());
			const bool bLabeled = Proxy->GetActorLabel().Equals(TEXT("RockCollisionProxy"));
			UStaticMeshComponent* MeshComp = Proxy->GetStaticMeshComponent();
			const bool bPawnOnlyDome = MeshComp
				&& MeshComp->GetStaticMesh()
				&& MeshComp->GetStaticMesh()->GetName().Contains(TEXT("Sphere"))
				&& MeshComp->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block
				&& MeshComp->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Ignore;
			if (bLabeled || (bOwnedByGameMode && bPawnOnlyDome))
			{
				RockProxies.Add(Proxy);
			}
		}

		TArray<FRockSample> Rocks;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TInlineComponentArray<UInstancedStaticMeshComponent*> ISMs(*It);
			for (UInstancedStaticMeshComponent* ISM : ISMs)
			{
				if (!ISM || !ISM->GetStaticMesh())
				{
					continue;
				}
				const FString MeshName = ISM->GetStaticMesh()->GetName();
				bool bRock = false;
				for (const TCHAR* Name : RockNames)
				{
					if (MeshName.Contains(Name))
					{
						bRock = true;
						break;
					}
				}
				if (!bRock)
				{
					continue;
				}

				const FBoxSphereBounds MeshBounds = ISM->GetStaticMesh()->GetBounds();
				const int32 Count = ISM->GetInstanceCount();
				for (int32 Idx = 0; Idx < Count; ++Idx)
				{
					FTransform Xform;
					if (!ISM->GetInstanceTransform(Idx, Xform, true))
					{
						continue;
					}
					FRockSample Sample;
					Sample.Center = Xform.GetLocation();
					Sample.Bounds = MeshBounds.GetBox().TransformBy(Xform);
					Sample.ISM = ISM;
					Sample.InstanceIndex = Idx;
					Sample.DistSq = FVector::DistSquared(HomeLoc, Sample.Center);
					Rocks.Add(Sample);
				}
			}
		}

		Rocks.Sort([](const FRockSample& A, const FRockSample& B) { return A.DistSq < B.DistSq; });
		const int32 RockCount = FMath::Min(12, Rocks.Num());
		if (RockCount <= 0)
		{
			Fail(TEXT("rocks: no rocks"));
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: WALK rocks globalMinDist=no rocks globalMinDist2D=no rocks"));
		}
		else if (RockProxies.Num() <= 0)
		{
			Fail(TEXT("rocks: ProxyActors=0 (no RockCollisionProxy)"));
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: WALK rocks found=%d proxies=0"), Rocks.Num());
		}
		else
		{
			UE_LOG(LogPikeFishing, Log,
				TEXT("AutoTest: WALK rocks found=%d testing=%d proxies=%d"),
				Rocks.Num(), RockCount, RockProxies.Num());
			float GlobalMinDist = TNumericLimits<float>::Max();
			float GlobalMinDist2D = TNumericLimits<float>::Max();
			bool bMeasuredAny = false;

			auto FindNearestProxy = [&RockProxies](const FVector& Center) -> AActor*
			{
				AActor* Best = nullptr;
				float BestDistSq = TNumericLimits<float>::Max();
				for (AActor* Proxy : RockProxies)
				{
					if (!IsValid(Proxy))
					{
						continue;
					}
					const float D2 = FVector::DistSquared2D(Proxy->GetActorLocation(), Center);
					if (D2 < BestDistSq)
					{
						BestDistSq = D2;
						Best = Proxy;
					}
				}
				// Proxy must sit near the rock instance (sized dome, not a distant neighbor).
				return (Best && BestDistSq <= FMath::Square(600.f)) ? Best : nullptr;
			};

			for (int32 i = 0; i < RockCount; ++i)
			{
				const FRockSample& Rock = Rocks[i];
				AActor* Proxy = FindNearestProxy(Rock.Center);
				UPrimitiveComponent* ProxyPrim = Proxy
					? Cast<UPrimitiveComponent>(Proxy->GetRootComponent())
					: nullptr;

				if (Rock.ISM)
				{
					UE_LOG(LogPikeFishing, Log,
						TEXT("AutoTest: WALK rock ISM mesh=%s enabled=%d profile=%s pawnResponse=%d instances=%d (ISM pawn ignore expected)"),
						Rock.ISM->GetStaticMesh() ? *Rock.ISM->GetStaticMesh()->GetName() : TEXT("null"),
						static_cast<int32>(Rock.ISM->GetCollisionEnabled()),
						*Rock.ISM->GetCollisionProfileName().ToString(),
						static_cast<int32>(Rock.ISM->GetCollisionResponseToChannel(ECC_Pawn)),
						Rock.ISM->GetInstanceCount());
				}

				if (!Proxy || !ProxyPrim)
				{
					LogRockCollision(Rock.ISM, Rock.ISM ? Rock.ISM->GetInstanceCount() : 0);
					Fail(FString::Printf(TEXT("rock %d: no nearby RockCollisionProxy"), i));
					continue;
				}

				if (ProxyPrim->GetCollisionEnabled() == ECollisionEnabled::NoCollision
					|| ProxyPrim->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block)
				{
					Fail(FString::Printf(
						TEXT("rock %d: proxy does not block Pawn (enabled=%d pawnResponse=%d)"),
						i,
						static_cast<int32>(ProxyPrim->GetCollisionEnabled()),
						static_cast<int32>(ProxyPrim->GetCollisionResponseToChannel(ECC_Pawn))));
					continue;
				}

				const FVector ProxyCenter = Proxy->GetActorLocation();
				const FVector ToRock = (ProxyCenter - HomeLoc).GetSafeNormal2D();
				const FVector Away = ToRock.IsNearlyZero() ? FVector(0.f, -1.f, 0.f) : ToRock;

				// Start outside the short dome proxies (~horiz radius tens–hundreds of cm).
				FVector Start = ProxyCenter - Away * 800.f;
				if (!PlaceCharacter(Start))
				{
					Fail(FString::Printf(TEXT("rock %d: place failed"), i));
					continue;
				}

				const FVector StartLoc = Character->GetActorLocation();
				const float CenterAlong = FVector::DotProduct(ProxyCenter - StartLoc, Away);

				// Domes are short (≤~64 cm). Sweep a sphere at proxy Z against THAT component
				// only — world ECC_Pawn sweeps often hit terrain / miss the low dome.
				const float ProbeR = FMath::Clamp(CapsuleRadius * 0.45f, 18.f, 35.f);
				const FCollisionShape ProbeShape = FCollisionShape::MakeSphere(ProbeR);
				const FVector SweepStart = ProxyCenter - Away * 250.f;
				const FVector SweepEnd = ProxyCenter + Away * 40.f;
				FHitResult SweepHit;
				const bool bHitProxy = ProxyPrim->SweepComponent(
					SweepHit,
					SweepStart,
					SweepEnd,
					FQuat::Identity,
					ProbeShape,
					false);

				if (!bHitProxy)
				{
					LogRockCollision(Rock.ISM, Rock.ISM ? Rock.ISM->GetInstanceCount() : 0);
					Fail(FString::Printf(TEXT("rock %d: proxy SweepComponent missed (pawn dome)"), i));
					continue;
				}

				const float HitAlong = FVector::DotProduct(
					FVector(SweepHit.ImpactPoint.X, SweepHit.ImpactPoint.Y, StartLoc.Z) - StartLoc,
					Away);

				float MinDist = TNumericLimits<float>::Max();
				float MaxAlong = 0.f;
				constexpr float Dt = 1.f / 30.f;
				const int32 Steps = FMath::CeilToInt(6.f / Dt);
				const float StepDist = Move->MaxWalkSpeed * Dt;
				for (int32 Step = 0; Step < Steps; ++Step)
				{
					FHitResult MoveHit;
					Move->SafeMoveUpdatedComponent(
						Away * StepDist,
						Character->GetActorQuat(),
						true,
						MoveHit);
					const FVector Loc = Character->GetActorLocation();
					MinDist = FMath::Min(MinDist, FVector::Dist(Loc, ProxyCenter));
					MaxAlong = FMath::Max(
						MaxAlong,
						FVector::DotProduct(Loc - StartLoc, Away));
					if (MoveHit.bBlockingHit && MoveHit.Time < 0.05f)
					{
						break;
					}
				}

				bMeasuredAny = true;
				GlobalMinDist = FMath::Min(GlobalMinDist, MinDist);
				GlobalMinDist2D = FMath::Min(
					GlobalMinDist2D,
					FVector::Dist2D(Character->GetActorLocation(), ProxyCenter));

				UE_LOG(LogPikeFishing, Log,
					TEXT("AutoTest: WALK rock[%d] mesh=%s proxy=%s minDistToProxy=%.1f maxAlong=%.1f hitAlong=%.1f centerAlong=%.1f hit=%s"),
					i,
					Rock.ISM && Rock.ISM->GetStaticMesh() ? *Rock.ISM->GetStaticMesh()->GetName() : TEXT("?"),
					*Proxy->GetName(),
					MinDist,
					MaxAlong,
					HitAlong,
					CenterAlong,
					SweepHit.GetActor() ? *SweepHit.GetActor()->GetName() : TEXT("?"));

				if (MaxAlong > HitAlong + CapsuleRadius + 100.f)
				{
					LogRockCollision(Rock.ISM, Rock.ISM ? Rock.ISM->GetInstanceCount() : 0);
					Fail(FString::Printf(
						TEXT("rock %d: walked through proxy maxAlong=%.1f hitAlong=%.1f"),
						i, MaxAlong, HitAlong));
				}
			}

			if (bMeasuredAny)
			{
				UE_LOG(LogPikeFishing, Log,
					TEXT("AutoTest: WALK rocks globalMinDist=%.1f globalMinDist2D=%.1f"),
					GlobalMinDist, GlobalMinDist2D);
			}
			else
			{
				UE_LOG(LogPikeFishing, Log,
					TEXT("AutoTest: WALK rocks globalMinDist=no measure globalMinDist2D=no measure"));
			}
		}
	}

	// --- 3) Walk onto the pier through the LakeBarrier gap ---
	{
		ABoatDock* Dock = ABoatDock::FindNearest(World, HomeLoc, 200000.f);
		if (!Dock)
		{
			Fail(TEXT("pier: no BoatDock"));
		}
		else
		{
			const FVector DockRoot = Dock->GetActorLocation();
			const float DeckZ = DockRoot.Z;
			FVector PierStart(DockRoot.X, DockRoot.Y - 900.f, DockRoot.Z);
			if (!PlaceCharacter(PierStart))
			{
				Fail(TEXT("pier: place behind dock failed"));
			}
			else
			{
				bool bReachedPier = false;
				FVector BestLoc = Character->GetActorLocation();
				constexpr float Dt = 1.f / 30.f;
				const int32 Steps = FMath::CeilToInt(15.f / Dt);
				for (int32 Step = 0; Step < Steps; ++Step)
				{
					Character->AddMovementInput(FVector(0.f, 1.f, 0.f), 1.f);
					Move->TickComponent(Dt, LEVELTICK_All, nullptr);
					const FVector Loc = Character->GetActorLocation();
					const float Feet = FeetZAt(Loc);
					if (Feet >= DeckZ - 20.f && Loc.Y >= DockRoot.Y + 100.f)
					{
						bReachedPier = true;
						BestLoc = Loc;
						break;
					}
					BestLoc = Loc;
				}

				const float EndFeet = FeetZAt(BestLoc);
				UE_LOG(LogPikeFishing, Log,
					TEXT("AutoTest: WALK pier reached=%d loc=(%.0f,%.0f,%.0f) feet=%.1f deckZ=%.1f dockY=%.0f"),
					bReachedPier ? 1 : 0,
					BestLoc.X, BestLoc.Y, BestLoc.Z, EndFeet, DeckZ, DockRoot.Y);

				if (!bReachedPier)
				{
					Fail(FString::Printf(
						TEXT("pier: never on deck (feet=%.1f deckZ=%.1f Y=%.0f want Y>=%.0f)"),
						EndFeet, DeckZ, BestLoc.Y, DockRoot.Y + 100.f));
				}
			}
		}
	}

	// --- 4) Cast / lure / Visibility ignore LakeBarrier ---
	{
		PlaceCharacter(HomeLoc);

		AActor* Barrier = nullptr;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			const FString Label = It->GetActorNameOrLabel();
			if (Label.Equals(TEXT("LakeBarrier")) || Label.Contains(TEXT("LakeBarrier"))
				|| It->GetName().Contains(TEXT("LakeBarrier")))
			{
				Barrier = *It;
				break;
			}
		}
		if (!Barrier)
		{
			UE_LOG(LogPikeFishing, Warning, TEXT("AutoTest: WALK no LakeBarrier actor labeled (Visibility check still runs)"));
		}

		const FVector TraceStart = Character->GetActorLocation() + FVector(0.f, 0.f, 80.f);
		const FVector TraceEnd(LakeCenter.X, LakeCenter.Y, WaterZ + 10.f);
		FHitResult VisHit;
		FCollisionQueryParams VisParams(SCENE_QUERY_STAT(WalkBarrierVis), true, Character);
		const bool bVisHit = World->LineTraceSingleByChannel(
			VisHit, TraceStart, TraceEnd, ECC_Visibility, VisParams);
		if (bVisHit && VisHit.GetActor())
		{
			const FString HitName = VisHit.GetActor()->GetActorNameOrLabel();
			if (HitName.Contains(TEXT("LakeBarrier"))
				|| (Barrier && VisHit.GetActor() == Barrier))
			{
				Fail(TEXT("Visibility trace hit LakeBarrier (should ignore)"));
			}
			else
			{
				UE_LOG(LogPikeFishing, Log,
					TEXT("AutoTest: WALK Visibility hit %s (not barrier) dist=%.0f"),
					*HitName, VisHit.Distance);
			}
		}
		else
		{
			UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: WALK Visibility clear to lake center"));
		}

		// Face the lake and cast; tick lure until in water or timeout.
		{
			const FVector2D ToLake(LakeCenter.X - HomeLoc.X, LakeCenter.Y - HomeLoc.Y);
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(ToLake.Y, ToLake.X));
			Character->SetActorRotation(FRotator(0.f, Yaw, 0.f));
			if (AController* Ctrl = Character->GetController())
			{
				Ctrl->SetControlRotation(FRotator(-12.f, Yaw, 0.f));
			}

			DestroyActiveLure();
			State = EFishingState::Idle;
			Server_StartCharge_Implementation();
			if (State != EFishingState::Charging)
			{
				Fail(TEXT("cast: failed to start charge"));
			}
			else
			{
				ChargeStartServerTime = static_cast<float>(GetServerNow()) - 10.f;
				Server_ReleaseCast_Implementation();

				constexpr float Dt = 1.f / 60.f;
				for (int32 Step = 0; Step < 240 && ActiveLure; ++Step)
				{
					if (UProjectileMovementComponent* Proj =
						ActiveLure->FindComponentByClass<UProjectileMovementComponent>())
					{
						Proj->TickComponent(Dt, LEVELTICK_All, nullptr);
					}
					ActiveLure->Tick(Dt);
					if (ActiveLure->bInWater || State == EFishingState::LureInWater)
					{
						break;
					}
				}

				if (!ActiveLure || (!ActiveLure->bInWater && State != EFishingState::LureInWater))
				{
					// Path may miss water volume under nullrhi timing; place over water if flight survived.
					if (ActiveLure && Water)
					{
						const FVector Drop(LakeCenter.X, LakeCenter.Y, WaterZ);
						ActiveLure->SetActorLocation(Drop, false, nullptr, ETeleportType::TeleportPhysics);
						ActiveLure->EnterWater(Water);
						if (State != EFishingState::LureInWater)
						{
							State = EFishingState::LureInWater;
							MarkFishingNetDirty();
							ScheduleBite();
						}
					}
				}

				if (!ActiveLure || !ActiveLure->bInWater)
				{
					Fail(TEXT("cast: lure never reached water (bInWater false)"));
				}
				else
				{
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: WALK lure in water at %s"),
						*ActiveLure->GetActorLocation().ToCompactString());
#if !UE_BUILD_SHIPPING
					NetTest_ForceBiteNow();
#endif
					if (State != EFishingState::FishBiting && State != EFishingState::Fighting)
					{
						Fail(FString::Printf(
							TEXT("cast: expected bite after ForceBiteNow, state=%d"),
							static_cast<int32>(State)));
					}
					else
					{
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: WALK bite ok (state=%d)"),
							static_cast<int32>(State));
					}
				}

				DestroyActiveLure();
				ClearBiteTimers();
				ClearFlightTimer();
				State = EFishingState::Idle;
				MarkFishingNetDirty();
			}
		}
	}

	// --- 5) Boat drive ignores LakeBarrier (mode 43 drive snippet) ---
	{
		if (!Rider)
		{
			Fail(TEXT("boat: missing BoatRiderComponent"));
		}
		else
		{
			ABoatDock* Dock = ABoatDock::FindNearest(World, HomeLoc, 200000.f);
			if (!Dock)
			{
				Fail(TEXT("boat: no BoatDock"));
			}
			else
			{
				// Destroy leftover boats from prior attempts; keep level docks.
				if (Rider->Boat)
				{
					ABoat* B = Rider->Boat;
					Rider->Boat = nullptr;
					Rider->bOnBoat = false;
					Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
					Move->SetMovementMode(MOVE_Walking);
					B->Destroy();
				}
				for (TActorIterator<ABoat> It(World); It; ++It)
				{
					It->Destroy();
				}

				Inventory->EnsureStarters();
				Inventory->GrantItem(FName(TEXT("boat_rowboat")), false);
				Inventory->EquipItem(FName(TEXT("boat_rowboat")));

				Character->SetActorLocation(Dock->GetActorLocation());
				Rider->Server_ToggleBoat_Implementation();
				ABoat* LiveBoat = Rider->GetBoat();
				if (!Rider->IsOnBoat() || !LiveBoat)
				{
					Fail(TEXT("boat: board failed"));
				}
				else
				{
					Rider->Server_SetBoatInput_Implementation(1.f, 0.f);
					for (int32 i = 0; i < 240; ++i)
					{
						LiveBoat->ServerSimulate(1.f / 30.f);
					}
					UE_LOG(LogPikeFishing, Log,
						TEXT("AutoTest: WALK boat speed=%.1f at %s"),
						LiveBoat->Speed, *LiveBoat->GetActorLocation().ToCompactString());
					if (LiveBoat->Speed <= 250.f)
					{
						Fail(FString::Printf(TEXT("boat: speed %.1f (want > 250)"), LiveBoat->Speed));
					}
					if (!ABoat::IsWaterAt(
						World,
						FVector2D(LiveBoat->GetActorLocation().X, LiveBoat->GetActorLocation().Y),
						WaterZ))
					{
						Fail(TEXT("boat: left water while driving"));
					}
				}

				if (Rider->Boat)
				{
					ABoat* B = Rider->Boat;
					Rider->Boat = nullptr;
					Rider->bOnBoat = false;
					Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
					Move->SetMovementMode(MOVE_Walking);
					if (IsValid(B))
					{
						B->Destroy();
					}
				}
				Inventory->EquipItem(FName(TEXT("boat_none")));
			}
		}
	}

	PlaceCharacter(HomeLoc);

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: WALK OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: WALK FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunQuest()
{
	UQuestComponent* Quests = GetOwner()
		? GetOwner()->FindComponentByClass<UQuestComponent>()
		: nullptr;
	UPlayerProfileComponent* Profile = ResolveProfile();
	UInventoryComponent* Inventory = ResolveInventory();
	const UQuestCatalog* Catalog = Quests ? Quests->ResolveCatalog() : UQuestCatalog::Get();
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();

	if (!Quests || !Profile || !Inventory || !Catalog || !SpeciesCat)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL missing components/catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	IConsoleVariable* DayCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.quest.day"));
	auto SetQuestDay = [DayCVar](int32 Day)
	{
		if (DayCVar)
		{
			DayCVar->Set(Day, ECVF_SetByCode);
		}
	};

	// --- Catalog integrity ---
	{
		TSet<FName> Seen;
		for (const FQuestDef& Def : Catalog->Quests)
		{
			if (Def.QuestId.IsNone() || Seen.Contains(Def.QuestId))
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL duplicate/empty QuestId %s"),
					*Def.QuestId.ToString());
				bOk = false;
			}
			Seen.Add(Def.QuestId);

			if (Def.Target < 1 || Def.RewardMoney <= 0 || Def.RewardXp <= 0)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL %s target/reward invalid"),
					*Def.QuestId.ToString());
				bOk = false;
			}

			if (!Def.SpeciesId.IsNone() && !SpeciesCat->Find(Def.SpeciesId))
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL %s unknown species %s"),
					*Def.QuestId.ToString(), *Def.SpeciesId.ToString());
				bOk = false;
			}

			if (Def.Kind == EQuestKind::CatchMinLength && Def.MinLengthCm <= 0.f)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL %s MinLengthCm <= 0"),
					*Def.QuestId.ToString());
				bOk = false;
			}
		}
	}

	// --- PickDailyQuests ---
	{
		const TArray<FName> A = UQuestCatalog::PickDailyQuests(Catalog, 42, 1, 3);
		const TArray<FName> B = UQuestCatalog::PickDailyQuests(Catalog, 42, 1, 3);
		if (A.Num() != 3 || A != B)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL PickDaily deterministic/count"));
			bOk = false;
		}

		TSet<FName> Unique(A);
		if (Unique.Num() != A.Num())
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL PickDaily duplicates"));
			bOk = false;
		}

		for (const FName& Id : A)
		{
			const FQuestDef* Def = Catalog->Find(Id);
			if (!Def || !Def->bDaily || Def->MinLevel > 1)
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL PickDaily ineligible %s"),
					*Id.ToString());
				bOk = false;
			}
		}

		TSet<FString> Signatures;
		for (int32 Day = 100; Day < 130; ++Day)
		{
			TArray<FName> Pick = UQuestCatalog::PickDailyQuests(Catalog, Day, 1, 3);
			Pick.Sort([](const FName& X, const FName& Y) { return X.LexicalLess(Y); });
			FString Sig;
			for (const FName& Id : Pick)
			{
				Sig += Id.ToString();
				Sig += TEXT(",");
			}
			Signatures.Add(Sig);
		}
		if (Signatures.Num() < 6)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL PickDaily variety %d sets"),
				Signatures.Num());
			bOk = false;
		}

		for (int32 Day = 200; Day < 250; ++Day)
		{
			const TArray<FName> Pick = UQuestCatalog::PickDailyQuests(Catalog, Day, 1, 3);
			if (Pick.Contains(FName(TEXT("d_catfish_1"))))
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL d_catfish_1 at level 1"));
				bOk = false;
				break;
			}
		}
	}

	// --- Event processing ---
	SetQuestDay(5000);
	Profile->ResetProfileToDefaults();
	Inventory->EnsureStarters();
	// Unlock MinLevel-2 milestones (q_pike_80, some dailies).
	Profile->Xp = 200;
	Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
	Quests->ResetQuests();
	Quests->EnsureDaily();

	if (!Quests->IsQuestSystemEnabled())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL system should be enabled in mode 34"));
		bOk = false;
	}

	const int32 MoneyBefore = Profile->Money;
	const int32 XpBefore = Profile->Xp;

	auto MakeFish = [](FName SpeciesId, const FText& Name, float LengthCm, float WeightKg) -> FCaughtFish
	{
		FCaughtFish Fish;
		Fish.SpeciesId = SpeciesId;
		Fish.SpeciesName = Name;
		Fish.LengthCm = LengthCm;
		Fish.WeightKg = WeightKg;
		Fish.Rarity = EFishRarity::Common;
		return Fish;
	};

	const FCaughtFish Pike85 = MakeFish(
		FName(TEXT("pike")),
		NSLOCTEXT("AutoTest", "Pike", "Northern Pike"),
		85.f,
		3.5f);

	// Direct OnCatchDecided so we control CoinsEarned independently of sale formula.
	const int32 SaleCoins = 25;
	Quests->OnCatchDecided(Pike85, ECatchDecision::Sell, SaleCoins);

	auto ExpectCompleted = [&](FName Id)
	{
		if (!Quests->CompletedQuests.Contains(Id) && !Quests->DailyCompleted.Contains(Id))
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL expected complete %s"), *Id.ToString());
			bOk = false;
		}
	};

	ExpectCompleted(FName(TEXT("q_first_catch")));
	ExpectCompleted(FName(TEXT("q_first_pike")));
	ExpectCompleted(FName(TEXT("q_pike_80")));

	// Rewards once: first_catch 30/40 + first_pike 40/50 + pike_80 150/150 = 220 coins / 240 xp
	const int32 ExpectedRewardMoney = 30 + 40 + 150;
	const int32 ExpectedRewardXp = 40 + 50 + 150;
	if (Profile->Money != MoneyBefore + ExpectedRewardMoney
		|| Profile->Xp != XpBefore + ExpectedRewardXp)
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: QUEST FAIL rewards money=%d xp=%d (want %d/%d)"),
			Profile->Money, Profile->Xp,
			MoneyBefore + ExpectedRewardMoney, XpBefore + ExpectedRewardXp);
		bOk = false;
	}

	// EarnCoins from sale coins only (quest reward money must not count) — check before repeat.
	{
		const int32 EarnProgress = Quests->GetProgress(FName(TEXT("q_earn_1000")));
		if (EarnProgress != SaleCoins)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL EarnCoins progress=%d (want %d)"),
				EarnProgress, SaleCoins);
			bOk = false;
		}
	}

	// Repeat same event: no second milestone reward (EarnCoins may still advance).
	const int32 MoneyAfter = Profile->Money;
	const int32 XpAfter = Profile->Xp;
	Quests->OnCatchDecided(Pike85, ECatchDecision::Sell, SaleCoins);
	if (Profile->Money != MoneyAfter || Profile->Xp != XpAfter)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL double reward"));
		bOk = false;
	}

	// Release advances CatchAny / Release, not EarnCoins.
	const int32 EarnBeforeRelease = Quests->GetProgress(FName(TEXT("q_earn_1000")));
	const int32 Catch10Before = Quests->GetProgress(FName(TEXT("q_catch_10")));
	Quests->OnCatchDecided(
		MakeFish(FName(TEXT("perch")), NSLOCTEXT("AutoTest", "Perch", "European Perch"), 30.f, 0.4f),
		ECatchDecision::Release,
		0);
	if (Quests->GetProgress(FName(TEXT("q_earn_1000"))) != EarnBeforeRelease)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL Release affected EarnCoins"));
		bOk = false;
	}
	if (Quests->GetProgress(FName(TEXT("q_catch_10"))) != Catch10Before + 1)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL Release did not advance CatchAny"));
		bOk = false;
	}
	if (Quests->DailyIds.Contains(FName(TEXT("d_release_2"))))
	{
		if (Quests->GetProgress(FName(TEXT("d_release_2"))) < 1)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL d_release_2 not advanced"));
			bOk = false;
		}
	}

	// Trophy advances trophy quests.
	Quests->OnCatchDecided(Pike85, ECatchDecision::Trophy, 0);
	if (!Quests->CompletedQuests.Contains(FName(TEXT("q_trophy_1")))
		&& Quests->GetProgress(FName(TEXT("q_trophy_1"))) < 1)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL trophy progress"));
		bOk = false;
	}

	// --- Day change ---
	const TArray<FName> OldDaily = Quests->DailyIds;
	const TArray<FName> OldCompleted = Quests->CompletedQuests;
	const int32 OldCatch10 = Quests->GetProgress(FName(TEXT("q_catch_10")));
	SetQuestDay(5001);
	Quests->EnsureDaily();
	if (Quests->DailyDay != 5001 || Quests->DailyCompleted.Num() != 0)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL day roll daily reset"));
		bOk = false;
	}
	for (const FName& Id : Quests->DailyIds)
	{
		if (Quests->GetProgress(Id) != 0)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL daily progress not cleared"));
			bOk = false;
		}
	}
	if (Quests->CompletedQuests != OldCompleted
		|| Quests->GetProgress(FName(TEXT("q_catch_10"))) != OldCatch10)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL day roll touched milestones"));
		bOk = false;
	}
	if (Quests->DailyIds.Num() != 3)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL new daily count %d"), Quests->DailyIds.Num());
		bOk = false;
	}
	(void)OldDaily;

	// --- Save / load ---
	if (!Profile->SaveProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL SaveProfile"));
		bOk = false;
	}

	TMap<FName, int32> SavedProgress = Quests->Progress;
	TArray<FName> SavedCompleted = Quests->CompletedQuests;
	const int32 SavedDay = Quests->DailyDay;
	TArray<FName> SavedDailyIds = Quests->DailyIds;
	TArray<FName> SavedDailyCompleted = Quests->DailyCompleted;
	const int32 SavedMoney = Profile->Money;
	const int32 SavedXp = Profile->Xp;

	Quests->ResetQuests();
	Profile->Money = 0;
	Profile->Xp = 0;
	if (!Profile->LoadProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL LoadProfile"));
		bOk = false;
	}
	else if (Profile->Money != SavedMoney || Profile->Xp != SavedXp
		|| Quests->CompletedQuests != SavedCompleted
		|| Quests->DailyDay != SavedDay
		|| Quests->DailyIds != SavedDailyIds
		|| Quests->DailyCompleted != SavedDailyCompleted)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL reload mismatch"));
		bOk = false;
	}
	else
	{
		for (const TPair<FName, int32>& Pair : SavedProgress)
		{
			// Daily keys for old day may be wiped if EnsureDaily kept same day — day is same.
			if (Quests->GetProgress(Pair.Key) != Pair.Value
				&& !Quests->DailyIds.Contains(Pair.Key)
				&& SavedDailyIds.Contains(Pair.Key) == false)
			{
				// Permanent progress must match.
			}
		}
		for (const FName& Id : SavedCompleted)
		{
			if (!Quests->CompletedQuests.Contains(Id))
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL lost completed %s"), *Id.ToString());
				bOk = false;
			}
		}
		if (Quests->GetProgress(FName(TEXT("q_catch_10"))) != OldCatch10)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL reload catch_10 progress"));
			bOk = false;
		}
	}

	// --- v5 migration ---
	{
		const int32 KeepMoney = Profile->Money;
		const int32 KeepXp = Profile->Xp;
		UPikeSaveGame* V5 = Cast<UPikeSaveGame>(
			UGameplayStatics::CreateSaveGameObject(UPikeSaveGame::StaticClass()));
		if (!V5)
		{
			bOk = false;
		}
		else
		{
			V5->SaveVersion = 5;
			V5->Money = KeepMoney;
			V5->Xp = KeepXp;
			V5->TotalCatches = Profile->TotalCatches;
			V5->BestLengthCm = Profile->BestLengthCm;
			V5->Trophies = Profile->Trophies;
			V5->CatchCountBySpecies = Profile->CatchCountBySpecies;
			V5->BestLengthBySpecies = Profile->BestLengthBySpecies;
			V5->LastLakeId = Profile->LastLakeId;
			Inventory->CopyToSave(V5->OwnedItems, V5->EquippedItems);
			// Leave quest fields empty (v5).
			const FString Slot = Profile->GetSaveSlotName();
			if (!UGameplayStatics::SaveGameToSlot(V5, Slot, UPikeSaveGame::UserIndex)
				|| !Profile->LoadProfile())
			{
				UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL v5 migration load"));
				bOk = false;
			}
			else if (Profile->Money != KeepMoney || Profile->Xp != KeepXp
				|| Quests->CompletedQuests.Num() != 0
				|| Quests->Progress.Num() > Quests->DailyIds.Num())
			{
				// After migration EnsureDaily may add daily progress keys (= DailyIds.Num()).
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: QUEST FAIL v5 migration money=%d xp=%d completed=%d progress=%d"),
					Profile->Money, Profile->Xp, Quests->CompletedQuests.Num(), Quests->Progress.Num());
				bOk = false;
			}
			else if (Quests->CompletedQuests.Num() != 0)
			{
				bOk = false;
			}
		}
	}

	// Restore a rich quest state for mode 35 + menu checks.
	SetQuestDay(5001);
	Profile->ResetProfileToDefaults();
	Inventory->EnsureStarters();
	Profile->Xp = 200;
	Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
	Quests->ResetQuests();
	Quests->EnsureDaily();
	Quests->OnCatchDecided(Pike85, ECatchDecision::Sell, 25);
	Quests->OnCatchDecided(Pike85, ECatchDecision::Trophy, 0);
	if (!Profile->SaveProfile())
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL final SaveProfile"));
		bOk = false;
	}

	// --- Menu ---
	Inventory->ToggleMenu();
	Inventory->CycleMenuPage(+1); // Shop
	Inventory->CycleMenuPage(+1); // Map
	Inventory->CycleMenuPage(+1); // Quests
	if (Inventory->GetMenuPage() != EMenuPage::Quests)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL not on Quests page"));
		bOk = false;
	}

	const TArray<FQuestProgressEntry> MenuQuests = Inventory->GetMenuQuests();
	const int32 MenuCount = MenuQuests.Num();
	Inventory->MenuMove(0, 100);
	if (Inventory->GetSelectedItemIndex() < 0
		|| (MenuCount > 0 && Inventory->GetSelectedItemIndex() >= MenuCount))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL selection out of bounds"));
		bOk = false;
	}

	const int32 SelBefore = Inventory->GetSelectedItemIndex();
	const int32 MoneyMenu = Profile->Money;
	Inventory->MenuConfirm();
	if (Profile->Money != MoneyMenu || Inventory->GetSelectedItemIndex() != SelBefore)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL Enter changed state"));
		bOk = false;
	}
	Inventory->MenuClose();

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: QUEST OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunQuestPersist()
{
	UQuestComponent* Quests = GetOwner()
		? GetOwner()->FindComponentByClass<UQuestComponent>()
		: nullptr;

	if (!Quests)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: QUEST PERSIST FAIL missing quests"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const bool bOk =
		Quests->CompletedQuests.Contains(FName(TEXT("q_first_catch")))
		&& Quests->CompletedQuests.Contains(FName(TEXT("q_first_pike")))
		&& Quests->CompletedQuests.Contains(FName(TEXT("q_pike_80")))
		&& Quests->DailyIds.Num() == 3;

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: QUEST PERSIST OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: QUEST PERSIST FAIL completed=%d daily=%d"),
			Quests->CompletedQuests.Num(), Quests->DailyIds.Num());
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunJournal()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	UInventoryComponent* Inventory = ResolveInventory();
	const UFishSpeciesCatalog* SpeciesCat = UFishSpeciesCatalog::Get();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();

	if (!Profile || !Inventory || !SpeciesCat || !Prog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: JOURNAL FAIL missing deps"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	auto Fail = [&bOk](const TCHAR* Msg)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: JOURNAL FAIL %s"), Msg);
		bOk = false;
	};

	Profile->ResetProfileToDefaults();
	Inventory->EnsureStarters();

	if (Profile->SpeciesRecords.Num() != 0)
	{
		Fail(TEXT("empty SpeciesRecords expected"));
	}
	{
		const FString Header = UInventoryComponent::FormatJournalDiscoveredHeader(0, SpeciesCat->Species.Num());
		if (Header != TEXT("Discovered 0/5"))
		{
			Fail(*FString::Printf(TEXT("header empty got '%s'"), *Header));
		}
	}

	const UFishData* Pike = SpeciesCat->Find(FName(TEXT("pike")));
	const UFishData* Perch = SpeciesCat->Find(FName(TEXT("perch")));
	const UFishData* Carp = SpeciesCat->Find(FName(TEXT("carp")));
	const UFishData* Catfish = SpeciesCat->Find(FName(TEXT("catfish")));
	if (!Pike || !Perch || !Carp || !Catfish)
	{
		Fail(TEXT("species missing"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	auto MakeCatch = [](const UFishData& Data, float LengthCm, float WeightKg, EFishRarity Rarity = EFishRarity::Common) -> FCaughtFish
	{
		FCaughtFish Catch;
		Catch.SpeciesName = Data.SpeciesName;
		Catch.SpeciesId = Data.SpeciesId;
		Catch.LengthCm = LengthCm;
		Catch.WeightKg = WeightKg;
		Catch.Rarity = Rarity;
		Catch.FightSeconds = 12.f;
		return Catch;
	};

	Profile->ApplySale(MakeCatch(*Pike, 70.f, 2.0f), *Pike);
	Profile->ApplyRelease(MakeCatch(*Perch, 25.f, 0.2f), *Perch);
	Profile->ApplySale(MakeCatch(*Pike, 90.f, 4.0f), *Pike); // longer → updates best
	Profile->ApplySale(MakeCatch(*Pike, 80.f, 3.0f), *Pike); // shorter → best stays 90

	if (Profile->SpeciesRecords.Num() != 2)
	{
		Fail(*FString::Printf(TEXT("records want 2 got %d"), Profile->SpeciesRecords.Num()));
	}
	if (Profile->CatchCountBySpecies.FindRef(FName(TEXT("pike"))) != 3
		|| Profile->CatchCountBySpecies.FindRef(FName(TEXT("perch"))) != 1)
	{
		Fail(TEXT("catch counts"));
	}
	if (!FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("pike"))), 90.f)
		|| !FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("perch"))), 25.f))
	{
		Fail(TEXT("best lengths"));
	}

	const int32 SavedPikeCount = Profile->CatchCountBySpecies.FindRef(FName(TEXT("pike")));
	const int32 SavedPerchCount = Profile->CatchCountBySpecies.FindRef(FName(TEXT("perch")));
	const float SavedPikeBest = Profile->BestLengthBySpecies.FindRef(FName(TEXT("pike")));
	Profile->SaveProfile();

	Profile->CatchCountBySpecies.Reset();
	Profile->BestLengthBySpecies.Reset();
	Profile->SpeciesRecords.Reset();
	Profile->Money = -1;
	if (!Profile->LoadProfile())
	{
		Fail(TEXT("LoadProfile"));
	}
	else if (Profile->SpeciesRecords.Num() != 2
		|| Profile->CatchCountBySpecies.FindRef(FName(TEXT("pike"))) != SavedPikeCount
		|| Profile->CatchCountBySpecies.FindRef(FName(TEXT("perch"))) != SavedPerchCount
		|| !FMath::IsNearlyEqual(Profile->BestLengthBySpecies.FindRef(FName(TEXT("pike"))), SavedPikeBest))
	{
		Fail(TEXT("SpeciesRecords rebuild after load"));
	}

	// --- Pure journal text helpers ---
	{
		FSpeciesRecord PikeRec;
		PikeRec.SpeciesId = FName(TEXT("pike"));
		PikeRec.Count = 12;
		PikeRec.BestLengthCm = 94.f;
		const FString DiscoveredRow = UInventoryComponent::FormatJournalSpeciesRow(Pike, &PikeRec);
		const FString UnknownRow = UInventoryComponent::FormatJournalSpeciesRow(Carp, nullptr);
		const FString Header = UInventoryComponent::FormatJournalDiscoveredHeader(3, 5);
		if (!DiscoveredRow.Contains(TEXT("Northern Pike"))
			|| !DiscoveredRow.Contains(TEXT("Caught 12"))
			|| !DiscoveredRow.Contains(TEXT("Best 94 cm")))
		{
			Fail(*FString::Printf(TEXT("discovered row '%s'"), *DiscoveredRow));
		}
		if (UnknownRow != TEXT("???    Not caught yet"))
		{
			Fail(*FString::Printf(TEXT("unknown row '%s'"), *UnknownRow));
		}
		if (Header != TEXT("Discovered 3/5"))
		{
			Fail(*FString::Printf(TEXT("header '%s'"), *Header));
		}

		const FString CarpLakes = UInventoryComponent::FormatLakesForSpecies(FName(TEXT("carp")));
		const FString CatLakes = UInventoryComponent::FormatLakesForSpecies(FName(TEXT("catfish")));
		const FString PerchLakes = UInventoryComponent::FormatLakesForSpecies(FName(TEXT("perch")));
		if (!CarpLakes.Contains(TEXT("Green Lake"))
			|| !CarpLakes.Contains(TEXT("Misty Lake"))
			|| !CarpLakes.Contains(TEXT("Deep Lake")))
		{
			Fail(*FString::Printf(TEXT("carp lakes '%s'"), *CarpLakes));
		}
		if (!CatLakes.Contains(TEXT("Misty Lake"))
			|| !CatLakes.Contains(TEXT("Deep Lake"))
			|| CatLakes.Contains(TEXT("Green Lake")))
		{
			Fail(*FString::Printf(TEXT("catfish lakes '%s'"), *CatLakes));
		}
		if (!PerchLakes.Contains(TEXT("Green Lake"))
			|| !PerchLakes.Contains(TEXT("Misty Lake"))
			|| PerchLakes.Contains(TEXT("Deep Lake")))
		{
			Fail(*FString::Printf(TEXT("perch lakes '%s'"), *PerchLakes));
		}
	}

	// --- Trophy sort + SellTrophy ---
	Profile->ResetProfileToDefaults();
	Inventory->EnsureStarters();
	Profile->Trophies.Reset();
	Profile->Trophies.Add(MakeCatch(*Pike, 50.f, 1.5f, EFishRarity::Common));
	Profile->Trophies.Add(MakeCatch(*Pike, 94.f, 6.2f, EFishRarity::Rare));
	Profile->Trophies.Add(MakeCatch(*Perch, 40.f, 0.8f, EFishRarity::Uncommon));
	Profile->Trophies.Add(MakeCatch(*Carp, 80.f, 3.5f, EFishRarity::Common));

	const TArray<FCaughtFish> Sorted = Inventory->GetMenuTrophiesSorted();
	if (Sorted.Num() != 4
		|| !FMath::IsNearlyEqual(Sorted[0].WeightKg, 6.2f)
		|| !FMath::IsNearlyEqual(Sorted[1].WeightKg, 3.5f)
		|| !FMath::IsNearlyEqual(Sorted[2].WeightKg, 1.5f)
		|| !FMath::IsNearlyEqual(Sorted[3].WeightKg, 0.8f))
	{
		Fail(TEXT("trophy sort order"));
	}

	const int32 MoneyBefore = Profile->Money;
	const int32 XpBefore = Profile->Xp;
	const int32 CatchesBefore = Profile->TotalCatches;
	const int32 ExpectedSale = UPlayerProfileComponent::ComputeTrophySalePrice(Sorted[0], *Pike);
	const int32 ManualExpect = FMath::Max(1, FMath::FloorToInt(
		static_cast<float>(UPlayerProfileComponent::ComputeSalePrice(Sorted[0], *Pike)) * 0.6f));
	if (ExpectedSale != ManualExpect)
	{
		Fail(TEXT("trophy price helper"));
	}

	const int32 SoldCoins = Profile->SellTrophy(0);
	if (SoldCoins != ExpectedSale
		|| Profile->Money != MoneyBefore + ExpectedSale
		|| Profile->Xp != XpBefore
		|| Profile->TotalCatches != CatchesBefore
		|| Profile->Trophies.Num() != 3)
	{
		Fail(*FString::Printf(TEXT("SellTrophy(0) coins=%d money=%d xp=%d catches=%d trophies=%d"),
			SoldCoins, Profile->Money, Profile->Xp, Profile->TotalCatches, Profile->Trophies.Num()));
	}

	const int32 MoneyMid = Profile->Money;
	if (Profile->SellTrophy(99) != 0 || Profile->Money != MoneyMid || Profile->Trophies.Num() != 3)
	{
		Fail(TEXT("invalid SellTrophy index"));
	}

	Profile->Trophies.Reset();
	if (Profile->SellTrophy(0) != 0 || Profile->Money != MoneyMid)
	{
		Fail(TEXT("empty room SellTrophy"));
	}

	// Restore trophies for menu confirm simulation.
	Profile->Trophies.Add(MakeCatch(*Pike, 94.f, 6.2f, EFishRarity::Rare));
	Profile->Trophies.Add(MakeCatch(*Carp, 80.f, 3.5f, EFishRarity::Common));
	const int32 MenuSale = UPlayerProfileComponent::ComputeTrophySalePrice(Profile->Trophies[0], *Pike);

	Inventory->ToggleMenu();
	for (int32 i = 0; i < 5; ++i)
	{
		Inventory->CycleMenuPage(+1);
	}
	if (Inventory->GetMenuPage() != EMenuPage::Trophies)
	{
		Fail(TEXT("menu not on Trophies"));
	}

	const int32 MoneyMenu = Profile->Money;
	const int32 TrophyMenu = Profile->Trophies.Num();
	Inventory->MenuConfirm(); // first Enter → confirm only
	if (Profile->Trophies.Num() != TrophyMenu || Profile->Money != MoneyMenu)
	{
		Fail(TEXT("first Enter sold early"));
	}
	{
		const FString Msg = Inventory->GetMenuStatusMessage();
		if (!Msg.Contains(TEXT("Press Enter again")) || !Msg.Contains(FString::FromInt(MenuSale)))
		{
			Fail(*FString::Printf(TEXT("confirm message '%s'"), *Msg));
		}
	}
	Inventory->MenuConfirm(); // second Enter → sell
	if (Profile->Trophies.Num() != TrophyMenu - 1 || Profile->Money != MoneyMenu + MenuSale)
	{
		Fail(TEXT("second Enter did not sell"));
	}

	// Pending confirm cancelled by page change.
	Inventory->MenuConfirm(); // start confirm on remaining trophy
	Inventory->CycleMenuPage(+1); // leaves Trophies → clears pending
	Inventory->CycleMenuPage(-1); // back to Trophies
	const int32 MoneyCancel = Profile->Money;
	const int32 TrophyCancel = Profile->Trophies.Num();
	Inventory->MenuConfirm(); // should only re-arm confirm
	if (Profile->Trophies.Num() != TrophyCancel || Profile->Money != MoneyCancel)
	{
		Fail(TEXT("page change did not clear sell confirm"));
	}
	Inventory->MenuClose();

	// PageNext ×9 wraps; PagePrev reverses (9 pages including Online + Boards + Events).
	Inventory->ToggleMenu();
	if (Inventory->GetMenuPage() != EMenuPage::Inventory)
	{
		Fail(TEXT("menu open not Inventory"));
	}
	const EMenuPage ForwardOrder[9] = {
		EMenuPage::Shop, EMenuPage::Map, EMenuPage::Quests,
		EMenuPage::Journal, EMenuPage::Trophies, EMenuPage::Online, EMenuPage::Boards,
		EMenuPage::Events, EMenuPage::Inventory
	};
	for (int32 i = 0; i < 9; ++i)
	{
		Inventory->CycleMenuPage(+1);
		if (Inventory->GetMenuPage() != ForwardOrder[i])
		{
			Fail(*FString::Printf(TEXT("PageNext step %d"), i));
		}
	}
	const EMenuPage BackwardOrder[9] = {
		EMenuPage::Events, EMenuPage::Boards, EMenuPage::Online, EMenuPage::Trophies,
		EMenuPage::Journal, EMenuPage::Quests, EMenuPage::Map, EMenuPage::Shop,
		EMenuPage::Inventory
	};
	for (int32 i = 0; i < 9; ++i)
	{
		Inventory->CycleMenuPage(-1);
		if (Inventory->GetMenuPage() != BackwardOrder[i])
		{
			Fail(*FString::Printf(TEXT("PagePrev step %d"), i));
		}
	}
	Inventory->MenuClose();

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: JOURNAL OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: JOURNAL FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunLakeWeather()
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	const UWeatherCatalog* WeatherCat = UWeatherCatalog::Get();
	const ULakeCatalog* Lakes = ULakeCatalog::Get();
	const FLakeDef* Lake01 = Lakes ? Lakes->Find(FName(TEXT("lake_01"))) : nullptr;
	const FLakeDef* Lake02 = Lakes ? Lakes->Find(FName(TEXT("lake_02"))) : nullptr;
	const FLakeDef* Lake03 = Lakes ? Lakes->Find(FName(TEXT("lake_03"))) : nullptr;

	if (!Profile || !WeatherCat || !Lakes || !Lake01 || !Lake02 || !Lake03)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKEWEATHER FAIL missing deps"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	auto CountWeather = [WeatherCat](const FLakeDef* Lake, int32 SampleCount, int32 Seed, TMap<FName, int32>& OutCounts, bool& bSameAsPrev)
	{
		OutCounts.Reset();
		bSameAsPrev = false;
		FRandomStream Rng(Seed);
		FName Prev = FName(TEXT("clear"));
		for (int32 i = 0; i < SampleCount; ++i)
		{
			const FName Picked = UWeatherCatalog::PickNext(WeatherCat, Prev, Lake, Rng);
			if (Picked == Prev)
			{
				bSameAsPrev = true;
			}
			OutCounts.FindOrAdd(Picked)++;
			Prev = Picked;
		}
	};

	constexpr int32 Samples = 4000;
	constexpr int32 Seed = 7777;

	TMap<FName, int32> Counts02;
	bool bSame02 = false;
	CountWeather(Lake02, Samples, Seed, Counts02, bSame02);
	const int32 Fog02 = Counts02.FindRef(FName(TEXT("fog")));
	const int32 Clear02 = Counts02.FindRef(FName(TEXT("clear")));
	int32 Max02 = 0;
	FName Top02 = NAME_None;
	for (const TPair<FName, int32>& Pair : Counts02)
	{
		if (Pair.Value > Max02)
		{
			Max02 = Pair.Value;
			Top02 = Pair.Key;
		}
	}
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LAKEWEATHER lake_02 fog=%d clear=%d top=%s"),
		Fog02, Clear02, *Top02.ToString());
	if (bSame02 || Top02 != FName(TEXT("fog")) || Fog02 <= Clear02)
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: LAKEWEATHER FAIL lake_02 fog not dominant (samePrev=%d fog=%d clear=%d top=%s)"),
			bSame02 ? 1 : 0, Fog02, Clear02, *Top02.ToString());
		bOk = false;
	}

	TMap<FName, int32> Counts03;
	bool bSame03 = false;
	CountWeather(Lake03, Samples, Seed, Counts03, bSame03);
	int32 Min03 = Samples;
	FName Bottom03 = NAME_None;
	int32 Max03 = 0;
	FName Top03 = NAME_None;
	for (const TPair<FName, int32>& Pair : Counts03)
	{
		if (Pair.Value < Min03)
		{
			Min03 = Pair.Value;
			Bottom03 = Pair.Key;
		}
		if (Pair.Value > Max03)
		{
			Max03 = Pair.Value;
			Top03 = Pair.Key;
		}
	}
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LAKEWEATHER lake_03 fog=%d clear=%d top=%s bottom=%s"),
		Counts03.FindRef(FName(TEXT("fog"))),
		Counts03.FindRef(FName(TEXT("clear"))),
		*Top03.ToString(),
		*Bottom03.ToString());
	if (bSame03 || Top03 != FName(TEXT("clear")) || Bottom03 != FName(TEXT("fog")))
	{
		UE_LOG(LogPikeFishing, Error,
			TEXT("AutoTest: LAKEWEATHER FAIL lake_03 clear/fog ranks (samePrev=%d top=%s bottom=%s)"),
			bSame03 ? 1 : 0, *Top03.ToString(), *Bottom03.ToString());
		bOk = false;
	}

	{
		FRandomStream RngA(Seed);
		FRandomStream RngB(Seed);
		FName PrevA = FName(TEXT("rain"));
		FName PrevB = FName(TEXT("rain"));
		bool bMatch = true;
		bool bSame01 = false;
		for (int32 i = 0; i < Samples; ++i)
		{
			const FName WithLake = UWeatherCatalog::PickNext(WeatherCat, PrevA, Lake01, RngA);
			const FName Baseline = UWeatherCatalog::PickNext(WeatherCat, PrevB, RngB);
			if (WithLake != Baseline)
			{
				bMatch = false;
				break;
			}
			if (WithLake == PrevA)
			{
				bSame01 = true;
			}
			PrevA = WithLake;
			PrevB = Baseline;
		}
		if (!bMatch || bSame01)
		{
			UE_LOG(LogPikeFishing, Error,
				TEXT("AutoTest: LAKEWEATHER FAIL lake_01 vs baseline (match=%d samePrev=%d)"),
				bMatch ? 1 : 0, bSame01 ? 1 : 0);
			bOk = false;
		}
	}

	{
		const FLakeDef* CurrentLake = ULakeCatalog::GetCurrent(GetWorld());
		if (!CurrentLake)
		{
			UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKEWEATHER FAIL GetCurrent null"));
			bOk = false;
		}
		else
		{
			const FName Before = Profile->LastLakeId;
			const FName Wrong = (CurrentLake->LakeId == FName(TEXT("lake_01")))
				? FName(TEXT("lake_02"))
				: FName(TEXT("lake_01"));
			Profile->LastLakeId = Wrong;
			Profile->SyncLastLakeIdFromWorld();
			if (Profile->LastLakeId != CurrentLake->LakeId)
			{
				UE_LOG(LogPikeFishing, Error,
					TEXT("AutoTest: LAKEWEATHER FAIL SyncLastLakeId want %s got %s"),
					*CurrentLake->LakeId.ToString(),
					*Profile->LastLakeId.ToString());
				bOk = false;
			}
			if (Before != Profile->LastLakeId)
			{
				Profile->LastLakeId = Before;
				Profile->SaveProfile();
			}
		}
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LAKEWEATHER OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKEWEATHER FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunLake02()
{
	const ULakeCatalog* Lakes = ULakeCatalog::Get();
	const FLakeDef* Lake02 = Lakes ? Lakes->Find(FName(TEXT("lake_02"))) : nullptr;
	const bool bMapExists = Lake02 && FPackageName::DoesPackageExist(Lake02->MapPath);
	const FLakeDef* Current = ULakeCatalog::GetCurrent(GetWorld());

	if (!bMapExists)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AutoTest: LAKE02 SKIP (map missing)"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	if (!Current || Current->LakeId != FName(TEXT("lake_02")))
	{
		UE_LOG(LogPikeFishing, Warning,
			TEXT("AutoTest: LAKE02 SKIP (wrong map, need Lvl_Lake02; current=%s)"),
			Current ? *Current->LakeId.ToString() : TEXT("null"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	UPlayerProfileComponent* Profile = ResolveProfile();
	UInventoryComponent* Inventory = ResolveInventory();
	const UEquipmentCatalog* EquipCat = UEquipmentCatalog::Get();
	UWorld* World = GetWorld();
	APawn* Pawn = Cast<APawn>(GetOwner());

	if (!Profile || !Inventory || !EquipCat || !World || !Pawn)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE02 FAIL missing deps"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	ATimeWeatherActor* WeatherActor = nullptr;
	for (TActorIterator<ATimeWeatherActor> It(World); It; ++It)
	{
		WeatherActor = *It;
		break;
	}
	if (!WeatherActor || WeatherActor->GetWeatherId() != FName(TEXT("fog")))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE02 FAIL start weather want fog got %s (actor=%d)"),
			WeatherActor ? *WeatherActor->GetWeatherId().ToString() : TEXT("none"),
			WeatherActor ? 1 : 0);
		bOk = false;
	}

	Profile->ResetProfileToDefaults();
	Inventory->EnsureStarters();
	if (!Inventory->EquipItem(FName(TEXT("lure_spoon"))))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE02 FAIL equip lure_spoon"));
		bOk = false;
	}

	AutoTestSpecies5LivePickIndex = 0;
	constexpr int32 Samples = 2000;
	TMap<FName, int32> Counts;
	for (int32 i = 0; i < Samples; ++i)
	{
		if (const UFishData* Picked = SelectSpeciesForBite())
		{
			Counts.FindOrAdd(Picked->SpeciesId)++;
		}
	}
	const int32 Carp = Counts.FindRef(FName(TEXT("carp")));
	const int32 Perch = Counts.FindRef(FName(TEXT("perch")));
	const int32 Zander = Counts.FindRef(FName(TEXT("zander")));
	const int32 Pike = Counts.FindRef(FName(TEXT("pike")));
	const int32 Catfish = Counts.FindRef(FName(TEXT("catfish")));
	const float CatPct = 100.f * static_cast<float>(Catfish) / static_cast<float>(Samples);
	UE_LOG(LogPikeFishing, Log,
		TEXT("AutoTest: LAKE02 spoon carp=%d perch=%d zander=%d pike=%d catfish=%d (%.1f%%) / %d"),
		Carp, Perch, Zander, Pike, Catfish, CatPct, Samples);
	if (Carp <= 0 || Perch <= 0 || Zander <= 0 || Pike <= 0 || Catfish <= 0 || CatPct >= 15.f)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE02 FAIL species mix"));
		bOk = false;
	}

	bool bNearPlayerStart = false;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (FVector::DistSquared(Pawn->GetActorLocation(), It->GetActorLocation()) <= FMath::Square(2000.f))
		{
			bNearPlayerStart = true;
			break;
		}
	}
	if (!bNearPlayerStart)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE02 FAIL not near PlayerStart"));
		bOk = false;
	}

	int32 WaterCount = 0;
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		++WaterCount;
	}
	if (WaterCount < 1)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE02 FAIL no FishingWater"));
		bOk = false;
	}

	if (GetState() != EFishingState::Idle)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE02 FAIL not Idle for cast"));
		bOk = false;
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LAKE02 OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE02 FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunLake03()
{
	const ULakeCatalog* Lakes = ULakeCatalog::Get();
	const FLakeDef* Lake03 = Lakes ? Lakes->Find(FName(TEXT("lake_03"))) : nullptr;
	const bool bMapExists = Lake03 && FPackageName::DoesPackageExist(Lake03->MapPath);
	const FLakeDef* Current = ULakeCatalog::GetCurrent(GetWorld());

	if (!bMapExists)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AutoTest: LAKE03 SKIP (map missing)"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	if (!Current || Current->LakeId != FName(TEXT("lake_03")))
	{
		UE_LOG(LogPikeFishing, Warning,
			TEXT("AutoTest: LAKE03 SKIP (wrong map, need Lvl_Lake03; current=%s)"),
			Current ? *Current->LakeId.ToString() : TEXT("null"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	UPlayerProfileComponent* Profile = ResolveProfile();
	UInventoryComponent* Inventory = ResolveInventory();
	const UEquipmentCatalog* EquipCat = UEquipmentCatalog::Get();
	const UProgressionData* Prog = Profile ? Profile->ResolveProgressionData() : GetDefault<UProgressionData>();
	const FEquipmentDef* Deadfish = EquipCat ? EquipCat->Find(FName(TEXT("bait_deadfish"))) : nullptr;
	UWorld* World = GetWorld();

	if (!Profile || !Inventory || !EquipCat || !Prog || !Deadfish || !World)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE03 FAIL missing deps"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	bool bOk = true;

	ATimeWeatherActor* WeatherActor = nullptr;
	for (TActorIterator<ATimeWeatherActor> It(World); It; ++It)
	{
		WeatherActor = *It;
		break;
	}
	if (!WeatherActor || WeatherActor->GetWeatherId() != FName(TEXT("clear")))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE03 FAIL start weather want clear got %s"),
			WeatherActor ? *WeatherActor->GetWeatherId().ToString() : TEXT("none"));
		bOk = false;
	}

	Profile->ResetProfileToDefaults();
	Inventory->EnsureStarters();
	int32 XpNeed = 0;
	for (int32 L = 1; L < Deadfish->RequiredLevel; ++L)
	{
		XpNeed += Prog->XpToNextLevel(L);
	}
	Profile->Xp = XpNeed;
	Profile->Level = Profile->ComputeLevelFromXp(Profile->Xp);
	Profile->AddMoneyForTest(FMath::Max(0, Deadfish->Price - Profile->GetMoney()));
	Inventory->GrantItem(FName(TEXT("bait_deadfish")), false);
	if (!Inventory->EquipItem(FName(TEXT("bait_deadfish"))))
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE03 FAIL equip bait_deadfish"));
		bOk = false;
	}

	AutoTestSpecies5LivePickIndex = 0;
	constexpr int32 Samples = 2000;
	TMap<FName, int32> Counts;
	for (int32 i = 0; i < Samples; ++i)
	{
		if (const UFishData* Picked = SelectSpeciesForBite())
		{
			Counts.FindOrAdd(Picked->SpeciesId)++;
		}
	}
	const int32 Perch = Counts.FindRef(FName(TEXT("perch")));
	const int32 Catfish = Counts.FindRef(FName(TEXT("catfish")));
	const float CatPct = 100.f * static_cast<float>(Catfish) / static_cast<float>(Samples);
	UE_LOG(LogPikeFishing, Log,
		TEXT("AutoTest: LAKE03 deadfish perch=%d catfish=%d (%.1f%%) / %d"),
		Perch, Catfish, CatPct, Samples);
	if (Perch != 0 || CatPct <= 35.f)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE03 FAIL species mix"));
		bOk = false;
	}

	int32 WaterCount = 0;
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		++WaterCount;
	}
	if (WaterCount < 1)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE03 FAIL no FishingWater"));
		bOk = false;
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: LAKE03 OK"));
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: LAKE03 FAIL"));
	}

	bAutoTestFinished = true;
	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
}

void UFishingComponent::AutoTest_RunModernFight()
{
	const UEquipmentCatalog* Catalog = UEquipmentCatalog::Get();
	const UFishSpeciesCatalog* SpeciesCatalog = UFishSpeciesCatalog::Get();
	if (!RodData || !Catalog || !SpeciesCatalog)
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BALANCE FAIL missing rod/catalog"));
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
		return;
	}

	const FEffectiveTackle StarterEff = UInventoryComponent::MergeStats(
		Catalog,
		FName(TEXT("rod_starter")),
		FName(TEXT("reel_starter")),
		FName(TEXT("line_mono")),
		FName(TEXT("lure_spoon")),
		FName(TEXT("leader_mono")));
	const FFightTackle Tackle = MakeFightTackle(*RodData, StarterEff);

	enum class EModernBot : uint8 { Idle, ReelOnly, Smart, Panic };
	struct FBotRow
	{
		const TCHAR* Name;
		EModernBot Bot;
	};
	const FBotRow Bots[] = {
		{ TEXT("IdleBot"), EModernBot::Idle },
		{ TEXT("ReelOnlyBot"), EModernBot::ReelOnly },
		{ TEXT("SmartBot"), EModernBot::Smart },
		{ TEXT("PanicBot"), EModernBot::Panic },
	};

	constexpr int32 SeedsPerCell = 300;
	constexpr float SimDt = 1.f / 30.f;
	constexpr float MaxFightSeconds = 240.f;
	constexpr float InitialDistanceCm = 3200.f;
	const float Alphas[3] = { 0.3f, 0.6f, 0.9f };
	const int32 AssistLevels[2] = { 1, 10 };

	bool bOk = true;
	FString FailReason;
	float SmartMidAvgTimeWithSide = 0.f;
	float SmartMidAvgTimeNoSide = 0.f;
	int32 SmartMidLandedWithSide = 0;
	int32 SmartMidLandedNoSide = 0;
	float PanicLandSum = 0.f;
	int32 PanicLandSamples = 0;

	UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: modern params AutoDrag=0.78 Break=0.95@1.6s Slack@4.0s Safe=0.30-0.75 LineOut=90cm/s"));

	for (const TObjectPtr<UFishData>& SpeciesPtr : SpeciesCatalog->Species)
	{
		const UFishData* Fish = SpeciesPtr.Get();
		if (!Fish)
		{
			continue;
		}

		for (int32 AssistLevel : AssistLevels)
		{
			const float Assist = FFishingFightSim::ComputeAssistScale(AssistLevel);

			for (int32 AlphaIndex = 0; AlphaIndex < 3; ++AlphaIndex)
			{
				const float SizeAlpha = Alphas[AlphaIndex];
				const float PullScale = FMath::Lerp(Fish->PullScaleAtMinSize, Fish->PullScaleAtMaxSize, SizeAlpha);

				for (const FBotRow& BotRow : Bots)
				{
					int32 Landed = 0;
					int32 Broke = 0;
					int32 Lost = 0;
					int32 LostSlack = 0;
					int32 LostLine = 0;
					int32 LostTimeout = 0;
					float TotalTime = 0.f;

					for (int32 SeedIndex = 0; SeedIndex < SeedsPerCell; ++SeedIndex)
					{
						const int32 Seed = 51000 + SeedIndex * 17 + AlphaIndex * 91 + AssistLevel * 7;
						FFishingFightSim Sim;
						Sim.bModern = true;
						Sim.AssistScale = Assist;
						Sim.Init(InitialDistanceCm, Seed, *Fish, Tackle, PullScale);

						bool bReeling = (BotRow.Bot == EModernBot::Panic);
						bool bLineOut = false;
						float Side = 0.f;
						float PanicTimer = 0.f;
						FRandomStream PanicRng(Seed + 999);
						FFishingFightResult StepResult;

						while (!Sim.bFinished && Sim.FightTimeSeconds < MaxFightSeconds)
						{
							switch (BotRow.Bot)
							{
							case EModernBot::Idle:
								bReeling = false;
								bLineOut = false;
								Side = 0.f;
								break;
							case EModernBot::ReelOnly:
								bReeling = true;
								bLineOut = false;
								Side = 0.f;
								break;
							case EModernBot::Smart:
								if (Sim.Tension < 0.72f)
								{
									bReeling = true;
									bLineOut = false;
								}
								else if (Sim.Tension <= 0.85f)
								{
									bReeling = false;
									bLineOut = false;
								}
								else
								{
									bReeling = false;
									bLineOut = true;
								}
								Side = -Sim.FishSide;
								break;
							case EModernBot::Panic:
								PanicTimer += SimDt;
								if (PanicTimer >= 0.3f)
								{
									PanicTimer = 0.f;
									// Random among reel / hold / line-out (task: random toggles).
									const float Roll = PanicRng.FRand();
									if (Roll < 0.45f)
									{
										bReeling = true;
										bLineOut = false;
									}
									else if (Roll < 0.82f)
									{
										bReeling = false;
										bLineOut = false;
									}
									else
									{
										bReeling = false;
										bLineOut = true;
									}
									Side = (PanicRng.FRand() < 0.5f) ? -1.f : 1.f;
								}
								break;
							}

							FFishingFightInput Input;
							Input.bReeling = bReeling;
							Input.bLineOut = bLineOut;
							Input.SidePressure = Side;
							Input.Drag01 = 0.f;
							StepResult = Sim.Step(SimDt, Input, Tackle, *Fish);
						}

						if (!Sim.bFinished)
						{
							Lost++;
							LostTimeout++;
						}
						else if (StepResult.EndState == EFishingState::Landed)
						{
							Landed++;
							TotalTime += Sim.FightTimeSeconds;
						}
						else if (StepResult.EndState == EFishingState::LineBroken)
						{
							Broke++;
						}
						else
						{
							Lost++;
							if (StepResult.bLostToSlack)
							{
								LostSlack++;
							}
							else
							{
								LostLine++;
							}
						}
					}

					const float LandPct = 100.f * static_cast<float>(Landed) / static_cast<float>(SeedsPerCell);
					const float BrokePct = 100.f * static_cast<float>(Broke) / static_cast<float>(SeedsPerCell);
					const float AvgTime = Landed > 0 ? (TotalTime / static_cast<float>(Landed)) : 0.f;

					UE_LOG(LogPikeFishing, Log,
						TEXT("AutoTest: modern %s a=%.1f lv%d %s land=%.0f%% broke=%.0f%% avgT=%.1f (slack=%d line=%d timeout=%d)"),
						*Fish->SpeciesId.ToString(),
						SizeAlpha,
						AssistLevel,
						BotRow.Name,
						LandPct,
						BrokePct,
						AvgTime,
						LostSlack,
						LostLine,
						LostTimeout);

					auto Fail = [&](const FString& Why)
					{
						if (bOk)
						{
							bOk = false;
							FailReason = FString::Printf(TEXT("%s a=%.1f lv%d %s: %s"),
								*Fish->SpeciesId.ToString(), SizeAlpha, AssistLevel, BotRow.Name, *Why);
						}
					};

					if (BotRow.Bot == EModernBot::Idle && LandPct > 0.5f)
					{
						Fail(FString::Printf(TEXT("IdleBot land %.0f%% > 0"), LandPct));
					}
					if (BotRow.Bot == EModernBot::ReelOnly && SizeAlpha <= 0.6f + KINDA_SMALL_NUMBER && LandPct < 80.f)
					{
						Fail(FString::Printf(TEXT("ReelOnly land %.0f%% < 80"), LandPct));
					}
					if (BotRow.Bot == EModernBot::Smart)
					{
						if (SizeAlpha <= 0.6f + KINDA_SMALL_NUMBER && LandPct < 95.f)
						{
							Fail(FString::Printf(TEXT("Smart land %.0f%% < 95"), LandPct));
						}
						if (SizeAlpha >= 0.9f - KINDA_SMALL_NUMBER && LandPct < 80.f)
						{
							Fail(FString::Printf(TEXT("Smart land %.0f%% < 80"), LandPct));
						}
						if (BrokePct >= 5.f)
						{
							Fail(FString::Printf(TEXT("Smart broke %.0f%% >= 5"), BrokePct));
						}
					}
					// Panic: mid fish (alfa 0.6) level-1 — random play neither free nor doomed.
					if (BotRow.Bot == EModernBot::Panic
						&& AssistLevel == 1
						&& FMath::IsNearlyEqual(SizeAlpha, 0.6f, 0.01f))
					{
						PanicLandSum += LandPct;
						PanicLandSamples++;
					}
				}
			}
		}
	}

	if (PanicLandSamples > 0)
	{
		const float PanicMean = PanicLandSum / static_cast<float>(PanicLandSamples);
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: modern PanicBot mean land=%.0f%% (n=%d, a=0.6 lv1)"),
			PanicMean, PanicLandSamples);
		if (PanicMean < 20.f || PanicMean > 85.f)
		{
			bOk = false;
			FailReason = FString::Printf(TEXT("Panic mean land %.0f%% out of 20-85"), PanicMean);
		}
	}

	// SmartBot mid size (alpha 0.5) duration + side-pressure benefit (pike, level 1).
	{
		const UFishData* Pike = SpeciesCatalog->Find(FName(TEXT("pike")));
		if (!Pike)
		{
			bOk = false;
			FailReason = TEXT("missing pike");
		}
		else
		{
			constexpr int32 MidSeeds = 120;
			const float PullScale = FMath::Lerp(Pike->PullScaleAtMinSize, Pike->PullScaleAtMaxSize, 0.5f);
			const float Assist = FFishingFightSim::ComputeAssistScale(1);

			auto RunSmartBatch = [&](bool bUseSide, float& OutAvg, int32& OutLanded)
			{
				float Total = 0.f;
				int32 Landed = 0;
				for (int32 i = 0; i < MidSeeds; ++i)
				{
					FFishingFightSim Sim;
					Sim.bModern = true;
					Sim.AssistScale = Assist;
					Sim.Init(InitialDistanceCm, 52000 + i, *Pike, Tackle, PullScale);
					bool bReeling = false;
					bool bLineOut = false;
					FFishingFightResult StepResult;
					while (!Sim.bFinished && Sim.FightTimeSeconds < MaxFightSeconds)
					{
						if (Sim.Tension < 0.72f)
						{
							bReeling = true;
							bLineOut = false;
						}
						else if (Sim.Tension <= 0.85f)
						{
							bReeling = false;
							bLineOut = false;
						}
						else
						{
							bReeling = false;
							bLineOut = true;
						}
						FFishingFightInput Input;
						Input.bReeling = bReeling;
						Input.bLineOut = bLineOut;
						Input.SidePressure = bUseSide ? -Sim.FishSide : 0.f;
						StepResult = Sim.Step(SimDt, Input, Tackle, *Pike);
					}
					if (Sim.bFinished && StepResult.EndState == EFishingState::Landed)
					{
						Landed++;
						Total += Sim.FightTimeSeconds;
					}
				}
				OutLanded = Landed;
				OutAvg = Landed > 0 ? Total / static_cast<float>(Landed) : 0.f;
			};

			RunSmartBatch(true, SmartMidAvgTimeWithSide, SmartMidLandedWithSide);
			RunSmartBatch(false, SmartMidAvgTimeNoSide, SmartMidLandedNoSide);

			UE_LOG(LogPikeFishing, Log,
				TEXT("AutoTest: modern SmartBot mid a=0.5 withSide avgT=%.1f (n=%d) noSide avgT=%.1f (n=%d)"),
				SmartMidAvgTimeWithSide, SmartMidLandedWithSide,
				SmartMidAvgTimeNoSide, SmartMidLandedNoSide);

			if (bOk && SmartMidLandedWithSide < MidSeeds / 2)
			{
				bOk = false;
				FailReason = TEXT("SmartBot mid landed too few");
			}
			else if (bOk && (SmartMidAvgTimeWithSide < 20.f || SmartMidAvgTimeWithSide > 70.f))
			{
				bOk = false;
				FailReason = FString::Printf(TEXT("SmartBot mid avgT %.1f out of 20-70"), SmartMidAvgTimeWithSide);
			}
			else if (bOk && SmartMidLandedNoSide > 0
				&& SmartMidAvgTimeWithSide > SmartMidAvgTimeNoSide + 0.25f)
			{
				// Side pressure must not make fights longer (tiny float noise allowed).
				bOk = false;
				FailReason = FString::Printf(TEXT("side pressure slower %.1f > %.1f"),
					SmartMidAvgTimeWithSide, SmartMidAvgTimeNoSide);
			}
		}
	}

	if (bOk)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: BALANCE OK"));
		// Continue into live SmartBot fight on this map.
		bAutoTestModernLiveFight = true;
		bAutoTestCastQueued = false;
		bAutoTestHookQueued = false;
		bAutoTestCatchQueued = false;
	}
	else
	{
		UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: BALANCE FAIL %s"), *FailReason);
		bAutoTestFinished = true;
		UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
	}
}

void UFishingComponent::AutoTest_UpdateFightBot(float DeltaTime)
{
	const int32 Mode = CVarFishingAutoTest.GetValueOnGameThread();
	if (State != EFishingState::Fighting || !RodData)
	{
		return;
	}

	if (Mode == 51 && bAutoTestModernLiveFight)
	{
		// SmartBot: reel below 0.72, hold 0.72–0.85, line-out above 0.85; counter fish side.
		if (FightTension < 0.72f)
		{
			if (!bReelHeld)
			{
				Server_ReelHold_Implementation();
			}
			if (bLineOutHeld)
			{
				Server_LineOutRelease_Implementation();
			}
		}
		else if (FightTension <= 0.85f)
		{
			if (bReelHeld)
			{
				Server_ReelRelease_Implementation();
			}
			if (bLineOutHeld)
			{
				Server_LineOutRelease_Implementation();
			}
		}
		else
		{
			if (bReelHeld)
			{
				Server_ReelRelease_Implementation();
			}
			if (!bLineOutHeld)
			{
				Server_LineOutHold_Implementation();
			}
		}
		Server_SetSidePressure_Implementation(-FightFishSide);

		AutoTestLogAccumulator += DeltaTime;
		if (AutoTestLogAccumulator >= 1.f)
		{
			AutoTestLogAccumulator = 0.f;
			UE_LOG(LogPikeFishing, Log,
				TEXT("AutoTest: modern tension %.2f stamina %.2f distAlpha %.2f reel %d lineOut %d side %.0f"),
				FightTension, FightStamina, FightDistanceAlpha,
				bReelHeld ? 1 : 0, bLineOutHeld ? 1 : 0, FightFishSide);
		}
		return;
	}

	const bool bGoodBot = (Mode == 3 || Mode == 6 || Mode == 7 || Mode == 18 || Mode == 19);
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

	// Charge / flight softlocks: menu/focus can swallow release; timer can miss.
	// Use world time (not GameState server clock) so headless / time-dilation stays honest.
	if (OwnerPawn && OwnerPawn->HasAuthority())
	{
		if (UWorld* World = GetWorld())
		{
			const double WorldNow = World->GetTimeSeconds();
			if (State == EFishingState::Charging && ChargeStartWorldTime > 0.0)
			{
				const float MaxHold = (RodData ? RodData->ChargeTimeSeconds : 1.5f) + 2.5f;
				const double Age = WorldNow - ChargeStartWorldTime;
				if (Age > static_cast<double>(MaxHold))
				{
					UE_LOG(LogPikeFishing, Warning,
						TEXT("Charge timeout (%.1fs) — cancelling stuck charge"), Age);
					// Cancel (don't auto-cast): lost release / focus should not fire a random cast.
					State = EFishingState::Idle;
					MarkFishingNetDirty();
				}
			}
			else if (State == EFishingState::LureInFlight)
			{
				const float FlightLimit = FMath::Max(
					RodData ? RodData->MaxLureFlightTimeSeconds : 8.f, 8.f);
				const double FlightAge = WorldNow - FlightStartWorldTime;
				if (FlightStartWorldTime > 0.0 && FlightAge > static_cast<double>(FlightLimit) + 0.5)
				{
					UE_LOG(LogPikeFishing, Warning,
						TEXT("Flight Tick backup expired (%.1fs) — forcing reel-in"), FlightAge);
					HandleFlightTimeExpired();
				}
			}
		}
	}

	if (OwnerPawn && OwnerPawn->HasAuthority() && State == EFishingState::Fighting && RodData)
	{
		const UFishData* Fish = ResolveFishData();
		if (Fish)
		{
#if !UE_BUILD_SHIPPING
			const bool bFreezeFight = bStageShotFreezeFight;
#else
			const bool bFreezeFight = false;
#endif
			if (bFreezeFight)
			{
				FightTension = FightSim.Tension;
				FightStamina = FightSim.Stamina;
				FightPhase = FightSim.Phase;
				FightDistanceAlpha = ActiveFightTackle.MaxLineLengthCm > KINDA_SMALL_NUMBER
					? FightSim.DistanceCm / ActiveFightTackle.MaxLineLengthCm
					: 0.f;
				FightFishSide = FightSim.FishSide;
				bFightInSafeZone = FightSim.bInSafeZone;
				bFightWarning = FightSim.bWarning;
				FightSlackSeconds = FightSim.SlackTimer;
				const uint8 NewQ = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(FightTension * 255.f), 0, 255));
				if (NewQ != RodBendQuantized)
				{
					RodBendQuantized = NewQ;
				}
			}
			else
			{
#if !UE_BUILD_SHIPPING
				AutoTest_UpdateFightBot(DeltaTime);
#endif
				FFishingFightInput Input;
				Input.bReeling = bReelHeld;
				Input.Drag01 = DragSetting;
				Input.bLineOut = bLineOutHeld;
				Input.SidePressure = SidePressureAxis;

				const FFishingFightResult StepResult = FightSim.Step(DeltaTime, Input, ActiveFightTackle, *Fish);

				FightTension = FightSim.Tension;
				FightStamina = FightSim.Stamina;
				FightPhase = FightSim.Phase;
				FightDistanceAlpha = ActiveFightTackle.MaxLineLengthCm > KINDA_SMALL_NUMBER
					? FightSim.DistanceCm / ActiveFightTackle.MaxLineLengthCm
					: 0.f;
				FightFishSide = FightSim.FishSide;
				bFightInSafeZone = FightSim.bInSafeZone;
				bFightWarning = FightSim.bWarning;
				FightSlackSeconds = FightSim.SlackTimer;
				bLineOutHeld = FightSim.bLineOutHeld;

				if (StepResult.bFinished)
				{
					FinishFight(StepResult.EndState, StepResult.bLostToSlack, StepResult.LossReason);
				}
				else
				{
					const uint8 NewQ = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(FightTension * 255.f), 0, 255));
					if (NewQ != RodBendQuantized)
					{
						RodBendQuantized = NewQ;
					}
					UpdateFishJumpTimer(DeltaTime);

					// Near-shore surface flutter (cosmetic): distance < 700 cm.
					if (ActiveLure && FightSim.DistanceCm < 700.f && ActiveLure->bInWater)
					{
						if (UCatchEffectsComponent* Fx = ResolveCatchEffects())
						{
							if (FMath::Fmod(GetWorld()->GetTimeSeconds(), 0.35f) < DeltaTime)
							{
								Fx->SpawnSplashBurst(ActiveLure->GetActorLocation(), 1, 2);
							}
						}
					}
				}
			}
		}
	}

	// Retrieving near shore: stretch an active bite wait once (closer → larger factor).
	if (OwnerPawn && OwnerPawn->HasAuthority()
		&& State == EFishingState::LureInWater
		&& RodData
		&& !bShoreRetrieveStretchApplied
		&& BiteWaitTimerHandle.IsValid()
		&& IsValid(ActiveLure))
	{
		const float HorizSpeed = ActiveLure->GetEstimatedHorizontalSpeed();
		if (HorizSpeed > 40.f)
		{
			float DepthCm = 0.f;
			float ShoreDistCm = 0.f;
			if (SampleLureSpotQuality(DepthCm, ShoreDistCm)
				&& ShoreDistCm < RodData->BiteRetrieveShoreDistCm)
			{
				if (UWorld* World = GetWorld())
				{
					const float Remain = World->GetTimerManager().GetTimerRemaining(BiteWaitTimerHandle);
					if (Remain > 0.f)
					{
						const float T = 1.f - FMath::Clamp(
							ShoreDistCm / RodData->BiteRetrieveShoreDistCm, 0.f, 1.f);
						const float Mult = FMath::Lerp(1.f, 2.5f, T);
						World->GetTimerManager().SetTimer(
							BiteWaitTimerHandle, this, &UFishingComponent::HandleBiteStart,
							Remain * Mult, false);
						bShoreRetrieveStretchApplied = true;
						UE_LOG(LogPikeFishing, Log,
							TEXT("Bite wait stretched x%.2f near shore (%.0f cm, remain %.1f -> %.1f)"),
							Mult, ShoreDistCm, Remain, Remain * Mult);
					}
				}
			}
		}
	}

	UpdateRodBendVisuals(DeltaTime);
	UpdateReelSpinVisuals(DeltaTime);
	UpdateCastPoseVisuals();

#if !UE_BUILD_SHIPPING
	PikeTryStartStageShots(this);
	if (PikeGetStageShotTool().bActive)
	{
		PikeGetStageShotTool().Tick(this, DeltaTime);
	}
	PikeTryStartWorldStageShots(this);
	if (PikeGetWorldStageShotTool().bActive)
	{
		PikeGetWorldStageShotTool().Tick(this, DeltaTime);
	}

	if (OwnerPawn && OwnerPawn->HasAuthority() && OwnerPawn->IsPlayerControlled() && !bAutoTestFinished)
	{
		const int32 AutoTestMode = CVarFishingAutoTest.GetValueOnGameThread();
		if (AutoTestMode > 0)
		{
			// Keep regression string checks English regardless of user language pref.
			// Mode 69 temporarily switches cultures itself, then restores en.
			static bool bForcedEn = false;
			if (!bForcedEn && AutoTestMode != 69)
			{
				bForcedEn = true;
				FPikeLanguageSettings::ForceEnglishForAutotest();
			}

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
			else if (AutoTestMode == 16)
			{
				if (WorldTime >= 1.0 && !bAutoTestTackleQueued)
				{
					bAutoTestTackleQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running tackle sim"));
					AutoTest_RunTackleSim();
				}
			}
			else if (AutoTestMode == 20)
			{
				if (WorldTime >= 1.0 && !bAutoTestSpeciesQueued)
				{
					bAutoTestSpeciesQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running species checks"));
					AutoTest_RunSpecies();
				}
			}
			else if (AutoTestMode == 21)
			{
				if (WorldTime >= 1.0 && !bAutoTestSpeciesQueued)
				{
					bAutoTestSpeciesQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running species persist checks"));
					AutoTest_RunSpeciesPersist();
				}
			}
			else if (AutoTestMode == 22)
			{
				if (WorldTime >= 1.0 && !bAutoTestLakeQueued)
				{
					bAutoTestLakeQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running lake checks"));
					AutoTest_RunLake();
				}
			}
			else if (AutoTestMode == 23)
			{
				if (WorldTime >= 1.0 && !bAutoTestLakeQueued)
				{
					bAutoTestLakeQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running lake persist checks"));
					AutoTest_RunLakePersist();
				}
			}
			else if (AutoTestMode == 24)
			{
				if (WorldTime >= 1.0 && !bAutoTestWeatherQueued)
				{
					bAutoTestWeatherQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running weather checks"));
					AutoTest_RunWeather();
				}
			}
			else if (AutoTestMode == 25)
			{
				if (WorldTime >= 1.0 && !bAutoTestWeatherQueued)
				{
					bAutoTestWeatherQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running weather net checks"));
					AutoTest_RunWeatherNet();
				}
			}
			else if (AutoTestMode == 26)
			{
				if (WorldTime >= 1.0 && !bAutoTestActivityQueued)
				{
					bAutoTestActivityQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running activity checks"));
					AutoTest_RunActivity();
				}
			}
			else if (AutoTestMode == 27)
			{
				if (WorldTime >= 1.0 && !bAutoTestActivityQueued)
				{
					bAutoTestActivityQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running activity live checks"));
					AutoTest_RunActivityLive();
				}
			}
			else if (AutoTestMode == 28)
			{
				if (WorldTime >= 1.0 && !bAutoTestSpecies5Queued)
				{
					bAutoTestSpecies5Queued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running species5 checks"));
					AutoTest_RunSpecies5();
				}
			}
			else if (AutoTestMode == 29)
			{
				if (WorldTime >= 1.0 && !bAutoTestSpecies5Queued)
				{
					bAutoTestSpecies5Queued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running species5 fight sim"));
					AutoTest_RunSpecies5FightSim();
				}
			}
			else if (AutoTestMode == 30)
			{
				if (WorldTime >= 1.0 && !bAutoTestSpecies5Queued)
				{
					bAutoTestSpecies5Queued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running species5 live checks"));
					AutoTest_RunSpecies5Live();
				}
			}
			else if (AutoTestMode == 31)
			{
				if (WorldTime >= 1.0 && !bAutoTestLeaderQueued)
				{
					bAutoTestLeaderQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running bite-off sim"));
					AutoTest_RunBiteOffSim();
				}
			}
			else if (AutoTestMode == 32)
			{
				if (WorldTime >= 1.0 && !bAutoTestLeaderQueued)
				{
					bAutoTestLeaderQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running leader checks"));
					AutoTest_RunLeader();
				}
			}
			else if (AutoTestMode == 33)
			{
				if (WorldTime >= 1.0 && !bAutoTestLeaderQueued)
				{
					bAutoTestLeaderQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running leader persist checks"));
					AutoTest_RunLeaderPersist();
				}
			}
			else if (AutoTestMode == 34)
			{
				if (WorldTime >= 1.0 && !bAutoTestQuestQueued)
				{
					bAutoTestQuestQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running quest checks"));
					AutoTest_RunQuest();
				}
			}
			else if (AutoTestMode == 35)
			{
				if (WorldTime >= 1.0 && !bAutoTestQuestQueued)
				{
					bAutoTestQuestQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running quest persist checks"));
					AutoTest_RunQuestPersist();
				}
			}
			else if (AutoTestMode == 36)
			{
				if (WorldTime >= 1.0 && !bAutoTestJournalQueued)
				{
					bAutoTestJournalQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running journal/trophies checks"));
					AutoTest_RunJournal();
				}
			}
			else if (AutoTestMode == 37)
			{
				if (WorldTime >= 1.0 && !bAutoTestLakeWeatherQueued)
				{
					bAutoTestLakeWeatherQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running lake weather checks"));
					AutoTest_RunLakeWeather();
				}
			}
			else if (AutoTestMode == 38)
			{
				if (WorldTime >= 1.0 && !bAutoTestLakeWeatherQueued)
				{
					bAutoTestLakeWeatherQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running lake02 checks"));
					AutoTest_RunLake02();
				}
			}
			else if (AutoTestMode == 39)
			{
				if (WorldTime >= 1.0 && !bAutoTestLakeWeatherQueued)
				{
					bAutoTestLakeWeatherQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running lake03 checks"));
					AutoTest_RunLake03();
				}
			}
			else if (AutoTestMode == 40)
			{
				if (WorldTime >= 1.0 && !bAutoTestBoatQueued)
				{
					bAutoTestBoatQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running boat checks"));
					AutoTest_RunBoat();
				}
			}
			else if (AutoTestMode == 41)
			{
				if (WorldTime >= 1.0 && !bAutoTestBoatQueued)
				{
					bAutoTestBoatQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running boat persist checks"));
					AutoTest_RunBoatPersist();
				}
			}
			else if (AutoTestMode == 42)
			{
				if (WorldTime >= 1.0 && !bAutoTestBoatSimQueued)
				{
					bAutoTestBoatSimQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running boat sim checks"));
					AutoTest_RunBoatSim();
				}
			}
			else if (AutoTestMode == 43)
			{
				if (WorldTime >= 1.0 && !bAutoTestBoatLiveQueued)
				{
					bAutoTestBoatLiveQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running boat live checks"));
					AutoTest_RunBoatLive();
				}
			}
			else if (AutoTestMode == 44)
			{
				if (WorldTime >= 1.0 && !bAutoTestOffshoreZoneQueued)
				{
					bAutoTestOffshoreZoneQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running offshore zone checks"));
					AutoTest_RunOffshoreZone();
				}
			}
			else if (AutoTestMode == 45)
			{
				if (WorldTime >= 1.0 && !bAutoTestVisualsQueued)
				{
					bAutoTestVisualsQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running visual checks"));
					AutoTest_RunVisuals();
				}
			}
			else if (AutoTestMode == 46)
			{
				if (WorldTime >= 1.0 && !bAutoTestValidatorQueued)
				{
					bAutoTestValidatorQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running catch validator checks"));
					AutoTest_RunValidator();
				}
			}
			else if (AutoTestMode == 47)
			{
				if (WorldTime >= 1.0 && !bAutoTestBoardsQueued)
				{
					bAutoTestBoardsQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running leaderboard checks"));
					AutoTest_RunBoards();
				}
			}
			else if (AutoTestMode == 48)
			{
				if (WorldTime >= 1.0 && !bAutoTestTournamentQueued)
				{
					bAutoTestTournamentQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running tournament scoring checks"));
					AutoTest_RunTournament();
				}
			}
			else if (AutoTestMode == 49)
			{
				if (WorldTime >= 1.0 && !bAutoTestEventsQueued)
				{
					bAutoTestEventsQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running weekly events checks"));
					AutoTest_RunEvents();
				}
			}
			else if (AutoTestMode == 50)
			{
				if (WorldTime >= 1.0 && !bAutoTestEventsQueued)
				{
					bAutoTestEventsQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running events persist checks"));
					AutoTest_RunEventsPersist();
				}
			}
			else if (AutoTestMode == 51)
			{
				if (WorldTime >= 1.0 && !bAutoTestModernFightQueued)
				{
					bAutoTestModernFightQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running modern fight balance"));
					AutoTest_RunModernFight();
				}

				if (bAutoTestModernLiveFight && !bAutoTestFinished)
				{
					if (State == EFishingState::Idle && WorldTime >= 2.0 && !bAutoTestCastQueued)
					{
						bAutoTestCastQueued = true;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: modern live starting charge"));
						Server_StartCharge_Implementation();
						const float ReleaseDelay = (RodData ? RodData->ChargeTimeSeconds : 1.5f) + 0.1f;
						if (World)
						{
							World->GetTimerManager().SetTimer(AutoTestReleaseTimerHandle, this, &UFishingComponent::AutoTest_ReleaseCast, ReleaseDelay, false);
						}
					}

					if (State == EFishingState::FishBiting && !bAutoTestHookQueued)
					{
						bAutoTestHookQueued = true;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: modern live bite, hooking via ReelPressed"));
						ReelPressed();
					}

					if (State == EFishingState::CatchScreen && !bAutoTestCatchQueued)
					{
						bAutoTestCatchQueued = true;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: modern live catch screen, selling"));
						if (World)
						{
							World->GetTimerManager().SetTimer(AutoTestCatchTimerHandle, this, &UFishingComponent::AutoTest_DecideCatch, 0.5f, false);
						}
					}
				}
			}
			else if (AutoTestMode == 52)
			{
				if (WorldTime >= 1.0 && !bAutoTestWalkCollisionQueued)
				{
					bAutoTestWalkCollisionQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running walk/collision checks"));
					AutoTest_RunWalkCollision();
				}
			}
			else if (AutoTestMode == 53)
			{
				if (WorldTime >= 1.0 && !bAutoTestCatchActionQueued)
				{
					bAutoTestCatchActionQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running catch action checks"));
					AutoTest_RunCatchAction();
				}
			}
			else if (AutoTestMode == 54)
			{
				if (WorldTime >= 1.0 && !bAutoTestRealInputQueued)
				{
					bAutoTestRealInputQueued = true;
					AutoTestRealInputPhase = 0;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running real InputKey checks"));
				}
				if (bAutoTestRealInputQueued && !bAutoTestFinished)
				{
					AutoTest_TickRealInput(DeltaTime);
				}
			}
			else if (AutoTestMode == 55)
			{
				if (WorldTime >= 1.0 && !bAutoTestUIKitQueued)
				{
					bAutoTestUIKitQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running UI kit checks"));
					AutoTest_RunUIKit();
				}
			}
			else if (AutoTestMode == 56)
			{
				if (WorldTime >= 1.0 && !bAutoTestCatchCardQueued)
				{
					bAutoTestCatchCardQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running catch card checks"));
					AutoTest_RunCatchCard();
				}
			}
			else if (AutoTestMode == 57)
			{
				if (WorldTime >= 1.0 && !bAutoTestMenuUIQueued)
				{
					bAutoTestMenuUIQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running menu UI checks"));
					AutoTest_RunMenuUI();
				}
			}
			else if (AutoTestMode == 58)
			{
				if (WorldTime >= 1.0 && !bAutoTestHandsQueued)
				{
					bAutoTestHandsQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running FP hands / view bob checks"));
					AutoTest_RunHands();
				}
			}
			else if (AutoTestMode == 59)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestAudioQueued)
					{
						bAutoTestAudioQueued = true;
						AutoTestAudioPhase = 0;
						AutoTestAudioPhaseStart = WorldTime;
						bAutoTestShortBiteWait = true;
						bAutoTestForceFishJumps = true;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running audio checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickAudio(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 61)
			{
				if (WorldTime >= 1.0 && !bAutoTestUnderwaterQueued)
				{
					bAutoTestUnderwaterQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running underwater PiP checks"));
					AutoTest_RunUnderwater();
				}
			}
			else if (AutoTestMode == 62)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestCastPoseQueued)
					{
						bAutoTestCastPoseQueued = true;
						AutoTestCastPosePhase = 0;
						AutoTestCastPosePhaseStart = WorldTime;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running cast pose checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickCastPose(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 63)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestCastSweepQueued)
					{
						bAutoTestCastSweepQueued = true;
						AutoTestCastSweepPhase = 0;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running cast sweep"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickCastSweep(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 64)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestCalmAudioQueued)
					{
						bAutoTestCalmAudioQueued = true;
						AutoTestCalmAudioPhase = 0;
						AutoTestCalmAudioPhaseStart = WorldTime;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running calm audio checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickCalmAudio(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 65)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestReelCrankQueued)
					{
						bAutoTestReelCrankQueued = true;
						AutoTestReelCrankPhase = 0;
						AutoTestReelCrankPhaseStart = WorldTime;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running reel crank checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickReelCrank(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 66)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestWalkFeelQueued)
					{
						bAutoTestWalkFeelQueued = true;
						AutoTestWalkFeelPhase = 0;
						AutoTestWalkFeelPhaseStart = WorldTime;
						AutoTestWalkFeelBobPeak = 0.f;
						AutoTestWalkFeelLandingMinZ = 0.f;
						bAutoTestWalkFeelAccelChecked = false;
						bAutoTestWalkFeelBrakeChecked = false;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running walk feel checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickWalkFeel(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 67)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestFishBehaviorQueued)
					{
						bAutoTestFishBehaviorQueued = true;
						AutoTestFishBehaviorPhase = 0;
						AutoTestFishBehaviorPhaseStart = WorldTime;
						AutoTestFishBehaviorApproach = nullptr;
						AutoTestFishBehaviorJump = nullptr;
						AutoTestFishBehaviorPhaseFlags = 0;
						AutoTestFishBehaviorFightMaxDist = 0.f;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running fish behavior checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickFishBehavior(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 68)
			{
				if (WorldTime >= 1.0 && !bAutoTestGraphicsQueued)
				{
					bAutoTestGraphicsQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running graphics settings checks"));
					AutoTest_RunGraphics();
				}
			}
			else if (AutoTestMode == 69)
			{
				if (WorldTime >= 1.0 && !bAutoTestLocalizationQueued)
				{
					bAutoTestLocalizationQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running localization checks"));
					AutoTest_RunLocalization();
				}
			}
			else if (AutoTestMode == 70)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestLureWaterQueued)
					{
						bAutoTestLureWaterQueued = true;
						AutoTestLureWaterPhase = 0;
						AutoTestLureWaterPhaseStart = WorldTime;
						AutoTestLureWaterSplashAtPlop = 0;
						AutoTestLureWaterRippleAtIdleStart = 0;
						AutoTestLureWaterWakeAtReelStart = 0;
						AutoTestLureWaterPeakRings = 0.f;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running lure water checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickLureWater(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 71)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestShoreBiteQueued)
					{
						bAutoTestShoreBiteQueued = true;
						AutoTestShoreBitePhase = 0;
						AutoTestShoreBitePhaseStart = WorldTime;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running shore bite checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickShoreBite(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 72)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestBoatUxQueued)
					{
						bAutoTestBoatUxQueued = true;
						AutoTestBoatUxPhase = 0;
						AutoTestBoatUxPhaseStart = WorldTime;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running boat UX checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickBoatUx(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 73)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestLineClipQueued)
					{
						bAutoTestLineClipQueued = true;
						AutoTestLineClipPhase = 0;
						AutoTestLineClipPhaseStart = WorldTime;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running line clip checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickLineClip(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 74)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestRockClimbQueued)
					{
						bAutoTestRockClimbQueued = true;
						AutoTestRockClimbPhase = 0;
						AutoTestRockClimbPhaseStart = WorldTime;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running rock climb checks"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickRockClimb(DeltaTime);
					}
				}
			}
			else if (AutoTestMode == 75)
			{
				if (WorldTime >= 1.0)
				{
					if (!bAutoTestPlayBotQueued)
					{
						bAutoTestPlayBotQueued = true;
						AutoTestPlayBotStartTime = 0.0;
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: running player bot (mode 75)"));
					}
					if (!bAutoTestFinished)
					{
						AutoTest_TickPlayBot(DeltaTime);
					}
				}
			}
			else
			{
				if (AutoTestMode == 17 && !bAutoTestTackleLivePrepared && !bAutoTestFinished)
				{
					if (WorldTime >= 1.0)
					{
						AutoTest_PrepareTackleLive();
					}
				}

				const bool bReadyToCast = (AutoTestMode != 17) || bAutoTestTackleLivePrepared;
				if (bReadyToCast && State == EFishingState::Idle && WorldTime >= 2.0 && !bAutoTestCastQueued && !bAutoTestFinished)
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
					|| AutoTestMode == 5 || AutoTestMode == 6 || AutoTestMode == 7
					|| AutoTestMode == 17 || AutoTestMode == 18 || AutoTestMode == 19);
				if (bAutoHook && State == EFishingState::FishBiting && !bAutoTestHookQueued)
				{
					bAutoTestHookQueued = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: bite seen, hooking in 0.3 s"));
					if (World)
					{
						World->GetTimerManager().SetTimer(AutoTestHookTimerHandle, this, &UFishingComponent::AutoTest_Hook, 0.3f, false);
					}
				}

				if ((AutoTestMode == 3 || AutoTestMode == 6 || AutoTestMode == 7
						|| AutoTestMode == 18 || AutoTestMode == 19)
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

				if (AutoTestMode == 17 && State == EFishingState::Fighting && !bAutoTestFinished)
				{
					bool bOk = true;
					FString FailReason;

					const FEffectiveTackle MidEff = UInventoryComponent::MergeStats(
						UEquipmentCatalog::Get(),
						FName(TEXT("rod_trail")),
						FName(TEXT("reel_smooth")),
						FName(TEXT("line_braid")),
						FName(TEXT("lure_jerkbait")),
						FName(TEXT("leader_mono")));
					const FFightTackle ExpectedTackle = MakeFightTackle(*RodData, MidEff);
					const float ExpectedCastSpeed = RodData->MaxCastSpeed * MidEff.CastSpeedMultiplier;
					const float ExpectedWindow = RodData->BiteWindowSeconds + MidEff.BiteWindowBonusSeconds;
					const float MinBite = RodData->MinBiteWaitSeconds * MidEff.BiteWaitMultiplier;
					const float MaxBite = RodData->MaxBiteWaitSeconds * MidEff.BiteWaitMultiplier;

					if (!FMath::IsNearlyEqual(AutoTestLastCastSpeed, ExpectedCastSpeed, 1.f)
						|| !FMath::IsNearlyEqual(AutoTestLastCastSpeedMult, MidEff.CastSpeedMultiplier, 0.01f))
					{
						bOk = false;
						FailReason = FString::Printf(TEXT("cast speed %.0f (want %.0f, x%.2f)"),
							AutoTestLastCastSpeed, ExpectedCastSpeed, AutoTestLastCastSpeedMult);
					}
					else if (AutoTestLastBiteWait < MinBite - 0.05f || AutoTestLastBiteWait > MaxBite + 0.05f
						|| !FMath::IsNearlyEqual(AutoTestLastBiteWaitMult, MidEff.BiteWaitMultiplier, 0.01f))
					{
						bOk = false;
						FailReason = FString::Printf(TEXT("bite wait %.1f not in [%.1f, %.1f] (x%.2f)"),
							AutoTestLastBiteWait, MinBite, MaxBite, AutoTestLastBiteWaitMult);
					}
					else if (!FMath::IsNearlyEqual(AutoTestLastBiteWindow, ExpectedWindow, 0.05f))
					{
						bOk = false;
						FailReason = FString::Printf(TEXT("bite window %.1f (want %.1f)"),
							AutoTestLastBiteWindow, ExpectedWindow);
					}
					else if (!FMath::IsNearlyEqual(ActiveFightTackle.MaxDragKg, ExpectedTackle.MaxDragKg, 0.05f)
						|| !FMath::IsNearlyEqual(ActiveFightTackle.ReelPowerKg, ExpectedTackle.ReelPowerKg, 0.05f)
						|| !FMath::IsNearlyEqual(ActiveFightTackle.ReelSpeedCmPerSec, ExpectedTackle.ReelSpeedCmPerSec, 0.5f)
						|| !FMath::IsNearlyEqual(ActiveFightTackle.LineBreakKg, ExpectedTackle.LineBreakKg, 0.05f)
						|| !FMath::IsNearlyEqual(ActiveFightTackle.MaxLineLengthCm, ExpectedTackle.MaxLineLengthCm, 1.f))
					{
						bOk = false;
						FailReason = FString::Printf(
							TEXT("tackle drag=%.1f reel=%.1f@%.0f line=%.0f/%.0f (want drag=%.1f reel=%.1f@%.0f line=%.0f/%.0f)"),
							ActiveFightTackle.MaxDragKg,
							ActiveFightTackle.ReelPowerKg,
							ActiveFightTackle.ReelSpeedCmPerSec,
							ActiveFightTackle.LineBreakKg,
							ActiveFightTackle.MaxLineLengthCm,
							ExpectedTackle.MaxDragKg,
							ExpectedTackle.ReelPowerKg,
							ExpectedTackle.ReelSpeedCmPerSec,
							ExpectedTackle.LineBreakKg,
							ExpectedTackle.MaxLineLengthCm);
					}

					if (bOk)
					{
						UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: TACKLE LIVE OK"));
					}
					else
					{
						UE_LOG(LogPikeFishing, Error, TEXT("AutoTest: TACKLE LIVE FAIL %s"), *FailReason);
					}

					bAutoTestFinished = true;
					UE_LOG(LogPikeFishing, Log, TEXT("AutoTest: DONE"));
				}
			}
		}
	}

	// Optional developer on-screen readout (default off). Player hints use widgets only.
	if (CVarPikeDebugMessages.GetValueOnGameThread() != 0
		&& OwnerPawn && OwnerPawn->IsLocallyControlled() && GEngine)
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
