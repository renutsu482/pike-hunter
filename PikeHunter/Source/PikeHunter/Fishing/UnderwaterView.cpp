// Pike Hunter - local SceneCapture PiP of the lure / approach fish.

#include "Fishing/UnderwaterView.h"
#include "Fishing/FishApproachVisual.h"
#include "Fishing/FishData.h"
#include "Fishing/FishJumpActor.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Fishing/FishVisual.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/FishingWater.h"
#include "Fishing/Lure.h"
#include "PikeHunterCharacter.h"
#include "UI/UnderwaterWidget.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

UUnderwaterViewComponent::UUnderwaterViewComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(false);
	// Capture + Bubbles are created in EnsureRuntimeComponents and attached to the
	// owner RootComponent (instance). Nesting CreateDefaultSubobject children under
	// this component caused "Template Mismatch during attachment" with BP characters.
}

void UUnderwaterViewComponent::EnsureRuntimeComponents()
{
	AActor* Owner = GetOwner();
	if (!Owner || Owner->HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}
	USceneComponent* Root = Owner->GetRootComponent();
	if (!Root)
	{
		return;
	}

	if (!Capture)
	{
		Capture = NewObject<USceneCaptureComponent2D>(Owner, TEXT("UnderwaterCapture"));
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->FOVAngle = 60.f;
		Capture->CaptureSource = SCS_FinalColorLDR;
		Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
		Capture->bAlwaysPersistRenderingState = false;
		Capture->bAutoActivate = false;
		Capture->SetupAttachment(Root);
		Capture->RegisterComponent();
		Capture->Deactivate();
	}
	else if (Capture->GetAttachParent() != Root)
	{
		Capture->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
	}

	if (!Bubbles)
	{
		Bubbles = NewObject<UInstancedStaticMeshComponent>(Owner, TEXT("UnderwaterBubbles"));
		Bubbles->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Bubbles->SetGenerateOverlapEvents(false);
		Bubbles->SetCastShadow(false);
		Bubbles->SetCanEverAffectNavigation(false);
		Bubbles->SetHiddenInGame(true);
		Bubbles->SetupAttachment(Root);
		Bubbles->RegisterComponent();
	}
	else if (Bubbles->GetAttachParent() != Root)
	{
		Bubbles->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
	}
}

void UUnderwaterViewComponent::BeginPlay()
{
	Super::BeginPlay();

	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	// Local logic runs even under -nullrhi (autotest); actual SceneCapture needs a renderer.
	bLocallyActive = Char && Char->IsLocallyControlled();
	if (!bLocallyActive)
	{
		SetComponentTickEnabled(false);
		return;
	}

	EnsureRuntimeComponents();

	if (Bubbles)
	{
		if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			Bubbles->SetStaticMesh(Sphere);
		}
		ParticleState.Reset();
		ParticleState.Reserve(BubbleCount + SnowCount);
		Bubbles->ClearInstances();
		for (int32 i = 0; i < BubbleCount; ++i)
		{
			FUwParticle P;
			P.Kind = EParticleKind::Bubble;
			P.Offset = FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-30.f, 10.f));
			P.Speed = FMath::FRandRange(18.f, 42.f);
			P.Phase = FMath::FRandRange(0.f, 100.f);
			P.Scale = FMath::FRandRange(0.025f, 0.055f);
			ParticleState.Add(P);
			Bubbles->AddInstance(FTransform(FRotator::ZeroRotator, P.Offset, FVector(P.Scale)));
		}
		for (int32 i = 0; i < SnowCount; ++i)
		{
			FUwParticle P;
			P.Kind = EParticleKind::Snow;
			P.Offset = FVector(FMath::FRandRange(-55.f, 55.f), FMath::FRandRange(-55.f, 55.f), FMath::FRandRange(-45.f, 35.f));
			P.Speed = FMath::FRandRange(4.f, 12.f);
			P.Phase = FMath::FRandRange(0.f, 100.f);
			// 0.15–0.35 cm visual size on the 100 cm engine sphere → scale 0.0015–0.0035
			P.Scale = FMath::FRandRange(0.0015f, 0.0035f);
			ParticleState.Add(P);
			Bubbles->AddInstance(FTransform(FRotator::ZeroRotator, P.Offset, FVector(P.Scale)));
		}
		Bubbles->SetHiddenInGame(true);
	}

	EnsureWidget();
}

void UUnderwaterViewComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyApproachFish();
	ReleaseCaptureResources();
	if (Capture)
	{
		Capture->DestroyComponent();
		Capture = nullptr;
	}
	if (Bubbles)
	{
		Bubbles->DestroyComponent();
		Bubbles = nullptr;
	}
	if (Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void UUnderwaterViewComponent::SetViewMode(EUnderwaterViewMode Mode)
{
	FPikeUnderwaterSettings::Set(Mode);
	if (Mode == EUnderwaterViewMode::Off)
	{
		SetCaptureEnabled(false);
		bWidgetWanted = false;
		WidgetOpacity = 0.f;
		if (Widget)
		{
			Widget->SetOpacity(0.f);
		}
		DestroyApproachFish();
	}
}

void UUnderwaterViewComponent::ForceShowForShot(bool bShow, bool bCloseFraming)
{
	bForceShow = bShow;
	bForceCloseFraming = bShow && bCloseFraming;
	if (bShow)
	{
		EnsureRuntimeComponents();
		EnsureCaptureResources();
		SetCaptureEnabled(true);
		bWidgetWanted = true;
		WidgetOpacity = 1.f;
		HideFadeLeft = 0.f;
		bCamInitialized = false;
		EnsureWidget();
		if (Widget)
		{
			Widget->SetRenderTarget(RenderTarget);
			Widget->SetFullscreen(false);
			Widget->SetOpacity(1.f);
		}
	}
	else
	{
		bForceCloseFraming = false;
	}
}

AFishApproachVisual* UUnderwaterViewComponent::EnsureApproachFish(FName SpeciesId, float LengthCm, const FVector& LureLoc)
{
	if (!GetWorld())
	{
		return nullptr;
	}
	if (!ApproachFish)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.Owner = GetOwner();
		ApproachFish = GetWorld()->SpawnActor<AFishApproachVisual>(AFishApproachVisual::StaticClass(), LureLoc, FRotator::ZeroRotator, Params);
		if (ApproachFish)
		{
			ApproachFish->BeginApproach(SpeciesId, LengthCm, LureLoc);
		}
	}
	else
	{
		ApproachFish->SetLureLocation(LureLoc);
		ApproachFish->ApplySpecies(SpeciesId, LengthCm);
	}
	return ApproachFish;
}

void UUnderwaterViewComponent::DestroyApproachFish()
{
	if (ApproachFish)
	{
		ApproachFish->Destroy();
		ApproachFish = nullptr;
	}
	bApproachSpawnedThisWait = false;
}

void UUnderwaterViewComponent::TriggerFullscreenFlash()
{
	if (FPikeUnderwaterSettings::Get() != EUnderwaterViewMode::FullscreenFlash)
	{
		return;
	}
	FullscreenFlashLeft = 1.5f;
	EnsureRuntimeComponents();
	EnsureCaptureResources();
	SetCaptureEnabled(true);
	EnsureWidget();
	if (Widget)
	{
		Widget->SetFullscreen(true);
		Widget->SetOpacity(1.f);
	}
}

void UUnderwaterViewComponent::DismissFullscreenFlash()
{
	FullscreenFlashLeft = 0.f;
	if (Widget)
	{
		Widget->SetFullscreen(false);
	}
}

bool UUnderwaterViewComponent::HasValidRenderTargetSize() const
{
	return RenderTarget && RenderTarget->SizeX == RTWidth && RenderTarget->SizeY == RTHeight;
}

int32 UUnderwaterViewComponent::CountLocalFishActors() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	int32 Count = 0;
	for (TActorIterator<AFishVisual> It(World); It; ++It)
	{
		++Count;
	}
	for (TActorIterator<AFishJumpActor> It(World); It; ++It)
	{
		++Count;
	}
	for (TActorIterator<AFishApproachVisual> It(World); It; ++It)
	{
		++Count;
	}
	return Count;
}

float UUnderwaterViewComponent::ResolveSurfaceZ(const FVector& Near) const
{
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AFishingWater> It(World); It; ++It)
		{
			return It->GetSurfaceWorldZ();
		}
	}
	return Near.Z + 40.f;
}

float UUnderwaterViewComponent::ResolveBottomZ(const FVector& Near) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return Near.Z - 400.f;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(UnderwaterBottom), false);
	if (AActor* Owner = GetOwner())
	{
		Params.AddIgnoredActor(Owner);
	}
	// Ignore playable water volumes so the "bottom" is the lake bed, not the surface collider.
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		Params.AddIgnoredActor(*It);
	}
	const float SurfaceZ = ResolveSurfaceZ(Near);
	// Start well below the surface so Water plugin meshes are skipped.
	const FVector Start = FVector(Near.X, Near.Y, SurfaceZ - 40.f);
	const FVector End = FVector(Near.X, Near.Y, SurfaceZ - 2500.f);
	if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
	{
		return Hit.ImpactPoint.Z;
	}
	return SurfaceZ - 400.f;
}

void UUnderwaterViewComponent::ApplyCapturePostProcess(float FocusDistanceCm)
{
	if (!Capture)
	{
		return;
	}

	FEngineShowFlags& Flags = Capture->ShowFlags;
	Flags.SetAntiAliasing(false);
	Flags.SetTemporalAA(false);
	Flags.SetBloom(true);
	Flags.SetEyeAdaptation(false);
	Flags.SetMotionBlur(false);
	Flags.SetAmbientOcclusion(false);
	Flags.SetVolumetricFog(false);
	Flags.SetFog(true);
	Flags.SetReflectionEnvironment(false);
	Flags.SetScreenSpaceReflections(false);
	Flags.SetContactShadows(false);
	Flags.SetTranslucency(true);
	Flags.SetDepthOfField(true);

	Capture->PostProcessBlendWeight = 1.f;
	FPostProcessSettings& PP = Capture->PostProcessSettings;

	// Cool teal-green underwater tint (Water plugin underwater PP is player-cam only).
	PP.bOverride_ColorGain = true;
	PP.ColorGain = FVector4(0.55f, 0.85f, 0.80f, 1.f);
	PP.bOverride_ColorGamma = true;
	PP.ColorGamma = FVector4(0.92f, 1.05f, 1.02f, 1.f);
	PP.bOverride_SceneColorTint = true;
	PP.SceneColorTint = FLinearColor(0.50f, 0.78f, 0.74f);
	PP.bOverride_ColorSaturation = true;
	PP.ColorSaturation = FVector4(0.85f, 0.85f, 0.85f, 1.f);
	PP.bOverride_ColorContrast = true;
	PP.ColorContrast = FVector4(0.88f, 0.88f, 0.88f, 1.f);
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = 0.35f;
	PP.bOverride_BloomIntensity = true;
	PP.BloomIntensity = 0.22f;
	PP.bOverride_AmbientCubemapIntensity = true;
	PP.AmbientCubemapIntensity = 0.f;

	PP.bOverride_DepthOfFieldFocalDistance = true;
	PP.DepthOfFieldFocalDistance = FMath::Clamp(FocusDistanceCm, 25.f, 250.f);
	PP.bOverride_DepthOfFieldFstop = true;
	PP.DepthOfFieldFstop = 4.f;
	PP.bOverride_DepthOfFieldDepthBlurAmount = true;
	PP.DepthOfFieldDepthBlurAmount = 0.4f;
	PP.bOverride_DepthOfFieldDepthBlurRadius = true;
	PP.DepthOfFieldDepthBlurRadius = 0.6f;
}

void UUnderwaterViewComponent::EnsureCaptureResources()
{
	EnsureRuntimeComponents();
	if (!Capture)
	{
		return;
	}
	if (!RenderTarget)
	{
		RenderTarget = NewObject<UTextureRenderTarget2D>(this, TEXT("UnderwaterRT"));
		RenderTarget->RenderTargetFormat = RTF_RGBA8;
		RenderTarget->ClearColor = FLinearColor(0.02f, 0.10f, 0.11f, 1.f);
		RenderTarget->bAutoGenerateMips = false;
		RenderTarget->InitCustomFormat(RTWidth, RTHeight, PF_B8G8R8A8, false);
		RenderTarget->UpdateResourceImmediate(true);
	}
	Capture->TextureTarget = RenderTarget;
	Capture->FOVAngle = 60.f;
	ApplyCapturePostProcess(90.f);
}

void UUnderwaterViewComponent::ReleaseCaptureResources()
{
	SetCaptureEnabled(false);
	if (Capture)
	{
		Capture->TextureTarget = nullptr;
	}
	RenderTarget = nullptr;
}

void UUnderwaterViewComponent::SetCaptureEnabled(bool bEnable)
{
	if (bCaptureActive == bEnable)
	{
		return;
	}
	bCaptureActive = bEnable;
	if (bEnable)
	{
		EnsureCaptureResources();
		if (Capture)
		{
			Capture->Activate();
		}
		if (Bubbles)
		{
			Bubbles->SetHiddenInGame(false);
		}
	}
	else
	{
		if (Capture)
		{
			Capture->Deactivate();
		}
		if (Bubbles)
		{
			Bubbles->SetHiddenInGame(true);
		}
		LastCaptureHz = 0.f;
		CapturesInWindow = 0.f;
		CaptureWindowTime = 0.f;
	}
}

void UUnderwaterViewComponent::EnsureWidget()
{
	if (Widget || !bLocallyActive || !FApp::CanEverRender())
	{
		return;
	}
	APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC)
	{
		return;
	}
	Widget = CreateWidget<UUnderwaterWidget>(PC);
	if (Widget)
	{
		Widget->AddToViewport(40);
		Widget->SetRenderTarget(RenderTarget);
		Widget->SetOpacity(0.f);
	}
}

bool UUnderwaterViewComponent::IsMenuBlocking() const
{
	if (const APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner()))
	{
		return Char->IsInventoryMenuOpen();
	}
	return false;
}

FName UUnderwaterViewComponent::PickPlaceholderSpecies() const
{
	if (const UFishSpeciesCatalog* Cat = UFishSpeciesCatalog::Get())
	{
		float BestLen = TNumericLimits<float>::Max();
		FName Best = FName(TEXT("perch"));
		for (const UFishData* Def : Cat->Species)
		{
			if (!Def)
			{
				continue;
			}
			if (Def->MinLengthCm < BestLen)
			{
				BestLen = Def->MinLengthCm;
				Best = Def->SpeciesId;
			}
		}
		return Best;
	}
	return FName(TEXT("perch"));
}

bool UUnderwaterViewComponent::ShouldShowWindow(UFishingComponent* Fish) const
{
	if (bForceShow)
	{
		return true;
	}
	if (!Fish || FPikeUnderwaterSettings::Get() == EUnderwaterViewMode::Off)
	{
		return false;
	}
	if (IsMenuBlocking())
	{
		return false;
	}
	if (FullscreenFlashLeft > 0.f)
	{
		return true;
	}

	const EFishingState State = Fish->GetState();
	const ALure* Lure = Fish->GetActiveLure();
	const bool bLureInWater = Lure && Lure->bInWater;
	const bool bFishPresent = ApproachFish != nullptr
		|| State == EFishingState::FishBiting
		|| State == EFishingState::Fighting
		|| State == EFishingState::Hooked;

	if (FPikeUnderwaterSettings::Get() == EUnderwaterViewMode::FullscreenFlash)
	{
		return FullscreenFlashLeft > 0.f;
	}

	// Corner: lure in water AND (approaching / biting / fighting).
	return bLureInWater && bFishPresent;
}

void UUnderwaterViewComponent::UpdateCamera(const FVector& LureLoc, const FVector* OptionalFishLoc, float DeltaTime)
{
	const float SurfaceZ = ResolveSurfaceZ(LureLoc);
	const float BottomZ = ResolveBottomZ(LureLoc);
	const float LureDepth = SurfaceZ - LureLoc.Z;
	const bool bShallow = LureDepth < 70.f;

	FVector Focus = LureLoc;
	if (OptionalFishLoc)
	{
		Focus = (*OptionalFishLoc + LureLoc) * 0.5f;
	}

	FVector Along = Focus - LureLoc;
	Along.Z = 0.f;
	if (!Along.Normalize())
	{
		Along = FVector::ForwardVector;
	}
	FVector Side = FVector::CrossProduct(FVector::UpVector, Along);
	if (!Side.Normalize())
	{
		Side = FVector::RightVector;
	}

	float SideCm;
	float BackCm;
	float BelowSurfaceCm;
	float PitchDeg;
	if (bForceCloseFraming)
	{
		SideCm = 28.f;
		BackCm = 12.f;
		BelowSurfaceCm = FMath::Clamp(LureDepth + 15.f, 30.f, 70.f);
		PitchDeg = -18.f;
		Focus = OptionalFishLoc ? ((*OptionalFishLoc) * 0.55f + LureLoc * 0.45f) : LureLoc;
	}
	else if (bShallow)
	{
		SideCm = 80.f;
		BackCm = 25.f;
		BelowSurfaceCm = 25.f;
		PitchDeg = -15.f;
	}
	else
	{
		SideCm = 90.f; // mid of 70–110
		BackCm = 30.f;
		BelowSurfaceCm = 65.f; // mid of 50–80
		PitchDeg = -25.f; // mid of −20…−30
	}

	// Surface wins over bed: camera must stay underwater even in shallow water.
	const float MaxZ = SurfaceZ - (bShallow ? 20.f : 12.f);
	float DesiredZ = FMath::Min(SurfaceZ - BelowSurfaceCm, LureLoc.Z - 8.f);
	DesiredZ = FMath::Min(DesiredZ, MaxZ);
	if (DesiredZ < BottomZ + 25.f)
	{
		DesiredZ = FMath::Min(BottomZ + 25.f, MaxZ);
	}

	const float HorizDist = bForceCloseFraming ? 40.f : SideCm;
	FVector Desired = FVector(LureLoc.X, LureLoc.Y, DesiredZ) + Side * HorizDist - Along * BackCm;
	if (bForceCloseFraming && OptionalFishLoc)
	{
		// Sit ~40 cm from the lure/fish pair.
		const FVector PairMid = Focus;
		FVector Away = Desired - PairMid;
		Away.Z = 0.f;
		if (!Away.Normalize())
		{
			Away = Side;
		}
		Desired = PairMid + Away * 40.f;
		Desired.Z = DesiredZ;
	}

	if (!bCamInitialized)
	{
		SmoothedCamLoc = Desired;
		bCamInitialized = true;
	}
	else
	{
		SmoothedCamLoc = FMath::VInterpTo(SmoothedCamLoc, Desired, DeltaTime, 6.f);
	}

	// Hard clamp: never above the surface. Bed clearance only when it still fits under water.
	SmoothedCamLoc.Z = FMath::Min(SmoothedCamLoc.Z, MaxZ);
	if (SmoothedCamLoc.Z < BottomZ + 25.f && BottomZ + 25.f < MaxZ)
	{
		SmoothedCamLoc.Z = BottomZ + 25.f;
	}

	FRotator Look = (Focus - SmoothedCamLoc).Rotation();
	Look.Pitch = FMath::Clamp(PitchDeg, -35.f, -10.f);
	// Blend look-at yaw with forced pitch so framing stays underwater-looking.
	const float LookPitch = (Focus - SmoothedCamLoc).Rotation().Pitch;
	Look.Pitch = FMath::Clamp(FMath::Lerp(LookPitch, PitchDeg, 0.65f), -35.f, -10.f);
	LastCamRot = Look;

	if (Capture)
	{
		Capture->SetWorldLocationAndRotation(SmoothedCamLoc, Look);
		Capture->FOVAngle = 60.f;
		const float FocusDist = FVector::Dist(SmoothedCamLoc, Focus);
		ApplyCapturePostProcess(FocusDist);
	}
	if (Bubbles)
	{
		Bubbles->SetWorldLocation(SmoothedCamLoc);
	}
}

void UUnderwaterViewComponent::UpdateParticles(float DeltaTime)
{
	if (!Bubbles || ParticleState.Num() == 0)
	{
		return;
	}
	for (int32 i = 0; i < ParticleState.Num(); ++i)
	{
		FUwParticle& P = ParticleState[i];
		P.Phase += DeltaTime;
		if (P.Kind == EParticleKind::Bubble)
		{
			P.Offset.Z += P.Speed * DeltaTime;
			P.Offset.X += FMath::Sin(P.Phase * 2.f) * 6.f * DeltaTime;
			P.Offset.Y += FMath::Cos(P.Phase * 1.7f) * 6.f * DeltaTime;
			if (P.Offset.Z > 35.f)
			{
				P.Offset.Z = FMath::FRandRange(-40.f, -25.f);
				P.Offset.X = FMath::FRandRange(-40.f, 40.f);
				P.Offset.Y = FMath::FRandRange(-40.f, 40.f);
			}
		}
		else
		{
			// Marine snow: slow drift; respawn near the camera when it drifts away.
			P.Offset.Z -= P.Speed * 0.35f * DeltaTime;
			P.Offset.X += FMath::Sin(P.Phase * 0.7f) * 8.f * DeltaTime;
			P.Offset.Y += FMath::Cos(P.Phase * 0.55f) * 8.f * DeltaTime;
			if (P.Offset.SizeSquared() > FMath::Square(70.f) || P.Offset.Z < -55.f)
			{
				P.Offset = FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-20.f, 30.f));
				P.Speed = FMath::FRandRange(4.f, 12.f);
			}
		}
		Bubbles->UpdateInstanceTransform(
			i,
			FTransform(FRotator::ZeroRotator, P.Offset, FVector(P.Scale)),
			false,
			i == ParticleState.Num() - 1,
			false);
	}
}

void UUnderwaterViewComponent::UpdateWidgetVisibility(float DeltaTime)
{
	EnsureWidget();
	if (!Widget)
	{
		return;
	}

	const bool bWant = bWidgetWanted || FullscreenFlashLeft > 0.f;
	const float Target = bWant ? 1.f : 0.f;
	if (bWant)
	{
		HideFadeLeft = 0.f;
		WidgetOpacity = FMath::FInterpTo(WidgetOpacity, 1.f, DeltaTime, 8.f);
	}
	else if (HideFadeLeft > 0.f)
	{
		HideFadeLeft = FMath::Max(0.f, HideFadeLeft - DeltaTime);
		WidgetOpacity = HideFadeLeft / 0.4f;
	}
	else if (WidgetOpacity > 0.f && Target < WidgetOpacity)
	{
		HideFadeLeft = 0.4f;
	}
	else
	{
		WidgetOpacity = FMath::FInterpTo(WidgetOpacity, 0.f, DeltaTime, 10.f);
	}

	Widget->SetRenderTarget(RenderTarget);
	Widget->SetFullscreen(FullscreenFlashLeft > 0.f && FPikeUnderwaterSettings::Get() == EUnderwaterViewMode::FullscreenFlash);
	Widget->SetOpacity(WidgetOpacity);
}

void UUnderwaterViewComponent::SyncFromFishing(UFishingComponent* Fish, float DeltaTime)
{
	if (!bLocallyActive)
	{
		return;
	}

	if (FullscreenFlashLeft > 0.f)
	{
		FullscreenFlashLeft = FMath::Max(0.f, FullscreenFlashLeft - DeltaTime);
		if (FullscreenFlashLeft <= 0.f && Widget)
		{
			Widget->SetFullscreen(false);
		}
	}

	const EUnderwaterViewMode Mode = FPikeUnderwaterSettings::Get();
	if (Mode == EUnderwaterViewMode::Off && !bForceShow)
	{
		SetCaptureEnabled(false);
		bWidgetWanted = false;
		DestroyApproachFish();
		UpdateWidgetVisibility(DeltaTime);
		return;
	}

	ALure* Lure = Fish ? Fish->GetActiveLure() : nullptr;
	const bool bLureInWater = Lure && Lure->bInWater;
	const EFishingState State = Fish ? Fish->GetState() : EFishingState::Idle;

	if (!bLureInWater && !bForceShow)
	{
		TimeLureInWater = 0.f;
		bApproachSpawnedThisWait = false;
		if (bCaptureActive || bWidgetWanted)
		{
			SetCaptureEnabled(false);
			if (bWidgetWanted)
			{
				bWidgetWanted = false;
				HideFadeLeft = 0.4f;
			}
			DestroyApproachFish();
		}
		UpdateWidgetVisibility(DeltaTime);
		return;
	}

	if (bLureInWater)
	{
		TimeLureInWater += DeltaTime;
	}

	const FVector LureLoc = Lure ? Lure->GetActorLocation() : GetComponentLocation();

	// Approach lead-in: last ~4 s of bite wait (authority), else estimate from time in water.
	bool bShouldApproach = false;
	if (Fish && State == EFishingState::LureInWater && !bApproachSpawnedThisWait)
	{
		float Remaining = ApproachLeadSeconds;
		if (Fish->GetOwner() && Fish->GetOwner()->HasAuthority())
		{
			Remaining = Fish->GetBiteWaitRemainingSeconds();
			if (Remaining < 0.f)
			{
				Remaining = ApproachLeadSeconds + 1.f;
			}
		}
		else
		{
			// Clients: start after ~ (min wait - 4) using a gentle estimate.
			Remaining = FMath::Max(0.f, 6.f - TimeLureInWater);
		}
		bShouldApproach = Remaining <= ApproachLeadSeconds;
	}

	if (bShouldApproach && Mode != EUnderwaterViewMode::Off)
	{
		EnsureApproachFish(PickPlaceholderSpecies(), 32.f, LureLoc);
		bApproachSpawnedThisWait = true;
	}

	if (ApproachFish && Lure)
	{
		ApproachFish->SetLureLocation(LureLoc);
	}

	if (Fish && State == EFishingState::FishBiting && ApproachFish)
	{
		const FName BiteSpecies = Fish->GetVisualSpeciesId();
		const float BiteLen = Fish->GetVisualLengthCm();
		if (!BiteSpecies.IsNone())
		{
			ApproachFish->ApplySpecies(BiteSpecies, BiteLen);
		}
		ApproachFish->NotifyBiteStart();
	}
	if (Fish && State == EFishingState::Fighting)
	{
		const FName FightSpecies = Fish->GetVisualSpeciesId();
		const float FightLen = Fish->GetVisualLengthCm();
		if (!ApproachFish && Lure)
		{
			EnsureApproachFish(
				FightSpecies.IsNone() ? PickPlaceholderSpecies() : FightSpecies,
				FightLen > 1.f ? FightLen : 70.f,
				LureLoc);
		}
		if (ApproachFish)
		{
			if (!FightSpecies.IsNone())
			{
				ApproachFish->ApplySpecies(FightSpecies, FightLen);
			}
			ApproachFish->BeginFightHold(LureLoc);
			ApproachFish->SetFightMotion(Fish->FightTension, Fish->FightFishSide);
		}
	}

	if (Fish && (State == EFishingState::Idle || State == EFishingState::CatchScreen
		|| State == EFishingState::LineBroken || State == EFishingState::FishLost
		|| State == EFishingState::Landed))
	{
		if (ApproachFish && !ApproachFish->IsInFightHold())
		{
			// Keep through shake; destroy when leaving water / idle cleanup.
		}
		if (State == EFishingState::Idle || State == EFishingState::CatchScreen
			|| State == EFishingState::LineBroken || State == EFishingState::FishLost)
		{
			DestroyApproachFish();
		}
	}

	const bool bShow = ShouldShowWindow(Fish);
	if (bShow)
	{
		EnsureCaptureResources();
		SetCaptureEnabled(true);
		bWidgetWanted = (Mode == EUnderwaterViewMode::Corner) || FullscreenFlashLeft > 0.f || bForceShow;
		const FVector* FishLoc = nullptr;
		FVector FishLocStorage;
		if (ApproachFish)
		{
			FishLocStorage = ApproachFish->GetActorLocation();
			FishLoc = &FishLocStorage;
		}
		UpdateCamera(LureLoc, FishLoc, DeltaTime);
		UpdateParticles(DeltaTime);

		CaptureAccumulator += DeltaTime;
		CaptureWindowTime += DeltaTime;
		const float Interval = 1.f / MaxCaptureHz;
		if (CaptureAccumulator >= Interval && Capture)
		{
			CaptureAccumulator = 0.f;
			if (FApp::CanEverRender())
			{
				Capture->CaptureScene();
			}
			CapturesInWindow += 1.f;
		}
		if (CaptureWindowTime >= 0.5f)
		{
			LastCaptureHz = CapturesInWindow / CaptureWindowTime;
			CapturesInWindow = 0.f;
			CaptureWindowTime = 0.f;
		}
	}
	else
	{
		if (bCaptureActive)
		{
			SetCaptureEnabled(false);
		}
		if (bWidgetWanted)
		{
			bWidgetWanted = false;
			HideFadeLeft = 0.4f;
		}
	}

	UpdateWidgetVisibility(DeltaTime);
}

void UUnderwaterViewComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bLocallyActive)
	{
		return;
	}

	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(GetOwner());
	UFishingComponent* Fish = Char ? Char->GetFishingComponent() : nullptr;
	SyncFromFishing(Fish, DeltaTime);

	// Esc / click dismisses fullscreen flash.
	if (FullscreenFlashLeft > 0.f)
	{
		APlayerController* PC = Char ? Cast<APlayerController>(Char->GetController()) : nullptr;
		if (PC && (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)))
		{
			DismissFullscreenFlash();
		}
	}
}
