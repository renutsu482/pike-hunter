// Copyright Epic Games, Inc. All Rights Reserved.

#include "PikeHunterCharacter.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CoreDelegates.h"
#include "PikeHunter.h"
#include "Boats/Boat.h"
#include "Boats/BoatDock.h"
#include "Boats/BoatRiderComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Competition/EventComponent.h"
#include "Competition/TournamentManager.h"
#include "Equipment/InventoryComponent.h"
#include "Fishing/CatchEffects.h"
#include "Fishing/CatchScreenWidget.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingLineComponent.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/RodBendComponent.h"
#include "Fishing/UnderwaterView.h"
#include "Menu/MainMenuWidget.h"
#include "Progression/PlayerProfileComponent.h"
#include "Quests/QuestComponent.h"
#include "Audio/PikeAudioSubsystem.h"

APikeHunterCharacter::APikeHunterCharacter()
{
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(55.f, 96.0f);
	
	// Create the first person mesh that will be viewed only by this character's owner
	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("First Person Mesh"));

	FirstPersonMesh->SetupAttachment(GetMesh());
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FirstPersonMesh->SetCollisionProfileName(FName("NoCollision"));

	// Create the Camera Component	
	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("First Person Camera"));
	FirstPersonCameraComponent->SetupAttachment(FirstPersonMesh, FName("head"));
	FirstPersonCameraComponent->SetRelativeLocationAndRotation(FVector(-2.8f, 5.89f, 0.0f), FRotator(0.0f, 90.0f, -90.0f));
	FirstPersonCameraComponent->bUsePawnControlRotation = true;
	FirstPersonCameraComponent->bEnableFirstPersonFieldOfView = true;
	FirstPersonCameraComponent->bEnableFirstPersonScale = true;
	FirstPersonCameraComponent->FirstPersonFieldOfView = 70.0f;
	FirstPersonCameraComponent->FirstPersonScale = 0.6f;

	// configure the character comps
	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;

	GetCapsuleComponent()->SetCapsuleSize(34.0f, 96.0f);

	// Configure character movement (angler walk — re-applied in BeginPlay if BP overrides)
	ApplyAnglerMovementDefaults();
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	PrimaryActorTick.bCanEverTick = true;

	// Fishing (charge, cast, reel in)
	FishingComponent = CreateDefaultSubobject<UFishingComponent>(TEXT("FishingComponent"));

	// Progression (money, XP, trophies)
	PlayerProfile = CreateDefaultSubobject<UPlayerProfileComponent>(TEXT("PlayerProfile"));

	// Equipment inventory / Tab menu
	InventoryComponent = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComponent"));

	// Milestone / daily quests
	QuestComponent = CreateDefaultSubobject<UQuestComponent>(TEXT("QuestComponent"));

	// Weekly challenges / seasons
	EventComponent = CreateDefaultSubobject<UEventComponent>(TEXT("EventComponent"));

	// Boat boarding / driving
	BoatRiderComponent = CreateDefaultSubobject<UBoatRiderComponent>(TEXT("BoatRiderComponent"));

	// Visual rod / cap / line (meshes loaded at BeginPlay)
	static const FName HandGripR(TEXT("HandGrip_R"));
	static const FName HeadSocket(TEXT("head"));

	FirstPersonRodBend = CreateDefaultSubobject<URodBendComponent>(TEXT("FirstPersonRodBend"));
	FirstPersonRodBend->SetupAttachment(FirstPersonCameraComponent);
	FirstPersonRodBend->bFirstPersonView = true;
	FirstPersonRodBend->SetRelativeLocation(RodFPLocation);
	FirstPersonRodBend->SetRelativeRotation(RodFPRotation);

	ThirdPersonRodBend = CreateDefaultSubobject<URodBendComponent>(TEXT("ThirdPersonRodBend"));
	ThirdPersonRodBend->SetupAttachment(GetMesh(), HandGripR);
	ThirdPersonRodBend->bFirstPersonView = false;
	ThirdPersonRodBend->SetRelativeLocation(RodTPLocation);
	ThirdPersonRodBend->SetRelativeRotation(RodTPRotation);

	CapMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CapMesh"));
	CapMesh->SetupAttachment(GetMesh(), HeadSocket);
	CapMesh->SetOwnerNoSee(true);
	CapMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CapMesh->SetGenerateOverlapEvents(false);
	CapMesh->SetCastShadow(true);
	CapMesh->SetCanEverAffectNavigation(false);
	CapMesh->SetRelativeLocation(CapLocation);
	CapMesh->SetRelativeRotation(CapRotation);

	FishingLineComponent = CreateDefaultSubobject<UFishingLineComponent>(TEXT("FishingLineComponent"));
	CatchEffects = CreateDefaultSubobject<UCatchEffectsComponent>(TEXT("CatchEffects"));

	UnderwaterView = CreateDefaultSubobject<UUnderwaterViewComponent>(TEXT("UnderwaterView"));
	UnderwaterView->SetupAttachment(RootComponent);
}

void APikeHunterCharacter::BeginPlay()
{
	Super::BeginPlay();
	ApplyAnglerMovementDefaults();
	LoadVisualMeshes();
	ApplyVisualAttachTransforms();

	if (FirstPersonCameraComponent)
	{
		CameraBaseRelativeLocation = FirstPersonCameraComponent->GetRelativeLocation();
		CameraBaseRelativeRotation = FirstPersonCameraComponent->GetRelativeRotation();
	}

	// Hide template Manny arms in first person; camera stays on the head socket.
	// Hands (SM_FP_Hand_*) on the rod replace the arms visually.
	// Do NOT propagate: camera + FP rod are children of FirstPersonMesh.
	if (FirstPersonMesh)
	{
		FirstPersonMesh->SetHiddenInGame(true, /*bPropagateToChildren=*/false);
		FirstPersonMesh->SetVisibility(false, /*bPropagateToChildren=*/false);
	}

	if (HasAuthority())
	{
		ATournamentManager::GetOrSpawn(GetWorld());
	}

	if (IsLocallyControlled())
	{
		AppDeactivateHandle = FCoreDelegates::ApplicationWillDeactivateDelegate.AddUObject(
			this, &APikeHunterCharacter::HandleAppDeactivate);
	}
}

void APikeHunterCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AppDeactivateHandle.IsValid())
	{
		FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(AppDeactivateHandle);
		AppDeactivateHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void APikeHunterCharacter::HandleAppDeactivate()
{
	if (FishingComponent && FishingComponent->GetState() == EFishingState::Charging)
	{
		FishingComponent->CancelCharge();
	}
}

void APikeHunterCharacter::ApplyAnglerMovementDefaults()
{
	WalkSpeedCms = 520.f;
	SprintSpeedCms = 820.f;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = WalkSpeedCms;
		Move->MaxAcceleration = 1800.f;
		Move->BrakingDecelerationWalking = 2000.f;
		Move->GroundFriction = 8.f;
		Move->JumpZVelocity = 500.f; // ~127 cm apex — keep ≥120 cm rock crest
		Move->AirControl = 0.35f;
		Move->MaxStepHeight = 70.f;
		Move->SetWalkableFloorAngle(58.f);
	}
}

void APikeHunterCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (Move->IsFalling())
		{
			LastFallingVelocityZ = GetVelocity().Z;
		}
	}

	if (HasAuthority())
	{
		VoidRecoverCooldownLeft = FMath::Max(0.f, VoidRecoverCooldownLeft - DeltaSeconds);
		UpdateSafeGroundAndRecover();
	}

	UpdateSprintMovement(DeltaSeconds);

	// Local camera bob/dip is advanced inside CatchEffects::ApplyCameraFx (same frame stack).
	// Headless / no CatchEffects: still advance so autotest can read offsets.
	if (IsLocallyControlled() && !CatchEffects)
	{
		UpdateCameraWalkFeel(DeltaSeconds);
	}
}

void APikeHunterCharacter::UpdateSprintMovement(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}

	const bool bForwardOrSide =
		LastMoveInput2D.Y > 0.1f || FMath::Abs(LastMoveInput2D.X) > 0.1f;
	bool bFishingBlocksSprint = false;
	if (FishingComponent)
	{
		bFishingBlocksSprint = FishingComponent->GetState() != EFishingState::Idle;
	}

	const bool bSprintActive =
		bSprintHeld
		&& !IsInventoryMenuOpen()
		&& !bFishingBlocksSprint
		&& bForwardOrSide;

	Move->MaxWalkSpeed = bSprintActive ? SprintSpeedCms : WalkSpeedCms;

	if (!IsLocallyControlled() || !FirstPersonCameraComponent || DeltaSeconds <= 0.f)
	{
		return;
	}

	const float Speed2D = GetVelocity().Size2D();
	const float TargetFovAdd = (bSprintActive && Speed2D > WalkSpeedCms * 0.55f)
		? 6.f
		: 0.f;
	SprintFovOffset = FMath::FInterpTo(SprintFovOffset, TargetFovAdd, DeltaSeconds, 3.f / 0.2f);
	const float Fov = CameraFovBase + SprintFovOffset;
	FirstPersonCameraComponent->SetFieldOfView(Fov);
	FirstPersonCameraComponent->FirstPersonFieldOfView = Fov;
}

void APikeHunterCharacter::OnSprintPressed()
{
	bSprintHeld = true;
}

void APikeHunterCharacter::OnSprintReleased()
{
	bSprintHeld = false;
}

void APikeHunterCharacter::SetSprintHeldForTest(bool bHeld)
{
	bSprintHeld = bHeld;
	// Autotests drive movement via AddMovementInput (skips MoveInput), so seed planar intent.
	LastMoveInput2D = bHeld ? FVector2D(0.f, 1.f) : FVector2D::ZeroVector;
}

void APikeHunterCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	const float DownSpeed = FMath::Abs(FMath::Min(LastFallingVelocityZ, 0.f));
	LastFallingVelocityZ = 0.f;
	if (DownSpeed < 80.f)
	{
		return;
	}

	LandingDipStartCm = FMath::GetMappedRangeValueClamped(
		FVector2D(200.f, 700.f),
		FVector2D(4.f, 7.f),
		DownSpeed);
	LandingDipCm = LandingDipStartCm;
	LandingDipTime = 0.f;
	LandingDipDuration = 0.25f;
}

void APikeHunterCharacter::UpdateCameraWalkFeel(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}

	if (LastWalkFeelFrame == GFrameCounter)
	{
		return;
	}
	LastWalkFeelFrame = GFrameCounter;

	if (!IsLocallyControlled())
	{
		CameraWalkBobLoc = FVector::ZeroVector;
		CameraWalkBobRot = FRotator::ZeroRotator;
		WalkBobAmount = 0.f;
		return;
	}

	UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Speed2D = GetVelocity().Size2D();
	const float MaxSpeed = Move ? FMath::Max(Move->GetMaxSpeed(), 1.f) : 340.f;
	const bool bGrounded = Move && Move->IsMovingOnGround();
	const float SpeedRatio = bGrounded ? FMath::Clamp(Speed2D / MaxSpeed, 0.f, 1.f) : 0.f;

	float BobScale = 1.f;
	if (bIsCrouched)
	{
		BobScale = 0.3f;
	}
	else if (FishingComponent)
	{
		const EFishingState FishState = FishingComponent->GetState();
		if (FishState == EFishingState::Fighting || FishState == EFishingState::Charging)
		{
			BobScale = 0.3f;
		}
	}

	const float TargetBob = SpeedRatio * BobScale;
	const float EaseHz = 1.f / 0.2f; // ~0.2 s to settle when stopping
	WalkBobAmount = FMath::FInterpTo(WalkBobAmount, TargetBob, DeltaSeconds, EaseHz);

	if (SpeedRatio > 0.05f && bGrounded)
	{
		// Phase in cycles: distance / step length; full sine = two steps.
		WalkBobPhase += (Speed2D * DeltaSeconds) / WalkStepLengthCm;
	}

	const float Wave = FMath::Sin(2.f * PI * WalkBobPhase);
	const float WaveHoriz = FMath::Sin(2.f * PI * WalkBobPhase + 0.5f * PI);
	constexpr float BobZCm = 1.1f;
	constexpr float BobYCm = 0.6f;
	constexpr float BobRollDeg = 0.25f;

	CameraWalkBobLoc = FVector(
		0.f,
		BobYCm * WalkBobAmount * WaveHoriz,
		BobZCm * WalkBobAmount * Wave);
	CameraWalkBobRot = FRotator(0.f, 0.f, BobRollDeg * WalkBobAmount * WaveHoriz);

	if (LandingDipStartCm > KINDA_SMALL_NUMBER)
	{
		LandingDipTime += DeltaSeconds;
		const float T = FMath::Clamp(LandingDipTime / FMath::Max(LandingDipDuration, 0.05f), 0.f, 1.f);
		// Ease-out recovery: dip starts full, returns to 0.
		const float Remain = 1.f - (T * T * (3.f - 2.f * T));
		LandingDipCm = LandingDipStartCm * Remain;
		if (T >= 1.f)
		{
			LandingDipCm = 0.f;
			LandingDipStartCm = 0.f;
		}
	}
}

void APikeHunterCharacter::Client_NotifyTournamentReward_Implementation(ETournamentRewardKind Kind)
{
	if (ATournamentManager* Tourney = ATournamentManager::Get(GetWorld()))
	{
		Tourney->SetLocalRewardKind(Kind);
	}

	if (!PlayerProfile)
	{
		return;
	}
	if (Kind == ETournamentRewardKind::Winner)
	{
		PlayerProfile->ShowHudMessage(NSLOCTEXT("Tournament", "RewardWinner",
			"You won +500 coins +300 XP"));
	}
	else if (Kind == ETournamentRewardKind::Participant)
	{
		PlayerProfile->ShowHudMessage(NSLOCTEXT("Tournament", "RewardPart",
			"+50 coins participation"));
	}
}

void APikeHunterCharacter::LoadVisualMeshes()
{
	if (UStaticMesh* Cap = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/Angler/SM_Angler_Cap.SM_Angler_Cap")))
	{
		if (CapMesh)
		{
			CapMesh->SetStaticMesh(Cap);
			CapMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	else
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("Failed to load SM_Angler_Cap; cap visual skipped"));
	}
}

void APikeHunterCharacter::ApplyVisualAttachTransforms()
{
	if (FirstPersonRodBend)
	{
		// Base attach; view bob applies offsets on top each tick.
		FirstPersonRodBend->SetBaseRelativeTransform(RodFPLocation, RodFPRotation);
	}
	if (ThirdPersonRodBend)
	{
		ThirdPersonRodBend->SetBaseRelativeTransform(RodTPLocation, RodTPRotation);
	}
	if (CapMesh)
	{
		CapMesh->SetRelativeLocation(CapLocation);
		CapMesh->SetRelativeRotation(CapRotation);
	}
}

FVector APikeHunterCharacter::GetActiveRodTipWorldLocation() const
{
	if (IsLocallyControlled() && FirstPersonRodBend)
	{
		return FirstPersonRodBend->GetTipWorldLocation();
	}
	if (ThirdPersonRodBend)
	{
		return ThirdPersonRodBend->GetTipWorldLocation();
	}
	return GetActorLocation();
}

void APikeHunterCharacter::SetFishingVisualsHiddenForMenu(bool bHideVisuals)
{
	if (FirstPersonRodBend)
	{
		// Hides rod segments and FP hands together.
		FirstPersonRodBend->SetRodHidden(bHideVisuals);
	}
	// FirstPersonMesh stays render-hidden (Manny arms); camera socket still updates.
	// FishingLineComponent hides itself while the inventory menu is open.
}

void APikeHunterCharacter::OpenPauseCard()
{
	if (PauseCard)
	{
		return;
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PauseCard = UMainMenuWidget::ShowPause(PC);
		if (PauseCard)
		{
			SetFishingVisualsHiddenForMenu(true);
		}
	}
}

void APikeHunterCharacter::ClosePauseCard()
{
	if (PauseCard)
	{
		PauseCard->RemoveFromParent();
		PauseCard = nullptr;
	}
	SetFishingVisualsHiddenForMenu(InventoryComponent && InventoryComponent->IsMenuOpen());
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Audio->SetMenuOpen(InventoryComponent && InventoryComponent->IsMenuOpen());
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (!(InventoryComponent && InventoryComponent->IsMenuOpen()))
		{
			PC->bShowMouseCursor = false;
			FInputModeGameOnly Mode;
			PC->SetInputMode(Mode);
		}
	}
}

bool APikeHunterCharacter::IsInventoryMenuOpen() const
{
	return (InventoryComponent && InventoryComponent->IsMenuOpen()) || PauseCard != nullptr;
}

void APikeHunterCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{	
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &APikeHunterCharacter::DoJumpStart);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &APikeHunterCharacter::DoJumpEnd);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &APikeHunterCharacter::MoveInput);

		// Looking/Aiming
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &APikeHunterCharacter::LookInput);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &APikeHunterCharacter::LookInput);

		// Fishing (blocked while inventory menu is open)
		if (CastAction)
		{
			EnhancedInputComponent->BindAction(CastAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnCastStarted);
			EnhancedInputComponent->BindAction(CastAction, ETriggerEvent::Completed, this, &APikeHunterCharacter::OnCastCompleted);
		}
		if (ReelAction)
		{
			EnhancedInputComponent->BindAction(ReelAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnReelStarted);
			EnhancedInputComponent->BindAction(ReelAction, ETriggerEvent::Completed, this, &APikeHunterCharacter::OnReelCompleted);
		}
		if (LineOutAction)
		{
			EnhancedInputComponent->BindAction(LineOutAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnLineOutStarted);
			EnhancedInputComponent->BindAction(LineOutAction, ETriggerEvent::Completed, this, &APikeHunterCharacter::OnLineOutCompleted);
		}
		if (DragUpAction)
		{
			EnhancedInputComponent->BindAction(DragUpAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnDragUp);
		}
		if (DragDownAction)
		{
			EnhancedInputComponent->BindAction(DragDownAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnDragDown);
		}
		if (SellFishAction)
		{
			EnhancedInputComponent->BindAction(SellFishAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnSellFish);
		}
		if (TrophyFishAction)
		{
			EnhancedInputComponent->BindAction(TrophyFishAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnTrophyFish);
		}
		if (ReleaseFishAction)
		{
			EnhancedInputComponent->BindAction(ReleaseFishAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnReleaseFish);
		}

		// Inventory menu
		if (InventoryAction)
		{
			EnhancedInputComponent->BindAction(InventoryAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnInventoryPressed);
		}
		if (MenuUpAction)
		{
			EnhancedInputComponent->BindAction(MenuUpAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnMenuUp);
		}
		if (MenuDownAction)
		{
			EnhancedInputComponent->BindAction(MenuDownAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnMenuDown);
		}
		if (MenuLeftAction)
		{
			EnhancedInputComponent->BindAction(MenuLeftAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnMenuLeft);
		}
		if (MenuRightAction)
		{
			EnhancedInputComponent->BindAction(MenuRightAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnMenuRight);
		}
		if (MenuConfirmAction)
		{
			EnhancedInputComponent->BindAction(MenuConfirmAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnMenuConfirm);
		}
		if (MenuBackAction)
		{
			EnhancedInputComponent->BindAction(MenuBackAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnMenuBack);
		}
		if (MenuPagePrevAction)
		{
			EnhancedInputComponent->BindAction(MenuPagePrevAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnMenuPagePrev);
		}
		if (MenuPageNextAction)
		{
			EnhancedInputComponent->BindAction(MenuPageNextAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnMenuPageNext);
		}
		if (InteractAction)
		{
			EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Started, this, &APikeHunterCharacter::OnInteractPressed);
		}
	}
	else
	{
		UE_LOG(LogPikeHunter, Error, TEXT("'%s' Failed to find an Enhanced Input Component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}

	// Sprint: Shift / gamepad L3 (avoid editing IMC assets).
	PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &APikeHunterCharacter::OnSprintPressed);
	PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Released, this, &APikeHunterCharacter::OnSprintReleased);
	PlayerInputComponent->BindKey(EKeys::Gamepad_LeftThumbstick, IE_Pressed, this, &APikeHunterCharacter::OnSprintPressed);
	PlayerInputComponent->BindKey(EKeys::Gamepad_LeftThumbstick, IE_Released, this, &APikeHunterCharacter::OnSprintReleased);
}


void APikeHunterCharacter::MoveInput(const FInputActionValue& Value)
{
	if (IsInventoryMenuOpen())
	{
		LastMoveInput2D = FVector2D::ZeroVector;
		return;
	}

	// get the Vector2D move axis
	FVector2D MovementVector = Value.Get<FVector2D>();
	LastMoveInput2D = MovementVector;

	// Modern fight: lock walking; A/D (stick X) is side pressure only.
	if (FishingComponent && FishingComponent->GetState() == EFishingState::Fighting)
	{
		FishingComponent->SetSidePressure(MovementVector.X);
		LastMoveInput2D = FVector2D::ZeroVector;
		return;
	}

	// pass the axis values to the move input
	DoMove(MovementVector.X, MovementVector.Y);

}

void APikeHunterCharacter::LookInput(const FInputActionValue& Value)
{
	if (IsInventoryMenuOpen())
	{
		return;
	}

	// get the Vector2D look axis
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	// pass the axis values to the aim input
	DoAim(LookAxisVector.X, LookAxisVector.Y);

}

void APikeHunterCharacter::DoAim(float Yaw, float Pitch)
{
	if (GetController())
	{
		// pass the rotation inputs
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void APikeHunterCharacter::DoMove(float Right, float Forward)
{
	if (BoatRiderComponent && BoatRiderComponent->IsOnBoat())
	{
		// Forward = throttle, Right = steer. Do not walk while aboard.
		BoatRiderComponent->SetBoatInput(Forward, Right);
		return;
	}

	if (GetController())
	{
		AddMovementInput(GetActorRightVector(), Right);
		AddMovementInput(GetActorForwardVector(), Forward);
	}
}

void APikeHunterCharacter::DoJumpStart()
{
	if (IsInventoryMenuOpen())
	{
		return;
	}
	// pass Jump to the character
	Jump();
}

void APikeHunterCharacter::DoJumpEnd()
{
	// pass StopJumping to the character
	StopJumping();
}

void APikeHunterCharacter::OnInventoryPressed()
{
	if (InventoryComponent)
	{
		InventoryComponent->ToggleMenu();
	}
}

void APikeHunterCharacter::OnMenuUp()
{
	if (FishingComponent && FishingComponent->GetState() == EFishingState::CatchScreen)
	{
		if (UCatchScreenWidget* CatchUI = FishingComponent->GetCatchScreenWidget())
		{
			CatchUI->NavigateRows(-1);
			return;
		}
	}
	if (InventoryComponent)
	{
		InventoryComponent->MenuMove(0, -1);
	}
}

void APikeHunterCharacter::OnMenuDown()
{
	if (FishingComponent && FishingComponent->GetState() == EFishingState::CatchScreen)
	{
		if (UCatchScreenWidget* CatchUI = FishingComponent->GetCatchScreenWidget())
		{
			CatchUI->NavigateRows(+1);
			return;
		}
	}
	if (InventoryComponent)
	{
		InventoryComponent->MenuMove(0, 1);
	}
}

void APikeHunterCharacter::OnMenuLeft()
{
	if (InventoryComponent)
	{
		InventoryComponent->MenuMove(-1, 0);
	}
}

void APikeHunterCharacter::OnMenuRight()
{
	if (InventoryComponent)
	{
		InventoryComponent->MenuMove(1, 0);
	}
}

void APikeHunterCharacter::OnMenuConfirm()
{
	if (FishingComponent && FishingComponent->GetState() == EFishingState::CatchScreen)
	{
		if (UCatchScreenWidget* CatchUI = FishingComponent->GetCatchScreenWidget())
		{
			CatchUI->ConfirmSelectedRow();
			return;
		}
	}
	if (InventoryComponent)
	{
		InventoryComponent->MenuConfirm();
	}
}

void APikeHunterCharacter::OnMenuBack()
{
	if (InventoryComponent && InventoryComponent->IsMenuOpen())
	{
		InventoryComponent->MenuBack();
		return;
	}
	if (PauseCard)
	{
		ClosePauseCard();
		return;
	}
	OpenPauseCard();
}

void APikeHunterCharacter::OnMenuPagePrev()
{
	if (InventoryComponent && InventoryComponent->IsMenuOpen())
	{
		InventoryComponent->CycleMenuPage(-1);
	}
}

void APikeHunterCharacter::OnMenuPageNext()
{
	if (InventoryComponent && InventoryComponent->IsMenuOpen())
	{
		InventoryComponent->CycleMenuPage(+1);
	}
}

void APikeHunterCharacter::OnCastStarted()
{
	if (IsInventoryMenuOpen() || !FishingComponent)
	{
		return;
	}
	// LMB is shared with Reel: only charge while idle (or picking up a land lure).
	const EFishingState St = FishingComponent->GetState();
	if (St == EFishingState::Fighting
		|| St == EFishingState::FishBiting
		|| St == EFishingState::CatchScreen
		|| St == EFishingState::LureInWater
		|| St == EFishingState::LureInFlight
		|| St == EFishingState::LineBroken
		|| St == EFishingState::FishLost)
	{
		return;
	}
	FishingComponent->StartCharge();
}

void APikeHunterCharacter::OnCastCompleted()
{
	if (!FishingComponent)
	{
		return;
	}
	if (FishingComponent->GetState() != EFishingState::Charging)
	{
		return;
	}
	// Menu / UI can swallow release — never leave Charging stuck.
	if (IsInventoryMenuOpen())
	{
		FishingComponent->CancelCharge();
		return;
	}
	FishingComponent->ReleaseCast();
}

void APikeHunterCharacter::UpdateSafeGroundAndRecover()
{
	TryRecoverFromVoidOrUnderwater();
}

bool APikeHunterCharacter::IsValidSafeGroundLocation(const FVector& Loc, float WaterZ, FHitResult* OutFloorHit) const
{
	UWorld* World = GetWorld();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!World || !Move)
	{
		return false;
	}

	if (Loc.Z < WaterZ - 40.f || Loc.Z > WaterZ + SafeGroundMaxAboveWaterCm)
	{
		return false;
	}

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SafeGroundSupport), false, this);
	const FVector TraceStart = Loc + FVector(0.f, 0.f, 50.f);
	const FVector TraceEnd = Loc - FVector(0.f, 0.f, SafeGroundSupportTraceCm);
	if (!World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_WorldStatic, Params)
		&& !World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Params))
	{
		return false;
	}

	if (!Move->IsWalkable(Hit))
	{
		return false;
	}

	const float WaterDepthCm = WaterZ - Hit.ImpactPoint.Z;
	if (WaterDepthCm > MaxWadeDepthCm)
	{
		return false;
	}

	if (OutFloorHit)
	{
		*OutFloorHit = Hit;
	}
	return true;
}

FVector APikeHunterCharacter::ResolveFallbackRecoverLocation(const FVector& HintLoc, float WaterZ) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return FVector(HintLoc.X, HintLoc.Y, WaterZ + 120.f);
	}

	if (AActor* Start = UGameplayStatics::GetActorOfClass(World, APlayerStart::StaticClass()))
	{
		return Start->GetActorLocation();
	}

	if (ABoatDock* Dock = ABoatDock::FindNearest(World, HintLoc, 200000.f))
	{
		if (Dock->DisembarkPoint)
		{
			return Dock->DisembarkPoint->GetComponentLocation();
		}
		return Dock->GetActorLocation();
	}

	return FVector(HintLoc.X, HintLoc.Y, WaterZ + 120.f);
}

void APikeHunterCharacter::ApplyDeepWaterWadeLimit(float WaterZ)
{
	UWorld* World = GetWorld();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!World || !Move || !Move->IsMovingOnGround())
	{
		return;
	}

	const FVector Loc = GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WadeDepth), false, this);
	const bool bHit = World->LineTraceSingleByChannel(
		Hit,
		Loc + FVector(0.f, 0.f, 50.f),
		Loc - FVector(0.f, 0.f, 500.f),
		ECC_WorldStatic,
		Params)
		|| World->LineTraceSingleByChannel(
			Hit,
			Loc + FVector(0.f, 0.f, 50.f),
			Loc - FVector(0.f, 0.f, 500.f),
			ECC_Visibility,
			Params);
	if (!bHit)
	{
		return;
	}

	const float DepthCm = WaterZ - Hit.ImpactPoint.Z;
	if (DepthCm <= MaxWadeDepthCm)
	{
		return;
	}

	FVector PushDir = FVector::ZeroVector;
	if (bHasLastSafeGround)
	{
		PushDir = LastSafeGroundLocation - Loc;
		PushDir.Z = 0.f;
	}
	if (PushDir.SizeSquared() < 1.f)
	{
		const FVector Vel = GetVelocity();
		PushDir = FVector(-Vel.X, -Vel.Y, 0.f);
	}
	if (!PushDir.Normalize())
	{
		PushDir = FVector(-1.f, 0.f, 0.f);
	}

	// Soft inland nudge + kill velocity into deeper water.
	const FVector Nudge = Loc + PushDir * 40.f;
	SetActorLocation(FVector(Nudge.X, Nudge.Y, Loc.Z), true);
	FVector Vel = Move->Velocity;
	const float IntoDeep = FVector::DotProduct(FVector(Vel.X, Vel.Y, 0.f), -PushDir);
	if (IntoDeep > 0.f)
	{
		Vel -= (-PushDir) * IntoDeep;
		Move->Velocity = Vel;
	}
}

bool APikeHunterCharacter::TryRecoverFromVoidOrUnderwater()
{
	UWorld* World = GetWorld();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!World || !Move || !HasAuthority())
	{
		return false;
	}

	const FVector Loc = GetActorLocation();
	const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, Loc);
	const bool bOnBoat = BoatRiderComponent && BoatRiderComponent->IsOnBoat();

	if (!bOnBoat)
	{
		ApplyDeepWaterWadeLimit(WaterZ);
	}

	if (!bOnBoat && Move->IsMovingOnGround())
	{
		FHitResult FloorHit;
		const bool bValid = IsValidSafeGroundLocation(Loc, WaterZ, &FloorHit);
		if (bValid)
		{
			if (!bLoggedSafeGroundFloor)
			{
				bLoggedSafeGroundFloor = true;
				const AActor* FloorActor = FloorHit.GetActor();
				const UPrimitiveComponent* FloorComp = FloorHit.GetComponent();
				FString MeshName = TEXT("none");
				if (const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(FloorComp))
				{
					if (SMC->GetStaticMesh())
					{
						MeshName = SMC->GetStaticMesh()->GetName();
					}
				}
				UE_LOG(LogPikeHunter, Warning,
					TEXT("SafeGround saved: loc=(%.0f,%.0f,%.0f) waterZ=%.0f actor=%s comp=%s mesh=%s normal=(%.2f,%.2f,%.2f) impactZ=%.0f"),
					Loc.X, Loc.Y, Loc.Z, WaterZ,
					FloorActor ? *FloorActor->GetName() : TEXT("none"),
					FloorComp ? *FloorComp->GetName() : TEXT("none"),
					*MeshName,
					FloorHit.ImpactNormal.X, FloorHit.ImpactNormal.Y, FloorHit.ImpactNormal.Z,
					FloorHit.ImpactPoint.Z);
			}

			LastSafeGroundLocation = Loc;
			bHasLastSafeGround = true;
			ConsecutiveVoidRecoveries = 0;
		}
		else if (!bLoggedRejectedSafeGround && Move->CurrentFloor.bBlockingHit)
		{
			bLoggedRejectedSafeGround = true;
			const FHitResult& Cur = Move->CurrentFloor.HitResult;
			const AActor* FloorActor = Cur.GetActor();
			const UPrimitiveComponent* FloorComp = Cur.GetComponent();
			FString MeshName = TEXT("none");
			if (const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(FloorComp))
			{
				if (SMC->GetStaticMesh())
				{
					MeshName = SMC->GetStaticMesh()->GetName();
				}
			}
			UE_LOG(LogPikeHunter, Warning,
				TEXT("SafeGround rejected: loc=(%.0f,%.0f,%.0f) waterZ=%.0f actor=%s comp=%s mesh=%s normal=(%.2f,%.2f,%.2f) (need Z in [%.0f,%.0f], depth<=%.0f, walkable+support)"),
				Loc.X, Loc.Y, Loc.Z, WaterZ,
				FloorActor ? *FloorActor->GetName() : TEXT("none"),
				FloorComp ? *FloorComp->GetName() : TEXT("none"),
				*MeshName,
				Cur.ImpactNormal.X, Cur.ImpactNormal.Y, Cur.ImpactNormal.Z,
				WaterZ - 40.f, WaterZ + SafeGroundMaxAboveWaterCm, MaxWadeDepthCm);
		}
	}

	const bool bUnderwater = Loc.Z < WaterZ - 150.f;
	const bool bVoid = Loc.Z < -2000.f;
	if ((!bUnderwater && !bVoid) || VoidRecoverCooldownLeft > 0.f)
	{
		return false;
	}

	++ConsecutiveVoidRecoveries;

	FVector Recover = FVector::ZeroVector;
	bool bUseFallback = (ConsecutiveVoidRecoveries >= 3) || !bHasLastSafeGround
		|| !IsValidSafeGroundLocation(LastSafeGroundLocation, WaterZ);

	if (!bUseFallback)
	{
		Recover = LastSafeGroundLocation;
	}
	else
	{
		Recover = ResolveFallbackRecoverLocation(Loc, WaterZ);
		bHasLastSafeGround = false;
	}

	if (Recover.Z < WaterZ + 80.f)
	{
		Recover.Z = WaterZ + 120.f;
	}

	UE_LOG(LogPikeHunter, Warning,
		TEXT("Void/underwater recover: from (%.0f,%.0f,%.0f) waterZ=%.0f -> (%.0f,%.0f,%.0f) streak=%d fallback=%d"),
		Loc.X, Loc.Y, Loc.Z, WaterZ, Recover.X, Recover.Y, Recover.Z,
		ConsecutiveVoidRecoveries, bUseFallback ? 1 : 0);

	TeleportTo(Recover, GetActorRotation(), false, true);
	Move->StopMovementImmediately();

	const FVector After = GetActorLocation();
	const float AfterWaterZ = ABoat::ResolveWaterSurfaceZ(World, After);
	if (After.Z < AfterWaterZ - 150.f || After.Z < -2000.f)
	{
		const FVector Hard = ResolveFallbackRecoverLocation(After, AfterWaterZ);
		UE_LOG(LogPikeHunter, Warning,
			TEXT("Void/underwater recover retry PlayerStart/dock: still bad at (%.0f,%.0f,%.0f) -> (%.0f,%.0f,%.0f)"),
			After.X, After.Y, After.Z, Hard.X, Hard.Y, Hard.Z);
		TeleportTo(Hard, GetActorRotation(), false, true);
		Move->StopMovementImmediately();
		bHasLastSafeGround = false;
	}

	VoidRecoverCooldownLeft = 2.f;
	return true;
}

void APikeHunterCharacter::OnReelStarted()
{
	if (IsInventoryMenuOpen() || !FishingComponent)
	{
		return;
	}
	FishingComponent->ReelPressed();
}

void APikeHunterCharacter::OnReelCompleted()
{
	if (IsInventoryMenuOpen() || !FishingComponent)
	{
		return;
	}
	FishingComponent->ReelReleased();
}

void APikeHunterCharacter::OnLineOutStarted()
{
	if (IsInventoryMenuOpen() || !FishingComponent)
	{
		return;
	}
	FishingComponent->LineOutPressed();
}

void APikeHunterCharacter::OnLineOutCompleted()
{
	if (IsInventoryMenuOpen() || !FishingComponent)
	{
		return;
	}
	FishingComponent->LineOutReleased();
}

void APikeHunterCharacter::OnDragUp()
{
	if (IsInventoryMenuOpen() || !FishingComponent)
	{
		return;
	}
	// Modern fight uses auto-drag; E/Q stay as menu page keys only.
	if (FishingComponent->GetState() == EFishingState::Fighting && FishingComponent->bFightModern)
	{
		return;
	}
	FishingComponent->DragUp();
}

void APikeHunterCharacter::OnDragDown()
{
	if (IsInventoryMenuOpen() || !FishingComponent)
	{
		return;
	}
	if (FishingComponent->GetState() == EFishingState::Fighting && FishingComponent->bFightModern)
	{
		return;
	}
	FishingComponent->DragDown();
}

void APikeHunterCharacter::OnSellFish()
{
	if (IsInventoryMenuOpen() || !FishingComponent)
	{
		return;
	}
	FishingComponent->SellFish();
}

void APikeHunterCharacter::OnTrophyFish()
{
	if (IsInventoryMenuOpen() || !FishingComponent)
	{
		return;
	}
	FishingComponent->TrophyFish();
}

void APikeHunterCharacter::OnReleaseFish()
{
	if (IsInventoryMenuOpen() || !FishingComponent)
	{
		return;
	}
	FishingComponent->ReleaseFish();
}

void APikeHunterCharacter::OnInteractPressed()
{
	if (IsInventoryMenuOpen() || !BoatRiderComponent)
	{
		return;
	}
	BoatRiderComponent->ToggleBoat();
}
