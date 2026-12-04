// Pike Hunter - the lure (bait) actor thrown by the player.

#include "Fishing/Lure.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Fishing/CatchEffects.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/FishingWater.h"
#include "PikeHunterCharacter.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Net/UnrealNetwork.h"

ALure::ALure()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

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
	ProjectileMovement->bRotationFollowsVelocity = false;
	ProjectileMovement->bShouldBounce = false;

	VisualMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VisualMesh"));
	VisualMesh->SetupAttachment(CollisionSphere);
	VisualMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VisualMesh->SetGenerateOverlapEvents(false);
	VisualMesh->SetCastShadow(true);
	VisualMesh->SetCanEverAffectNavigation(false);
	VisualMesh->SetRelativeScale3D(FVector(LureVisualScale));
}

void ALure::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// Apply the radius again so Blueprint subclasses can override SphereRadius.
	CollisionSphere->SetSphereRadius(SphereRadius);

	ProjectileMovement->OnProjectileStop.AddDynamic(this, &ALure::HandleProjectileStop);
	HideBlueprintMeshes();
}

void ALure::BeginPlay()
{
	Super::BeginPlay();
	HideBlueprintMeshes();
	ApplyLureVisualMesh();
}

void ALure::HideBlueprintMeshes()
{
	TArray<UStaticMeshComponent*> Meshes;
	GetComponents<UStaticMeshComponent>(Meshes);
	for (UStaticMeshComponent* MeshComp : Meshes)
	{
		if (MeshComp && MeshComp != VisualMesh)
		{
			MeshComp->SetVisibility(false, true);
			MeshComp->SetHiddenInGame(true, true);
			MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}

ALure::ELureMeshKind ALure::ResolveMeshKind() const
{
	const FString IdLower = LureVisualId.ToString().ToLower();
	if (IdLower.Contains(TEXT("jerkbait")))
	{
		return ELureMeshKind::Jerkbait;
	}
	if (IdLower.Contains(TEXT("spoon")))
	{
		return ELureMeshKind::Spoon;
	}
	return ELureMeshKind::Float;
}

void ALure::SetLureVisualId(FName InVisualId)
{
	if (!HasAuthority())
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("ALure::SetLureVisualId called on a client, ignoring."));
		return;
	}

	LureVisualId = InVisualId;
	ApplyLureVisualMesh();
}

void ALure::ApplyLureVisualMesh()
{
	if (!VisualMesh)
	{
		return;
	}

	MeshKind = ResolveMeshKind();
	const TCHAR* Path = TEXT("/Game/Fishing/Visuals/SM_Lure_Float.SM_Lure_Float");
	switch (MeshKind)
	{
	case ELureMeshKind::Jerkbait:
		Path = TEXT("/Game/Fishing/Visuals/SM_Lure_Jerkbait.SM_Lure_Jerkbait");
		break;
	case ELureMeshKind::Spoon:
		Path = TEXT("/Game/Fishing/Visuals/SM_Lure_Spoon.SM_Lure_Spoon");
		break;
	default:
		break;
	}

	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
	if (!Mesh)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("ALure: failed to load lure mesh '%s' (id=%s)"),
			Path, *LureVisualId.ToString());
		return;
	}

	VisualMesh->SetStaticMesh(Mesh);
	VisualMesh->SetVisibility(true, true);
	VisualMesh->SetHiddenInGame(false, true);
	VisualMesh->SetRelativeScale3D(FVector(LureVisualScale));
	HideBlueprintMeshes();
}

FVector ALure::GetLineAttachWorldLocation() const
{
	if (VisualMesh && VisualMesh->GetStaticMesh())
	{
		static const FName EyeSocket(TEXT("Eye"));
		static const FName LineSocket(TEXT("Line"));
		// Float uses Line (top); spoon/jerkbait use Eye (nose).
		if (MeshKind == ELureMeshKind::Float && VisualMesh->DoesSocketExist(LineSocket))
		{
			return VisualMesh->GetSocketLocation(LineSocket);
		}
		if (VisualMesh->DoesSocketExist(EyeSocket))
		{
			return VisualMesh->GetSocketLocation(EyeSocket);
		}
		if (VisualMesh->DoesSocketExist(LineSocket))
		{
			return VisualMesh->GetSocketLocation(LineSocket);
		}
	}
	return GetActorLocation();
}

void ALure::BeginCosmeticTipBlend(const FVector& TipWorldLoc)
{
	if (!VisualMesh || TipWorldLoc.IsNearlyZero() || bTipBlendStarted)
	{
		return;
	}

	const FTransform ActorXform = GetActorTransform();
	TipBlendStartRelative = ActorXform.InverseTransformPosition(TipWorldLoc);
	TipBlendElapsed = 0.f;
	bTipBlendActive = true;
	bTipBlendStarted = true;
	VisualMesh->SetRelativeLocation(TipBlendStartRelative);
}

void ALure::UpdateCosmeticTipBlend(float DeltaSeconds)
{
	if (!bTipBlendActive || !VisualMesh)
	{
		return;
	}

	TipBlendElapsed += DeltaSeconds;
	const float T = FMath::Clamp(TipBlendElapsed / TipBlendDuration, 0.f, 1.f);
	// Ease-out: fast leave tip, settle at actor origin.
	const float Ease = 1.f - (1.f - T) * (1.f - T);
	VisualMesh->SetRelativeLocation(FMath::Lerp(TipBlendStartRelative, FVector::ZeroVector, Ease));
	if (T >= 1.f)
	{
		bTipBlendActive = false;
		VisualMesh->SetRelativeLocation(FVector::ZeroVector);
	}
}

void ALure::PlayLocalWaterEnterFx(float EntrySpeedCm)
{
	LastWaterEntrySpeed = EntrySpeedCm;
	APikeHunterCharacter* Caster = Cast<APikeHunterCharacter>(GetOwner());
	if (!Caster)
	{
		Caster = Cast<APikeHunterCharacter>(GetInstigator());
	}
	UCatchEffectsComponent* Fx = Caster ? Caster->GetCatchEffects() : nullptr;
	if (!Fx)
	{
		return;
	}

	const float Speed01 = FMath::Clamp((EntrySpeedCm - 400.f) / 1600.f, 0.f, 1.f);
	const int32 Rings = FMath::RoundToInt(FMath::Lerp(1.f, 3.f, Speed01));
	const int32 Drops = FMath::RoundToInt(FMath::Lerp(4.f, 14.f, Speed01));
	Fx->SpawnSplashBurst(GetActorLocation(), Rings, Drops);
	Fx->SpawnSurfaceRipple(GetActorLocation(), 60.f, 2.5f);

	// Entry dip 3–5 cm, spring back ~0.7 s (VisualMesh / orientation Z only).
	EntryDipOffsetZ = -FMath::Lerp(3.f, 5.f, Speed01);
	EntryDipVelZ = 0.f;
	bEntryDipActive = true;
	SurfaceRippleCooldown = 3.f;
}

void ALure::OnRep_LureVisualId()
{
	ApplyLureVisualMesh();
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
	SetActorTickEnabled(true);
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

	const float EntrySpeed = ProjectileMovement ? ProjectileMovement->Velocity.Size() : 0.f;

	// Set first: StopSimulating() fires OnProjectileStop, and HandleProjectileStop must not report a ground landing.
	bInWater = true;
	WaterSurfaceZ = Water->GetSurfaceWorldZ();
	WaterBobTime = 0.f;

	ProjectileMovement->StopSimulating(FHitResult());

	// Keep XY, snap Z to the water surface. Teleport, no sweep.
	FVector NewLocation = GetActorLocation();
	NewLocation.Z = WaterSurfaceZ;
	SetActorLocation(NewLocation, false, nullptr, ETeleportType::TeleportPhysics);
	BiteBaseLocation = NewLocation;
	SetActorTickEnabled(true);

	UE_LOG(LogPikeFishing, Log, TEXT("Lure '%s' entered water '%s' at %s"), *GetName(), *Water->GetName(), *NewLocation.ToCompactString());
	OnLureEnteredWater.Broadcast();

	// Authority path (OnRep does not fire on the server / listen-server owner).
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Audio->PlayAt(EPikeSound::SplashLure, NewLocation, 1.f, 1.f);
	}
	PlayLocalWaterEnterFx(EntrySpeed);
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
		BiteBaseLocation.Z = WaterSurfaceZ;
		bBiting = true;
		SetActorTickEnabled(true);
	}
	else
	{
		bBiting = false;
		FVector Rest = BiteBaseLocation;
		Rest.Z = WaterSurfaceZ;
		SetActorLocation(Rest, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void ALure::UpdateVisualOrientation(float DeltaSeconds)
{
	if (!VisualMesh)
	{
		return;
	}

	const FVector Vel = ProjectileMovement ? ProjectileMovement->Velocity : FVector::ZeroVector;
	const bool bFlying = !bInWater && !bLanded && Vel.SizeSquared() > 100.f;

	if (bFlying)
	{
		// Nose (+X) points along velocity.
		const FRotator Face = Vel.GetSafeNormal().Rotation();
		SetActorRotation(Face);
		return;
	}

	if (!bInWater)
	{
		return;
	}

	WaterBobTime += DeltaSeconds;
	const float Wave = FMath::Sin(WaterBobTime * 2.f * PI * 0.4f);

	// Entry dip spring (cosmetic Z only; WaterSurfaceZ / BiteBaseLocation unchanged).
	if (bEntryDipActive && !bBiting)
	{
		const float DipHz = 1.6f;
		const float DipDamp = 0.85f;
		const float W = 2.f * PI * DipHz;
		const float Acc = -W * W * EntryDipOffsetZ - 2.f * DipDamp * W * EntryDipVelZ;
		EntryDipVelZ += Acc * DeltaSeconds;
		EntryDipOffsetZ += EntryDipVelZ * DeltaSeconds;
		if (FMath::Abs(EntryDipOffsetZ) < 0.15f && FMath::Abs(EntryDipVelZ) < 0.5f)
		{
			EntryDipOffsetZ = 0.f;
			EntryDipVelZ = 0.f;
			bEntryDipActive = false;
		}
	}

	FVector Loc = GetActorLocation();
	FRotator Rot = GetActorRotation();

	float BodyHalfHeight = 3.f;
	if (VisualMesh->GetStaticMesh())
	{
		const FBoxSphereBounds B = VisualMesh->GetStaticMesh()->GetBounds();
		BodyHalfHeight = FMath::Max(1.f, B.BoxExtent.Z * LureVisualScale);
	}

	switch (MeshKind)
	{
	case ELureMeshKind::Jerkbait:
		// Horizontal float: half body underwater; slight rock ±1.5°.
		Loc.Z = WaterSurfaceZ - 0.35f * (BodyHalfHeight * 2.f);
		Rot = FRotator(Wave * 1.5f, Rot.Yaw, Wave * 1.5f);
		break;
	case ELureMeshKind::Spoon:
		// Slight lateral lean.
		Loc.Z = WaterSurfaceZ - 1.5f;
		Rot = FRotator(12.f + Wave * 2.f, Rot.Yaw, 35.f + Wave * 3.f);
		break;
	case ELureMeshKind::Float:
	default:
		// Upright float: top above water.
		Loc.Z = WaterSurfaceZ - 0.2f * (BodyHalfHeight * 2.f);
		Rot = FRotator(Wave * 1.0f, Rot.Yaw, Wave * 1.0f);
		break;
	}

	if (bBiting)
	{
		const UWorld* World = GetWorld();
		const float TimeSeconds = World ? World->GetTimeSeconds() : WaterBobTime;
		Loc.Z = WaterSurfaceZ - BiteDipDepth * (0.5f + 0.5f * FMath::Sin(2.f * PI * BiteBobFrequency * TimeSeconds));
		Rot.Pitch += FMath::Sin(TimeSeconds * 18.f) * 8.f;
	}

	if (HasAuthority())
	{
		SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
	}
	SetActorRotation(Rot);

	// Entry dip is VisualMesh-only so WaterSurfaceZ / BiteBaseLocation / server pose stay put.
	if (VisualMesh && !bTipBlendActive)
	{
		const float DipZ = (!bBiting && bEntryDipActive) ? EntryDipOffsetZ : 0.f;
		VisualMesh->SetRelativeLocation(FVector(0.f, 0.f, DipZ));
	}

	// Soft idle ripple while floating (~every 3 s).
	SurfaceRippleCooldown -= DeltaSeconds;
	if (SurfaceRippleCooldown <= 0.f && !bBiting)
	{
		SurfaceRippleCooldown = 3.f;
		if (APikeHunterCharacter* Caster = Cast<APikeHunterCharacter>(GetOwner()))
		{
			if (UCatchEffectsComponent* Fx = Caster->GetCatchEffects())
			{
				Fx->SpawnSurfaceRipple(GetActorLocation(), 36.f, 2.0f);
			}
		}
	}
}

void ALure::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority() && bBiting)
	{
		// Bite bob driven in UpdateVisualOrientation via bBiting.
	}

	UpdateCosmeticTipBlend(DeltaSeconds);
	UpdateVisualOrientation(DeltaSeconds);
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
	if (bInWater)
	{
		WaterSurfaceZ = GetActorLocation().Z;
		WaterBobTime = 0.f;
		SetActorTickEnabled(true);
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->PlayAt(EPikeSound::SplashLure, GetActorLocation(), 1.f, 1.f);
		}
		// Clients do not have pre-stop velocity; use a mid splash.
		PlayLocalWaterEnterFx(LastWaterEntrySpeed > 1.f ? LastWaterEntrySpeed : 1100.f);
	}
}

void ALure::OnRep_bBiting()
{
	UE_LOG(LogPikeFishing, Verbose, TEXT("Lure '%s' bBiting replicated: %d"), *GetName(), bBiting);
	if (bBiting)
	{
		BiteBaseLocation = GetActorLocation();
		SetActorTickEnabled(true);
	}
}

#if !UE_BUILD_SHIPPING
void ALure::StageFreezeAt(const FVector& Loc, bool bAir, float SurfaceZ)
{
	if (!HasAuthority())
	{
		return;
	}

	if (ProjectileMovement)
	{
		ProjectileMovement->StopSimulating(FHitResult());
		ProjectileMovement->Velocity = FVector::ZeroVector;
		ProjectileMovement->ProjectileGravityScale = 0.f;
	}

	bLanded = false;
	bBiting = false;
	if (bAir)
	{
		bInWater = false;
		SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
		// Nose toward camera-forward (+X of velocity-less flight): point slightly down.
		SetActorRotation(FRotator(-25.f, GetActorRotation().Yaw, 0.f));
	}
	else
	{
		bInWater = true;
		WaterSurfaceZ = SurfaceZ;
		WaterBobTime = 0.f;
		BiteBaseLocation = Loc;
		BiteBaseLocation.Z = SurfaceZ;
		FVector AtSurface = Loc;
		AtSurface.Z = SurfaceZ;
		SetActorLocation(AtSurface, false, nullptr, ETeleportType::TeleportPhysics);
	}
	SetActorTickEnabled(true);
	ForceNetUpdate();
}
#endif

void ALure::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALure, bLanded);
	DOREPLIFETIME(ALure, bInWater);
	DOREPLIFETIME(ALure, bBiting);
	DOREPLIFETIME(ALure, LureVisualId);
}
