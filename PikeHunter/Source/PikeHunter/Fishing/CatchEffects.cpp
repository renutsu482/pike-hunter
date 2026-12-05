// Pike Hunter - pooled splash rings / droplets and catch banner state.

#include "Fishing/CatchEffects.h"
#include "Fishing/RodBendComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ForceFeedbackEffect.h"
#include "Kismet/GameplayStatics.h"
#include "PikeHunterCharacter.h"

UCatchEffectsComponent::UCatchEffectsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(false);
}

void UCatchEffectsComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsurePools();
}

void UCatchEffectsComponent::EnsurePools()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (!RingISM)
	{
		RingISM = NewObject<UInstancedStaticMeshComponent>(Owner, TEXT("CatchRingISM"));
		if (RingISM)
		{
			RingISM->SetupAttachment(Owner->GetRootComponent());
			RingISM->RegisterComponent();
			RingISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			RingISM->SetCastShadow(false);
			RingISM->SetGenerateOverlapEvents(false);
			RingISM->SetCanEverAffectNavigation(false);
			RingISM->SetMobility(EComponentMobility::Movable);
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Fishing/Visuals/SM_SplashRing.SM_SplashRing")))
			{
				RingISM->SetStaticMesh(Mesh);
			}
			else
			{
				UE_LOG(LogPikeFishing, Warning, TEXT("UCatchEffectsComponent: SM_SplashRing missing"));
			}
			RingISM->ClearInstances();
			for (int32 i = 0; i < MaxRings; ++i)
			{
				RingISM->AddInstance(FTransform(FVector(0.f, 0.f, -100000.f)), false);
			}
		}
	}

	if (!DropletISM)
	{
		DropletISM = NewObject<UInstancedStaticMeshComponent>(Owner, TEXT("CatchDropletISM"));
		if (DropletISM)
		{
			DropletISM->SetupAttachment(Owner->GetRootComponent());
			DropletISM->RegisterComponent();
			DropletISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			DropletISM->SetCastShadow(false);
			DropletISM->SetGenerateOverlapEvents(false);
			DropletISM->SetCanEverAffectNavigation(false);
			DropletISM->SetMobility(EComponentMobility::Movable);
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Fishing/Visuals/SM_Droplet.SM_Droplet")))
			{
				DropletISM->SetStaticMesh(Mesh);
			}
			else
			{
				UE_LOG(LogPikeFishing, Warning, TEXT("UCatchEffectsComponent: SM_Droplet missing"));
			}
			DropletISM->ClearInstances();
			for (int32 i = 0; i < MaxDroplets; ++i)
			{
				DropletISM->AddInstance(FTransform(FVector(0.f, 0.f, -100000.f)), false);
			}
		}
	}

	if (!BiteMarkerMesh)
	{
		BiteMarkerMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("BiteMarker"));
		if (BiteMarkerMesh)
		{
			BiteMarkerMesh->SetupAttachment(Owner->GetRootComponent());
			BiteMarkerMesh->RegisterComponent();
			BiteMarkerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			BiteMarkerMesh->SetCastShadow(false);
			BiteMarkerMesh->SetGenerateOverlapEvents(false);
			BiteMarkerMesh->SetCanEverAffectNavigation(false);
			BiteMarkerMesh->SetMobility(EComponentMobility::Movable);
			BiteMarkerMesh->SetOnlyOwnerSee(false);
			BiteMarkerMesh->SetOwnerNoSee(false);
			BiteMarkerMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::None;
			BiteMarkerMesh->SetHiddenInGame(true, true);
			BiteMarkerMesh->SetVisibility(false, true);
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Fishing/Visuals/SM_BiteMarker.SM_BiteMarker")))
			{
				BiteMarkerMesh->SetStaticMesh(Mesh);
				// Bright red unlit-ish via vertex color material if present; scale applied each tick.
				BiteMarkerMesh->SetWorldScale3D(FVector(1.f));
			}
			else
			{
				UE_LOG(LogPikeFishing, Warning, TEXT("UCatchEffectsComponent: SM_BiteMarker missing"));
			}
		}
	}
}

FLinearColor UCatchEffectsComponent::RarityColor(EFishRarity Rarity)
{
	switch (Rarity)
	{
	case EFishRarity::Uncommon: return FLinearColor(0.25f, 0.9f, 0.35f);
	case EFishRarity::Rare: return FLinearColor(0.3f, 0.55f, 1.f);
	case EFishRarity::Legendary: return FLinearColor(1.f, 0.82f, 0.2f);
	default: return FLinearColor::White;
	}
}

void UCatchEffectsComponent::SpawnSurfaceRipple(const FVector& WorldLoc, float EndRadiusCm, float LifeSec)
{
	if (GetWorld() && GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	EnsurePools();
	if (GetActiveRingCount() >= MaxConcurrentRings)
	{
		return;
	}

	for (int32 i = 0; i < MaxRings; ++i)
	{
		if (Rings[i].bActive)
		{
			continue;
		}
		// SM_SplashRing ≈ 20 cm across at scale 1.
		const float EndScale = FMath::Clamp(EndRadiusCm / 20.f, 0.5f, 8.f);
		Rings[i].bActive = true;
		Rings[i].Location = WorldLoc + FVector(0.f, 0.f, 1.5f);
		Rings[i].Age = 0.f;
		Rings[i].Life = FMath::Clamp(LifeSec, 0.4f, 4.f);
		Rings[i].StartScale = 0.25f;
		Rings[i].EndScale = EndScale;
		++LifetimeRippleCount;
		PeakActiveRingCount = FMath::Max(PeakActiveRingCount, GetActiveRingCount());
		return;
	}
}

void UCatchEffectsComponent::SpawnWakeRipples(const FVector& WorldLoc, const FVector& MoveDirXY, float SpeedCm)
{
	if (GetWorld() && GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	FVector Dir = MoveDirXY;
	Dir.Z = 0.f;
	if (!Dir.Normalize())
	{
		return;
	}

	const FVector Right(-Dir.Y, Dir.X, 0.f);
	const float Speed01 = FMath::Clamp((SpeedCm - 30.f) / 170.f, 0.f, 1.f);
	const float Radius = FMath::Lerp(12.f, 20.f, Speed01);
	const float Life = FMath::Lerp(0.8f, 1.2f, Speed01);
	const float Side = FMath::Lerp(6.f, 12.f, Speed01);
	const FVector Behind = WorldLoc - Dir * FMath::Lerp(8.f, 16.f, Speed01);

	SpawnSurfaceRipple(Behind + Right * Side, Radius, Life);
	SpawnSurfaceRipple(Behind - Right * Side, Radius * 0.9f, Life * 0.95f);
	++LifetimeWakeCount;
}

void UCatchEffectsComponent::SpawnSplashBurst(const FVector& WorldLoc, int32 RingCount, int32 DropletCount)
{
	if (GetWorld() && GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	EnsurePools();

	const int32 Room = FMath::Max(0, MaxConcurrentRings - GetActiveRingCount());
	RingCount = FMath::Clamp(RingCount, 0, FMath::Min(MaxRings, Room));
	DropletCount = FMath::Clamp(DropletCount, 0, MaxDroplets);

	int32 RingsSpawned = 0;
	for (int32 i = 0; i < MaxRings && RingsSpawned < RingCount; ++i)
	{
		if (Rings[i].bActive)
		{
			continue;
		}
		Rings[i].bActive = true;
		Rings[i].Location = WorldLoc + FVector(0.f, 0.f, 2.f);
		Rings[i].Age = 0.f;
		Rings[i].Life = 1.2f;
		Rings[i].StartScale = 0.35f + 0.1f * RingsSpawned;
		Rings[i].EndScale = 2.2f + 0.4f * RingsSpawned;
		++RingsSpawned;
	}

	int32 DropsSpawned = 0;
	for (int32 i = 0; i < MaxDroplets && DropsSpawned < DropletCount; ++i)
	{
		if (Droplets[i].bActive)
		{
			continue;
		}
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float Speed = FMath::FRandRange(80.f, 220.f);
		Droplets[i].bActive = true;
		Droplets[i].Location = WorldLoc + FVector(0.f, 0.f, 8.f);
		Droplets[i].Velocity = FVector(
			FMath::Cos(Angle) * Speed * 0.35f,
			FMath::Sin(Angle) * Speed * 0.35f,
			FMath::FRandRange(160.f, 380.f));
		Droplets[i].Age = 0.f;
		Droplets[i].Life = FMath::FRandRange(0.8f, 1.4f);
		++DropsSpawned;
	}

	if (RingsSpawned > 0 || DropsSpawned > 0)
	{
		++LifetimeSplashCount;
		PeakActiveRingCount = FMath::Max(PeakActiveRingCount, GetActiveRingCount());
	}
}

void UCatchEffectsComponent::SpawnIdleRipple(const FVector& WorldLoc, float EndRadiusCm, float LifeSec)
{
	const int32 Before = LifetimeRippleCount;
	SpawnSurfaceRipple(WorldLoc, EndRadiusCm, LifeSec);
	if (LifetimeRippleCount > Before)
	{
		++LifetimeIdleRippleCount;
	}
}

void UCatchEffectsComponent::ResetLifetimeFxCounters()
{
	LifetimeSplashCount = 0;
	LifetimeRippleCount = 0;
	LifetimeWakeCount = 0;
	LifetimeIdleRippleCount = 0;
	PeakActiveRingCount = GetActiveRingCount();
}

void UCatchEffectsComponent::SpawnBiteMarker(const FVector& WorldLoc)
{
	EnsurePools();
	if (!BiteMarkerMesh)
	{
		return;
	}

	BiteMarkerBase = WorldLoc + FVector(0.f, 0.f, 30.f);
	BiteMarkerBobTime = 0.f;
	BiteMarkerMesh->SetWorldLocation(BiteMarkerBase);
	BiteMarkerMesh->SetHiddenInGame(false, true);
	BiteMarkerMesh->SetVisibility(true, true);
}

void UCatchEffectsComponent::ClearBiteMarker()
{
	if (BiteMarkerMesh)
	{
		BiteMarkerMesh->SetHiddenInGame(true, true);
		BiteMarkerMesh->SetVisibility(false, true);
		BiteMarkerMesh->SetWorldLocation(FVector(0.f, 0.f, -100000.f));
	}
}

bool UCatchEffectsComponent::HasBiteMarker() const
{
	return BiteMarkerMesh && BiteMarkerMesh->IsVisible() && !BiteMarkerMesh->bHiddenInGame;
}

void UCatchEffectsComponent::ShowBiteHint(bool bShow)
{
	bBiteHintVisible = bShow;
}

void UCatchEffectsComponent::ShowCatchBanner(const FText& Title, const FText& Detail, const FLinearColor& Color, float MaxSeconds)
{
	Banner.bVisible = true;
	Banner.Title = Title;
	Banner.Detail = Detail;
	Banner.Color = Color;
	Banner.ShowSeconds = 0.f;
	Banner.MaxSeconds = FMath::Max(0.f, MaxSeconds);
}

void UCatchEffectsComponent::ClearCatchBanner()
{
	Banner = FCatchBannerState();
}

void UCatchEffectsComponent::TriggerCameraShake(float DurationSec, float RotDeg, float LocCm)
{
	CameraShakeDuration = FMath::Max(0.05f, DurationSec);
	CameraShakeTimeLeft = CameraShakeDuration;
	CameraShakeRotDeg = RotDeg;
	CameraShakeLocCm = LocCm;
	bCameraShakeWasActive = true;
}

void UCatchEffectsComponent::TriggerFovPunch(float Degrees, float DurationSec)
{
	FovPunchDegrees = Degrees;
	FovPunchDuration = FMath::Max(0.05f, DurationSec);
	FovPunchTimeLeft = FovPunchDuration;
	bStoredBaseFov = false;
}

void UCatchEffectsComponent::TriggerGamepadPulse(float DurationSec, float Strength)
{
	GamepadPulseLeft = FMath::Max(0.05f, DurationSec);
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled())
	{
		return;
	}
	if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
	{
		const float S = FMath::Clamp(Strength, 0.f, 1.f);
		PC->PlayDynamicForceFeedback(S, S, true, true, true, true);
	}
}

int32 UCatchEffectsComponent::GetActiveRingCount() const
{
	int32 N = 0;
	for (int32 i = 0; i < MaxRings; ++i)
	{
		if (Rings[i].bActive)
		{
			++N;
		}
	}
	return N;
}

int32 UCatchEffectsComponent::GetActiveDropletCount() const
{
	int32 N = 0;
	for (int32 i = 0; i < MaxDroplets; ++i)
	{
		if (Droplets[i].bActive)
		{
			++N;
		}
	}
	return N;
}

void UCatchEffectsComponent::UpdateRingInstances(float DeltaTime)
{
	if (!RingISM)
	{
		return;
	}

	TArray<FTransform> Transforms;
	Transforms.SetNum(MaxRings);
	for (int32 i = 0; i < MaxRings; ++i)
	{
		if (!Rings[i].bActive)
		{
			Transforms[i] = FTransform(FVector(0.f, 0.f, -100000.f));
			continue;
		}

		Rings[i].Age += DeltaTime;
		if (Rings[i].Age >= Rings[i].Life)
		{
			Rings[i].bActive = false;
			Transforms[i] = FTransform(FVector(0.f, 0.f, -100000.f));
			continue;
		}

		const float T = Rings[i].Age / Rings[i].Life;
		const float Scale = FMath::Lerp(Rings[i].StartScale, Rings[i].EndScale, T);
		Transforms[i] = FTransform(FRotator::ZeroRotator, Rings[i].Location, FVector(Scale));
	}
	PeakActiveRingCount = FMath::Max(PeakActiveRingCount, GetActiveRingCount());
	RingISM->BatchUpdateInstancesTransforms(0, Transforms, true, true, false);
}

void UCatchEffectsComponent::UpdateDropletInstances(float DeltaTime)
{
	if (!DropletISM)
	{
		return;
	}

	TArray<FTransform> Transforms;
	Transforms.SetNum(MaxDroplets);
	for (int32 i = 0; i < MaxDroplets; ++i)
	{
		if (!Droplets[i].bActive)
		{
			Transforms[i] = FTransform(FVector(0.f, 0.f, -100000.f));
			continue;
		}

		Droplets[i].Age += DeltaTime;
		Droplets[i].Velocity.Z -= 980.f * DeltaTime;
		Droplets[i].Location += Droplets[i].Velocity * DeltaTime;
		if (Droplets[i].Age >= Droplets[i].Life)
		{
			Droplets[i].bActive = false;
			Transforms[i] = FTransform(FVector(0.f, 0.f, -100000.f));
			continue;
		}

		Transforms[i] = FTransform(FRotator::ZeroRotator, Droplets[i].Location, FVector(0.35f));
	}
	DropletISM->BatchUpdateInstancesTransforms(0, Transforms, true, true, false);
}

void UCatchEffectsComponent::UpdateBiteMarker(float DeltaTime)
{
	if (!HasBiteMarker())
	{
		return;
	}

	BiteMarkerBobTime += DeltaTime;
	const FVector Loc = BiteMarkerBase + FVector(0.f, 0.f, 4.f * FMath::Sin(BiteMarkerBobTime * 6.f));
	BiteMarkerMesh->SetWorldLocation(Loc);

	float WorldHeight = 30.f;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
	{
		FVector CamLoc;
		FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		const FVector ToCam = CamLoc - Loc;
		BiteMarkerMesh->SetWorldRotation(ToCam.Rotation());

		// Screen-space: aim for ~36 px height, cap world size at 90 cm.
		float FovDeg = 90.f;
		float ViewportHeight = 720.f;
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
		const float Dist = ToCam.Size();
		const float TanHalf = FMath::Tan(FMath::DegreesToRadians(FovDeg * 0.5f));
		WorldHeight = 36.f * (2.f * Dist * TanHalf / ViewportHeight);
		WorldHeight = FMath::Clamp(WorldHeight, 12.f, 90.f);
	}
	const float MeshUnit = 20.f; // SM_BiteMarker approximate height in cm at scale 1
	const float Scale = WorldHeight / MeshUnit;
	BiteMarkerMesh->SetWorldScale3D(FVector(Scale));
}

void UCatchEffectsComponent::ApplyCameraFx(float DeltaTime)
{
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	if (!Char || !Char->IsLocallyControlled())
	{
		return;
	}

	UCameraComponent* Cam = Char->GetFirstPersonCameraComponent();
	if (!Cam)
	{
		return;
	}

	// Walk bob + landing dip advance here so cast shake / pitch stack on the same frame.
	Char->UpdateCameraWalkFeel(DeltaTime);
	const FVector WalkLoc = Char->GetCameraWalkFeelLocationOffset();
	const FRotator WalkRot = Char->GetCameraWalkFeelRotationOffset();
	const FVector BaseLoc(-2.8f, 5.89f, 0.0f);
	const FRotator BaseRot(0.0f, 90.0f, -90.0f);

	float CastCamPitch = 0.f;
	if (URodBendComponent* FP = Char->GetFirstPersonRodBend())
	{
		CastCamPitch = FP->GetCastCameraPitchOffset();
	}

	float ShakePitch = 0.f;
	float ShakeYaw = 0.f;
	float ShakeLocX = 0.f;
	float ShakeLocZ = 0.f;
	if (CameraShakeTimeLeft > 0.f)
	{
		CameraShakeTimeLeft = FMath::Max(0.f, CameraShakeTimeLeft - DeltaTime);
		const float T = CameraShakeDuration > KINDA_SMALL_NUMBER
			? (CameraShakeTimeLeft / CameraShakeDuration)
			: 0.f;
		const float Wave = FMath::Sin(GetWorld()->GetTimeSeconds() * 55.f) * T;
		ShakePitch = CameraShakeRotDeg * Wave;
		ShakeYaw = CameraShakeRotDeg * 0.5f * Wave;
		ShakeLocX = CameraShakeLocCm * Wave * 0.3f;
		ShakeLocZ = CameraShakeLocCm * Wave;
		bCastCamPitchApplied = true;
	}
	else if (FMath::Abs(CastCamPitch) > 0.01f
		|| !WalkLoc.IsNearlyZero(0.01f)
		|| FMath::Abs(WalkRot.Roll) > 0.01f)
	{
		bCastCamPitchApplied = true;
	}
	else if (bCastCamPitchApplied)
	{
		bCastCamPitchApplied = false;
	}

	// Always write stacked cosmetics so idle frames stay at base + bob (bob is ~0 when still).
	Cam->SetRelativeLocation(BaseLoc + WalkLoc + FVector(-ShakeLocX, 0.f, ShakeLocZ));
	Cam->SetRelativeRotation(FRotator(
		BaseRot.Pitch + CastCamPitch + ShakePitch + WalkRot.Pitch,
		BaseRot.Yaw + ShakeYaw + WalkRot.Yaw,
		BaseRot.Roll + WalkRot.Roll));

	if (FovPunchTimeLeft > 0.f)
	{
		if (!bStoredBaseFov)
		{
			BaseFov = Cam->FieldOfView;
			bStoredBaseFov = true;
		}
		FovPunchTimeLeft = FMath::Max(0.f, FovPunchTimeLeft - DeltaTime);
		const float T = FovPunchDuration > KINDA_SMALL_NUMBER
			? (1.f - FovPunchTimeLeft / FovPunchDuration)
			: 1.f;
		const float Envelope = T < 0.35f ? (T / 0.35f) : (1.f - (T - 0.35f) / 0.65f);
		Cam->SetFieldOfView(BaseFov - FovPunchDegrees * FMath::Clamp(Envelope, 0.f, 1.f));
		if (FovPunchTimeLeft <= 0.f)
		{
			Cam->SetFieldOfView(BaseFov);
			bStoredBaseFov = false;
		}
	}

	if (GamepadPulseLeft > 0.f)
	{
		GamepadPulseLeft = FMath::Max(0.f, GamepadPulseLeft - DeltaTime);
		if (GamepadPulseLeft <= 0.f)
		{
			if (APlayerController* PC = Cast<APlayerController>(Char->GetController()))
			{
				PC->PlayDynamicForceFeedback(0.f, 0.f, false, false, false, false);
			}
		}
	}
}

void UCatchEffectsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (Banner.bVisible)
	{
		Banner.ShowSeconds += DeltaTime;
		if (Banner.MaxSeconds > KINDA_SMALL_NUMBER && Banner.ShowSeconds >= Banner.MaxSeconds)
		{
			ClearCatchBanner();
		}
	}

	UpdateRingInstances(DeltaTime);
	UpdateDropletInstances(DeltaTime);
	UpdateBiteMarker(DeltaTime);
	ApplyCameraFx(DeltaTime);
}
