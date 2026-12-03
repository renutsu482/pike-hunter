// Pike Hunter - local SceneCapture PiP of the lure / approach fish.

#include "Fishing/UnderwaterView.h"
#include "Fishing/FishApproachVisual.h"
#include "Fishing/FishData.h"
#include "Fishing/FishJumpActor.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Fishing/FishVisual.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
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

	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("UnderwaterCapture"));
	Capture->SetupAttachment(this);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->FOVAngle = 70.f;
	Capture->CaptureSource = SCS_FinalColorLDR;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
	Capture->bAlwaysPersistRenderingState = false;
	Capture->bAutoActivate = false;
	Capture->Deactivate();

	Bubbles = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("UnderwaterBubbles"));
	Bubbles->SetupAttachment(this);
	Bubbles->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bubbles->SetGenerateOverlapEvents(false);
	Bubbles->SetCastShadow(false);
	Bubbles->SetCanEverAffectNavigation(false);
	Bubbles->SetHiddenInGame(true);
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
		if (Capture)
		{
			Capture->Deactivate();
		}
		return;
	}

	if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		Bubbles->SetStaticMesh(Sphere);
	}
	BubbleState.Reset();
	BubbleState.Reserve(BubbleCount);
	for (int32 i = 0; i < BubbleCount; ++i)
	{
		FBubble B;
		B.Offset = FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-30.f, 10.f));
		B.Speed = FMath::FRandRange(18.f, 42.f);
		B.Phase = FMath::FRandRange(0.f, 100.f);
		B.Scale = FMath::FRandRange(0.025f, 0.055f);
		BubbleState.Add(B);
		Bubbles->AddInstance(FTransform(FRotator::ZeroRotator, B.Offset, FVector(B.Scale)));
	}
	Bubbles->SetHiddenInGame(true);

	EnsureWidget();
}

void UUnderwaterViewComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyApproachFish();
	ReleaseCaptureResources();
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

void UUnderwaterViewComponent::ForceShowForShot(bool bShow)
{
	bForceShow = bShow;
	if (bShow)
	{
		EnsureCaptureResources();
		SetCaptureEnabled(true);
		bWidgetWanted = true;
		WidgetOpacity = 1.f;
		HideFadeLeft = 0.f;
		EnsureWidget();
		if (Widget)
		{
			Widget->SetRenderTarget(RenderTarget);
			Widget->SetFullscreen(false);
			Widget->SetOpacity(1.f);
		}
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

void UUnderwaterViewComponent::EnsureCaptureResources()
{
	if (!Capture)
	{
		return;
	}
	if (!RenderTarget)
	{
		RenderTarget = NewObject<UTextureRenderTarget2D>(this, TEXT("UnderwaterRT"));
		RenderTarget->RenderTargetFormat = RTF_RGBA8;
		RenderTarget->ClearColor = FLinearColor(0.02f, 0.08f, 0.12f, 1.f);
		RenderTarget->bAutoGenerateMips = false;
		RenderTarget->InitCustomFormat(RTWidth, RTHeight, PF_B8G8R8A8, false);
		RenderTarget->UpdateResourceImmediate(true);
	}
	Capture->TextureTarget = RenderTarget;

	FEngineShowFlags& Flags = Capture->ShowFlags;
	Flags.SetAntiAliasing(false);
	Flags.SetTemporalAA(false);
	Flags.SetBloom(false);
	Flags.SetEyeAdaptation(false);
	Flags.SetMotionBlur(false);
	Flags.SetAmbientOcclusion(false);
	Flags.SetVolumetricFog(false);
	Flags.SetFog(true);
	Flags.SetReflectionEnvironment(false);
	Flags.SetScreenSpaceReflections(false);
	Flags.SetContactShadows(false);
	Flags.SetTranslucency(true);

	Capture->PostProcessBlendWeight = 1.f;
	FPostProcessSettings& PP = Capture->PostProcessSettings;
	PP.bOverride_SceneColorTint = true;
	PP.SceneColorTint = FLinearColor(0.45f, 0.75f, 0.85f);
	PP.bOverride_ColorSaturation = true;
	PP.ColorSaturation = FVector4(0.85f, 0.95f, 1.05f, 1.f);
	PP.bOverride_ColorContrast = true;
	PP.ColorContrast = FVector4(0.9f, 0.95f, 1.05f, 1.f);
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = 0.45f;
	PP.bOverride_BloomIntensity = true;
	PP.BloomIntensity = 0.15f;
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
	if (!Capture)
	{
		return;
	}
	if (bEnable)
	{
		EnsureCaptureResources();
		Capture->Activate();
		Bubbles->SetHiddenInGame(false);
	}
	else
	{
		Capture->Deactivate();
		Bubbles->SetHiddenInGame(true);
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
	// Keep the capture fully submerged and looking mostly horizontally so the
	// frame is lure + fish underwater (not up through the surface toward shore).
	FVector Focus = LureLoc + FVector(0.f, 0.f, -22.f);
	if (OptionalFishLoc)
	{
		Focus = (*OptionalFishLoc + LureLoc) * 0.5f;
		Focus.Z = FMath::Min(Focus.Z, LureLoc.Z - 18.f);
	}

	FVector Along = Focus - (LureLoc + FVector(0.f, 0.f, -20.f));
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
	const FVector Desired = Focus + Side * 65.f - Along * 35.f + FVector(0.f, 0.f, -20.f);
	if (!bCamInitialized)
	{
		SmoothedCamLoc = Desired;
		bCamInitialized = true;
	}
	else
	{
		SmoothedCamLoc = FMath::VInterpTo(SmoothedCamLoc, Desired, DeltaTime, 6.f);
	}

	// Never allow the capture above the waterline next to the lure.
	SmoothedCamLoc.Z = FMath::Min(SmoothedCamLoc.Z, LureLoc.Z - 25.f);

	SetWorldLocation(SmoothedCamLoc);
	FRotator Look = (Focus - SmoothedCamLoc).Rotation();
	Look.Pitch = FMath::Clamp(Look.Pitch, -25.f, 8.f);
	SetWorldRotation(Look);
}

void UUnderwaterViewComponent::UpdateBubbles(float DeltaTime)
{
	if (!Bubbles || BubbleState.Num() == 0)
	{
		return;
	}
	for (int32 i = 0; i < BubbleState.Num(); ++i)
	{
		FBubble& B = BubbleState[i];
		B.Phase += DeltaTime;
		B.Offset.Z += B.Speed * DeltaTime;
		B.Offset.X += FMath::Sin(B.Phase * 2.f) * 6.f * DeltaTime;
		B.Offset.Y += FMath::Cos(B.Phase * 1.7f) * 6.f * DeltaTime;
		if (B.Offset.Z > 35.f)
		{
			B.Offset.Z = FMath::FRandRange(-40.f, -25.f);
			B.Offset.X = FMath::FRandRange(-40.f, 40.f);
			B.Offset.Y = FMath::FRandRange(-40.f, 40.f);
		}
		Bubbles->UpdateInstanceTransform(i, FTransform(FRotator::ZeroRotator, B.Offset, FVector(B.Scale)), false, i == BubbleState.Num() - 1, false);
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
		UpdateBubbles(DeltaTime);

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
