// Pike Hunter - replicated visual for a landed fish.

#include "Fishing/FishVisual.h"
#include "Fishing/FishSwimWiggle.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/FishingWater.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

AFishVisual::AFishVisual()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(20.f);

	FishMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FishMesh"));
	SetRootComponent(FishMesh);
	FishMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FishMesh->SetGenerateOverlapEvents(false);
	FishMesh->SetCastShadow(true);
	FishMesh->SetCanEverAffectNavigation(false);
}

void AFishVisual::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFishVisual, SpeciesId);
	DOREPLIFETIME(AFishVisual, LengthCm);
}

void AFishVisual::BeginPlay()
{
	Super::BeginPlay();
	RestRotation = GetActorRotation();
	// SpeciesId may still be default until Configure / OnRep; skip empty loads.
	if (!SpeciesId.IsNone())
	{
		ApplyMeshAndScale();
	}
}

void AFishVisual::Configure(FName InSpeciesId, float InLengthCm)
{
	SpeciesId = InSpeciesId;
	LengthCm = FMath::Max(1.f, InLengthCm);
	ApplyMeshAndScale();
}

FString AFishVisual::MakeFishMeshPath(FName InSpeciesId)
{
	FString Id = InSpeciesId.ToString();
	if (Id.IsEmpty())
	{
		return FString();
	}
	Id[0] = FChar::ToUpper(Id[0]);
	return FString::Printf(TEXT("/Game/Fishing/Visuals/SM_Fish_%s.SM_Fish_%s"), *Id, *Id);
}

void AFishVisual::ApplyMeshAndScale()
{
	if (!FishMesh)
	{
		return;
	}

	const FString Path = MakeFishMeshPath(SpeciesId);
	if (Path.IsEmpty())
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AFishVisual: empty SpeciesId, mesh skipped"));
		return;
	}

	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
	if (!Mesh)
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("AFishVisual: failed to load '%s'"), *Path);
		return;
	}

	FishMesh->SetStaticMesh(Mesh);
	const float Scale = LengthCm / 100.f;
	SetActorScale3D(FVector(Scale));
}

void AFishVisual::OnRep_SpeciesId()
{
	ApplyMeshAndScale();
}

void AFishVisual::OnRep_LengthCm()
{
	ApplyMeshAndScale();
}

void AFishVisual::BeginReleaseAndDestroy()
{
	if (!HasAuthority() || bReleasing)
	{
		return;
	}

	bReleasing = true;
	ReleaseElapsed = 0.f;
	ReleaseStart = GetActorLocation();

	FVector WaterDir = GetActorForwardVector();
	WaterDir.Z = 0.f;
	if (!WaterDir.Normalize())
	{
		WaterDir = FVector::ForwardVector;
	}

	if (UWorld* World = GetWorld())
	{
		AFishingWater* Nearest = nullptr;
		float BestDistSq = TNumericLimits<float>::Max();
		for (TActorIterator<AFishingWater> It(World); It; ++It)
		{
			AFishingWater* Water = *It;
			if (!Water)
			{
				continue;
			}
			const float DistSq = FVector::DistSquared(ReleaseStart, Water->GetActorLocation());
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				Nearest = Water;
			}
		}
		if (Nearest)
		{
			FVector ToWater = Nearest->GetActorLocation() - ReleaseStart;
			ToWater.Z = 0.f;
			if (ToWater.Normalize())
			{
				WaterDir = ToWater;
			}
		}
	}

	ReleaseEnd = ReleaseStart + WaterDir * 100.f;
	ReleaseEnd.Z -= 40.f;
	SetActorTickEnabled(true);
}

void AFishVisual::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bReleasing)
	{
		if (!HasAuthority())
		{
			return;
		}

		ReleaseElapsed += DeltaSeconds;
		const float Alpha = FMath::Clamp(ReleaseElapsed / ReleaseDuration, 0.f, 1.f);
		const FVector Loc = FMath::Lerp(ReleaseStart, ReleaseEnd, Alpha);
		SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);

		const float Scale = (LengthCm / 100.f) * (1.f - Alpha);
		SetActorScale3D(FVector(FMath::Max(Scale, 0.01f)));

		if (Alpha >= 1.f)
		{
			Destroy();
		}
		return;
	}

	// Soft flop on the actor + mesh-relative swim wiggle (one SetRelativeRotation / frame).
	FlopTime += DeltaSeconds;
	SwimWiggleTime += DeltaSeconds;
	const float Damp = FMath::Clamp(1.f - FlopTime / 4.f, 0.f, 1.f);
	const float RollOffset = FlopAmplitudeDeg * Damp * FMath::Sin(2.f * PI * 3.f * FlopTime);
	FRotator FlopRot = RestRotation;
	FlopRot.Roll += RollOffset;
	SetActorRotation(FlopRot);
	if (FishMesh)
	{
		FishMesh->SetRelativeRotation(FishSwimWiggle::Compute(SwimWiggleTime, 0.35f * Damp + 0.15f, 0.7f));
	}
}
