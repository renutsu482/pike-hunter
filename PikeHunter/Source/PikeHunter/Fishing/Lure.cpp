// Pike Hunter - the lure (bait) actor thrown by the player.

#include "Fishing/Lure.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/FishingWater.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Net/UnrealNetwork.h"

ALure::ALure()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(30.f);

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(SphereRadius);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionSphere->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Block);
	// The lure must never collide with the character that threw it.
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	SetRootComponent(CollisionSphere);

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->UpdatedComponent = CollisionSphere;
	ProjectileMovement->InitialSpeed = 0.f;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bShouldBounce = false;
}

void ALure::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// Apply the radius again so Blueprint subclasses can override SphereRadius.
	CollisionSphere->SetSphereRadius(SphereRadius);

	ProjectileMovement->OnProjectileStop.AddDynamic(this, &ALure::HandleProjectileStop);
}

void ALure::Launch(const FVector& InVelocity, float InGravityScale, AActor* InCaster)
{
	if (!HasAuthority())
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("ALure::Launch called on a client, ignoring."));
		return;
	}

	if (InCaster)
	{
		// The lure's own movement never collides with the caster (Pawn channel is ignored too).
		CollisionSphere->IgnoreActorWhenMoving(InCaster, true);
		SetInstigator(Cast<APawn>(InCaster));
		SetOwner(InCaster);
	}

	// The lure may already be floating if it spawned inside a water volume. Do not restart its flight.
	if (bInWater)
	{
		return;
	}

	bLanded = false;
	ProjectileMovement->ProjectileGravityScale = InGravityScale;
	ProjectileMovement->Velocity = InVelocity;
	ProjectileMovement->UpdateComponentVelocity();
}

void ALure::EnterWater(AFishingWater* Water)
{
	if (!HasAuthority())
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("ALure::EnterWater called on a client, ignoring."));
		return;
	}

	if (!Water || bLanded || bInWater)
	{
		return;
	}

	// Set first: StopSimulating() fires OnProjectileStop, and HandleProjectileStop must not report a ground landing.
	bInWater = true;

	ProjectileMovement->StopSimulating(FHitResult());

	// Keep XY, snap Z to the water surface. Teleport, no sweep.
	FVector NewLocation = GetActorLocation();
	NewLocation.Z = Water->GetSurfaceWorldZ();
	SetActorLocation(NewLocation, false, nullptr, ETeleportType::TeleportPhysics);

	UE_LOG(LogPikeFishing, Log, TEXT("Lure '%s' entered water '%s' at %s"), *GetName(), *Water->GetName(), *NewLocation.ToCompactString());
	OnLureEnteredWater.Broadcast();
}

void ALure::SetBiting(bool bInBiting)
{
	if (!HasAuthority())
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("ALure::SetBiting called on a client, ignoring."));
		return;
	}

	if (bInBiting)
	{
		if (!bInWater)
		{
			UE_LOG(LogPikeFishing, Warning, TEXT("ALure::SetBiting(true) ignored: lure is not in water."));
			return;
		}

		BiteBaseLocation = GetActorLocation();
		bBiting = true;
		SetActorTickEnabled(true);
	}
	else
	{
		bBiting = false;
		SetActorTickEnabled(false);
		SetActorLocation(BiteBaseLocation, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void ALure::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!HasAuthority() || !bBiting)
	{
		return;
	}

	const UWorld* World = GetWorld();
	const float TimeSeconds = World ? World->GetTimeSeconds() : 0.f;
	FVector NewLocation = BiteBaseLocation;
	NewLocation.Z = BiteBaseLocation.Z - BiteDipDepth * (0.5f + 0.5f * FMath::Sin(2.f * PI * BiteBobFrequency * TimeSeconds));
	SetActorLocation(NewLocation, false, nullptr, ETeleportType::TeleportPhysics);
}

void ALure::HandleProjectileStop(const FHitResult& ImpactResult)
{
	if (!HasAuthority() || bLanded || bInWater)
	{
		return;
	}

	bLanded = true;
	UE_LOG(LogPikeFishing, Log, TEXT("Lure '%s' landed at %s"), *GetName(), *GetActorLocation().ToCompactString());
	OnLureLanded.Broadcast();
}

void ALure::OnRep_bLanded()
{
	UE_LOG(LogPikeFishing, Verbose, TEXT("Lure '%s' bLanded replicated: %d"), *GetName(), bLanded);
}

void ALure::OnRep_bInWater()
{
	UE_LOG(LogPikeFishing, Verbose, TEXT("Lure '%s' bInWater replicated: %d"), *GetName(), bInWater);
}

void ALure::OnRep_bBiting()
{
	UE_LOG(LogPikeFishing, Verbose, TEXT("Lure '%s' bBiting replicated: %d"), *GetName(), bBiting);
}

void ALure::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALure, bLanded);
	DOREPLIFETIME(ALure, bInWater);
	DOREPLIFETIME(ALure, bBiting);
}
