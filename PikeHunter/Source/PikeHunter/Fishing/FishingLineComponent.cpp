// Pike Hunter - local-only fishing line visual (rod tip → lure).

#include "Fishing/FishingLineComponent.h"
#include "Fishing/CatchEffects.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/FishingWater.h"
#include "Fishing/Lure.h"
#include "Fishing/RodBendComponent.h"
#include "Boats/Boat.h"
#include "Equipment/InventoryComponent.h"
#include "PikeHunterCharacter.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "WorldCollision.h"

UFishingLineComponent::UFishingLineComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(false);
}

void UFishingLineComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureLineMesh();
	SetLineHidden();
}

void UFishingLineComponent::EnsureLineMesh()
{
	if (LineISM)
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	LineISM = NewObject<UInstancedStaticMeshComponent>(Owner, TEXT("FishingLineISM"));
	if (!LineISM)
	{
		return;
	}

	LineISM->SetupAttachment(Owner->GetRootComponent());
	LineISM->RegisterComponent();
	LineISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LineISM->SetGenerateOverlapEvents(false);
	LineISM->SetCastShadow(false);
	LineISM->SetCanEverAffectNavigation(false);
	LineISM->SetMobility(EComponentMobility::Movable);
	LineISM->SetOnlyOwnerSee(false);
	LineISM->SetOwnerNoSee(false);
	LineISM->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::None;
	LineISM->NumCustomDataFloats = 0;

	if (UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		LineISM->SetStaticMesh(Cylinder);
	}
	else
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("UFishingLineComponent: failed to load Engine Cylinder mesh"));
	}

	if (UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(
		nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BaseMat, LineISM))
		{
			// Pale mono: light grey-green, not shiny.
			Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.62f, 0.70f, 0.58f));
			LineColorMID = Mid;
			LineISM->SetMaterial(0, Mid);
		}
	}

	LineISM->ClearInstances();
	for (int32 i = 0; i < SegmentCount; ++i)
	{
		LineISM->AddInstance(FTransform::Identity, false);
	}
}

void UFishingLineComponent::SetLineHidden()
{
	bLineVisible = false;
	CachedTipLocation = FVector::ZeroVector;
	CachedLureLocation = FVector::ZeroVector;
	LastLinePoints.Reset();
	if (LineISM)
	{
		LineISM->SetVisibility(false, true);
		LineISM->SetHiddenInGame(true, true);
	}
}

void UFishingLineComponent::ForceUpdateLineForTest(const FVector& Tip, const FVector& Lure, float CurveTension)
{
	ClipFrameCounter = 0; // force clip this frame
	UpdateLineGeometry(Tip, Lure, CurveTension, CurveTension);
}

void UFishingLineComponent::ApplyWorldClipping(TArray<FVector>& Points)
{
	UWorld* World = GetWorld();
	if (!World || Points.Num() < 2)
	{
		return;
	}

	// Cheap (~16 short sphere sweeps); run every frame so the line never pops through geo.
	++ClipFrameCounter;

	AActor* Owner = GetOwner();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FishingLineClip), false, Owner);
	if (Owner)
	{
		Params.AddIgnoredActor(Owner);
		if (const APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(Owner))
		{
			if (const UFishingComponent* Fishing = Char->GetFishingComponent())
			{
				if (ALure* Lure = Fishing->GetActiveLure())
				{
					Params.AddIgnoredActor(Lure);
				}
			}
		}
	}

	constexpr float SphereRadiusCm = 3.f;
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(SphereRadiusCm);

	auto PushPointOut = [&](FVector& P)
	{
		for (int32 Iter = 0; Iter < 4; ++Iter)
		{
			FHitResult Hit;
			const bool bHit = World->SweepSingleByChannel(
				Hit,
				P + FVector(0.f, 0.f, 0.5f),
				P - FVector(0.f, 0.f, 0.5f),
				FQuat::Identity,
				ECC_Visibility,
				Sphere,
				Params);
			TArray<FOverlapResult> Overlaps;
			const bool bOverlap = World->OverlapMultiByChannel(
				Overlaps, P, FQuat::Identity, ECC_Visibility, Sphere, Params);
			if (!bHit && !bOverlap)
			{
				return;
			}

			FVector Normal = (bHit && !Hit.ImpactNormal.IsNearlyZero())
				? Hit.ImpactNormal
				: FVector::UpVector;
			Normal.Normalize();
			P += Normal * SphereRadiusCm;
			(void)bOverlap;
		}
	};

	for (int32 i = 1; i < Points.Num(); ++i)
	{
		FHitResult Hit;
		const FVector Start = Points[i - 1];
		const FVector End = Points[i];
		if (!Start.Equals(End, 0.1f)
			&& World->SweepSingleByChannel(
				Hit, Start, End, FQuat::Identity, ECC_Visibility, Sphere, Params))
		{
			FVector Normal = Hit.ImpactNormal;
			if (Normal.IsNearlyZero())
			{
				Normal = FVector::UpVector;
			}
			Normal.Normalize();
			Points[i] = Hit.ImpactPoint + Normal * SphereRadiusCm;
			if (i > 1 && i < Points.Num() - 1)
			{
				Points[i - 1] = Points[i - 1] + Normal * (SphereRadiusCm * 0.5f);
			}
		}
	}

	// Endpoints stay at tip/lure; interior points must leave solid geometry.
	for (int32 i = 1; i < Points.Num() - 1; ++i)
	{
		PushPointOut(Points[i]);
	}

	// Soften neighbors so the line drapes over/around instead of kinking.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 i = 1; i < Points.Num() - 1; ++i)
		{
			Points[i] = (Points[i - 1] + Points[i] * 2.f + Points[i + 1]) * 0.25f;
		}
		for (int32 i = 1; i < Points.Num() - 1; ++i)
		{
			PushPointOut(Points[i]);
		}
	}
}

void UFishingLineComponent::ApplyTensionColor(float ColorTension)
{
	if (!LineColorMID)
	{
		return;
	}

	const FLinearColor Mono(0.62f, 0.70f, 0.58f);
	FLinearColor Color = Mono;
	if (ColorTension >= 0.9f)
	{
		Color = FLinearColor(1.f, 0.15f, 0.1f);
	}
	else if (ColorTension >= 0.75f)
	{
		Color = FLinearColor(1.f, 0.85f, 0.15f);
	}
	LineColorMID->SetVectorParameterValue(TEXT("Color"), Color);
}

bool UFishingLineComponent::ResolveEndpoints(
	FVector& OutTip, FVector& OutLure, float& OutCurveTension, float& OutColorTension) const
{
	const APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	if (!Char)
	{
		return false;
	}

	const UFishingComponent* Fishing = Char->FindComponentByClass<UFishingComponent>();
	if (!Fishing)
	{
		return false;
	}

	if (const UInventoryComponent* Inv = Char->FindComponentByClass<UInventoryComponent>())
	{
		if (Inv->IsMenuOpen())
		{
			return false;
		}
	}

	const EFishingState State = Fishing->GetState();
	if (State == EFishingState::Idle)
	{
		return false;
	}

	ALure* Lure = Fishing->GetActiveLure();
	if (!IsValid(Lure))
	{
		return false;
	}

	OutTip = Char->GetActiveRodTipWorldLocation();
	OutLure = Lure->GetLineAttachWorldLocation();
	OutCurveTension = 0.f;
	OutColorTension = 0.f;
	if (State == EFishingState::Fighting)
	{
		OutCurveTension = FMath::Clamp(Fishing->FightTension, 0.f, 1.f);
		if (VisualSlack01 > 0.f)
		{
			OutCurveTension *= (1.f - VisualSlack01);
		}
		OutColorTension = OutCurveTension;
	}
	else if (State == EFishingState::LureInFlight)
	{
		// Flight still needs shape feedback, but it is not real fight tension.
		const float Dist = FVector::Dist(OutTip, OutLure);
		OutCurveTension = FMath::Clamp(Dist / 1400.f, 0.08f, 0.92f);
		if (GetWorld())
		{
			const float T = GetWorld()->GetTimeSeconds();
			OutCurveTension = FMath::Clamp(OutCurveTension + 0.03f * FMath::Sin(T * 22.f), 0.05f, 0.95f);
		}
	}
	else if (State == EFishingState::LureInWater || State == EFishingState::FishBiting)
	{
		OutCurveTension = 0.12f;
	}
	return true;
}

void UFishingLineComponent::SetVisualSlack(float InSlack01, float DurationSec)
{
	VisualSlack01 = FMath::Clamp(InSlack01, 0.f, 1.f);
	VisualSlackTimeLeft = FMath::Max(0.f, DurationSec);
}

bool UFishingLineComponent::GetWaterSurfaceEntry(FVector& OutEntry) const
{
	OutEntry = FVector::ZeroVector;
	if (!bLineVisible)
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	float SurfaceZ = CachedLureLocation.Z;
	bool bHaveSurface = false;
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		if (AFishingWater* Water = *It)
		{
			SurfaceZ = Water->GetSurfaceWorldZ();
			bHaveSurface = true;
			break;
		}
	}
	if (!bHaveSurface)
	{
		SurfaceZ = ABoat::ResolveWaterSurfaceZ(World, CachedLureLocation);
	}

	const FVector Tip = CachedTipLocation;
	const FVector Lure = CachedLureLocation;
	const bool bTipAbove = Tip.Z > SurfaceZ + 1.f;
	const bool bLureBelow = Lure.Z < SurfaceZ + 8.f;
	if (!bTipAbove || !bLureBelow)
	{
		return false;
	}

	const float Dz = Tip.Z - Lure.Z;
	if (FMath::Abs(Dz) < KINDA_SMALL_NUMBER)
	{
		return false;
	}

	const float T = FMath::Clamp((Tip.Z - SurfaceZ) / Dz, 0.f, 1.f);
	OutEntry = FMath::Lerp(Tip, Lure, T);
	OutEntry.Z = SurfaceZ;
	return true;
}

void UFishingLineComponent::UpdateLineGeometry(
	const FVector& Tip, const FVector& Lure, float CurveTension, float ColorTension)
{
	EnsureLineMesh();
	if (!LineISM || !LineISM->GetStaticMesh() || SegmentCount <= 0)
	{
		SetLineHidden();
		return;
	}

	CachedTipLocation = Tip;
	CachedLureLocation = Lure;

	const float Distance = FVector::Dist(Tip, Lure);
	const float EffectiveTension = FMath::Clamp(CurveTension, 0.f, 1.f);
	float SagAmount = Distance * SagFactor * (1.f - EffectiveTension);

	// High tension: slight jitter.
	FVector TipJitter = FVector::ZeroVector;
	if (EffectiveTension > 0.85f && GetWorld())
	{
		const float T = GetWorld()->GetTimeSeconds();
		TipJitter = FVector(
			FMath::Sin(T * 40.f) * 1.2f,
			FMath::Cos(T * 47.f) * 1.2f,
			FMath::Sin(T * 53.f) * 0.8f);
	}

	const FVector TipUse = Tip + TipJitter;

	const int32 PointCount = SegmentCount + 1;
	TArray<FVector> Points;
	Points.SetNum(PointCount);
	for (int32 i = 0; i < PointCount; ++i)
	{
		const float T = static_cast<float>(i) / static_cast<float>(SegmentCount);
		FVector P = FMath::Lerp(TipUse, Lure, T);
		const float Parabola = 4.f * T * (1.f - T);
		P.Z -= SagAmount * Parabola;
		Points[i] = P;
	}

	ApplyWorldClipping(Points);
	LastLinePoints = Points;

	while (LineISM->GetInstanceCount() < SegmentCount)
	{
		LineISM->AddInstance(FTransform::Identity, false);
	}
	while (LineISM->GetInstanceCount() > SegmentCount)
	{
		LineISM->RemoveInstance(LineISM->GetInstanceCount() - 1);
	}

	// Screen-space thickness: world radius so the line reads ~LineThicknessPx tall on screen.
	FVector CamLoc = TipUse;
	float FovDeg = 90.f;
	float ViewportHeight = 720.f;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
	{
		FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		if (PC->PlayerCameraManager)
		{
			FovDeg = PC->PlayerCameraManager->GetFOVAngle();
		}
		if (ULocalPlayer* LP = PC->GetLocalPlayer())
		{
			if (LP->ViewportClient)
			{
				FVector2D Size(1280.f, 720.f);
				LP->ViewportClient->GetViewportSize(Size);
				ViewportHeight = FMath::Max(1.f, static_cast<float>(Size.Y));
			}
		}
	}
	const float TanHalfFov = FMath::Tan(FMath::DegreesToRadians(FovDeg * 0.5f));

	TArray<FTransform> Transforms;
	Transforms.SetNum(SegmentCount);
	for (int32 i = 0; i < SegmentCount; ++i)
	{
		const FVector& A = Points[i];
		const FVector& B = Points[i + 1];
		FVector Delta = B - A;
		const float Len = Delta.Size();
		const FVector Mid = (A + B) * 0.5f;
		const float Dist = FVector::Dist(CamLoc, Mid);
		float ThicknessPx = LineThicknessPx;
		if (EffectiveTension >= 0.6f)
		{
			// Slight thicken under fight load (×1.3 at full tension).
			const float FightT = FMath::Clamp((EffectiveTension - 0.6f) / 0.4f, 0.f, 1.f);
			ThicknessPx *= FMath::Lerp(1.f, 1.3f, FightT);
		}
		float WorldRadius = 0.5f * ThicknessPx * (2.f * Dist * TanHalfFov / ViewportHeight);
		WorldRadius = FMath::Clamp(WorldRadius, 0.025f, 1.2f);
		const float RadiusScale = WorldRadius / 50.f;
		if (Len < KINDA_SMALL_NUMBER)
		{
			Transforms[i] = FTransform(FRotator::ZeroRotator, A, FVector(RadiusScale, RadiusScale, 0.01f));
			continue;
		}

		const FRotator Rot = FRotationMatrix::MakeFromZ(Delta / Len).Rotator();
		const float ZScale = Len / 100.f;
		Transforms[i] = FTransform(Rot, Mid, FVector(RadiusScale, RadiusScale, ZScale));
	}

	// Transforms are built in world space (tip/lure are world locations).
	LineISM->BatchUpdateInstancesTransforms(0, Transforms, /*bWorldSpace=*/true, true, false);
	LineISM->SetVisibility(true, true);
	LineISM->SetHiddenInGame(false, true);
	ApplyTensionColor(FMath::Clamp(ColorTension, 0.f, 1.f));
	bLineVisible = true;
}

void UFishingLineComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (GetWorld() && GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	if (VisualSlackTimeLeft > 0.f)
	{
		VisualSlackTimeLeft = FMath::Max(0.f, VisualSlackTimeLeft - DeltaTime);
		if (VisualSlackTimeLeft <= 0.f)
		{
			VisualSlack01 = 0.f;
		}
	}

	FVector Tip, Lure;
	float CurveTension = 0.f;
	float ColorTension = 0.f;
	if (!ResolveEndpoints(Tip, Lure, CurveTension, ColorTension))
	{
		SetLineHidden();
		bHasPrevLureLocForEntry = false;
		LineEntryRippleCooldown = 0.f;
		return;
	}

	UpdateLineGeometry(Tip, Lure, CurveTension, ColorTension);

	// Soft drip at water entry while the lure is being retrieved / moved.
	float LureSpeed = 0.f;
	if (bHasPrevLureLocForEntry && DeltaTime > KINDA_SMALL_NUMBER)
	{
		LureSpeed = FVector::Dist2D(Lure, PrevLureLocForEntry) / DeltaTime;
	}
	PrevLureLocForEntry = Lure;
	bHasPrevLureLocForEntry = true;

	LineEntryRippleCooldown = FMath::Max(0.f, LineEntryRippleCooldown - DeltaTime);

	float LureMotionCm = LureSpeed;
	if (const APikeHunterCharacter* CharOwner = Cast<APikeHunterCharacter>(GetOwner()))
	{
		if (const UFishingComponent* Fishing = CharOwner->GetFishingComponent())
		{
			if (const ALure* Active = Fishing->GetActiveLure())
			{
				LureMotionCm = FMath::Max(LureMotionCm, Active->GetEstimatedHorizontalSpeed());
			}
		}
	}

	// Only while retrieving / moving — ignore bob/socket jitter under 40 cm/s.
	if (LureMotionCm >= 40.f && LineEntryRippleCooldown <= 0.f)
	{
		FVector Entry;
		if (GetWaterSurfaceEntry(Entry))
		{
			if (APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner()))
			{
				if (UCatchEffectsComponent* Fx = Char->GetCatchEffects())
				{
					Fx->SpawnSurfaceRipple(Entry, 8.f, 0.7f);
					LineEntryRippleCooldown = FMath::FRandRange(0.4f, 0.7f);
				}
			}
		}
	}
}
