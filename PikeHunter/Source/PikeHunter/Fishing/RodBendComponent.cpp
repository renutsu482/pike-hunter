// Pike Hunter - segmented bending rod visual (cosmetic only).

#include "Fishing/RodBendComponent.h"
#include "Fishing/FishingTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace RodBendPrivate
{
	static const TCHAR* HandlePath = TEXT("/Game/Fishing/Visuals/SM_Rod_Handle.SM_Rod_Handle");
	static const TCHAR* SegmentPaths[8] = {
		TEXT("/Game/Fishing/Visuals/SM_Rod_Seg_0.SM_Rod_Seg_0"),
		TEXT("/Game/Fishing/Visuals/SM_Rod_Seg_1.SM_Rod_Seg_1"),
		TEXT("/Game/Fishing/Visuals/SM_Rod_Seg_2.SM_Rod_Seg_2"),
		TEXT("/Game/Fishing/Visuals/SM_Rod_Seg_3.SM_Rod_Seg_3"),
		TEXT("/Game/Fishing/Visuals/SM_Rod_Seg_4.SM_Rod_Seg_4"),
		TEXT("/Game/Fishing/Visuals/SM_Rod_Seg_5.SM_Rod_Seg_5"),
		TEXT("/Game/Fishing/Visuals/SM_Rod_Seg_6.SM_Rod_Seg_6"),
		TEXT("/Game/Fishing/Visuals/SM_Rod_Seg_7.SM_Rod_Seg_7"),
	};
}

URodBendComponent::URodBendComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(false);
}

void URodBendComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureMeshes();
}

void URodBendComponent::ConfigureMeshVisibility(UStaticMeshComponent* Mesh) const
{
	if (!Mesh)
	{
		return;
	}

	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);

	if (bFirstPersonView)
	{
		Mesh->SetOnlyOwnerSee(true);
		Mesh->SetOwnerNoSee(false);
		Mesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		Mesh->SetCastShadow(false);
	}
	else
	{
		Mesh->SetOnlyOwnerSee(false);
		Mesh->SetOwnerNoSee(true);
		Mesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;
		Mesh->SetCastShadow(true);
	}
}

void URodBendComponent::EnsureMeshes()
{
	if (bMeshesLoaded)
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	// Runtime NewObject on the *actor* avoids Blueprint CDO template-mismatch on nested
	// CreateDefaultSubobject children of a USceneComponent (breaks net replication).
	const FString Prefix = bFirstPersonView ? TEXT("FPRod") : TEXT("TPRod");
	HandleMesh = NewObject<UStaticMeshComponent>(Owner, *FString::Printf(TEXT("%s_Handle"), *Prefix));
	if (!HandleMesh)
	{
		return;
	}
	HandleMesh->SetupAttachment(this);
	HandleMesh->SetMobility(EComponentMobility::Movable);
	HandleMesh->RegisterComponent();
	ConfigureMeshVisibility(HandleMesh);

	if (UStaticMesh* Handle = LoadObject<UStaticMesh>(nullptr, RodBendPrivate::HandlePath))
	{
		HandleMesh->SetStaticMesh(Handle);
		HandleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	else
	{
		UE_LOG(LogPikeFishing, Warning, TEXT("URodBendComponent: failed to load SM_Rod_Handle"));
	}

	static const FName SegStart(TEXT("SegStart"));
	static const FName EndSock(TEXT("End"));

	for (int32 i = 0; i < 8; ++i)
	{
		const FName SegName(*FString::Printf(TEXT("%s_Seg_%d"), *Prefix, i));
		SegmentMeshes[i] = NewObject<UStaticMeshComponent>(Owner, SegName);
		if (!SegmentMeshes[i])
		{
			continue;
		}

		SegmentMeshes[i]->SetMobility(EComponentMobility::Movable);
		if (i == 0)
		{
			SegmentMeshes[i]->SetupAttachment(HandleMesh, SegStart);
		}
		else
		{
			SegmentMeshes[i]->SetupAttachment(SegmentMeshes[i - 1], EndSock);
		}
		SegmentMeshes[i]->RegisterComponent();
		ConfigureMeshVisibility(SegmentMeshes[i]);

		if (UStaticMesh* Seg = LoadObject<UStaticMesh>(nullptr, RodBendPrivate::SegmentPaths[i]))
		{
			SegmentMeshes[i]->SetStaticMesh(Seg);
			SegmentMeshes[i]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			// Re-attach after mesh load so sockets resolve.
			if (i == 0)
			{
				SegmentMeshes[i]->AttachToComponent(HandleMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, SegStart);
			}
			else
			{
				SegmentMeshes[i]->AttachToComponent(
					SegmentMeshes[i - 1], FAttachmentTransformRules::SnapToTargetNotIncludingScale, EndSock);
			}
		}
		else
		{
			UE_LOG(LogPikeFishing, Warning, TEXT("URodBendComponent: failed to load SM_Rod_Seg_%d"), i);
		}
	}

	bMeshesLoaded = true;
}

float URodBendComponent::SegmentWeight(int32 SegmentIndex) const
{
	// Bend weight only ramps on the outer ~60% (segments 2..7). Base stays nearly straight.
	const float Raw = (static_cast<float>(FMath::Clamp(SegmentIndex, 0, 7)) - 2.f) / 5.f;
	const float T = FMath::Clamp(Raw, 0.f, 1.f);
	const float Smooth = T * T * (3.f - 2.f * T);
	return 0.15f + 0.85f * Smooth;
}

void URodBendComponent::SetBendInputs(float InTension01, float InFishSide, float InSlack01)
{
	Tension01 = FMath::Clamp(InTension01, 0.f, 1.f);
	FishSide = FMath::Clamp(InFishSide, -1.f, 1.f);
	Slack01 = FMath::Clamp(InSlack01, 0.f, 1.f);
}

void URodBendComponent::Kick(float Strength)
{
	bKickWasCalled = true;
	const float S = FMath::Clamp(Strength, 0.f, 3.f);
	KickPitchVel += -28.f * S;
	KickYawVel += 6.f * S * (FishSide >= 0.f ? 1.f : -1.f);
	KickTimeLeft = FMath::Max(KickTimeLeft, 0.45f);
}

void URodBendComponent::SetRodHidden(bool bHidden)
{
	bRodHidden = bHidden;
	EnsureMeshes();
	const auto Apply = [bHidden](UStaticMeshComponent* Mesh)
	{
		if (!Mesh)
		{
			return;
		}
		Mesh->SetHiddenInGame(bHidden, true);
		Mesh->SetVisibility(!bHidden, true);
	};
	Apply(HandleMesh);
	for (int32 i = 0; i < 8; ++i)
	{
		Apply(SegmentMeshes[i]);
	}
}

UStaticMeshComponent* URodBendComponent::GetSegmentMesh(int32 Index) const
{
	if (Index < 0 || Index >= 8)
	{
		return nullptr;
	}
	return SegmentMeshes[Index];
}

int32 URodBendComponent::GetLoadedMeshCount() const
{
	int32 Count = 0;
	if (HandleMesh && HandleMesh->GetStaticMesh())
	{
		++Count;
	}
	for (int32 i = 0; i < 8; ++i)
	{
		if (SegmentMeshes[i] && SegmentMeshes[i]->GetStaticMesh())
		{
			++Count;
		}
	}
	return Count;
}

FVector URodBendComponent::GetTipWorldLocation() const
{
	if (SegmentMeshes[7] && SegmentMeshes[7]->DoesSocketExist(FName(TEXT("End"))))
	{
		return SegmentMeshes[7]->GetSocketLocation(FName(TEXT("End")));
	}
	if (SegmentMeshes[7])
	{
		return SegmentMeshes[7]->GetComponentLocation();
	}
	return GetComponentLocation();
}

void URodBendComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bMeshesLoaded)
	{
		EnsureMeshes();
	}
	if (!HandleMesh)
	{
		return;
	}

	SwayTime += DeltaTime;

	const float InterpSpeed = FMath::Max(BendResponseHz, 1.f) * 2.5f;

	const float SlackMul = 1.f - Slack01;
	float IdlePitch = 0.f;
	if (Tension01 < 0.05f && Slack01 < 0.2f)
	{
		IdlePitch = IdleSwayDeg * FMath::Sin(SwayTime * 1.7f);
	}

	if (KickTimeLeft > 0.f)
	{
		KickTimeLeft -= DeltaTime;
		KickPitch = FMath::FInterpTo(KickPitch + KickPitchVel * DeltaTime, 0.f, DeltaTime, 14.f);
		KickYaw = FMath::FInterpTo(KickYaw + KickYawVel * DeltaTime, 0.f, DeltaTime, 14.f);
		KickPitchVel = FMath::FInterpTo(KickPitchVel, 0.f, DeltaTime, 18.f);
		KickYawVel = FMath::FInterpTo(KickYawVel, 0.f, DeltaTime, 18.f);
	}
	else
	{
		KickPitch = FMath::FInterpTo(KickPitch, 0.f, DeltaTime, 12.f);
		KickYaw = FMath::FInterpTo(KickYaw, 0.f, DeltaTime, 12.f);
		KickPitchVel = 0.f;
		KickYawVel = 0.f;
	}

	// Kick may overshoot the steady-state arc by at most +25%.
	const float KickPitchCap = MaxBendDeg * 0.25f;
	const float KickYawCap = MaxSideBendDeg * 0.25f;
	KickPitch = FMath::Clamp(KickPitch, -KickPitchCap, KickPitchCap);
	KickYaw = FMath::Clamp(KickYaw, -KickYawCap, KickYawCap);

	for (int32 i = 0; i < 8; ++i)
	{
		const float W = SegmentWeight(i);
		const float TargetPitch =
			(-Tension01 * MaxBendDeg * W + IdlePitch * W + KickPitch * W) * SlackMul;
		const float TargetYaw =
			(FishSide * Tension01 * MaxSideBendDeg * W + KickYaw * W) * SlackMul;

		CurrentPitchDeg[i] = FMath::FInterpTo(CurrentPitchDeg[i], TargetPitch, DeltaTime, InterpSpeed);
		CurrentYawDeg[i] = FMath::FInterpTo(CurrentYawDeg[i], TargetYaw, DeltaTime, InterpSpeed);
		PitchVel[i] = 0.f;
		YawVel[i] = 0.f;

		if (SegmentMeshes[i])
		{
			SegmentMeshes[i]->SetRelativeRotation(FRotator(CurrentPitchDeg[i], CurrentYawDeg[i], 0.f));
		}
	}
}
