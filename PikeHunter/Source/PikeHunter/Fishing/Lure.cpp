// Pike Hunter - the lure (bait) actor thrown by the player.

#include "Fishing/Lure.h"
#include "Fishing/FishingTypes.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Net/UnrealNetwork.h"

ALure::ALure()
{
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;
	SetReplicateMovement(true);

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

	bLanded = false;
	ProjectileMovement->ProjectileGravityScale = InGravityScale;
	ProjectileMovement->Velocity = InVelocity;
	ProjectileMovement->UpdateComponentVelocity();
}

void ALure::HandleProjectileStop(const FHitResult& ImpactResult)
{
	if (!HasAuthority() || bLanded)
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

void ALure::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALure, bLanded);
}
