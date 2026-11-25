// Pike Hunter - replicated boat actor.

#include "Boats/Boat.h"
#include "Boats/BoatCatalog.h"
#include "Fishing/FishingWater.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY(LogPikeBoat);

ABoat::ABoat()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(30.f);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);

	// Engine cube as a safe constructor default; LoadOrFallbackMesh upgrades at BeginPlay.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(CubeMesh.Object);
		bUsingFallbackCube = true;
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, 25.f));
		Mesh->SetRelativeScale3D(FVector(4.2f, 1.5f, 0.5f));
	}
}

void ABoat::LoadOrFallbackMesh()
{
	if (UStaticMesh* Rowboat = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Game/Boats/SM_Rowboat.SM_Rowboat")))
	{
		Mesh->SetStaticMesh(Rowboat);
		bUsingFallbackCube = false;
		Mesh->SetRelativeLocation(FVector::ZeroVector);
		Mesh->SetRelativeScale3D(FVector::OneVector);
		return;
	}

	if (!Mesh->GetStaticMesh())
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			Mesh->SetStaticMesh(Cube);
		}
	}

	bUsingFallbackCube = true;
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, 25.f));
	Mesh->SetRelativeScale3D(FVector(4.2f, 1.5f, 0.5f));
}

void ABoat::BeginPlay()
{
	Super::BeginPlay();
	LoadOrFallbackMesh();

	if (const FBoatDef* Def = ResolveDef())
	{
		ConfigureBoat(BoatId);
	}

	if (HasAuthority())
	{
		const FVector Loc = GetActorLocation();
		SimState.Pos = FVector2D(Loc.X, Loc.Y);
		SimState.YawDeg = GetActorRotation().Yaw;
		SimState.Speed = 0.f;
		Speed = 0.f;
	}
}

void ABoat::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RiderPawn = nullptr;
	Super::EndPlay(EndPlayReason);
}

void ABoat::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABoat, BoatId);
	DOREPLIFETIME(ABoat, RiderPawn);
	DOREPLIFETIME(ABoat, Speed);
}

const FBoatDef* ABoat::ResolveDef() const
{
	const UBoatCatalog* Catalog = UBoatCatalog::Get();
	return Catalog ? Catalog->Find(BoatId) : nullptr;
}

void ABoat::ConfigureBoat(FName InBoatId)
{
	BoatId = InBoatId;
	if (const FBoatDef* Def = ResolveDef())
	{
		if (bUsingFallbackCube)
		{
			Mesh->SetRelativeScale3D(FVector(4.2f, 1.5f, 0.5f) * Def->MeshScale);
			Mesh->SetRelativeLocation(FVector(0.f, 0.f, 25.f * Def->MeshScale.Z));
		}
		else
		{
			Mesh->SetRelativeScale3D(Def->MeshScale);
			Mesh->SetRelativeLocation(FVector::ZeroVector);
		}
	}
}

void ABoat::SetDriverInput(float InThrottle, float InSteer)
{
	ThrottleInput = FMath::Clamp(InThrottle, -1.f, 1.f);
	SteerInput = FMath::Clamp(InSteer, -1.f, 1.f);
}

float ABoat::ResolveWaterSurfaceZ(const UWorld* World, const FVector& NearLocation)
{
	if (!World)
	{
		return -10.f;
	}

	AFishingWater* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		AFishingWater* Water = *It;
		if (!IsValid(Water))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(NearLocation, Water->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Water;
		}
	}

	return Best ? Best->GetSurfaceWorldZ() : -10.f;
}

bool ABoat::IsWaterAt(
	const UWorld* World,
	const FVector2D& PosXY,
	float WaterSurfaceZ,
	const AActor* IgnoreActor)
{
	if (!World)
	{
		return false;
	}

	const FVector Start(PosXY.X, PosXY.Y, WaterSurfaceZ + 500.f);
	const FVector End(PosXY.X, PosXY.Y, WaterSurfaceZ - 2500.f);

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BoatWaterTrace), false);
	if (IgnoreActor)
	{
		Params.AddIgnoredActor(IgnoreActor);
	}
	// Ignore all boats so a nearby hull does not count as "ground".
	for (TActorIterator<ABoat> It(World); It; ++It)
	{
		Params.AddIgnoredActor(*It);
	}

	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	if (!bHit)
	{
		// No ground under us — treat as deep water.
		return true;
	}

	return Hit.ImpactPoint.Z < (WaterSurfaceZ - 25.f);
}

void ABoat::ApplySimToActor()
{
	const float WaterZ = ResolveWaterSurfaceZ(GetWorld(), FVector(SimState.Pos.X, SimState.Pos.Y, 0.f));
	const FVector Loc(SimState.Pos.X, SimState.Pos.Y, WaterZ + 5.f);
	SetActorLocationAndRotation(Loc, FRotator(0.f, SimState.YawDeg, 0.f));
	Speed = SimState.Speed;
}

void ABoat::ServerSimulate(float DeltaSeconds)
{
	if (!HasAuthority())
	{
		return;
	}

	const FBoatDef* Def = ResolveDef();
	if (!Def)
	{
		return;
	}

	UWorld* World = GetWorld();
	const float WaterZ = ResolveWaterSurfaceZ(World, GetActorLocation());

	APawn* IgnorePawn = RiderPawn;
	FBoatSim::Step(
		SimState,
		ThrottleInput,
		SteerInput,
		*Def,
		DeltaSeconds,
		[World, WaterZ, this, IgnorePawn](const FVector2D& Pos) -> bool
		{
			// IsWaterAt already ignores all ABoat; also skip the rider capsule.
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BoatWaterTraceRider), false);
			Params.AddIgnoredActor(this);
			if (IgnorePawn)
			{
				Params.AddIgnoredActor(IgnorePawn);
			}
			for (TActorIterator<ABoat> It(World); It; ++It)
			{
				Params.AddIgnoredActor(*It);
			}
			const FVector Start(Pos.X, Pos.Y, WaterZ + 500.f);
			const FVector End(Pos.X, Pos.Y, WaterZ - 2500.f);
			if (!World || !World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
			{
				return true;
			}
			return Hit.ImpactPoint.Z < (WaterZ - 25.f);
		});

	ApplySimToActor();
}

void ABoat::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority())
	{
		if (RiderPawn)
		{
			ServerSimulate(DeltaSeconds);
		}
		else
		{
			// Keep Z glued to water while docked / idle.
			ApplySimToActor();
			Speed = SimState.Speed;
		}
	}

	// Cosmetic mesh motion (render clients only; does not affect sim).
	if (FApp::CanEverRender() && Mesh)
	{
		BobPhase += DeltaSeconds;
		const FBoatDef* Def = ResolveDef();
		const float MaxSpeed = Def ? FMath::Max(UBoatCatalog::EffectiveMaxSpeed(*Def), 1.f) : 1.f;
		const float SpeedFrac = FMath::Clamp(FMath::Abs(Speed) / MaxSpeed, 0.f, 1.f);
		const float RollDeg = -SteerInput * SpeedFrac * 4.f;
		const float BobZ = FMath::Sin(BobPhase * 1.2f) * 2.f;

		FVector Rel = bUsingFallbackCube
			? FVector(0.f, 0.f, 25.f * (Def ? Def->MeshScale.Z : 1.f) + BobZ)
			: FVector(0.f, 0.f, BobZ);
		Mesh->SetRelativeLocation(Rel);
		Mesh->SetRelativeRotation(FRotator(0.f, 0.f, RollDeg));
	}
}
