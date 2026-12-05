// Pike Hunter - the lure (bait) actor thrown by the player.

#include "Fishing/Lure.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Boats/BoatDock.h"
#include "Fishing/CatchEffects.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/FishingWater.h"
#include "PikeHunterCharacter.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "WorldCollision.h"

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
	// High-speed casts can tunnel past thin water volumes without sub-stepping.
	ProjectileMovement->bForceSubStepping = true;
	ProjectileMovement->MaxSimulationTimeStep = 0.016f;
	ProjectileMovement->MaxSimulationIterations = 8;
	ProjectileMovement->BounceVelocityStopSimulatingThreshold = 5.f;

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

void ALure::ResolveSinkParams(float& OutRateCm, float& OutMaxDepthCm, bool& OutHeavy) const
{
	switch (MeshKind)
	{
	case ELureMeshKind::Jerkbait:
		OutRateCm = 40.f;
		OutMaxDepthCm = 55.f;
		OutHeavy = true;
		break;
	case ELureMeshKind::Spoon:
		OutRateCm = 28.f;
		OutMaxDepthCm = 40.f;
		OutHeavy = true;
		break;
	case ELureMeshKind::Float:
	default:
		OutRateCm = 15.f;
		OutMaxDepthCm = 18.f;
		OutHeavy = false;
		break;
	}
}

void ALure::PlayLocalWaterEnterFx(float EntrySpeedCm)
{
	LastWaterEntrySpeed = EntrySpeedCm;

	UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	APikeHunterCharacter* Caster = Cast<APikeHunterCharacter>(GetOwner());
	if (!Caster)
	{
		Caster = Cast<APikeHunterCharacter>(GetInstigator());
	}
	UCatchEffectsComponent* Fx = Caster ? Caster->GetCatchEffects() : nullptr;

	bool bHeavy = false;
	ResolveSinkParams(SinkRateCm, SinkMaxDepthCm, bHeavy);
	SinkDepthTarget = SinkMaxDepthCm;
	SinkDepthCurrent = 0.f;

	const int32 Rings = bHeavy ? 2 : 1;
	const int32 Drops = bHeavy ? 6 : 3;
	if (Fx)
	{
		Fx->SpawnSplashBurst(GetActorLocation(), Rings, Drops);
	}

	// Soft plop only (volume ≤ 0.5). Authority path also calls this; OnRep uses same helper.
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(World))
	{
		Audio->PlayAt(EPikeSound::SplashLure, GetActorLocation(), 0.4f, 1.f);
	}

	// Entry dip 3–5 cm, spring back ~0.7 s (VisualMesh / orientation Z only).
	const float Speed01 = FMath::Clamp((EntrySpeedCm - 400.f) / 1600.f, 0.f, 1.f);
	EntryDipOffsetZ = -FMath::Lerp(3.f, 5.f, Speed01);
	EntryDipVelZ = 0.f;
	bEntryDipActive = true;
	SurfaceRippleCooldown = FMath::FRandRange(4.5f, 5.5f);
	WakeCooldown = 0.f;
	bHasPrevWaterLoc = false;
	EstimatedHorizSpeed = 0.f;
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
	HangAirSeconds = 0.f;
	bHangAirWarned = false;
	StuckFallGraceSeconds = 0.f;
	bTipBlendActive = false;
	bTipBlendStarted = false;
	TipBlendElapsed = 0.f;
	SinkDepthCurrent = 0.f;
	SinkDepthTarget = 0.f;
	bHasPrevWaterLoc = false;
	EstimatedHorizSpeed = 0.f;
	WakeCooldown = 0.f;
	WobblePhase = 0.f;
	if (VisualMesh)
	{
		VisualMesh->SetRelativeLocation(FVector::ZeroVector);
	}
#if !UE_BUILD_SHIPPING
	bHungInAirThisFlight = false;
	LastStopActorName.Reset();
	LastStopCompName.Reset();
#endif

	ProjectileMovement->SetUpdatedComponent(CollisionSphere);
	ProjectileMovement->ProjectileGravityScale = InGravityScale;
	ProjectileMovement->bForceSubStepping = true;
	ProjectileMovement->MaxSimulationTimeStep = 0.016f;
	ProjectileMovement->MaxSimulationIterations = 8;
	ProjectileMovement->Velocity = InVelocity;
	ProjectileMovement->UpdateComponentVelocity();
	ProjectileMovement->SetActive(true);
	ProjectileMovement->SetComponentTickEnabled(true);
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

	// Horizontal speed first so sink rise / wake see this frame's motion.
	{
		const FVector LocNow = GetActorLocation();
		if (bHasPrevWaterLoc && DeltaSeconds > KINDA_SMALL_NUMBER)
		{
			const FVector Delta = LocNow - PrevWaterLoc;
			EstimatedHorizSpeed = FVector(Delta.X, Delta.Y, 0.f).Size() / DeltaSeconds;
			FVector Dir(Delta.X, Delta.Y, 0.f);
			if (Dir.Normalize())
			{
				EstimatedMoveDir = Dir;
			}
		}
		else
		{
			EstimatedHorizSpeed = 0.f;
		}
		PrevWaterLoc = LocNow;
		bHasPrevWaterLoc = true;
	}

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

	// Ease sink depth (VisualMesh only). Rise when retrieving (horizontal motion).
	{
		bool bHeavy = false;
		ResolveSinkParams(SinkRateCm, SinkMaxDepthCm, bHeavy);
		const bool bRetrieving = EstimatedHorizSpeed >= 30.f;
		SinkDepthTarget = bRetrieving ? 0.f : (bBiting ? 0.f : SinkMaxDepthCm);
		const float Rate = bRetrieving ? SinkRateCm * 1.6f : SinkRateCm;
		if (SinkDepthCurrent < SinkDepthTarget)
		{
			SinkDepthCurrent = FMath::Min(SinkDepthTarget, SinkDepthCurrent + Rate * DeltaSeconds);
		}
		else if (SinkDepthCurrent > SinkDepthTarget)
		{
			SinkDepthCurrent = FMath::Max(SinkDepthTarget, SinkDepthCurrent - Rate * DeltaSeconds);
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

	// Retrieve wobble: yaw ±8°, 3–6 Hz by speed; spoon/jerkbait more pronounced.
	if (!bBiting && EstimatedHorizSpeed > 1.f)
	{
		const float Speed01 = FMath::Clamp(EstimatedHorizSpeed / 180.f, 0.f, 1.f);
		const float Hz = FMath::Lerp(3.f, 6.f, Speed01);
		const float Amp = 8.f * Speed01 * ((MeshKind == ELureMeshKind::Spoon || MeshKind == ELureMeshKind::Jerkbait) ? 1.35f : 1.f);
		WobblePhase += DeltaSeconds * Hz * 2.f * PI;
		Rot.Yaw += FMath::Sin(WobblePhase) * Amp;
	}
	else
	{
		WobblePhase = 0.f;
	}

	if (HasAuthority())
	{
		SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
	}
	SetActorRotation(Rot);

	// Entry dip + sink are VisualMesh-only so WaterSurfaceZ / BiteBaseLocation / server pose stay put.
	if (VisualMesh && !bTipBlendActive)
	{
		const float DipZ = (!bBiting && bEntryDipActive) ? EntryDipOffsetZ : 0.f;
		VisualMesh->SetRelativeLocation(FVector(0.f, 0.f, DipZ - SinkDepthCurrent));
	}

	UpdateWaterMotionFx(DeltaSeconds);
}

void ALure::UpdateWaterMotionFx(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || !bInWater)
	{
		return;
	}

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

	const FVector Loc = GetActorLocation();

	// Near-surface wake while retrieving (skip when deeply sunk).
	const bool bNearSurface = SinkDepthCurrent <= FMath::Max(14.f, SinkMaxDepthCm * 0.35f);
	WakeCooldown = FMath::Max(0.f, WakeCooldown - DeltaSeconds);
	if (!bBiting && bNearSurface && EstimatedHorizSpeed >= 30.f && WakeCooldown <= 0.f)
	{
		Fx->SpawnWakeRipples(Loc, EstimatedMoveDir, EstimatedHorizSpeed);
		WakeCooldown = 0.25f; // ≤ 4 / s
	}

	// Calm idle ripple while waiting (~every 5 s, 20 cm).
	SurfaceRippleCooldown -= DeltaSeconds;
	if (SurfaceRippleCooldown <= 0.f)
	{
		if (!bBiting && EstimatedHorizSpeed < 15.f)
		{
			SurfaceRippleCooldown = 5.f;
			Fx->SpawnIdleRipple(Loc, 20.f, 1.6f);
		}
		else
		{
			// Don't dump an idle ripple the instant retrieve stops.
			SurfaceRippleCooldown = FMath::FRandRange(4.5f, 5.5f);
		}
	}
}

void ALure::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority())
	{
		UpdateFlightSafety(DeltaSeconds);
	}

	UpdateCosmeticTipBlend(DeltaSeconds);
	UpdateVisualOrientation(DeltaSeconds);
}

bool ALure::ActorOrCompLooksLikeWater(const AActor* Actor, const UPrimitiveComponent* Comp)
{
	auto NameLooksWater = [](const FString& Name) -> bool
	{
		return Name.Contains(TEXT("Water"), ESearchCase::IgnoreCase)
			|| Name.Contains(TEXT("LakeWater"), ESearchCase::IgnoreCase)
			|| Name.Contains(TEXT("WaterZone"), ESearchCase::IgnoreCase)
			|| Name.Contains(TEXT("WaterBody"), ESearchCase::IgnoreCase)
			|| Name.Contains(TEXT("SurfaceMesh"), ESearchCase::IgnoreCase);
	};

	if (Actor)
	{
		if (NameLooksWater(Actor->GetName()) || NameLooksWater(Actor->GetClass()->GetName()))
		{
			return true;
		}
	}
	if (Comp && NameLooksWater(Comp->GetName()))
	{
		return true;
	}
	return false;
}

AFishingWater* ALure::FindWaterForLocation(const FVector& WorldLoc) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	AFishingWater* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		AFishingWater* Water = *It;
		if (!Water)
		{
			continue;
		}
		FVector Origin, Extent;
		Water->GetActorBounds(false, Origin, Extent);
		const float Dx = FMath::Max(0.f, FMath::Abs(WorldLoc.X - Origin.X) - Extent.X);
		const float Dy = FMath::Max(0.f, FMath::Abs(WorldLoc.Y - Origin.Y) - Extent.Y);
		const float DistSq = Dx * Dx + Dy * Dy;
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Water;
		}
	}
	return Best;
}

bool ALure::TraceGroundZ(float& OutGroundZ) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const FVector Loc = GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LureGroundTrace), false, this);
	Params.AddIgnoredActor(this);
	const FVector Start = Loc + FVector(0.f, 0.f, 10.f);
	const FVector End = Loc - FVector(0.f, 0.f, 20000.f);
	if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
	{
		OutGroundZ = Hit.ImpactPoint.Z;
		return true;
	}
	if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		OutGroundZ = Hit.ImpactPoint.Z;
		return true;
	}
	return false;
}

void ALure::ForceResumeFall(AActor* IgnoreHitActor)
{
	if (!HasAuthority() || !ProjectileMovement || !CollisionSphere || bInWater || bLanded)
	{
		return;
	}

	if (IgnoreHitActor)
	{
		CollisionSphere->IgnoreActorWhenMoving(IgnoreHitActor, true);
	}

	StuckFallGraceSeconds = 0.35f;
	ProjectileMovement->SetUpdatedComponent(CollisionSphere);
	ProjectileMovement->ProjectileGravityScale = FMath::Max(ProjectileMovement->ProjectileGravityScale, 1.f);
	ProjectileMovement->Velocity = FVector(0.f, 0.f, -250.f);
	ProjectileMovement->UpdateComponentVelocity();
	ProjectileMovement->SetActive(true);
	ProjectileMovement->SetComponentTickEnabled(true);
	SetActorTickEnabled(true);

	UE_LOG(LogPikeFishing, Warning, TEXT("Lure '%s' force-resume fall (ignore=%s)"),
		*GetName(), IgnoreHitActor ? *IgnoreHitActor->GetName() : TEXT("None"));
}

void ALure::UpdateFlightSafety(float DeltaSeconds)
{
	if (bInWater || bLanded || StuckFallGraceSeconds > 0.f)
	{
		if (StuckFallGraceSeconds > 0.f)
		{
			StuckFallGraceSeconds = FMath::Max(0.f, StuckFallGraceSeconds - DeltaSeconds);
		}
		HangAirSeconds = 0.f;
		return;
	}

	const FVector Loc = GetActorLocation();
	const float Speed = ProjectileMovement ? ProjectileMovement->Velocity.Size() : 0.f;

	// Reliable water entry when Z drops through the surface (overlap tunnel fallback).
	if (AFishingWater* Water = FindWaterForLocation(Loc))
	{
		const float SurfaceZ = Water->GetSurfaceWorldZ();
		FVector Origin, Extent;
		Water->GetActorBounds(false, Origin, Extent);
		const bool bOverWaterXY =
			FMath::Abs(Loc.X - Origin.X) <= Extent.X + 50.f
			&& FMath::Abs(Loc.Y - Origin.Y) <= Extent.Y + 50.f;
		if (bOverWaterXY && Loc.Z <= SurfaceZ + 5.f)
		{
			EnterWater(Water);
			return;
		}
	}

	float GroundZ = Loc.Z;
	const bool bHasGround = TraceGroundZ(GroundZ);
	const float HeightAbove = bHasGround ? (Loc.Z - GroundZ) : 0.f;

	if (bHasGround && HeightAbove > 80.f && Speed < 30.f)
	{
		HangAirSeconds += DeltaSeconds;
		if (!bHangAirWarned && HangAirSeconds >= 1.f)
		{
			bHangAirWarned = true;
#if !UE_BUILD_SHIPPING
			bHungInAirThisFlight = true;
#endif
			UE_LOG(LogPikeFishing, Warning,
				TEXT("Lure '%s' stuck in air: height=%.0f cm speed=%.1f Z=%.1f groundZ=%.1f"),
				*GetName(), HeightAbove, Speed, Loc.Z, GroundZ);
		}
		if (HangAirSeconds >= 0.5f && HeightAbove > 60.f)
		{
			if (AFishingWater* Water = FindWaterForLocation(Loc))
			{
				FVector Origin, Extent;
				Water->GetActorBounds(false, Origin, Extent);
				const bool bOverWaterXY =
					FMath::Abs(Loc.X - Origin.X) <= Extent.X + 80.f
					&& FMath::Abs(Loc.Y - Origin.Y) <= Extent.Y + 80.f;
				if (bOverWaterXY)
				{
					EnterWater(Water);
					return;
				}
			}
			ForceResumeFall(nullptr);
		}
	}
	else
	{
		HangAirSeconds = 0.f;
	}
}

void ALure::HandleProjectileStop(const FHitResult& ImpactResult)
{
	if (!HasAuthority() || bLanded || bInWater)
	{
		return;
	}

	AActor* HitActor = ImpactResult.GetActor();
	UPrimitiveComponent* HitComp = ImpactResult.GetComponent();
	const FVector Loc = GetActorLocation();
	const float Speed = ProjectileMovement ? ProjectileMovement->Velocity.Size() : 0.f;

	UE_LOG(LogPikeFishing, Warning,
		TEXT("Lure '%s' projectile stop: actor=%s comp=%s impact=%s lureZ=%.1f speed=%.1f bInWater=%d bLanded=%d"),
		*GetName(),
		HitActor ? *HitActor->GetName() : TEXT("None"),
		HitComp ? *HitComp->GetName() : TEXT("None"),
		*ImpactResult.ImpactPoint.ToCompactString(),
		Loc.Z,
		Speed,
		bInWater ? 1 : 0,
		bLanded ? 1 : 0);

#if !UE_BUILD_SHIPPING
	LastStopActorName = HitActor ? HitActor->GetName() : TEXT("None");
	LastStopCompName = HitComp ? HitComp->GetName() : TEXT("None");
#endif

	// Water plugin meshes / old LakeWater planes: treat as water entry when plausible.
	if (AFishingWater* Water = FindWaterForLocation(Loc))
	{
		const float SurfaceZ = Water->GetSurfaceWorldZ();
		const bool bLooksWater = ActorOrCompLooksLikeWater(HitActor, HitComp);
		FVector Origin, Extent;
		Water->GetActorBounds(false, Origin, Extent);
		const bool bOverWaterXY =
			FMath::Abs(Loc.X - Origin.X) <= Extent.X + 100.f
			&& FMath::Abs(Loc.Y - Origin.Y) <= Extent.Y + 100.f;
		if (bLooksWater || (bOverWaterXY && Loc.Z <= SurfaceZ + 80.f))
		{
			EnterWater(Water);
			return;
		}
	}

	float GroundZ = Loc.Z;
	const bool bHasGround = TraceGroundZ(GroundZ);
	const float HeightAbove = bHasGround ? (Loc.Z - GroundZ) : 0.f;
	if (bHasGround && HeightAbove > 60.f)
	{
		// Hit a wall/prop mid-air — ignore it and fall, or snap into water if over the lake.
		if (AFishingWater* Water = FindWaterForLocation(Loc))
		{
			FVector Origin, Extent;
			Water->GetActorBounds(false, Origin, Extent);
			const bool bOverWaterXY =
				FMath::Abs(Loc.X - Origin.X) <= Extent.X + 80.f
				&& FMath::Abs(Loc.Y - Origin.Y) <= Extent.Y + 80.f;
			if (bOverWaterXY)
			{
				EnterWater(Water);
				return;
			}
		}
		ForceResumeFall(HitActor);
		return;
	}

	bLanded = true;
	LogLandedMessage(Loc);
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

void ALure::ForceLandAtForTest(const FVector& Loc)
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
	bInWater = false;
	bBiting = false;
	bLanded = true;
	SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
	LogLandedMessage(Loc);
	OnLureLanded.Broadcast();
	ForceNetUpdate();
}
#endif

void ALure::LogLandedMessage(const FVector& Loc) const
{
	bool bOnDock = false;
	if (UWorld* World = GetWorld())
	{
		if (ABoatDock* Dock = ABoatDock::FindNearest(World, Loc, 5000.f))
		{
			const FBox DockBox = Dock->GetDockBounds().ExpandBy(25.f);
			if (DockBox.IsInsideOrOn(Loc) || Dock->DistanceToClosestPoint(Loc) <= 80.f)
			{
				bOnDock = true;
			}
		}
	}
	if (bOnDock)
	{
		UE_LOG(LogPikeFishing, Log, TEXT("Lure '%s' landed on dock at %s"),
			*GetName(), *Loc.ToCompactString());
	}
	else
	{
		UE_LOG(LogPikeFishing, Log, TEXT("Lure '%s' landed at %s"),
			*GetName(), *Loc.ToCompactString());
	}
}

void ALure::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALure, bLanded);
	DOREPLIFETIME(ALure, bInWater);
	DOREPLIFETIME(ALure, bBiting);
	DOREPLIFETIME(ALure, LureVisualId);
}
