// Pike Hunter - local-only fishing line visual (rod tip → lure).

#include "Fishing/FishingLineComponent.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/Lure.h"
#include "PikeHunterCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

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
			Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.85f, 0.88f));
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
	if (LineISM)
	{
		LineISM->SetVisibility(false, true);
		LineISM->SetHiddenInGame(true, true);
	}
}

bool UFishingLineComponent::ResolveEndpoints(FVector& OutTip, FVector& OutLure, float& OutTension) const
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

	const UStaticMeshComponent* Rod = nullptr;
	const APawn* Pawn = Char;
	if (Pawn && Pawn->IsLocallyControlled())
	{
		Rod = Char->GetFirstPersonRod();
	}
	else
	{
		Rod = Char->GetThirdPersonRod();
	}

	if (!Rod || !Rod->GetStaticMesh())
	{
		return false;
	}

	static const FName TipSocket(TEXT("Tip"));
	if (Rod->DoesSocketExist(TipSocket))
	{
		OutTip = Rod->GetSocketLocation(TipSocket);
	}
	else
	{
		OutTip = Rod->GetComponentLocation();
	}

	OutLure = Lure->GetLineAttachWorldLocation();
	OutTension = 0.f;
	if (State == EFishingState::Fighting)
	{
		OutTension = FMath::Clamp(Fishing->FightTension, 0.f, 1.f);
	}
	return true;
}

void UFishingLineComponent::UpdateLineGeometry(const FVector& Tip, const FVector& Lure, float Tension)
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
	const float SagAmount = Distance * SagFactor * (1.f - FMath::Clamp(Tension, 0.f, 1.f));

	const int32 PointCount = SegmentCount + 1;
	TArray<FVector, TInlineAllocator<33>> Points;
	Points.SetNum(PointCount);
	for (int32 i = 0; i < PointCount; ++i)
	{
		const float T = static_cast<float>(i) / static_cast<float>(SegmentCount);
		FVector P = FMath::Lerp(Tip, Lure, T);
		const float Parabola = 4.f * T * (1.f - T);
		P.Z -= SagAmount * Parabola;
		Points[i] = P;
	}

	// Keep instance count exact.
	while (LineISM->GetInstanceCount() < SegmentCount)
	{
		LineISM->AddInstance(FTransform::Identity, false);
	}
	while (LineISM->GetInstanceCount() > SegmentCount)
	{
		LineISM->RemoveInstance(LineISM->GetInstanceCount() - 1);
	}

	const float RadiusScale = LineRadiusCm / 50.f;
	TArray<FTransform> Transforms;
	Transforms.SetNum(SegmentCount);
	for (int32 i = 0; i < SegmentCount; ++i)
	{
		const FVector& A = Points[i];
		const FVector& B = Points[i + 1];
		FVector Delta = B - A;
		const float Len = Delta.Size();
		if (Len < KINDA_SMALL_NUMBER)
		{
			Transforms[i] = FTransform(FRotator::ZeroRotator, A, FVector(RadiusScale, RadiusScale, 0.01f));
			continue;
		}

		const FVector Mid = (A + B) * 0.5f;
		const FRotator Rot = FRotationMatrix::MakeFromZ(Delta / Len).Rotator();
		const float ZScale = Len / 100.f;
		Transforms[i] = FTransform(Rot, Mid, FVector(RadiusScale, RadiusScale, ZScale));
	}

	LineISM->BatchUpdateInstancesTransforms(0, Transforms, false, true, false);
	LineISM->SetVisibility(true, true);
	LineISM->SetHiddenInGame(false, true);
	bLineVisible = true;
}

void UFishingLineComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	FVector Tip, Lure;
	float Tension = 0.f;
	if (!ResolveEndpoints(Tip, Lure, Tension))
	{
		SetLineHidden();
		return;
	}

	UpdateLineGeometry(Tip, Lure, Tension);
}
