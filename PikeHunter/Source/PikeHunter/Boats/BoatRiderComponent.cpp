// Pike Hunter - boat boarding / driving component.

#include "Boats/BoatRiderComponent.h"
#include "Boats/Boat.h"
#include "Boats/BoatCatalog.h"
#include "Boats/BoatDock.h"
#include "Equipment/InventoryComponent.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Progression/PlayerProfileComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY(LogPikeBoatRider);

UBoatRiderComponent::UBoatRiderComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UBoatRiderComponent::BeginPlay()
{
	Super::BeginPlay();
}

void UBoatRiderComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		DestroyOwnedBoat();
	}
	Super::EndPlay(EndPlayReason);
}

void UBoatRiderComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBoatRiderComponent, bOnBoat);
	DOREPLIFETIME(UBoatRiderComponent, Boat);
}

UInventoryComponent* UBoatRiderComponent::ResolveInventory() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UInventoryComponent>() : nullptr;
}

UFishingComponent* UBoatRiderComponent::ResolveFishing() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UFishingComponent>() : nullptr;
}

UPlayerProfileComponent* UBoatRiderComponent::ResolveProfile() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UPlayerProfileComponent>() : nullptr;
}

void UBoatRiderComponent::ShowMessage(const FText& Message) const
{
	if (UPlayerProfileComponent* Profile = ResolveProfile())
	{
		Profile->ShowHudMessage(Message);
	}
}

float UBoatRiderComponent::GetBoatAbsSpeed() const
{
	return (Boat) ? Boat->GetAbsSpeed() : 0.f;
}

ABoatDock* UBoatRiderComponent::FindNearestDock() const
{
	AActor* OwnerActor = GetOwner();
	UWorld* World = GetWorld();
	if (!OwnerActor || !World)
	{
		return nullptr;
	}
	const FVector Origin = (bOnBoat && Boat) ? Boat->GetActorLocation() : OwnerActor->GetActorLocation();
	return ABoatDock::FindNearest(World, Origin, 200000.f);
}

ABoatDock* UBoatRiderComponent::FindDockInRange() const
{
	ABoatDock* Nearest = FindNearestDock();
	if (!Nearest)
	{
		return nullptr;
	}

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return nullptr;
	}

	const FVector Origin = (bOnBoat && Boat) ? Boat->GetActorLocation() : OwnerActor->GetActorLocation();
	return Nearest->IsLocationInZone(Origin) ? Nearest : nullptr;
}

bool UBoatRiderComponent::IsNearDock() const
{
	return FindDockInRange() != nullptr;
}

FText UBoatRiderComponent::GetBoatUxHintText() const
{
	const UInventoryComponent* Inventory = ResolveInventory();
	const UFishingComponent* Fishing = ResolveFishing();

	if (Inventory && Inventory->IsMenuOpen())
	{
		return FText::GetEmpty();
	}

	const bool bEquippedRealBoat = Inventory && Inventory->GetEquippedBoatDef() != nullptr;
	const bool bOwnsRealBoat = Inventory
		&& (Inventory->OwnsItem(FName(TEXT("boat_rowboat")))
			|| Inventory->OwnsItem(FName(TEXT("boat_motor")))
			|| Inventory->OwnsItem(FName(TEXT("boat_cruiser"))));

	const bool bIdle = !Fishing || Fishing->GetState() == EFishingState::Idle
		|| Fishing->GetState() == EFishingState::LureLanded;

	if (bOnBoat)
	{
		if (IsNearDock())
		{
			return NSLOCTEXT("Boat", "HintDriveLeave",
				"W/S throttle · A/D steer · [E] Leave (at dock)");
		}
		return NSLOCTEXT("Boat", "ReturnToDock", "Return to the dock to get off");
	}

	if (!bIdle)
	{
		return FText::GetEmpty();
	}

	if (bOwnsRealBoat && !bEquippedRealBoat)
	{
		return NSLOCTEXT("Boat", "HintEquipBoat",
			"Equip your boat (Tab → Inventory → Boat)");
	}

	if (bEquippedRealBoat)
	{
		if (FindDockInRange())
		{
			return NSLOCTEXT("Boat", "HintBoard", "[E] Board boat");
		}

		if (ABoatDock* FarDock = FindNearestDock())
		{
			const AActor* OwnerActor = GetOwner();
			if (OwnerActor)
			{
				const float Dist = FarDock->DistanceToClosestPoint(OwnerActor->GetActorLocation());
				if (Dist > FarDock->DockZoneRadiusCm && Dist <= 6000.f)
				{
					const int32 Meters = FMath::Max(1, FMath::RoundToInt(Dist * 0.01f));
					return FText::Format(
						NSLOCTEXT("Boat", "HintDockDir", "Dock {0} m ▸"),
						FText::AsNumber(Meters));
				}
			}
		}
	}

	return FText::GetEmpty();
}

void UBoatRiderComponent::ToggleBoat()
{
	Server_ToggleBoat();
}

void UBoatRiderComponent::SetBoatInput(float Throttle, float Steer)
{
	if (!bOnBoat)
	{
		return;
	}

	Throttle = FMath::Clamp(Throttle, -1.f, 1.f);
	Steer = FMath::Clamp(Steer, -1.f, 1.f);

	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	const bool bChanged =
		!FMath::IsNearlyEqual(Throttle, LastSentThrottle, 0.02f)
		|| !FMath::IsNearlyEqual(Steer, LastSentSteer, 0.02f);
	const bool bDue = (Now - LastInputSendTime) >= (1.0 / 15.0);

	if (!bChanged && !bDue)
	{
		return;
	}

	LastSentThrottle = Throttle;
	LastSentSteer = Steer;
	LastInputSendTime = Now;
	Server_SetBoatInput(Throttle, Steer);
}

void UBoatRiderComponent::Server_SetBoatInput_Implementation(float Throttle, float Steer)
{
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !bOnBoat || !Boat)
	{
		return;
	}

	if (Boat->RiderPawn != OwnerPawn)
	{
		UE_LOG(LogPikeBoatRider, Warning, TEXT("SetBoatInput rejected: not the rider"));
		return;
	}

	Boat->SetDriverInput(Throttle, Steer);
}

void UBoatRiderComponent::DestroyOwnedBoat()
{
	if (Boat)
	{
		if (bOnBoat)
		{
			if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
			{
				Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
				if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
				{
					Move->SetMovementMode(MOVE_Walking);
				}
			}
			bOnBoat = false;
		}

		ABoat* ToDestroy = Boat;
		Boat = nullptr;
		ToDestroy->RiderPawn = nullptr;
		ToDestroy->Destroy();
	}
}

ABoat* UBoatRiderComponent::SpawnBoatAtDock(ABoatDock* Dock, FName BoatId)
{
	UWorld* World = GetWorld();
	if (!World || !Dock || !Dock->BoatSpawn)
	{
		return nullptr;
	}

	const FTransform SpawnXf = Dock->BoatSpawn->GetComponentTransform();
	FActorSpawnParameters Params;
	Params.Owner = GetOwner();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ABoat* NewBoat = World->SpawnActor<ABoat>(ABoat::StaticClass(), SpawnXf, Params);
	if (!NewBoat)
	{
		return nullptr;
	}

	NewBoat->ConfigureBoat(BoatId);
	NewBoat->GetSimStateMutable().Pos = FVector2D(SpawnXf.GetLocation().X, SpawnXf.GetLocation().Y);
	NewBoat->GetSimStateMutable().YawDeg = SpawnXf.Rotator().Yaw;
	NewBoat->GetSimStateMutable().Speed = 0.f;
	NewBoat->ApplySimToActor();
	return NewBoat;
}

void UBoatRiderComponent::ServerBoard(ABoatDock* Dock)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UInventoryComponent* Inventory = ResolveInventory();
	if (!Character || !Inventory || !Dock)
	{
		return;
	}

	const FBoatDef* Def = Inventory->GetEquippedBoatDef();
	if (!Def)
	{
		return;
	}

	const FName WantedId = Inventory->GetEquippedBoatId();
	if (Boat && Boat->BoatId != WantedId)
	{
		ABoat* Old = Boat;
		Boat = nullptr;
		Old->Destroy();
	}

	if (!Boat)
	{
		Boat = SpawnBoatAtDock(Dock, WantedId);
	}

	if (!Boat)
	{
		UE_LOG(LogPikeBoatRider, Error, TEXT("Board failed: could not spawn boat"));
		return;
	}

	const FVector SeatWorld = Boat->GetActorTransform().TransformPosition(Def->SeatOffset);
	Character->SetActorLocation(SeatWorld);
	Character->AttachToActor(Boat, FAttachmentTransformRules::KeepWorldTransform);
	if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		Move->SetMovementMode(MOVE_None);
	}

	Boat->RiderPawn = Character;
	Boat->SetDriverInput(0.f, 0.f);
	Boat->ForceNetUpdate();
	bOnBoat = true;

	UE_LOG(LogPikeBoatRider, Log, TEXT("Boarded boat %s at dock"), *WantedId.ToString());
}

void UBoatRiderComponent::ServerDisembark(ABoatDock* Dock)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Boat || !Dock || !Dock->DisembarkPoint)
	{
		return;
	}

	Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Character->SetActorLocation(Dock->DisembarkPoint->GetComponentLocation());
	if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
	{
		Move->SetMovementMode(MOVE_Walking);
	}

	Boat->RiderPawn = nullptr;
	Boat->SetDriverInput(0.f, 0.f);
	Boat->GetSimStateMutable().Speed = 0.f;
	Boat->Speed = 0.f;

	// Park at BoatSpawn.
	if (Dock->BoatSpawn)
	{
		const FTransform Park = Dock->BoatSpawn->GetComponentTransform();
		Boat->GetSimStateMutable().Pos = FVector2D(Park.GetLocation().X, Park.GetLocation().Y);
		Boat->GetSimStateMutable().YawDeg = Park.Rotator().Yaw;
		Boat->ApplySimToActor();
	}

	bOnBoat = false;
	UE_LOG(LogPikeBoatRider, Log, TEXT("Disembarked at dock"));
}

void UBoatRiderComponent::Server_ToggleBoat_Implementation()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	UInventoryComponent* Inventory = ResolveInventory();
	if (Inventory && Inventory->IsMenuOpen())
	{
		return;
	}

	UFishingComponent* Fishing = ResolveFishing();
	if (Fishing && Fishing->GetState() != EFishingState::Idle)
	{
		return;
	}

	if (bOnBoat)
	{
		if (!Boat || Boat->GetAbsSpeed() >= 50.f)
		{
			return;
		}

		ABoatDock* Dock = FindDockInRange();
		if (!Dock)
		{
			ShowMessage(NSLOCTEXT("Boat", "ReturnToDock", "Return to the dock to get off"));
			UE_LOG(LogPikeBoatRider, Log, TEXT("Disembark rejected: not at dock"));
			return;
		}

		ServerDisembark(Dock);
		return;
	}

	const FBoatDef* Def = Inventory ? Inventory->GetEquippedBoatDef() : nullptr;
	if (!Def)
	{
		ShowMessage(NSLOCTEXT("Boat", "EquipBoatFirst", "Equip a boat in the shop first"));
		UE_LOG(LogPikeBoatRider, Log, TEXT("Board rejected: no equipped boat"));
		return;
	}

	ABoatDock* Dock = FindDockInRange();
	if (!Dock)
	{
		// Prefer player-based message; also check if any dock exists at all.
		ShowMessage(NSLOCTEXT("Boat", "GoToDock", "Go to a dock to board"));
		UE_LOG(LogPikeBoatRider, Log, TEXT("Board rejected: not near a dock"));
		return;
	}

	ServerBoard(Dock);
}
