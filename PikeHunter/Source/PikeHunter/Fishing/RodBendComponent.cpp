// Pike Hunter - segmented bending rod visual (cosmetic only).

#include "Fishing/RodBendComponent.h"
#include "Fishing/FishingTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Controller.h"

namespace RodBendPrivate
{
	static const TCHAR* HandlePath = TEXT("/Game/Fishing/Visuals/SM_Rod_Handle.SM_Rod_Handle");
	static const TCHAR* SpoolPath = TEXT("/Game/Fishing/Visuals/SM_Rod_ReelSpool.SM_Rod_ReelSpool");
	static const TCHAR* CrankPath = TEXT("/Game/Fishing/Visuals/SM_Rod_ReelCrank.SM_Rod_ReelCrank");
	/** Crank pivot vs Reel socket (cm); authored so the arm spins on its own axle. */
	static const FVector CrankSocketOffsetCm(-1.6f, 0.f, -1.9f);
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
	static const TCHAR* HandRPath = TEXT("/Game/Fishing/Visuals/SM_FP_Hand_R.SM_FP_Hand_R");
	static const TCHAR* HandLPath = TEXT("/Game/Fishing/Visuals/SM_FP_Hand_L.SM_FP_Hand_L");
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
	if (!bHasBaseTransform)
	{
		BaseRelativeLocation = GetRelativeLocation();
		BaseRelativeRotation = GetRelativeRotation();
		bHasBaseTransform = true;
	}
	EnsureMeshes();
	EnsureHands();
}

void URodBendComponent::SetBaseRelativeTransform(const FVector& Loc, const FRotator& Rot)
{
	BaseRelativeLocation = Loc;
	BaseRelativeRotation = Rot;
	bHasBaseTransform = true;
	ApplyRootTransform();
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

	static const FName ReelSock(TEXT("Reel"));
	static const FName SegStart(TEXT("SegStart"));
	static const FName EndSock(TEXT("End"));

	SpoolMesh = NewObject<UStaticMeshComponent>(Owner, *FString::Printf(TEXT("%s_Spool"), *Prefix));
	if (SpoolMesh)
	{
		SpoolMesh->SetMobility(EComponentMobility::Movable);
		SpoolMesh->SetupAttachment(HandleMesh, ReelSock);
		SpoolMesh->RegisterComponent();
		ConfigureMeshVisibility(SpoolMesh);

		if (UStaticMesh* Spool = LoadObject<UStaticMesh>(nullptr, RodBendPrivate::SpoolPath))
		{
			SpoolMesh->SetStaticMesh(Spool);
			SpoolMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			SpoolMesh->AttachToComponent(
				HandleMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, ReelSock);
			SpoolMesh->SetRelativeLocation(FVector::ZeroVector);
			SpoolMesh->SetRelativeRotation(FRotator::ZeroRotator);
		}
		else
		{
			UE_LOG(LogPikeFishing, Warning, TEXT("URodBendComponent: failed to load SM_Rod_ReelSpool"));
		}
	}

	CrankMesh = NewObject<UStaticMeshComponent>(Owner, *FString::Printf(TEXT("%s_Crank"), *Prefix));
	if (CrankMesh)
	{
		CrankMesh->SetMobility(EComponentMobility::Movable);
		CrankMesh->SetupAttachment(HandleMesh, ReelSock);
		CrankMesh->RegisterComponent();
		ConfigureMeshVisibility(CrankMesh);

		if (UStaticMesh* Crank = LoadObject<UStaticMesh>(nullptr, RodBendPrivate::CrankPath))
		{
			CrankMesh->SetStaticMesh(Crank);
			CrankMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			CrankMesh->AttachToComponent(
				HandleMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, ReelSock);
			CrankMesh->SetRelativeLocation(RodBendPrivate::CrankSocketOffsetCm);
			CrankMesh->SetRelativeRotation(FRotator::ZeroRotator);
		}
		else
		{
			UE_LOG(LogPikeFishing, Warning, TEXT("URodBendComponent: failed to load SM_Rod_ReelCrank"));
		}
	}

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

void URodBendComponent::EnsureHands()
{
	if (bHandsLoaded || !bFirstPersonView)
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	auto MakeHand = [this, Owner](const TCHAR* CompName, const TCHAR* MeshPath) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Hand = NewObject<UStaticMeshComponent>(Owner, CompName);
		if (!Hand)
		{
			return nullptr;
		}
		// Same component frame as the rod root / handle (authored in rod space).
		Hand->SetupAttachment(this);
		Hand->SetRelativeLocation(FVector::ZeroVector);
		Hand->SetRelativeRotation(FRotator::ZeroRotator);
		Hand->SetMobility(EComponentMobility::Movable);
		Hand->RegisterComponent();
		ConfigureMeshVisibility(Hand);
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath))
		{
			Hand->SetStaticMesh(Mesh);
			Hand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		else
		{
			UE_LOG(LogPikeFishing, Warning, TEXT("URodBendComponent: failed to load %s"), MeshPath);
		}
		if (bRodHidden)
		{
			Hand->SetHiddenInGame(true, true);
			Hand->SetVisibility(false, true);
		}
		return Hand;
	};

	HandMeshR = MakeHand(TEXT("FPRod_HandR"), RodBendPrivate::HandRPath);
	HandMeshL = MakeHand(TEXT("FPRod_HandL"), RodBendPrivate::HandLPath);
	bHandsLoaded = true;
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

void URodBendComponent::SetCastCharge(float Alpha01)
{
	CastChargeTarget = FMath::Clamp(Alpha01, 0.f, 1.f);
}

void URodBendComponent::TriggerCastWhip(float Power01)
{
	CastWhipPower = FMath::Clamp(Power01, 0.f, 1.f);
	CastWhipAge = 0.f;
	CastWhipStartPitch = CastPoseRot.Pitch;
	CastWhipPitch = CastWhipStartPitch;
	CastWhipPitchVel = 0.f;
	CastChargeTarget = 0.f;
	CastChargeSmoothed = 0.f;
	CastChargeVel = 0.f;
	// Tip kick scales with power (0.6..1.4).
	Kick(FMath::Lerp(0.6f, 1.4f, CastWhipPower));
	// Camera recoil −0.6…−1.2° × Power (returns in ~0.2 s).
	CastCameraRecoil = -FMath::Lerp(0.6f, 1.2f, CastWhipPower);
}

void URodBendComponent::SnapCastCharge(float Alpha01)
{
	const float A = FMath::Clamp(Alpha01, 0.f, 1.f);
	CastWhipAge = -1.f;
	CastWhipPitch = 0.f;
	CastWhipPitchVel = 0.f;
	CastWhipPower = 0.f;
	CastChargeTarget = A;
	CastChargeSmoothed = A;
	CastChargeVel = 0.f;
	CastCameraRecoil = 0.f;
	if (A > 0.001f)
	{
		CastPoseRot = FRotator(FMath::Lerp(10.f, 38.f, A), 0.f, 4.f * A);
		CastPoseLoc = FVector(FMath::Lerp(-6.f, -14.f, A), 0.f, 0.f);
		CastCameraPitch = -0.3f * A;
	}
	else
	{
		CastPoseRot = FRotator::ZeroRotator;
		CastPoseLoc = FVector::ZeroVector;
		CastCameraPitch = 0.f;
	}
	ApplyRootTransform();
}

void URodBendComponent::SetHandleSpin(float InDegPerSec)
{
	HandleSpinTargetDegPerSec = FMath::Clamp(InDegPerSec, -MaxHandleSpinDegPerSec, MaxHandleSpinDegPerSec);
}

void URodBendComponent::SetSpoolSpin(float InDegPerSec)
{
	SpoolSpinTargetDegPerSec = FMath::Clamp(InDegPerSec, -MaxSpoolSpinDegPerSec, MaxSpoolSpinDegPerSec);
}

void URodBendComponent::SetReelSpin(float InDegPerSec)
{
	SetHandleSpin(InDegPerSec);
}

void URodBendComponent::SetRodHidden(bool bHidden)
{
	bRodHidden = bHidden;
	EnsureMeshes();
	EnsureHands();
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
	Apply(SpoolMesh);
	Apply(CrankMesh);
	for (int32 i = 0; i < 8; ++i)
	{
		Apply(SegmentMeshes[i]);
	}
	Apply(HandMeshR);
	Apply(HandMeshL);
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
	if (SpoolMesh && SpoolMesh->GetStaticMesh())
	{
		++Count;
	}
	if (CrankMesh && CrankMesh->GetStaticMesh())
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

void URodBendComponent::ApplyRootTransform()
{
	if (!bHasBaseTransform)
	{
		return;
	}
	SetRelativeLocation(BaseRelativeLocation + ViewBobLocOffset + CastPoseLoc);
	SetRelativeRotation(BaseRelativeRotation + ViewBobRotOffset + CastPoseRot);
}

void URodBendComponent::UpdateCastPose(float DeltaTime)
{
	if (DeltaTime <= 0.f)
	{
		return;
	}

	// Critically-damped spring toward charge alpha (~0.35 s settle).
	const float ChargeHz = 3.2f;
	const float Omega = 2.f * PI * ChargeHz;
	const float Accel = Omega * Omega * (CastChargeTarget - CastChargeSmoothed) - 2.f * Omega * CastChargeVel;
	CastChargeVel += Accel * DeltaTime;
	CastChargeSmoothed = FMath::Clamp(CastChargeSmoothed + CastChargeVel * DeltaTime, 0.f, 1.f);

	float ChargePitch = 0.f;
	float ChargeRoll = 0.f;
	FVector ChargeLoc = FVector::ZeroVector;
	float ChargeCamPitch = 0.f;

	if (CastWhipAge < 0.f)
	{
		const float A = CastChargeSmoothed;
		if (A > 0.001f)
		{
			// Pitch +10…+28°, back −6…−10 cm (local −X toward shoulder), roll +4°.
			ChargePitch = FMath::Lerp(10.f, 28.f, A);
			ChargeLoc.X = FMath::Lerp(-6.f, -10.f, A);
			ChargeRoll = 4.f * A;
			ChargeCamPitch = -0.3f * A;

			if (A > 0.85f)
			{
				const float Tremor = 0.3f * FMath::Sin(SwayTime * 2.f * PI * 9.f);
				ChargePitch += Tremor;
				ChargeRoll += Tremor * 0.5f;
			}
		}
	}

	float WhipPitch = 0.f;
	if (CastWhipAge >= 0.f)
	{
		CastWhipAge += DeltaTime;
		const float Power = CastWhipPower;
		const float SnapDur = FMath::Lerp(0.10f, 0.14f, Power);
		const float TargetWhipPitch = -FMath::Lerp(14.f, 28.f, Power);

		if (CastWhipAge <= SnapDur)
		{
			// Ease-in toward forward whip pitch.
			const float T = FMath::Clamp(CastWhipAge / SnapDur, 0.f, 1.f);
			const float EaseIn = T * T;
			WhipPitch = FMath::Lerp(CastWhipStartPitch, TargetWhipPitch, EaseIn);
			CastWhipPitch = WhipPitch;
			CastWhipPitchVel = (TargetWhipPitch - CastWhipStartPitch) / FMath::Max(SnapDur, 0.05f);
		}
		else
		{
			// Damped spring back to neutral (~0.55 s, 1–2 overshoots).
			const float SpringHz = 2.4f;
			const float Damp = 0.55f;
			const float W = 2.f * PI * SpringHz;
			const float SpringAcc = -W * W * CastWhipPitch - 2.f * Damp * W * CastWhipPitchVel;
			CastWhipPitchVel += SpringAcc * DeltaTime;
			CastWhipPitch += CastWhipPitchVel * DeltaTime;
			WhipPitch = CastWhipPitch;

			if (CastWhipAge > 1.2f && FMath::Abs(CastWhipPitch) < 0.4f && FMath::Abs(CastWhipPitchVel) < 1.f)
			{
				CastWhipAge = -1.f;
				CastWhipPitch = 0.f;
				CastWhipPitchVel = 0.f;
				WhipPitch = 0.f;
			}
		}

		// Camera recoil decays in ~0.2 s.
		CastCameraRecoil = FMath::FInterpTo(CastCameraRecoil, 0.f, DeltaTime, 10.f);
	}
	else
	{
		CastCameraRecoil = FMath::FInterpTo(CastCameraRecoil, 0.f, DeltaTime, 12.f);
	}

	CastPoseLoc = ChargeLoc;
	CastPoseRot = FRotator(ChargePitch + WhipPitch, 0.f, ChargeRoll);
	CastCameraPitch = ChargeCamPitch + CastCameraRecoil;
}

void URodBendComponent::UpdateViewBob(float DeltaTime)
{
	ViewBobLocOffset = FVector::ZeroVector;
	ViewBobRotOffset = FRotator::ZeroRotator;

	if (!bFirstPersonView || ViewBobScale <= KINDA_SMALL_NUMBER || DeltaTime <= 0.f)
	{
		WalkBobAmount = 0.f;
		LookSwayYaw = 0.f;
		LookSwayPitch = 0.f;
		ApplyRootTransform();
		return;
	}

	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled())
	{
		ApplyRootTransform();
		return;
	}

	const float Scale = FMath::Clamp(ViewBobScale, 0.f, 2.f);
	// SwayTime is advanced by TickComponent before this call.

	// (a) Breathing: two incommensurate sines (broken period).
	const float BreathWave =
		FMath::Sin(2.f * PI * BreathHzA * SwayTime)
		+ 0.5f * FMath::Sin(2.f * PI * BreathHzB * SwayTime);
	const float BreathZ = BreathAmpCm * BreathWave;
	const float BreathPitch = BreathPitchDeg * BreathWave;

	// (b) Walk bob: proportional to horizontal speed; ease out when stopped.
	float Speed2D = 0.f;
	float MaxSpeed = 600.f;
	if (const ACharacter* Char = Cast<ACharacter>(Pawn))
	{
		Speed2D = Char->GetVelocity().Size2D();
		if (const UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			MaxSpeed = FMath::Max(Move->GetMaxSpeed(), 1.f);
		}
	}
	else
	{
		Speed2D = Pawn->GetVelocity().Size2D();
	}
	const float SpeedRatio = FMath::Clamp(Speed2D / MaxSpeed, 0.f, 1.f);
	const float TargetWalk = SpeedRatio;
	const float WalkEase = (WalkBobStopSeconds > KINDA_SMALL_NUMBER)
		? (1.f / WalkBobStopSeconds)
		: 20.f;
	WalkBobAmount = FMath::FInterpTo(WalkBobAmount, TargetWalk, DeltaTime, WalkEase);
	const float StepHz = FMath::Lerp(WalkStepHzMin, WalkStepHzMax, SpeedRatio) * FMath::Max(WalkBobAmount, 0.f);
	WalkPhase += StepHz * DeltaTime;
	const float WalkWave = FMath::Sin(2.f * PI * WalkPhase);
	const float WalkZ = WalkBobZCm * WalkBobAmount * WalkWave;
	const float WalkY = WalkBobYCm * WalkBobAmount * FMath::Sin(2.f * PI * WalkPhase + 0.5f * PI);

	// (c) Look sway: rod lags camera by up to LookSwayMaxDeg, damped in LookSwayDampSeconds.
	float LookYawRate = 0.f;
	float LookPitchRate = 0.f;
	if (const AController* C = Pawn->GetController())
	{
		const FRotator Now = C->GetControlRotation();
		if (bHavePrevControlRot)
		{
			const FRotator Delta = (Now - PrevControlRot).GetNormalized();
			LookYawRate = Delta.Yaw / DeltaTime;
			LookPitchRate = Delta.Pitch / DeltaTime;
		}
		PrevControlRot = Now;
		bHavePrevControlRot = true;
	}
	// Negative so the rod lags behind the camera turn.
	const float TargetSwayYaw = FMath::Clamp(-LookYawRate * 0.02f, -LookSwayMaxDeg, LookSwayMaxDeg);
	const float TargetSwayPitch = FMath::Clamp(-LookPitchRate * 0.02f, -LookSwayMaxDeg, LookSwayMaxDeg);
	const float SwayEase = (LookSwayDampSeconds > KINDA_SMALL_NUMBER)
		? (1.f / LookSwayDampSeconds)
		: 20.f;
	LookSwayYaw = FMath::FInterpTo(LookSwayYaw, TargetSwayYaw, DeltaTime, SwayEase);
	LookSwayPitch = FMath::FInterpTo(LookSwayPitch, TargetSwayPitch, DeltaTime, SwayEase);

	// (d) Fight jitter at high tension + (e) kick residual on the root so hands shake with the rod.
	const float Jitter =
		FightJitterCm * Tension01 * FMath::Sin(SwayTime * 38.f)
		+ KickPitch * 0.08f;
	const float JitterY = KickYaw * 0.08f;

	ViewBobLocOffset = FVector(0.f, (WalkY + JitterY) * Scale, (BreathZ + WalkZ + Jitter) * Scale);
	ViewBobRotOffset = FRotator(
		(BreathPitch + LookSwayPitch) * Scale,
		LookSwayYaw * Scale,
		0.f);

	ApplyRootTransform();
}

void URodBendComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bMeshesLoaded)
	{
		EnsureMeshes();
	}
	if (bFirstPersonView && !bHandsLoaded)
	{
		EnsureHands();
	}
	if (!HandleMesh)
	{
		return;
	}

	SwayTime += DeltaTime;

	// Handle: ease in ~0.12 s when reeling, friction stop ~0.2 s when released.
	const float HandleEaseIn = 3.f / 0.12f;
	const float HandleEaseOut = 3.f / 0.2f;
	if (FMath::Abs(HandleSpinTargetDegPerSec) < 0.5f)
	{
		HandleSpinDegPerSec = FMath::FInterpTo(HandleSpinDegPerSec, 0.f, DeltaTime, HandleEaseOut);
	}
	else
	{
		HandleSpinDegPerSec = FMath::FInterpTo(
			HandleSpinDegPerSec, HandleSpinTargetDegPerSec, DeltaTime, HandleEaseIn);
	}
	if (FMath::Abs(HandleSpinDegPerSec) < 5.f && FMath::Abs(HandleSpinTargetDegPerSec) < 0.5f)
	{
		HandleSpinDegPerSec = 0.f;
	}
	HandleAngleDeg = FMath::UnwindDegrees(HandleAngleDeg + HandleSpinDegPerSec * DeltaTime);
	if (CrankMesh)
	{
		CrankMesh->SetRelativeLocation(RodBendPrivate::CrankSocketOffsetCm);
		CrankMesh->SetRelativeRotation(FRotator(HandleAngleDeg, 0.f, 0.f));
	}

	// Spool: tracks target quickly (line-driven free-spool or geared to handle).
	const float SpoolEase = 3.f / 0.08f;
	SpoolSpinDegPerSec = FMath::FInterpTo(
		SpoolSpinDegPerSec, SpoolSpinTargetDegPerSec, DeltaTime, SpoolEase);
	if (FMath::Abs(SpoolSpinDegPerSec) < 5.f && FMath::Abs(SpoolSpinTargetDegPerSec) < 0.5f)
	{
		SpoolSpinDegPerSec = 0.f;
	}
	SpoolAngleDeg = FMath::UnwindDegrees(SpoolAngleDeg + SpoolSpinDegPerSec * DeltaTime);
	if (SpoolMesh)
	{
		SpoolMesh->SetRelativeRotation(FRotator(SpoolAngleDeg, 0.f, 0.f));
	}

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

	// Cast backswing / whip on the root (FP + TP), then FP view bob.
	UpdateCastPose(DeltaTime);
	UpdateViewBob(DeltaTime);
}
