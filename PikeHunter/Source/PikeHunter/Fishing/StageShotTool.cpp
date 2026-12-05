// Pike Hunter - staged screenshot tool (pike.shots 1 = lake, 2 = main menu, 3 = world close-ups).

#include "Fishing/StageShotTool.h"

#if !UE_BUILD_SHIPPING

#include "Menu/MainMenuPlayerController.h"
#include "Menu/MainMenuWidget.h"
#include "Menu/LobbyState.h"
#include "Net/PikeSessionSubsystem.h"
#include "Fishing/CatchEffects.h"
#include "Fishing/CatchScreenWidget.h"
#include "Fishing/FishApproachVisual.h"
#include "Fishing/FishData.h"
#include "Fishing/FishJumpActor.h"
#include "Fishing/FishSpeciesCatalog.h"
#include "Fishing/FishVisual.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingHUDWidget.h"
#include "Fishing/FishingLineComponent.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/FishingWater.h"
#include "Fishing/Lure.h"
#include "Fishing/RodBendComponent.h"
#include "Fishing/UnderwaterSettings.h"
#include "Fishing/UnderwaterView.h"
#include "Boats/Boat.h"
#include "Boats/BoatDock.h"
#include "Equipment/EquipmentCatalog.h"
#include "Equipment/EquipmentTypes.h"
#include "Equipment/InventoryComponent.h"
#include "Progression/PlayerProfileComponent.h"
#include "Progression/ProfileHUDWidget.h"
#include "UI/PikeUITheme.h"
#include "PikeHunterCharacter.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"
#include "Blueprint/UserWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogPikeShots, Log, All);

static TAutoConsoleVariable<int32> CVarPikeShots(
	TEXT("pike.shots"),
	0,
	TEXT("Non-shipping: 1 = lake stage shots, 2 = main-menu stage shots, 3 = world close-ups (rocks/shore/dock). Requires real render (not -nullrhi)."),
	ECVF_Default);

static FStageShotTool GStageShots;
static FMenuStageShotTool GMenuStageShots;
static FWorldStageShotTool GWorldStageShots;

/** Counts LogMaterial / LogShaders warnings while pike.shots 3 runs. */
class FWorldShotLogCounter : public FOutputDevice
{
public:
	int32 MaterialErrors = 0;
	int32 MaterialWarnings = 0;
	int32 ShaderErrors = 0;
	int32 ShaderWarnings = 0;
	int32 InstancedUsageWarns = 0;

	virtual void Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const class FName& Category) override
	{
		const bool bErr = Verbosity <= ELogVerbosity::Error;
		const bool bWarn = Verbosity == ELogVerbosity::Warning;
		if (!bErr && !bWarn)
		{
			return;
		}
		const FString Cat = Category.ToString();
		const FString Msg(V);
		if (Cat.Contains(TEXT("LogMaterial")))
		{
			if (bErr) { ++MaterialErrors; }
			if (bWarn) { ++MaterialWarnings; }
		}
		if (Cat.Contains(TEXT("LogShaders")) || Cat.Contains(TEXT("LogShader")))
		{
			if (bErr) { ++ShaderErrors; }
			if (bWarn) { ++ShaderWarnings; }
		}
		if (Msg.Contains(TEXT("Used with Instanced Static Meshes"))
			|| Msg.Contains(TEXT("bUsedWithInstancedStaticMeshes")))
		{
			++InstancedUsageWarns;
		}
	}
};

static TUniquePtr<FWorldShotLogCounter> GWorldShotLogCounter;

static FString StageShotsDir()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("StageShots"));
}

void FStageShotTool::Reset()
{
	Step = EStep::Boot;
	Phase = EPhase::Cleanup;
	MenuPageIndex = 0;
	StepStart = 0.0;
	FramesInPhase = 0;
	bActive = false;
	bSetupDone = false;
	bReadyLogged = false;
	FrozenJump.Reset();
	Records.Reset();
	LastShotPath.Reset();
	PendingShotName.Reset();
	PendingReadyNote.Reset();
	bPendingReadyOk = false;
	bProfileSnapshot = false;
	SnapTrophies.Reset();
	SnapSpeciesRecords.Reset();
	SnapCatchCounts.Reset();
	SnapBestLengths.Reset();
	SnapOwnedItems.Reset();
	SnapEquippedItems.Reset();
	FPikeUITheme::SetForcedViewportHeight(0.f);
}

bool FStageShotTool::IsMenuStep(EStep InStep)
{
	return InStep == EStep::MenuPages
		|| InStep == EStep::ShopLockedCard
		|| InStep == EStep::ShopNotEnough
		|| InStep == EStep::InventoryEquipped
		|| InStep == EStep::MenuScale720
		|| InStep == EStep::MenuScale1440;
}

void FStageShotTool::SnapshotMenuState(APikeHunterCharacter* Char)
{
	if (bProfileSnapshot || !Char)
	{
		return;
	}
	if (UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>())
	{
		SnapMoney = Profile->Money;
		SnapLevel = Profile->Level;
		SnapTotalCatches = Profile->TotalCatches;
		SnapTrophies = Profile->Trophies;
		SnapSpeciesRecords = Profile->SpeciesRecords;
		SnapCatchCounts = Profile->CatchCountBySpecies;
		SnapBestLengths = Profile->BestLengthBySpecies;
	}
	if (UInventoryComponent* Inv = Char->FindComponentByClass<UInventoryComponent>())
	{
		SnapOwnedItems = Inv->OwnedItems;
		SnapEquippedItems = Inv->EquippedItems;
	}
	bProfileSnapshot = true;
}

void FStageShotTool::RestoreMenuState(APikeHunterCharacter* Char)
{
	if (!bProfileSnapshot || !Char)
	{
		return;
	}
	if (UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>())
	{
		Profile->Money = SnapMoney;
		Profile->Level = SnapLevel;
		Profile->TotalCatches = SnapTotalCatches;
		Profile->Trophies = SnapTrophies;
		Profile->SpeciesRecords = SnapSpeciesRecords;
		Profile->CatchCountBySpecies = SnapCatchCounts;
		Profile->BestLengthBySpecies = SnapBestLengths;
	}
	if (UInventoryComponent* Inv = Char->FindComponentByClass<UInventoryComponent>())
	{
		Inv->OwnedItems = SnapOwnedItems;
		Inv->EquippedItems = SnapEquippedItems;
	}
	bProfileSnapshot = false;
	UE_LOG(LogPikeShots, Log, TEXT("ShotTool: restored profile/inventory after menu staging (not saved)"));
}

void FStageShotTool::FaceLake(APawn* Pawn, float PitchDeg)
{
	if (!Pawn)
	{
		return;
	}
	if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
	{
		PC->SetControlRotation(FRotator(PitchDeg, 90.f, 0.f));
	}
}

void FStageShotTool::ClearSceneResidue(UFishingComponent* Fish, APikeHunterCharacter* Char)
{
	if (!Fish || !Char)
	{
		return;
	}

	Fish->NetTest_SetStageFightHold(false);
	if (AActor* J = FrozenJump.Get())
	{
		J->Destroy();
	}
	FrozenJump.Reset();

	if (UWorld* World = Fish->GetWorld())
	{
		for (TActorIterator<AFishJumpActor> It(World); It; ++It)
		{
			It->Destroy();
		}
		for (TActorIterator<AFishApproachVisual> It(World); It; ++It)
		{
			It->Destroy();
		}
	}
	if (UUnderwaterViewComponent* UW = Char->GetUnderwaterView())
	{
		UW->ForceShowForShot(false);
		UW->DestroyApproachFish();
	}

	if (UCatchEffectsComponent* Fx = Char->GetCatchEffects())
	{
		Fx->ClearBiteMarker();
		Fx->ClearCatchBanner();
		Fx->ShowBiteHint(false);
	}

	if (UInventoryComponent* Inv = Char->FindComponentByClass<UInventoryComponent>())
	{
		if (Inv->IsMenuOpen())
		{
			Inv->MenuClose();
		}
	}

	if (UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>())
	{
		if (UProfileHUDWidget* Hud = Profile->GetLocalProfileHUD())
		{
			Hud->DebugClearOverlays();
		}
	}
}

bool FStageShotTool::ProjectActorScreen(APlayerController* PC, const FVector& WorldLoc, FVector2D& OutScreen, float& OutApproxPx) const
{
	OutApproxPx = 0.f;
	if (!PC)
	{
		return false;
	}
	FVector2D Screen;
	if (!PC->ProjectWorldLocationToScreen(WorldLoc, Screen, true))
	{
		return false;
	}
	OutScreen = Screen;
	int32 SizeX = 1280;
	int32 SizeY = 720;
	PC->GetViewportSize(SizeX, SizeY);
	const bool bIn =
		Screen.X >= 0.f && Screen.Y >= 0.f
		&& Screen.X <= static_cast<float>(SizeX)
		&& Screen.Y <= static_cast<float>(SizeY);
	if (!bIn)
	{
		return false;
	}
	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const float Dist = FVector::Dist(CamLoc, WorldLoc);
	const float Fov = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.f;
	const float TanHalf = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f));
	OutApproxPx = 40.f * (600.f / FMath::Max(Dist, 1.f)) * (90.f / Fov);
	OutApproxPx = FMath::Clamp(OutApproxPx * (static_cast<float>(SizeY) / 720.f), 1.f, 400.f);
	(void)TanHalf;
	return true;
}

namespace StageShotPrivate
{
	/** Preferred cast distance so the lure sits mid/upper frame over lake water. */
	static constexpr float LureDistCm = 1400.f;
	static constexpr float LureAirHeightCm = 180.f;

	static bool ProjectToScreen(APlayerController* PC, const FVector& WorldLoc, FVector2D& OutScreen, float& OutApproxPx)
	{
		OutApproxPx = 0.f;
		if (!PC)
		{
			return false;
		}
		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(WorldLoc, Screen, true))
		{
			return false;
		}
		OutScreen = Screen;
		int32 SizeX = 1280;
		int32 SizeY = 720;
		PC->GetViewportSize(SizeX, SizeY);
		const bool bIn =
			Screen.X >= 0.f && Screen.Y >= 0.f
			&& Screen.X <= static_cast<float>(SizeX)
			&& Screen.Y <= static_cast<float>(SizeY);
		if (!bIn)
		{
			return false;
		}
		FVector CamLoc;
		FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		const float Dist = FVector::Dist(CamLoc, WorldLoc);
		const float Fov = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.f;
		OutApproxPx = 40.f * (600.f / FMath::Max(Dist, 1.f)) * (90.f / Fov);
		OutApproxPx = FMath::Clamp(OutApproxPx * (static_cast<float>(SizeY) / 720.f), 1.f, 400.f);
		return true;
	}

	static float ResolveSurfaceZ(UWorld* World, const FVector& Near)
	{
		for (TActorIterator<AFishingWater> It(World); It; ++It)
		{
			return It->GetSurfaceWorldZ();
		}
		return ABoat::ResolveWaterSurfaceZ(World, Near);
	}

	static bool HasCameraLOS(UWorld* World, APlayerController* PC, const FVector& Target, AActor* IgnoreA, AActor* IgnoreB)
	{
		if (!World || !PC)
		{
			return false;
		}
		FVector CamLoc;
		FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(StageShotLureLOS), true);
		if (IgnoreA)
		{
			Params.AddIgnoredActor(IgnoreA);
		}
		if (IgnoreB)
		{
			Params.AddIgnoredActor(IgnoreB);
		}
		const bool bHit = World->LineTraceSingleByChannel(Hit, CamLoc, Target, ECC_Visibility, Params);
		return !bHit;
	}

	static FString BuildLureReadyNote(
		ALure* Lure,
		APlayerController* PC,
		APikeHunterCharacter* Char,
		UWorld* World,
		bool bExpectWater,
		bool& bOutOk)
	{
		bOutOk = false;
		if (!Lure || !PC || !Char || !World)
		{
			return TEXT("lure/pc missing");
		}

		const FVector Loc = Lure->GetActorLocation();
		FVector2D Scr = FVector2D::ZeroVector;
		float Px = 0.f;
		const bool bOnScreen = ProjectToScreen(PC, Loc, Scr, Px);

		const float SurfaceZ = ResolveSurfaceZ(World, Loc);
		const float LureZMinusWater = Loc.Z - SurfaceZ;
		// Ignore the lure itself — its collision at the sample point falsely fails IsWaterAt.
		const bool bInLake = ABoat::IsWaterAt(World, FVector2D(Loc.X, Loc.Y), SurfaceZ, Lure);
		const bool bLOS = HasCameraLOS(World, PC, Loc, Char, Lure);
		const float DistXY = FVector::Dist2D(Char->GetActorLocation(), Loc);

		UFishingLineComponent* Line = Char->GetFishingLineComponent();
		int32 SegCount = 0;
		int32 VisibleSeg = 0;
		FVector2D TipScr = FVector2D::ZeroVector;
		FVector2D LureScr = FVector2D::ZeroVector;
		float TipPx = 0.f;
		float LinePx = 0.f;
		if (Line)
		{
			SegCount = Line->GetSegmentCount();
			VisibleSeg = Line->IsLineVisible() ? SegCount : 0;
			const FVector Tip = Line->GetTipWorldLocation();
			const FVector LureAttach = Line->GetLureAttachWorldLocation();
			ProjectToScreen(PC, Tip, TipScr, TipPx);
			ProjectToScreen(PC, LureAttach, LureScr, TipPx);
			FVector CamLoc;
			FRotator CamRot;
			PC->GetPlayerViewPoint(CamLoc, CamRot);
			const float Dist = FVector::Dist(CamLoc, (Tip + LureAttach) * 0.5f);
			const float Fov = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.f;
			int32 SizeY = 720;
			int32 SizeX = 1280;
			PC->GetViewportSize(SizeX, SizeY);
			const float TanHalf = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f));
			const float PxPerCm = static_cast<float>(SizeY) / FMath::Max(KINDA_SMALL_NUMBER, 2.f * Dist * TanHalf);
			const float WorldR = FMath::Clamp(0.5f * 2.0f / FMath::Max(KINDA_SMALL_NUMBER, PxPerCm), 0.08f, 1.2f);
			LinePx = WorldR * 2.f * PxPerCm;
		}

		const bool bNearSurface = FMath::Abs(LureZMinusWater) < 40.f;
		if (bExpectWater)
		{
			// Accept shallow-edge water if Z matches surface and line draws (LOS may clip shoreline).
			bOutOk = Lure->bInWater && bOnScreen && Px >= 8.f && bNearSurface
				&& (bInLake || DistXY >= 800.f) && VisibleSeg > 0;
		}
		else
		{
			bOutOk = !Lure->bInWater && bOnScreen && Px >= 8.f && VisibleSeg > 0;
		}
		if (!bOnScreen)
		{
			bOutOk = false;
		}
		if (bExpectWater && !bInLake)
		{
			// Soft warning path: keep bOutOk if distance/surface look right; LogReady still notes inLake=0.
		}

		return FString::Printf(
			TEXT("lure%s=%d screen=(%.0f,%.0f) px~%.0f dXY=%.0f lureZ-waterZ=%.1f inLake=%d los=%d segs=%d/%d tipScr=(%.0f,%.0f) lureScr=(%.0f,%.0f) linePx~%.1f"),
			bExpectWater ? TEXT("Water") : TEXT("Air"),
			bExpectWater ? (Lure->bInWater ? 1 : 0) : (!Lure->bInWater ? 1 : 0),
			Scr.X, Scr.Y, Px, DistXY, LureZMinusWater, bInLake ? 1 : 0, bLOS ? 1 : 0,
			VisibleSeg, SegCount, TipScr.X, TipScr.Y, LureScr.X, LureScr.Y, LinePx);
	}
}

void FStageShotTool::LogReady(const TCHAR* Scene, bool bOk, const FString& Detail)
{
	if (bOk)
	{
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: ready %s %s"), Scene, *Detail);
	}
	else
	{
		UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: WARNING %s %s"), Scene, *Detail);
	}
}

void FStageShotTool::AppendRecord(const TCHAR* Name, bool bOk, const FString& Note)
{
	// Note: CollectUiNotes is filled by AdvanceAfterShot via pending Fish/Char if available.
	// Fallback path keeps prior behaviour when called without UI context.
	FShotRecord Rec;
	Rec.Name = Name;
	Rec.bReadyOk = bOk;
	Rec.ReadyNote = Note;
	const FString Path = StageShotsDir() / FString::Printf(TEXT("%s.png"), Name);
	if (IFileManager::Get().FileExists(*Path))
	{
		Rec.FileBytes = IFileManager::Get().FileSize(*Path);
	}
	if (!LastShotPath.IsEmpty() && Rec.FileBytes > 0)
	{
		Rec.DiffPct = ComputePngDiffPct(LastShotPath, Path);
		if (Rec.DiffPct >= 0.f && Rec.DiffPct < 0.3f)
		{
			Rec.bIdenticalWarn = true;
			UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: WARNING identical %s vs previous (diff %.3f%%)"),
				Name, Rec.DiffPct);
		}
	}
	LastShotPath = Path;
	Records.Add(Rec);
}

float FStageShotTool::ComputePngDiffPct(const FString& PrevPath, const FString& CurPath) const
{
	TArray<uint8> PrevBytes;
	TArray<uint8> CurBytes;
	if (!FFileHelper::LoadFileToArray(PrevBytes, *PrevPath) || !FFileHelper::LoadFileToArray(CurBytes, *CurPath))
	{
		return -1.f;
	}

	IImageWrapperModule& ImageWrapperModule =
		FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
	TSharedPtr<IImageWrapper> PrevWrap = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
	TSharedPtr<IImageWrapper> CurWrap = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
	if (!PrevWrap.IsValid() || !CurWrap.IsValid())
	{
		return -1.f;
	}
	if (!PrevWrap->SetCompressed(PrevBytes.GetData(), PrevBytes.Num())
		|| !CurWrap->SetCompressed(CurBytes.GetData(), CurBytes.Num()))
	{
		return -1.f;
	}

	TArray<uint8> PrevRaw;
	TArray<uint8> CurRaw;
	if (!PrevWrap->GetRaw(ERGBFormat::RGBA, 8, PrevRaw) || !CurWrap->GetRaw(ERGBFormat::RGBA, 8, CurRaw))
	{
		return -1.f;
	}
	if (PrevRaw.Num() != CurRaw.Num() || PrevRaw.Num() < 4)
	{
		return 100.f;
	}

	const int32 Pixels = PrevRaw.Num() / 4;
	int32 DiffPixels = 0;
	constexpr int32 Threshold = 12;
	for (int32 i = 0; i < PrevRaw.Num(); i += 4)
	{
		const int32 Dr = FMath::Abs(static_cast<int32>(PrevRaw[i]) - static_cast<int32>(CurRaw[i]));
		const int32 Dg = FMath::Abs(static_cast<int32>(PrevRaw[i + 1]) - static_cast<int32>(CurRaw[i + 1]));
		const int32 Db = FMath::Abs(static_cast<int32>(PrevRaw[i + 2]) - static_cast<int32>(CurRaw[i + 2]));
		if (Dr > Threshold || Dg > Threshold || Db > Threshold)
		{
			++DiffPixels;
		}
	}
	return 100.f * static_cast<float>(DiffPixels) / static_cast<float>(Pixels);
}

void FStageShotTool::CollectUiNotes(UFishingComponent* Fish, APikeHunterCharacter* Char, FString& OutNote, bool& bWarn) const
{
	OutNote.Reset();
	bWarn = false;
	FPikeUITheme::BeginPaintStatsFrame();

	float VW = 1280.f;
	float VH = 720.f;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size = FVector2D::ZeroVector;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 1.f)
		{
			VW = Size.X;
			VH = Size.Y;
		}
	}

	if (Char)
	{
		if (UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>())
		{
			if (UProfileHUDWidget* ProfileHud = Profile->GetLocalProfileHUD())
			{
				ProfileHud->ReportHudBounds();
			}
		}
	}
	if (Fish)
	{
		if (UFishingHUDWidget* Hud = Fish->GetFightHUDWidget())
		{
			Hud->ReportHudBounds();
		}
	}

	// Fonts are created with Scaled(SecondaryPx) minimum; seed the frame so the check is meaningful.
	FPikeUITheme::ReportFontSizePx(FPikeUITheme::Scaled(FPikeUITheme::SecondaryPx));

	FString Warn;
	if (!FPikeUITheme::CheckPaintStatsAgainstViewport(VW, VH, Warn))
	{
		bWarn = true;
		OutNote = Warn;
	}
	else
	{
		float MinFont = 0.f;
		TArray<FBox2D> Bounds;
		FPikeUITheme::GetPaintStats(Bounds, MinFont);
		OutNote = FString::Printf(TEXT("uiOK bounds=%d minFont=%.1f"), Bounds.Num(), MinFont);
	}
}

void FStageShotTool::StageFightScene(UFishingComponent* Fish, APikeHunterCharacter* Char, float Tension, float ForcedHeight)
{
	if (!Fish || !Char)
	{
		return;
	}
	FPikeUITheme::SetForcedViewportHeight(ForcedHeight);
	Fish->NetTest_StageLureInFront(StageShotPrivate::LureDistCm, 0.f, /*bAir=*/false);
	Fish->NetTest_ForceBiteNow();
	Fish->NetTest_ForcePikeSpecies();
	Fish->NetTest_ForceStartFight();
	if (Fish->GetState() != EFishingState::Fighting)
	{
		Fish->NetTest_StageLureInFront(StageShotPrivate::LureDistCm, 0.f, /*bAir=*/false);
		Fish->NetTest_ForceBiteNow();
		Fish->NetTest_ForcePikeSpecies();
		Fish->NetTest_ForceStartFight();
	}
	Fish->NetTest_SetStageFightHold(true, Tension);
	if (URodBendComponent* Rod = Char->GetFirstPersonRodBend())
	{
		Rod->SetBendInputs(Tension, 0.35f, 0.f);
	}
	if (UFishingLineComponent* Line = Char->GetFishingLineComponent())
	{
		Line->TickComponent(0.016f, LEVELTICK_All, nullptr);
	}
}

namespace StageShotMenuPrivate
{
	static const FName RodTrailId(TEXT("rod_trail"));
	static const FName RodProId(TEXT("rod_pro"));

	/** Open the menu (if closed) and cycle to Page. */
	static bool OpenMenuPage(UInventoryComponent* Inv, EMenuPage Page)
	{
		if (!Inv)
		{
			return false;
		}
		if (!Inv->IsMenuOpen())
		{
			Inv->ToggleMenu();
		}
		for (int32 Guard = 0; Guard < MenuPageCount + 1 && Inv->IsMenuOpen() && Inv->GetMenuPage() != Page; ++Guard)
		{
			Inv->CycleMenuPage(+1);
		}
		return Inv->IsMenuOpen() && Inv->GetMenuPage() == Page;
	}

	/** MenuMove to the category tab, then down to the item with ItemId. Menu must be open on Inventory/Shop. */
	static bool SelectMenuItem(UInventoryComponent* Inv, EEquipmentCategory Category, FName ItemId)
	{
		if (!Inv || !Inv->IsMenuOpen())
		{
			return false;
		}
		for (int32 Guard = 0; Guard < EquipmentCategoryCount + 1
			&& Inv->GetSelectedCategoryIndex() != static_cast<int32>(Category); ++Guard)
		{
			Inv->MenuMove(+1, 0);
		}
		for (int32 Guard = 0; Guard < 32; ++Guard)
		{
			const TArray<const FEquipmentDef*> Items = Inv->GetMenuItems();
			const int32 Idx = Inv->GetSelectedItemIndex();
			if (Items.IsValidIndex(Idx) && Items[Idx] && Items[Idx]->Id == ItemId)
			{
				return true;
			}
			if (Items.Num() <= 1)
			{
				break;
			}
			Inv->MenuMove(0, +1);
		}
		return false;
	}

	/** Pick a Rod shop item: locked (Level < Required) or level-OK but unaffordable. Prefers rod_pro. */
	static const FEquipmentDef* FindRodForShop(UInventoryComponent* Inv, UPlayerProfileComponent* Profile, bool bLocked)
	{
		if (!Inv || !Profile)
		{
			return nullptr;
		}
		const UEquipmentCatalog* Cat = Inv->ResolveCatalog();
		if (!Cat)
		{
			return nullptr;
		}
		const int32 Level = Profile->GetLevel();
		const int32 Money = Profile->GetMoney();
		auto Matches = [&](const FEquipmentDef* D)
		{
			if (!D || D->Price <= 0 || Inv->OwnsItem(D->Id))
			{
				return false;
			}
			return bLocked ? (Level < D->RequiredLevel) : (Level >= D->RequiredLevel && Money < D->Price);
		};
		const FEquipmentDef* Pro = Cat->Find(RodProId);
		if (Matches(Pro))
		{
			return Pro;
		}
		for (const FEquipmentDef* D : Cat->GetByCategory(EEquipmentCategory::Rod))
		{
			if (Matches(D))
			{
				return D;
			}
		}
		return nullptr;
	}

	static FCaughtFish MakeFakeCatch(FName SpeciesId, float LengthCm, EFishRarity Rarity)
	{
		FCaughtFish Fish;
		Fish.SpeciesId = SpeciesId;
		Fish.SpeciesName = FText::FromName(SpeciesId);
		Fish.LengthCm = LengthCm;
		Fish.Rarity = Rarity;
		Fish.WeightKg = 1.f + LengthCm * 0.05f;
		Fish.SizeAlpha = FMath::Clamp(LengthCm / 120.f, 0.f, 1.f);
		if (const UFishSpeciesCatalog* Cat = UFishSpeciesCatalog::Get())
		{
			if (const UFishData* Data = Cat->Find(SpeciesId))
			{
				Fish.SpeciesName = Data->SpeciesName;
				Fish.WeightKg = Data->WeightCoefficient * FMath::Pow(LengthCm, 3.f);
			}
		}
		return Fish;
	}

	/** Journal: 1-2 discovered species via catch-count maps (server-only TMaps) + rebuilt SpeciesRecords. */
	static void SeedJournal(UPlayerProfileComponent* Profile)
	{
		if (!Profile || Profile->SpeciesRecords.Num() > 0)
		{
			return;
		}
		Profile->CatchCountBySpecies.Add(FName(TEXT("pike")), 3);
		Profile->BestLengthBySpecies.Add(FName(TEXT("pike")), 85.f);
		Profile->CatchCountBySpecies.Add(FName(TEXT("perch")), 5);
		Profile->BestLengthBySpecies.Add(FName(TEXT("perch")), 31.f);
		Profile->TotalCatches = FMath::Max(Profile->TotalCatches, 8);
		Profile->RebuildSpeciesRecords();
	}

	/** Trophies: 2-3 fake entries when the room is empty. */
	static void SeedTrophies(UPlayerProfileComponent* Profile)
	{
		if (!Profile || Profile->Trophies.Num() > 0)
		{
			return;
		}
		Profile->Trophies.Add(MakeFakeCatch(FName(TEXT("pike")), 96.f, EFishRarity::Rare));
		Profile->Trophies.Add(MakeFakeCatch(FName(TEXT("pike")), 78.f, EFishRarity::Uncommon));
		Profile->Trophies.Add(MakeFakeCatch(FName(TEXT("perch")), 33.f, EFishRarity::Common));
	}

	static void EnsureRodTrailEquipped(UInventoryComponent* Inv)
	{
		if (!Inv)
		{
			return;
		}
		Inv->GrantItem(RodTrailId, /*bAutosave=*/false);
		if (Inv->OwnsItem(RodTrailId))
		{
			const int32 RodIdx = static_cast<int32>(EEquipmentCategory::Rod);
			if (Inv->EquippedItems.Num() < EquipmentCategoryCount)
			{
				Inv->EquippedItems.SetNum(EquipmentCategoryCount);
			}
			Inv->EquippedItems[RodIdx] = RodTrailId; // direct write: EquipItem would autosave the profile
		}
	}

	static bool MenuBaseOk(APikeHunterCharacter* Char, UInventoryComponent* Inv, bool& bOutMenu, bool& bOutRodHidden)
	{
		URodBendComponent* Rod = Char ? Char->GetFirstPersonRodBend() : nullptr;
		bOutRodHidden = Rod && Rod->IsRodHidden();
		bOutMenu = Inv && Inv->IsMenuOpen();
		return bOutMenu && bOutRodHidden;
	}

	static void ClearOverlays(APikeHunterCharacter* Char)
	{
		if (UPlayerProfileComponent* Profile = Char ? Char->FindComponentByClass<UPlayerProfileComponent>() : nullptr)
		{
			if (UProfileHUDWidget* Hud = Profile->GetLocalProfileHUD())
			{
				Hud->DebugClearOverlays();
			}
		}
	}
}

void FStageShotTool::StageMenuPage(UFishingComponent* Fish, APikeHunterCharacter* Char, FString& OutNote, bool& bOutOk)
{
	using namespace StageShotMenuPrivate;

	Fish->NetTest_CancelToIdle();
	ClearOverlays(Char);
	SnapshotMenuState(Char);

	UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>();
	UInventoryComponent* Inv = Char->FindComponentByClass<UInventoryComponent>();
	const EMenuPage Page = static_cast<EMenuPage>(FMath::Clamp(MenuPageIndex, 0, MenuPageCount - 1));

	// Seed data before the menu opens so the first painted frame already has content.
	switch (Page)
	{
	case EMenuPage::Inventory:
		if (Inv)
		{
			Inv->GrantItem(RodTrailId, /*bAutosave=*/false);
		}
		break;
	case EMenuPage::Shop:
		if (Profile)
		{
			Profile->Level = 1;   // rod_pro (Lv6) stays locked
			Profile->Money = 10;  // nothing affordable
		}
		break;
	case EMenuPage::Journal:
		SeedJournal(Profile);
		break;
	case EMenuPage::Trophies:
		SeedTrophies(Profile);
		break;
	default:
		break;
	}

	const bool bOpened = OpenMenuPage(Inv, Page);
	bool bPageOk = true;
	FString Content;

	switch (Page)
	{
	case EMenuPage::Inventory:
	{
		// Starter rod stays equipped; the (owned, not equipped) Trail Rod is selected.
		bPageOk = SelectMenuItem(Inv, EEquipmentCategory::Rod, RodTrailId);
		Content = FString::Printf(TEXT("select rod_trail=%d owned=%d"),
			bPageOk ? 1 : 0, (Inv && Inv->OwnsItem(RodTrailId)) ? 1 : 0);
		break;
	}
	case EMenuPage::Shop:
	{
		const FEquipmentDef* Def = FindRodForShop(Inv, Profile, /*bLocked=*/true);
		bPageOk = Def && SelectMenuItem(Inv, EEquipmentCategory::Rod, Def->Id);
		Content = FString::Printf(TEXT("lockedCard=%s level=%d money=%d"),
			Def ? *Def->Id.ToString() : TEXT("none"),
			Profile ? Profile->GetLevel() : -1, Profile ? Profile->GetMoney() : -1);
		break;
	}
	case EMenuPage::Map:
		Content = FString::Printf(TEXT("lastLake=%s (You are here)"),
			Profile ? *Profile->LastLakeId.ToString() : TEXT("?"));
		break;
	case EMenuPage::Quests:
		Content = FString::Printf(TEXT("quests=%d"), Inv ? Inv->GetMenuQuests().Num() : 0);
		break;
	case EMenuPage::Journal:
		bPageOk = Profile && Profile->SpeciesRecords.Num() > 0;
		Content = FString::Printf(TEXT("discovered=%d"), Profile ? Profile->SpeciesRecords.Num() : 0);
		break;
	case EMenuPage::Trophies:
		bPageOk = Profile && Profile->Trophies.Num() > 0;
		Content = FString::Printf(TEXT("trophies=%d"), Profile ? Profile->Trophies.Num() : 0);
		break;
	case EMenuPage::Boards:
		if (Inv)
		{
			Inv->RequestCurrentLeaderboard(); // rate-limited; CycleMenuPage already asked once
		}
		Content = FString::Printf(TEXT("boardRows=%d"), Inv ? Inv->GetCachedLeaderboard().Num() : 0);
		break;
	case EMenuPage::Events:
		Content = TEXT("weekly event card");
		break;
	case EMenuPage::Online:
		Content = FString::Printf(TEXT("row=%d (host/find)"), Inv ? Inv->GetSelectedItemIndex() : -1);
		break;
	default:
		break;
	}

	bool bMenu = false;
	bool bRodHidden = false;
	const bool bBaseOk = MenuBaseOk(Char, Inv, bMenu, bRodHidden);
	UE_LOG(LogPikeShots, Log, TEXT("ShotTool: menuOpen=%d rodHidden=%d handsHidden=%d page=%d"),
		bMenu ? 1 : 0, bRodHidden ? 1 : 0,
		Char->GetFirstPersonMesh() && Char->GetFirstPersonMesh()->bHiddenInGame ? 1 : 0,
		MenuPageIndex);
	bOutOk = bOpened && bBaseOk && bPageOk;
	OutNote = FString::Printf(TEXT("menu=%d rodHidden=%d page=%d %s"),
		bMenu ? 1 : 0, bRodHidden ? 1 : 0, MenuPageIndex, *Content);
}

void FStageShotTool::StageMenuExtra(UFishingComponent* Fish, APikeHunterCharacter* Char, FString& OutNote, bool& bOutOk)
{
	using namespace StageShotMenuPrivate;

	Fish->NetTest_CancelToIdle();
	ClearOverlays(Char);
	SnapshotMenuState(Char);

	UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>();
	UInventoryComponent* Inv = Char->FindComponentByClass<UInventoryComponent>();

	bool bOpened = false;
	bool bPageOk = false;
	FString Content;

	switch (Step)
	{
	case EStep::ShopLockedCard:
	case EStep::MenuScale720:
	case EStep::MenuScale1440:
	{
		if (Step == EStep::MenuScale720)
		{
			FPikeUITheme::SetForcedViewportHeight(720.f);
		}
		else if (Step == EStep::MenuScale1440)
		{
			FPikeUITheme::SetForcedViewportHeight(1440.f);
		}
		if (Profile)
		{
			Profile->Level = 1;
			// Scale shots: low coins too, so both the lock and the coin state are on screen.
			Profile->Money = (Step == EStep::ShopLockedCard) ? 500 : 10;
		}
		bOpened = OpenMenuPage(Inv, EMenuPage::Shop);
		const FEquipmentDef* Def = FindRodForShop(Inv, Profile, /*bLocked=*/true);
		bPageOk = Def && SelectMenuItem(Inv, EEquipmentCategory::Rod, Def->Id)
			&& Profile && Profile->GetLevel() < Def->RequiredLevel;
		Content = FString::Printf(TEXT("shop locked=%s level=%d money=%d forcedH=%.0f scale=%.2f"),
			Def ? *Def->Id.ToString() : TEXT("none"),
			Profile ? Profile->GetLevel() : -1, Profile ? Profile->GetMoney() : -1,
			Step == EStep::MenuScale720 ? 720.f : (Step == EStep::MenuScale1440 ? 1440.f : 0.f),
			FPikeUITheme::GetUIScale());
		break;
	}
	case EStep::ShopNotEnough:
	{
		if (Profile)
		{
			Profile->Level = 10; // every rod level-unlocked
			Profile->Money = 10;
		}
		bOpened = OpenMenuPage(Inv, EMenuPage::Shop);
		const FEquipmentDef* Def = FindRodForShop(Inv, Profile, /*bLocked=*/false);
		bPageOk = Def && SelectMenuItem(Inv, EEquipmentCategory::Rod, Def->Id)
			&& Profile && Profile->GetMoney() < Def->Price && Profile->GetLevel() >= Def->RequiredLevel;
		Content = FString::Printf(TEXT("shop unaffordable=%s price=%d money=%d level=%d"),
			Def ? *Def->Id.ToString() : TEXT("none"), Def ? Def->Price : -1,
			Profile ? Profile->GetMoney() : -1, Profile ? Profile->GetLevel() : -1);
		break;
	}
	case EStep::InventoryEquipped:
	{
		EnsureRodTrailEquipped(Inv);
		bOpened = OpenMenuPage(Inv, EMenuPage::Inventory);
		bPageOk = SelectMenuItem(Inv, EEquipmentCategory::Rod, RodTrailId)
			&& Inv && Inv->GetEquipped(EEquipmentCategory::Rod) == RodTrailId;
		Content = FString::Printf(TEXT("inventory equipped rod=%s"),
			Inv ? *Inv->GetEquipped(EEquipmentCategory::Rod).ToString() : TEXT("?"));
		break;
	}
	default:
		break;
	}

	bool bMenu = false;
	bool bRodHidden = false;
	const bool bBaseOk = MenuBaseOk(Char, Inv, bMenu, bRodHidden);
	bOutOk = bOpened && bBaseOk && bPageOk;
	OutNote = FString::Printf(TEXT("menu=%d rodHidden=%d %s"), bMenu ? 1 : 0, bRodHidden ? 1 : 0, *Content);
}

void FStageShotTool::WriteReportFile() const
{
	const FString Path = StageShotsDir() / TEXT("report.txt");
	FString Out;
	Out += TEXT("Pike Hunter stage shots report\n");
	Out += FString::Printf(TEXT("shots=%d\n"), Records.Num());
	for (const FShotRecord& Rec : Records)
	{
		Out += FString::Printf(
			TEXT("%s ready=%s bytes=%lld diffPct=%.3f%s%s note=%s ui=%s\n"),
			*Rec.Name,
			Rec.bReadyOk ? TEXT("ok") : TEXT("WARN"),
			static_cast<long long>(Rec.FileBytes),
			Rec.DiffPct,
			Rec.bIdenticalWarn ? TEXT(" IDENTICAL") : TEXT(""),
			Rec.bUiWarn ? TEXT(" WARNING") : TEXT(""),
			*Rec.ReadyNote,
			*Rec.UiNote);
	}
	FFileHelper::SaveStringToFile(Out, *Path);
	UE_LOG(LogPikeShots, Log, TEXT("ShotTool: wrote %s"), *Path);
}

bool FStageShotTool::TakeShot(UWorld* World, const TCHAR* Name)
{
	if (!World || !GEngine)
	{
		return false;
	}

	const FString Dir = StageShotsDir();
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString AbsPath = Dir / FString::Printf(TEXT("%s.png"), Name);

	if (UGameViewportClient* VPC = GEngine->GameViewport)
	{
		VPC->bDisableWorldRendering = false;
	}

	// Capture with Slate/UMG so HUD / menus appear.
	FScreenshotRequest::RequestScreenshot(AbsPath, /*bInShowUI=*/true, /*bAddFilenameSuffix=*/false);
	UE_LOG(LogPikeShots, Log, TEXT("ShotTool: requested %s (showUI=1)"), *AbsPath);
	return true;
}

bool FStageShotTool::AdvanceAfterShot(UFishingComponent* Fish, APikeHunterCharacter* Char, double Now)
{
	AppendRecord(*PendingShotName, bPendingReadyOk, PendingReadyNote);
	if (Records.Num() > 0)
	{
		FString UiNote;
		bool bUiWarn = false;
		CollectUiNotes(Fish, Char, UiNote, bUiWarn);
		Records.Last().UiNote = UiNote;
		Records.Last().bUiWarn = bUiWarn;
		if (bUiWarn)
		{
			UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: WARNING ui %s %s"), *PendingShotName, *UiNote);
		}
	}

	auto Go = [&](EStep Next)
	{
		Step = Next;
		Phase = EPhase::Cleanup;
		StepStart = Now;
		FramesInPhase = 0;
		bSetupDone = false;
		bReadyLogged = false;
		PendingShotName.Reset();
		if (Next != EStep::UiScale720 && Next != EStep::UiScale1440
			&& Next != EStep::MenuScale720 && Next != EStep::MenuScale1440
			&& Next != EStep::Hands720)
		{
			FPikeUITheme::SetForcedViewportHeight(0.f);
		}
		if (!IsMenuStep(Next))
		{
			// Menu staging mutated profile/inventory in memory only; put it back.
			RestoreMenuState(Char);
		}
	};

	switch (Step)
	{
	case EStep::Idle: Go(EStep::CastFlight); break;
	case EStep::CastFlight: Go(EStep::LureWater); break;
	case EStep::LureWater: Go(EStep::Bite); break;
	case EStep::Bite: Go(EStep::FightTaut); break;
	case EStep::FightTaut: Go(EStep::FishJump); break;
	case EStep::FishJump: Go(EStep::Landed); break;
	case EStep::Landed: Go(EStep::Escaped); break;
	case EStep::Escaped:
		MenuPageIndex = 0;
		Go(EStep::MenuPages);
		break;
	case EStep::MenuPages:
		++MenuPageIndex;
		if (MenuPageIndex >= 9)
		{
			Go(EStep::HudIdleClose);
		}
		else
		{
			Step = EStep::MenuPages;
			Phase = EPhase::Cleanup;
			StepStart = Now;
			FramesInPhase = 0;
			bSetupDone = false;
			bReadyLogged = false;
			PendingShotName.Reset();
		}
		break;
	case EStep::HudIdleClose: Go(EStep::TensionLow); break;
	case EStep::TensionLow: Go(EStep::TensionHigh); break;
	case EStep::TensionHigh: Go(EStep::HudPromptIdle); break;
	case EStep::HudPromptIdle: Go(EStep::CastPower); break;
	case EStep::CastPower: Go(EStep::HudCoinGain); break;
	case EStep::HudCoinGain: Go(EStep::FightHudFull); break;
	case EStep::FightHudFull: Go(EStep::FightWarning); break;
	case EStep::FightWarning: Go(EStep::UiScale720); break;
	case EStep::UiScale720: Go(EStep::UiScale1440); break;
	case EStep::UiScale1440: Go(EStep::CatchCard); break;
	case EStep::CatchCard: Go(EStep::CatchCardTrophyFull); break;
	case EStep::CatchCardTrophyFull: Go(EStep::LevelUp); break;
	case EStep::LevelUp: Go(EStep::RewardToast); break;
	case EStep::RewardToast: Go(EStep::QuestToast); break;
	case EStep::QuestToast: Go(EStep::ShopLockedCard); break;
	case EStep::ShopLockedCard: Go(EStep::ShopNotEnough); break;
	case EStep::ShopNotEnough: Go(EStep::InventoryEquipped); break;
	case EStep::InventoryEquipped: Go(EStep::MenuScale720); break;
	case EStep::MenuScale720: Go(EStep::MenuScale1440); break;
	case EStep::MenuScale1440: Go(EStep::HandsIdle); break;
	case EStep::HandsIdle: Go(EStep::HandsFight); break;
	case EStep::HandsFight: Go(EStep::LookDown); break;
	case EStep::LookDown: Go(EStep::Hands720); break;
	case EStep::Hands720: Go(EStep::PauseCard); break;
	case EStep::PauseCard:
		if (Char)
		{
			Char->ClosePauseCard();
		}
		Go(EStep::UnderwaterApproach);
		break;
	case EStep::UnderwaterApproach: Go(EStep::UnderwaterBite); break;
	case EStep::UnderwaterBite: Go(EStep::UnderwaterFight); break;
	case EStep::UnderwaterFight: Go(EStep::UnderwaterClose); break;
	case EStep::UnderwaterClose: Go(EStep::CastBackswing); break;
	case EStep::CastBackswing: Go(EStep::CastWhip); break;
	case EStep::CastWhip: Go(EStep::WriteReport); break;
	default:
		Go(EStep::WriteReport);
		break;
	}
	return true;
}

void FStageShotTool::Tick(UFishingComponent* Fish, float /*DeltaTime*/)
{
	if (!Fish || !bActive)
	{
		return;
	}

	UWorld* World = Fish->GetWorld();
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(Fish->GetOwner());
	if (!World || !Char || !Char->HasAuthority())
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Char->GetController());
	const double Now = World->GetTimeSeconds();
	++FramesInPhase;

	if (Step == EStep::Boot)
	{
		Fish->NetTest_CancelToIdle();
		ClearSceneResidue(Fish, Char);
		FaceLake(Char, -10.f);
		Step = EStep::Idle;
		Phase = EPhase::Cleanup;
		StepStart = Now;
		FramesInPhase = 0;
		bSetupDone = false;
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: boot → Idle"));
		return;
	}

	if (Step == EStep::WriteReport)
	{
		RestoreMenuState(Char);
		FPikeUITheme::SetForcedViewportHeight(0.f);
		WriteReportFile();
		Step = EStep::Done;
		return;
	}

	if (Step == EStep::Done)
	{
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: DONE"));
		bActive = false;
		FPlatformMisc::RequestExit(false);
		return;
	}

	// Keep camera locked toward the lake for most scenes.
	const float Pitch =
		(Step == EStep::LookDown) ? -60.f
		: (Step == EStep::Landed) ? -25.f
		: (Step == EStep::HudIdleClose) ? -5.f
		: (Step == EStep::LureWater || Step == EStep::Bite || Step == EStep::FightTaut
			|| Step == EStep::TensionLow || Step == EStep::TensionHigh
			|| Step == EStep::FightHudFull || Step == EStep::FightWarning
			|| Step == EStep::UiScale720 || Step == EStep::UiScale1440
			|| Step == EStep::HandsFight) ? -16.f
		: -10.f;
	if (!IsMenuStep(Step))
	{
		FaceLake(Char, Pitch);
	}

	auto BeginPhase = [&](EPhase Next)
	{
		Phase = Next;
		StepStart = Now;
		FramesInPhase = 0;
	};

	switch (Phase)
	{
	case EPhase::Cleanup:
		ClearSceneResidue(Fish, Char); // also closes the menu and clears HUD overlays
		if (Step != EStep::UiScale720 && Step != EStep::UiScale1440
			&& Step != EStep::MenuScale720 && Step != EStep::MenuScale1440
			&& Step != EStep::Hands720)
		{
			FPikeUITheme::SetForcedViewportHeight(0.f);
		}
		if (Step == EStep::Idle || Step == EStep::HudIdleClose || Step == EStep::Escaped
			|| IsMenuStep(Step) || Step == EStep::TensionLow || Step == EStep::TensionHigh
			|| Step == EStep::HudPromptIdle || Step == EStep::CastPower || Step == EStep::HudCoinGain
			|| Step == EStep::LevelUp || Step == EStep::RewardToast || Step == EStep::QuestToast
			|| Step == EStep::HandsIdle || Step == EStep::LookDown || Step == EStep::Hands720
			|| Step == EStep::PauseCard
			|| Step == EStep::UnderwaterApproach || Step == EStep::UnderwaterBite || Step == EStep::UnderwaterFight
			|| Step == EStep::UnderwaterClose || Step == EStep::CastBackswing || Step == EStep::CastWhip
			|| Step == EStep::WriteReport)
		{
			Fish->NetTest_CancelToIdle();
		}
		if (Step == EStep::PauseCard && Char)
		{
			Char->ClosePauseCard();
		}
		if (Char)
		{
			if (UUnderwaterViewComponent* UW = Char->GetUnderwaterView())
			{
				if (Step == EStep::WriteReport || Step == EStep::UnderwaterApproach
					|| Step == EStep::UnderwaterBite || Step == EStep::UnderwaterFight
					|| Step == EStep::UnderwaterClose || Step == EStep::CastBackswing
					|| Step == EStep::CastWhip)
				{
					UW->ForceShowForShot(false);
					if (Step == EStep::WriteReport)
					{
						UW->DestroyApproachFish();
					}
				}
			}
		}
		BeginPhase(EPhase::WaitCleanup);
		break;

	case EPhase::WaitCleanup:
		if (FramesInPhase >= 6 && (Now - StepStart) >= 0.3)
		{
			BeginPhase(EPhase::Setup);
		}
		break;

	case EPhase::Setup:
	{
		FString ReadyNote;
		bool bReadyOk = true;
		const TCHAR* ShotName = TEXT("unknown");

		switch (Step)
		{
		case EStep::Idle:
		case EStep::HudIdleClose:
		{
			ShotName = (Step == EStep::Idle) ? TEXT("s01_idle") : TEXT("s10_hud_idle_close");
			Fish->NetTest_CancelToIdle();
			FaceLake(Char, Step == EStep::HudIdleClose ? -5.f : -10.f);
			UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>();
			const bool bHud = Profile && Profile->HasLocalProfileHUD();
			bReadyOk = bHud;
			ReadyNote = bHud ? TEXT("profileHUD visible") : TEXT("profileHUD missing");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::CastFlight:
		{
			ShotName = TEXT("s02_cast_flight");
			Fish->NetTest_StageLureInFront(StageShotPrivate::LureDistCm, StageShotPrivate::LureAirHeightCm, /*bAir=*/true);
			if (ALure* L = Fish->GetActiveLure())
			{
				L->LureVisualScale = 4.0f;
				if (UStaticMeshComponent* Mesh = L->GetVisualMesh())
				{
					Mesh->SetRelativeScale3D(FVector(4.0f));
				}
			}
			if (UFishingLineComponent* Line = Char->GetFishingLineComponent())
			{
				Line->TickComponent(0.016f, LEVELTICK_All, nullptr);
			}
			ReadyNote = StageShotPrivate::BuildLureReadyNote(
				Fish->GetActiveLure(), PC, Char, World, /*bExpectWater=*/false, bReadyOk);
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::LureWater:
		{
			ShotName = TEXT("s03_lure_water");
			Fish->NetTest_StageLureInFront(StageShotPrivate::LureDistCm, 0.f, /*bAir=*/false);
			if (ALure* L = Fish->GetActiveLure())
			{
				L->LureVisualScale = 5.0f;
				if (UStaticMeshComponent* Mesh = L->GetVisualMesh())
				{
					Mesh->SetRelativeScale3D(FVector(5.0f));
				}
				L->Tick(0.016f);
			}
			if (UFishingLineComponent* Line = Char->GetFishingLineComponent())
			{
				Line->TickComponent(0.016f, LEVELTICK_All, nullptr);
			}
			ReadyNote = StageShotPrivate::BuildLureReadyNote(
				Fish->GetActiveLure(), PC, Char, World, /*bExpectWater=*/true, bReadyOk);
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::Bite:
		{
			ShotName = TEXT("s04_bite");
			Fish->NetTest_StageLureInFront(StageShotPrivate::LureDistCm, 0.f, /*bAir=*/false);
			Fish->NetTest_ForceBiteNow();
			Fish->NetTest_ForcePikeSpecies(); // after bite — HandleBiteStart overwrites species
			if (Fish->GetState() != EFishingState::FishBiting)
			{
				if (ALure* Lure = Fish->GetActiveLure())
				{
					Lure->SetBiting(true);
				}
			}
			if (UCatchEffectsComponent* Fx = Char->GetCatchEffects())
			{
				if (ALure* Lure = Fish->GetActiveLure())
				{
					Fx->SpawnBiteMarker(Lure->GetActorLocation());
					Fx->SpawnSplashBurst(Lure->GetActorLocation(), 2, 8);
				}
				Fx->ShowBiteHint(true);
			}
			if (UFishingLineComponent* Line = Char->GetFishingLineComponent())
			{
				Line->TickComponent(0.016f, LEVELTICK_All, nullptr);
			}
			ALure* Lure = Fish->GetActiveLure();
			UCatchEffectsComponent* Fx = Char->GetCatchEffects();
			const bool bMarker = Fx && Fx->HasBiteMarker();
			const bool bHint = Fx && Fx->IsBiteHintVisible();
			bool bLureOk = false;
			const FString LureNote = StageShotPrivate::BuildLureReadyNote(
				Lure, PC, Char, World, /*bExpectWater=*/true, bLureOk);
			bReadyOk = bMarker && bHint && bLureOk;
			ReadyNote = FString::Printf(TEXT("marker=%d hint=%d %s"),
				bMarker ? 1 : 0, bHint ? 1 : 0, *LureNote);
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::FightTaut:
		case EStep::TensionLow:
		case EStep::TensionHigh:
		{
			const float Tension =
				(Step == EStep::TensionLow) ? 0.35f
				: (Step == EStep::TensionHigh) ? 0.95f
				: 0.85f;
			ShotName =
				(Step == EStep::TensionLow) ? TEXT("s11_tension_low")
				: (Step == EStep::TensionHigh) ? TEXT("s12_tension_high_warning")
				: TEXT("s05_fight_taut");

			Fish->NetTest_StageLureInFront(StageShotPrivate::LureDistCm, 0.f, /*bAir=*/false);
			Fish->NetTest_ForceBiteNow();
			Fish->NetTest_ForcePikeSpecies();
			Fish->NetTest_ForceStartFight();
			if (Fish->GetState() != EFishingState::Fighting)
			{
				Fish->NetTest_StageLureInFront(StageShotPrivate::LureDistCm, 0.f, /*bAir=*/false);
				Fish->NetTest_ForceBiteNow();
				Fish->NetTest_ForcePikeSpecies();
				Fish->NetTest_ForceStartFight();
			}
			Fish->NetTest_SetStageFightHold(true, Tension);
			if (URodBendComponent* Rod = Char->GetFirstPersonRodBend())
			{
				Rod->SetBendInputs(Tension, 0.35f, 0.f);
			}
			if (UFishingLineComponent* Line = Char->GetFishingLineComponent())
			{
				Line->TickComponent(0.016f, LEVELTICK_All, nullptr);
			}

			UFishingHUDWidget* Hud = Fish->GetFightHUDWidget();
			const bool bHud = Hud && Hud->IsInViewport();
			// Tip drop is re-checked after settle (rod spring needs frames).
			bReadyOk = Fish->GetState() == EFishingState::Fighting && bHud;
			ReadyNote = FString::Printf(TEXT("state=%s tension=%.2f fightHUD=%d (pre-settle)"),
				*UEnum::GetValueAsString(Fish->GetState()), Tension, bHud ? 1 : 0);
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::FishJump:
		{
			ShotName = TEXT("s06_fish_jump");
			Fish->NetTest_StageLureInFront(StageShotPrivate::LureDistCm, 0.f, /*bAir=*/false);
			Fish->NetTest_ForceBiteNow();
			Fish->NetTest_ForcePikeSpecies();
			Fish->NetTest_ForceStartFight();
			Fish->NetTest_SetStageFightHold(true, 0.7f);
			Fish->NetTest_ForceFishJump();
			FVector Forward = Char->GetActorForwardVector();
			if (PC)
			{
				Forward = FRotator(0.f, PC->GetControlRotation().Yaw, 0.f).Vector();
			}
			float SurfaceZ = Char->GetActorLocation().Z;
			for (TActorIterator<AFishingWater> Wit(World); Wit; ++Wit)
			{
				SurfaceZ = Wit->GetSurfaceWorldZ();
				break;
			}
			// Raise start so peak sits near screen center (pitch −10°).
			const FVector PeakBase = Char->GetActorLocation() + Forward * StageShotPrivate::LureDistCm
				+ FVector(0.f, 0.f, 40.f);
			SurfaceZ = FMath::Max(SurfaceZ, PeakBase.Z);
			for (TActorIterator<AFishJumpActor> It(World); It; ++It)
			{
				It->SetActorLocation(FVector(PeakBase.X, PeakBase.Y, SurfaceZ), false, nullptr, ETeleportType::TeleportPhysics);
				It->Configure(FName(TEXT("pike")), 120.f, PC ? PC->GetControlRotation().Yaw : 90.f, 160.f,
					Char->GetCatchEffects());
				It->FreezeAtPeak(true);
				FrozenJump = *It;
				break;
			}
			AFishJumpActor* Jump = Cast<AFishJumpActor>(FrozenJump.Get());
			FVector2D Scr = FVector2D::ZeroVector;
			float Px = 0.f;
			const bool bOnScreen = Jump && PC && ProjectActorScreen(PC, Jump->GetActorLocation(), Scr, Px);
			bReadyOk = Jump != nullptr && bOnScreen && Jump->GetSpeciesId() == FName(TEXT("pike"));
			ReadyNote = FString::Printf(TEXT("jump=%d species=%s screen=(%.0f,%.0f) px~%.0f"),
				Jump ? 1 : 0,
				Jump ? *Jump->GetSpeciesId().ToString() : TEXT("none"),
				Scr.X, Scr.Y, Px);
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::Landed:
		{
			ShotName = TEXT("s07_landed");
			FaceLake(Char, -28.f);
			Fish->NetTest_StageLureInFront(StageShotPrivate::LureDistCm, 0.f, /*bAir=*/false);
			Fish->NetTest_ForceBiteNow();
			Fish->NetTest_ForcePikeSpecies();
			Fish->NetTest_ForceStartFight();
			Fish->NetTest_SetStageFightHold(true, 0.5f);
			Fish->NetTest_ForceLandCatch();
			Fish->NetTest_SetStageFightHold(false);
			// Catch screen reads LastCatch; force pike display if bite rolled another species.
			if (const UFishSpeciesCatalog* Cat = UFishSpeciesCatalog::Get())
			{
				if (const UFishData* Pike = Cat->Find(FName(TEXT("pike"))))
				{
					Fish->LastCatch.SpeciesId = Pike->SpeciesId;
					Fish->LastCatch.SpeciesName = Pike->SpeciesName;
					Fish->LastCatch.LengthCm = 85.f;
					Fish->LastCatch.WeightKg = Pike->WeightCoefficient * FMath::Pow(85.f, 3.f);
					Fish->LastCatch.Rarity = EFishRarity::Common;
				}
			}
			if (UCatchEffectsComponent* FxClear = Char->GetCatchEffects())
			{
				FxClear->ShowBiteHint(false);
				FxClear->ClearBiteMarker();
				// Refresh banner after LastCatch override: title only (stats on CatchScreenWidget).
				FxClear->ShowCatchBanner(
					NSLOCTEXT("FishingHUD", "CaughtTitle", "CAUGHT!"),
					FText::GetEmpty(),
					UCatchEffectsComponent::RarityColor(Fish->LastCatch.Rarity),
					1.4f);
			}
			if (AFishVisual* CatchFish = Fish->GetActiveCaughtFish())
			{
				FVector Forward = Char->GetActorForwardVector();
				if (PC)
				{
					Forward = FRotator(0.f, PC->GetControlRotation().Yaw, 0.f).Vector();
				}
				const FVector Place = Char->GetActorLocation() + Forward * 140.f + FVector(0.f, 0.f, 8.f);
				CatchFish->Configure(FName(TEXT("pike")), 100.f);
				CatchFish->SetActorLocation(Place, false, nullptr, ETeleportType::TeleportPhysics);
			}
			AFishVisual* CatchFish = Fish->GetActiveCaughtFish();
			UCatchScreenWidget* CatchUI = Fish->GetCatchScreenWidget();
			UCatchEffectsComponent* Fx = Char->GetCatchEffects();
			const bool bBanner = Fx && Fx->GetBanner().bVisible;
			const bool bCatchUI = CatchUI && CatchUI->IsInViewport()
				&& Fish->GetState() == EFishingState::CatchScreen;
			FVector2D Scr = FVector2D::ZeroVector;
			float Px = 0.f;
			const bool bOnScreen = CatchFish && PC && ProjectActorScreen(PC, CatchFish->GetActorLocation(), Scr, Px);
			bReadyOk = CatchFish && bCatchUI && bBanner && bOnScreen;
			ReadyNote = FString::Printf(TEXT("fish=%d catchUI=%d banner=%d screen=(%.0f,%.0f)"),
				CatchFish ? 1 : 0, bCatchUI ? 1 : 0, bBanner ? 1 : 0, Scr.X, Scr.Y);
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::Escaped:
		{
			ShotName = TEXT("s08_escaped");
			Fish->NetTest_CancelToIdle();
			if (UCatchEffectsComponent* Fx = Char->GetCatchEffects())
			{
				Fx->ClearCatchBanner();
				Fx->ShowCatchBanner(
					NSLOCTEXT("FishingHUD", "FishEscaped", "Fish escaped"),
					FText::GetEmpty(),
					FLinearColor(0.55f, 0.55f, 0.55f),
					3.f);
			}
			UCatchEffectsComponent* Fx = Char->GetCatchEffects();
			bReadyOk = Fx && Fx->GetBanner().bVisible;
			ReadyNote = bReadyOk ? TEXT("escaped banner once") : TEXT("escaped banner missing");
			LogReady(ShotName, bReadyOk, ReadyNote);
			// Extra hold so banner is ~1s old at Fire time (settle already 0.6s + fire).
			break;
		}
		case EStep::HudPromptIdle:
		{
			ShotName = TEXT("s13_hud_prompt_idle");
			Fish->NetTest_CancelToIdle();
			FaceLake(Char, -10.f);
			UFishingHUDWidget* Hud = Fish->GetFightHUDWidget();
			bReadyOk = Hud && Hud->IsInViewport();
			ReadyNote = bReadyOk ? TEXT("idle command bar") : TEXT("fightHUD missing");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::CastPower:
		{
			ShotName = TEXT("s14_cast_power");
			Fish->NetTest_CancelToIdle();
			// Enter charging: press cast without release via charge start time.
			Fish->StartCharge();
			if (Fish->GetState() != EFishingState::Charging)
			{
				UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: StartCharge did not enter Charging (state=%s)"),
					*UEnum::GetValueAsString(Fish->GetState()));
			}
			UFishingHUDWidget* Hud = Fish->GetFightHUDWidget();
			bReadyOk = Hud && Hud->IsInViewport() && Fish->GetState() == EFishingState::Charging;
			ReadyNote = FString::Printf(TEXT("charging=%d power=%.2f"),
				Fish->GetState() == EFishingState::Charging ? 1 : 0, Fish->GetCastPower01());
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::HudCoinGain:
		{
			ShotName = TEXT("s15_hud_coin_gain");
			Fish->NetTest_CancelToIdle();
			UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>();
			UProfileHUDWidget* ProfileHud = nullptr;
			if (Profile)
			{
				ProfileHud = Profile->GetLocalProfileHUD();
			}
			if (ProfileHud)
			{
				ProfileHud->DebugTriggerCoinGain(36);
			}
			bReadyOk = ProfileHud != nullptr;
			ReadyNote = bReadyOk ? TEXT("+36 coin flyout") : TEXT("profileHUD missing");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::FightHudFull:
		{
			ShotName = TEXT("s16_fight_hud_full");
			StageFightScene(Fish, Char, 0.55f, 0.f);
			UFishingHUDWidget* Hud = Fish->GetFightHUDWidget();
			bReadyOk = Fish->GetState() == EFishingState::Fighting && Hud && Hud->IsInViewport();
			ReadyNote = FString::Printf(TEXT("full fightHUD tension=%.2f dist=%.1fm"),
				Fish->FightTension, Fish->GetFightDistanceCm() / 100.f);
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::FightWarning:
		{
			ShotName = TEXT("s17_fight_warning");
			StageFightScene(Fish, Char, 0.95f, 0.f);
			UFishingHUDWidget* Hud = Fish->GetFightHUDWidget();
			bReadyOk = Fish->GetState() == EFishingState::Fighting && Fish->bFightWarning
				&& Hud && Hud->IsInViewport();
			ReadyNote = FString::Printf(TEXT("warning tension=%.2f warn=%d"),
				Fish->FightTension, Fish->bFightWarning ? 1 : 0);
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::UiScale720:
		{
			ShotName = TEXT("s18_ui_scale_720");
			StageFightScene(Fish, Char, 0.6f, 720.f);
			bReadyOk = Fish->GetState() == EFishingState::Fighting;
			ReadyNote = FString::Printf(TEXT("forcedH=720 scale=%.2f"), FPikeUITheme::GetUIScale());
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::UiScale1440:
		{
			ShotName = TEXT("s19_ui_scale_1440");
			StageFightScene(Fish, Char, 0.6f, 1440.f);
			bReadyOk = Fish->GetState() == EFishingState::Fighting;
			ReadyNote = FString::Printf(TEXT("forcedH=1440 scale=%.2f"), FPikeUITheme::GetUIScale());
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::CatchCard:
		case EStep::CatchCardTrophyFull:
		{
			ShotName = (Step == EStep::CatchCardTrophyFull)
				? TEXT("s21_catch_card_trophy_full")
				: TEXT("s20_catch_card");
			FaceLake(Char, -28.f);
			Fish->NetTest_StageLureInFront(StageShotPrivate::LureDistCm, 0.f, /*bAir=*/false);
			Fish->NetTest_ForceBiteNow();
			Fish->NetTest_ForcePikeSpecies();
			Fish->NetTest_ForceStartFight();
			Fish->NetTest_SetStageFightHold(true, 0.5f);
			Fish->NetTest_ForceLandCatch();
			Fish->NetTest_SetStageFightHold(false);
			if (const UFishSpeciesCatalog* Cat = UFishSpeciesCatalog::Get())
			{
				if (const UFishData* Pike = Cat->Find(FName(TEXT("pike"))))
				{
					Fish->LastCatch.SpeciesId = Pike->SpeciesId;
					Fish->LastCatch.SpeciesName = Pike->SpeciesName;
					Fish->LastCatch.LengthCm = 85.f;
					Fish->LastCatch.WeightKg = Pike->WeightCoefficient * FMath::Pow(85.f, 3.f);
					Fish->LastCatch.Rarity = EFishRarity::Common;
					Fish->LastCatch.bFirstOfSpecies = (Step == EStep::CatchCard);
					Fish->LastCatch.bPersonalBest = false;
				}
			}
			if (UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>())
			{
				Profile->Trophies.Reset();
				if (Step == EStep::CatchCardTrophyFull)
				{
					const int32 Cap = 10;
					for (int32 i = 0; i < Cap; ++i)
					{
						FCaughtFish Heavy = Fish->LastCatch;
						Heavy.WeightKg = 40.f + i;
						Profile->Trophies.Add(Heavy);
					}
					Fish->LastCatch.WeightKg = 1.f;
				}
			}
			if (UCatchEffectsComponent* FxClear = Char->GetCatchEffects())
			{
				FxClear->ShowBiteHint(false);
				FxClear->ClearBiteMarker();
				FxClear->ShowCatchBanner(
					NSLOCTEXT("FishingHUD", "CaughtTitle", "CAUGHT!"),
					FText::GetEmpty(),
					UCatchEffectsComponent::RarityColor(Fish->LastCatch.Rarity),
					1.4f);
			}
			if (AFishVisual* CatchFish = Fish->GetActiveCaughtFish())
			{
				FVector Forward = Char->GetActorForwardVector();
				if (PC)
				{
					Forward = FRotator(0.f, PC->GetControlRotation().Yaw, 0.f).Vector();
				}
				// Place fish mid-left so the right-side card does not cover it.
				const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
				const FVector Place = Char->GetActorLocation() + Forward * 150.f - Right * 60.f + FVector(0.f, 0.f, 8.f);
				CatchFish->Configure(FName(TEXT("pike")), 100.f);
				CatchFish->SetActorLocation(Place, false, nullptr, ETeleportType::TeleportPhysics);
			}
			if (UCatchScreenWidget* CatchUI = Fish->GetCatchScreenWidget())
			{
				for (int32 i = 0; i < 12; ++i)
				{
					CatchUI->TickForTest(0.05f);
				}
			}
			{
				AFishVisual* CatchFish = Fish->GetActiveCaughtFish();
				UCatchScreenWidget* CatchUI = Fish->GetCatchScreenWidget();
				const bool bCatchUI = CatchUI && CatchUI->IsInViewport()
					&& Fish->GetState() == EFishingState::CatchScreen
					&& CatchUI->GetCardPhase() == ECatchCardPhase::Open;
				FVector2D Scr = FVector2D::ZeroVector;
				float Px = 0.f;
				const bool bOnScreen = CatchFish && PC && ProjectActorScreen(PC, CatchFish->GetActorLocation(), Scr, Px);
				const bool bTrophyOff = (Step != EStep::CatchCardTrophyFull)
					|| (CatchUI && !CatchUI->IsTrophyRowEnabled());
				bReadyOk = CatchFish && bCatchUI && bOnScreen && bTrophyOff;
				ReadyNote = FString::Printf(TEXT("fish=%d catchUI=%d trophyOff=%d screen=(%.0f,%.0f)"),
					CatchFish ? 1 : 0, bCatchUI ? 1 : 0, bTrophyOff ? 1 : 0, Scr.X, Scr.Y);
				LogReady(ShotName, bReadyOk, ReadyNote);
			}
			break;
		}
		case EStep::LevelUp:
		{
			ShotName = TEXT("s22_level_up");
			Fish->NetTest_CancelToIdle();
			FaceLake(Char, -10.f);
			UProfileHUDWidget* ProfileHud = nullptr;
			if (UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>())
			{
				ProfileHud = Profile->GetLocalProfileHUD();
				if (ProfileHud)
				{
					ProfileHud->DebugShowLevelUp(3);
				}
			}
			bReadyOk = ProfileHud && ProfileHud->IsLevelUpBannerVisible();
			ReadyNote = bReadyOk ? TEXT("level up banner") : TEXT("level up missing");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::RewardToast:
		{
			ShotName = TEXT("s23_reward_toast");
			Fish->NetTest_CancelToIdle();
			FaceLake(Char, -10.f);
			UProfileHUDWidget* ProfileHud = nullptr;
			if (UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>())
			{
				ProfileHud = Profile->GetLocalProfileHUD();
				if (ProfileHud)
				{
					ProfileHud->DebugTriggerCoinGain(36);
					ProfileHud->ShowCatchRewardToast(36, 76);
				}
			}
			bReadyOk = ProfileHud && ProfileHud->IsRewardToastVisible();
			ReadyNote = bReadyOk ? TEXT("reward toast + coin flyout") : TEXT("reward toast missing");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::QuestToast:
		{
			ShotName = TEXT("s24_quest_toast");
			Fish->NetTest_CancelToIdle();
			FaceLake(Char, -10.f);
			UProfileHUDWidget* ProfileHud = nullptr;
			if (UPlayerProfileComponent* Profile = Char->FindComponentByClass<UPlayerProfileComponent>())
			{
				ProfileHud = Profile->GetLocalProfileHUD();
				if (ProfileHud)
				{
					ProfileHud->EnqueueQuestToast(
						NSLOCTEXT("PikeUI", "QuestToastDemo", "Catch 3 pike"), 120, 0);
				}
			}
			bReadyOk = ProfileHud && ProfileHud->GetQuestToastQueueCount() > 0;
			ReadyNote = bReadyOk ? TEXT("quest toast") : TEXT("quest toast missing");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::MenuPages:
		{
			PendingShotName = FString::Printf(TEXT("s09_menu_p%d"), MenuPageIndex + 1);
			StageMenuPage(Fish, Char, ReadyNote, bReadyOk);
			LogReady(*PendingShotName, bReadyOk, ReadyNote);
			PendingReadyNote = ReadyNote;
			bPendingReadyOk = bReadyOk;
			bSetupDone = true;
			BeginPhase(EPhase::Settle);
			return;
		}
		case EStep::ShopLockedCard:
		case EStep::ShopNotEnough:
		case EStep::InventoryEquipped:
		case EStep::MenuScale720:
		case EStep::MenuScale1440:
		{
			ShotName =
				(Step == EStep::ShopLockedCard) ? TEXT("s25_shop_locked_card")
				: (Step == EStep::ShopNotEnough) ? TEXT("s26_shop_not_enough_coins")
				: (Step == EStep::InventoryEquipped) ? TEXT("s27_inventory_equipped")
				: (Step == EStep::MenuScale720) ? TEXT("s28_menu_1280x720")
				: TEXT("s29_menu_2560x1440");
			StageMenuExtra(Fish, Char, ReadyNote, bReadyOk);
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::HandsIdle:
		case EStep::Hands720:
		{
			ShotName = (Step == EStep::Hands720) ? TEXT("s33_hands_720p") : TEXT("s30_hands_idle");
			if (Step == EStep::Hands720)
			{
				FPikeUITheme::SetForcedViewportHeight(720.f);
			}
			Fish->NetTest_CancelToIdle();
			FaceLake(Char, -10.f);
			{
				URodBendComponent* Rod = Char->GetFirstPersonRodBend();
				UStaticMeshComponent* HandR = Rod ? Rod->GetHandMeshR() : nullptr;
				UStaticMeshComponent* HandL = Rod ? Rod->GetHandMeshL() : nullptr;
				const bool bHands =
					HandR && HandR->GetStaticMesh() && !HandR->bHiddenInGame
					&& HandL && HandL->GetStaticMesh() && !HandL->bHiddenInGame;
				const bool bArmsHidden = Char->GetFirstPersonMesh()
					&& Char->GetFirstPersonMesh()->bHiddenInGame
					&& !Char->GetFirstPersonMesh()->IsVisible();
				bReadyOk = Rod && !Rod->IsRodHidden() && bHands && bArmsHidden;
				ReadyNote = FString::Printf(TEXT("hands=%d armsHidden=%d rodHidden=%d"),
					bHands ? 1 : 0, bArmsHidden ? 1 : 0, Rod && Rod->IsRodHidden() ? 1 : 0);
			}
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::HandsFight:
		{
			ShotName = TEXT("s31_hands_fight");
			StageFightScene(Fish, Char, 0.85f, 0.f);
			FaceLake(Char, -16.f);
			{
				URodBendComponent* Rod = Char->GetFirstPersonRodBend();
				if (Rod)
				{
					Rod->SetBendInputs(0.85f, 0.35f, 0.f);
				}
				UStaticMeshComponent* HandR = Rod ? Rod->GetHandMeshR() : nullptr;
				const bool bHands = HandR && HandR->GetStaticMesh() && !HandR->bHiddenInGame;
				bReadyOk = Fish->GetState() == EFishingState::Fighting && bHands;
				ReadyNote = FString::Printf(TEXT("state=%s hands=%d"),
					*UEnum::GetValueAsString(Fish->GetState()), bHands ? 1 : 0);
			}
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::LookDown:
		{
			ShotName = TEXT("s32_look_down");
			Fish->NetTest_CancelToIdle();
			FaceLake(Char, -60.f);
			{
				URodBendComponent* Rod = Char->GetFirstPersonRodBend();
				UStaticMeshComponent* HandR = Rod ? Rod->GetHandMeshR() : nullptr;
				USkeletalMeshComponent* Arms = Char->GetFirstPersonMesh();
				const bool bHands = HandR && HandR->GetStaticMesh() && !HandR->bHiddenInGame
					&& Rod && !Rod->IsRodHidden();
				const bool bArmsHidden = Arms && Arms->bHiddenInGame && !Arms->IsVisible();
				bReadyOk = bHands && bArmsHidden;
				ReadyNote = FString::Printf(TEXT("pitch=-60 hands=%d armsHidden=%d (no Manny arms)"),
					bHands ? 1 : 0, bArmsHidden ? 1 : 0);
			}
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::PauseCard:
		{
			ShotName = TEXT("s34_pause_card");
			Fish->NetTest_CancelToIdle();
			FaceLake(Char, -10.f);
			if (Char->IsPauseCardOpen())
			{
				Char->ClosePauseCard();
			}
			Char->OpenPauseCard();
			bReadyOk = Char->IsPauseCardOpen();
			ReadyNote = bReadyOk
				? TEXT("pause card open (Resume / Main menu / Quit)")
				: TEXT("pause card missing");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::UnderwaterApproach:
		{
			ShotName = TEXT("s35_underwater_approach");
			if (Char->IsPauseCardOpen())
			{
				Char->ClosePauseCard();
			}
			FPikeUnderwaterSettings::SetPersistToDisk(false);
			FPikeUnderwaterSettings::Set(EUnderwaterViewMode::Corner);
			FaceLake(Char, -12.f);
			Fish->NetTest_StageLureInFront(900.f, 0.f, false);
			UUnderwaterViewComponent* UW = Char->GetUnderwaterView();
			ALure* Lure = Fish->GetActiveLure();
			bReadyOk = UW && Lure && Lure->bInWater;
			if (bReadyOk)
			{
				AFishApproachVisual* Approach = UW->EnsureApproachFish(FName(TEXT("pike")), 70.f, Lure->GetActorLocation());
				if (Approach)
				{
					Approach->ForcePhase(EFishApproachPhase::Inspect, 0.4f);
					Approach->Tick(0.016f);
				}
				UW->ForceShowForShot(true);
				for (int32 i = 0; i < 8; ++i)
				{
					UW->TickComponent(0.033f, LEVELTICK_All, nullptr);
				}
				bReadyOk = Approach != nullptr && UW->IsCaptureActive();
			}
			ReadyNote = bReadyOk
				? TEXT("underwater PiP + approach fish near lure")
				: TEXT("underwater approach staging failed");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::UnderwaterBite:
		{
			ShotName = TEXT("s36_underwater_bite");
			FPikeUnderwaterSettings::SetPersistToDisk(false);
			FPikeUnderwaterSettings::Set(EUnderwaterViewMode::Corner);
			FaceLake(Char, -12.f);
			Fish->NetTest_StageLureInFront(900.f, 0.f, false);
			UUnderwaterViewComponent* UW = Char->GetUnderwaterView();
			ALure* Lure = Fish->GetActiveLure();
			bReadyOk = UW && Lure;
			if (bReadyOk)
			{
				AFishApproachVisual* Approach = UW->EnsureApproachFish(FName(TEXT("pike")), 85.f, Lure->GetActorLocation());
				if (Approach)
				{
					Approach->ForcePhase(EFishApproachPhase::Strike, 0.25f);
					Approach->Tick(0.2f);
					Approach->NotifyBiteStart();
					Approach->ForcePhase(EFishApproachPhase::Shake, 0.15f);
					Approach->Tick(0.016f);
				}
				UW->ForceShowForShot(true);
				for (int32 i = 0; i < 8; ++i)
				{
					UW->TickComponent(0.033f, LEVELTICK_All, nullptr);
				}
				bReadyOk = Approach && Approach->GetPhase() == EFishApproachPhase::Shake;
			}
			ReadyNote = bReadyOk
				? TEXT("underwater bite / swallow frame")
				: TEXT("underwater bite staging failed");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::UnderwaterFight:
		{
			ShotName = TEXT("s37_underwater_fight");
			FPikeUnderwaterSettings::SetPersistToDisk(false);
			FPikeUnderwaterSettings::Set(EUnderwaterViewMode::Corner);
			FaceLake(Char, -10.f);
			StageFightScene(Fish, Char, 0.72f, 0.f);
			UUnderwaterViewComponent* UW = Char->GetUnderwaterView();
			ALure* Lure = Fish->GetActiveLure();
			bReadyOk = UW && Lure && Fish->GetState() == EFishingState::Fighting;
			if (bReadyOk)
			{
				AFishApproachVisual* Approach = UW->EnsureApproachFish(FName(TEXT("pike")), 95.f, Lure->GetActorLocation());
				if (Approach)
				{
					Approach->BeginFightHold(Lure->GetActorLocation());
					Approach->SetFightMotion(0.72f, 1.f);
				}
				UW->ForceShowForShot(true);
				for (int32 i = 0; i < 8; ++i)
				{
					UW->TickComponent(0.033f, LEVELTICK_All, nullptr);
				}
				bReadyOk = UW->IsCaptureActive();
			}
			ReadyNote = bReadyOk
				? TEXT("underwater fight PiP open")
				: TEXT("underwater fight staging failed");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::UnderwaterClose:
		{
			ShotName = TEXT("s38_underwater_close");
			FPikeUnderwaterSettings::SetPersistToDisk(false);
			FPikeUnderwaterSettings::Set(EUnderwaterViewMode::Corner);
			FaceLake(Char, -12.f);
			Fish->NetTest_StageLureInFront(900.f, 0.f, false);
			UUnderwaterViewComponent* UW = Char->GetUnderwaterView();
			ALure* Lure = Fish->GetActiveLure();
			bReadyOk = UW && Lure && Lure->bInWater;
			if (bReadyOk)
			{
				AFishApproachVisual* Approach = UW->EnsureApproachFish(FName(TEXT("pike")), 80.f, Lure->GetActorLocation());
				if (Approach)
				{
					// Mouth-on-lure contact: shake phase, fish next to lure.
					Approach->ForcePhase(EFishApproachPhase::Shake, 0.2f);
					Approach->NotifyBiteStart();
					Approach->SetActorLocation(Lure->GetActorLocation() + FVector(8.f, 6.f, -4.f));
					Approach->Tick(0.016f);
				}
				UW->ForceShowForShot(true, /*bCloseFraming=*/true);
				for (int32 i = 0; i < 10; ++i)
				{
					UW->TickComponent(0.033f, LEVELTICK_All, nullptr);
				}
				bReadyOk = Approach != nullptr && UW->IsCaptureActive();
			}
			ReadyNote = bReadyOk
				? TEXT("underwater close-up mouth/lure (~40 cm)")
				: TEXT("underwater close staging failed");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::CastBackswing:
		{
			ShotName = TEXT("s39_cast_backswing");
			if (UUnderwaterViewComponent* UW = Char->GetUnderwaterView())
			{
				UW->ForceShowForShot(false);
			}
			FPikeUnderwaterSettings::Set(EUnderwaterViewMode::Off);
			FaceLake(Char, -8.f);
			Fish->NetTest_CancelToIdle();
			Fish->StartCharge();
			Fish->NetTest_ForceChargeAlpha(1.f);
			URodBendComponent* Rod = Char->GetFirstPersonRodBend();
			URodBendComponent* RodTP = Char->GetThirdPersonRodBend();
			bReadyOk = Rod && Fish->GetState() == EFishingState::Charging;
			if (bReadyOk && Rod)
			{
				Rod->ViewBobScale = 0.f;
				Rod->SnapCastCharge(1.f);
				if (RodTP)
				{
					RodTP->SnapCastCharge(1.f);
				}
				bReadyOk = Rod->GetCastPoseRotationOffset().Pitch > 20.f
					&& Rod->GetCastPoseLocationOffset().X < -6.f;
			}
			ReadyNote = bReadyOk
				? FString::Printf(TEXT("full backswing pitch=%.1f backX=%.1f"),
					Rod ? Rod->GetCastPoseRotationOffset().Pitch : 0.f,
					Rod ? Rod->GetCastPoseLocationOffset().X : 0.f)
				: FString::Printf(TEXT("cast backswing staging failed state=%d pitch=%.1f backX=%.1f"),
					static_cast<int32>(Fish->GetState()),
					Rod ? Rod->GetCastPoseRotationOffset().Pitch : 0.f,
					Rod ? Rod->GetCastPoseLocationOffset().X : 0.f);
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		case EStep::CastWhip:
		{
			ShotName = TEXT("s40_cast_whip");
			FaceLake(Char, -8.f);
			Fish->NetTest_CancelToIdle();
			Fish->StartCharge();
			Fish->NetTest_ForceChargeAlpha(1.f);
			URodBendComponent* Rod = Char->GetFirstPersonRodBend();
			if (Rod)
			{
				Rod->ViewBobScale = 0.f;
				Rod->SnapCastCharge(1.f);
			}
			Fish->ReleaseCast();
			// Drive whip frames (~0.1 s after release).
			if (Rod)
			{
				Rod->TriggerCastWhip(1.f);
				for (int32 i = 0; i < 8; ++i)
				{
					Rod->TickComponent(0.016f, LEVELTICK_All, nullptr);
				}
			}
			if (ALure* BlendLure = Fish->GetActiveLure())
			{
				if (Rod)
				{
					BlendLure->BeginCosmeticTipBlend(Rod->GetTipWorldLocation());
				}
			}
			ALure* Lure = Fish->GetActiveLure();
			bReadyOk = Rod && Rod->GetCastPoseRotationOffset().Pitch < -6.f && Lure != nullptr;
			ReadyNote = bReadyOk
				? FString::Printf(TEXT("whip pitch=%.1f lure=%d"),
					Rod->GetCastPoseRotationOffset().Pitch, Lure ? 1 : 0)
				: TEXT("cast whip staging failed");
			LogReady(ShotName, bReadyOk, ReadyNote);
			break;
		}
		default:
			ReadyNote = TEXT("unknown step");
			bReadyOk = false;
			break;
		}

		PendingShotName = ShotName;
		PendingReadyNote = ReadyNote;
		bPendingReadyOk = bReadyOk;
		bSetupDone = true;
		BeginPhase(EPhase::Settle);
		break;
	}

	case EPhase::Settle:
	{
		// Keep fight hold / bend pinned while settling.
		if (Step == EStep::FightTaut || Step == EStep::TensionLow || Step == EStep::TensionHigh
			|| Step == EStep::FishJump || Step == EStep::FightHudFull || Step == EStep::FightWarning
			|| Step == EStep::UiScale720 || Step == EStep::UiScale1440
			|| Step == EStep::HandsFight)
		{
			const float Tension =
				(Step == EStep::TensionLow) ? 0.35f
				: (Step == EStep::TensionHigh || Step == EStep::FightWarning) ? 0.95f
				: (Step == EStep::FishJump) ? 0.7f
				: (Step == EStep::FightHudFull) ? 0.55f
				: 0.85f;
			Fish->NetTest_SetStageFightHold(true, Tension);
			if (URodBendComponent* Rod = Char->GetFirstPersonRodBend())
			{
				Rod->SetBendInputs(Tension, 0.35f, 0.f);
			}
		}
		if (Step == EStep::CastPower)
		{
			// Keep charging while settling so power bar stays up.
			if (Fish->GetState() != EFishingState::Charging)
			{
				Fish->StartCharge();
			}
		}
		if (Step == EStep::CastBackswing)
		{
			if (Fish->GetState() != EFishingState::Charging)
			{
				Fish->StartCharge();
			}
			Fish->NetTest_ForceChargeAlpha(1.f);
			if (URodBendComponent* Rod = Char->GetFirstPersonRodBend())
			{
				Rod->ViewBobScale = 0.f;
				Rod->SnapCastCharge(1.f);
			}
			if (URodBendComponent* RodTP = Char->GetThirdPersonRodBend())
			{
				RodTP->SnapCastCharge(1.f);
			}
		}
		// Escaped banner shot after ~1s of visibility.
		const float MinSettle = (Step == EStep::Escaped) ? 1.0f : 0.6f;
		const int32 MinFrames = (Step == EStep::Escaped) ? 30 : 20;
		if (FramesInPhase >= MinFrames && (Now - StepStart) >= MinSettle)
		{
			// Re-check tip drop after bend spring has settled (component-local -Z, not world Z —
			// world Z also includes aim pitch and falsely spikes when looking down at the lake).
			if (Step == EStep::FightTaut || Step == EStep::TensionLow || Step == EStep::TensionHigh)
			{
				float TipDropCm = 0.f;
				if (URodBendComponent* Rod = Char->GetFirstPersonRodBend())
				{
					const FVector LocalTip = Rod->GetComponentTransform().InverseTransformPosition(
						Rod->GetTipWorldLocation());
					TipDropCm = -LocalTip.Z;
				}
				const float Tension =
					(Step == EStep::TensionLow) ? 0.35f
					: (Step == EStep::TensionHigh) ? 0.95f
					: 0.85f;
				const float MinDrop = (Tension < 0.5f) ? 2.f : 8.f;
				const float MaxDrop = (Tension < 0.5f) ? 20.f : 32.f;
				const bool bHud = Fish->GetFightHUDWidget() && Fish->GetFightHUDWidget()->IsInViewport();
				const bool bDropOk = TipDropCm >= MinDrop && TipDropCm <= MaxDrop;
				if (UFishingLineComponent* Line = Char->GetFishingLineComponent())
				{
					Line->TickComponent(0.016f, LEVELTICK_All, nullptr);
				}
				bPendingReadyOk = Fish->GetState() == EFishingState::Fighting && bHud && bDropOk;
				PendingReadyNote = FString::Printf(
					TEXT("state=%s tipDropCm=%.1f (want %.0f-%.0f) fightHUD=%d lineVis=%d (settled)"),
					*UEnum::GetValueAsString(Fish->GetState()), TipDropCm, MinDrop, MaxDrop, bHud ? 1 : 0,
					(Char->GetFishingLineComponent() && Char->GetFishingLineComponent()->IsLineVisible()) ? 1 : 0);
				LogReady(*PendingShotName, bPendingReadyOk, PendingReadyNote);
			}
			BeginPhase(EPhase::Fire);
		}
		break;
	}

	case EPhase::Fire:
		TakeShot(World, *PendingShotName);
		BeginPhase(EPhase::WaitCapture);
		break;

	case EPhase::WaitCapture:
		if (!FScreenshotRequest::IsScreenshotRequested())
		{
			BeginPhase(EPhase::WaitExtra);
		}
		else if ((Now - StepStart) > 8.0)
		{
			UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: WARNING screenshot timeout %s"), *PendingShotName);
			BeginPhase(EPhase::WaitExtra);
		}
		break;

	case EPhase::WaitExtra:
		if (FramesInPhase >= 3)
		{
			AdvanceAfterShot(Fish, Char, Now);
		}
		break;
	}
}

void PikeRegisterStageShotCVar()
{
	// CVar is constructed statically; mode 1 ticks from FishingComponent, mode 2 from MainMenuPC.
}

FStageShotTool& PikeGetStageShotTool()
{
	return GStageShots;
}

void PikeTryStartStageShots(UFishingComponent* Fish)
{
	// Root cause of "pike.shots 2 produces nothing": this entry point only accepts mode 1,
	// and it is only called from UFishingComponent (absent on Lvl_MainMenu). Mode 2 uses
	// PikeTryStartMenuStageShots from AMainMenuPlayerController instead.
	if (CVarPikeShots.GetValueOnGameThread() != 1)
	{
		return;
	}
	if (!GStageShots.bActive && Fish && Fish->GetOwner() && Fish->GetOwner()->HasAuthority())
	{
		GStageShots.Reset();
		GStageShots.bActive = true;
		GStageShots.StepStart = Fish->GetWorld() ? Fish->GetWorld()->GetTimeSeconds() : 0.0;
		IFileManager::Get().MakeDirectory(*StageShotsDir(), true);
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: starting staged screenshots (mode 1)"));
	}
}

// ---------------------------------------------------------------------------
// pike.shots 2 — main menu
// ---------------------------------------------------------------------------

void FMenuStageShotTool::Reset()
{
	Step = EStep::Boot;
	Phase = EPhase::Cleanup;
	StepStart = 0.0;
	FramesInPhase = 0;
	bActive = false;
	bSetupDone = false;
	Records.Reset();
	LastShotPath.Reset();
	PendingShotName.Reset();
	PendingReadyNote.Reset();
	bPendingReadyOk = false;
	PrevViewportSize = FVector2D::ZeroVector;
	bResizedForWide = false;
	FPikeUITheme::SetForcedViewportHeight(0.f);
}

void FMenuStageShotTool::RestoreViewportSize()
{
	FPikeUITheme::SetForcedViewportHeight(0.f);
	if (!bResizedForWide || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	if (TSharedPtr<SWindow> Win = GEngine->GameViewport->GetWindow())
	{
		if (PrevViewportSize.X > 1.f && PrevViewportSize.Y > 1.f)
		{
			Win->Resize(PrevViewportSize);
		}
	}
	bResizedForWide = false;
}

void FMenuStageShotTool::LogReady(const TCHAR* Scene, bool bOk, const FString& Detail)
{
	if (bOk)
	{
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: ready %s %s"), Scene, *Detail);
	}
	else
	{
		UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: WARNING %s %s"), Scene, *Detail);
	}
}

void FMenuStageShotTool::CollectMenuUiNotes(UMainMenuWidget* Menu, FString& OutNote, bool& bWarn) const
{
	OutNote.Reset();
	bWarn = false;
	FPikeUITheme::BeginPaintStatsFrame();
	FPikeUITheme::ReportFontSizePx(FPikeUITheme::Scaled(FPikeUITheme::SecondaryPx));

	float VW = 1280.f;
	float VH = 720.f;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size = FVector2D::ZeroVector;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 1.f)
		{
			VW = Size.X;
			VH = Size.Y;
		}
	}

	const int32 Buttons = Menu ? Menu->GetSelectableCount() : 0;
	FString Warn;
	if (!FPikeUITheme::CheckPaintStatsAgainstViewport(VW, VH, Warn))
	{
		bWarn = true;
		OutNote = FString::Printf(TEXT("%s buttons=%d"), *Warn, Buttons);
	}
	else
	{
		float MinFont = 0.f;
		TArray<FBox2D> Bounds;
		FPikeUITheme::GetPaintStats(Bounds, MinFont);
		OutNote = FString::Printf(TEXT("uiOK bounds=%d minFont=%.1f buttons=%d"), Bounds.Num(), MinFont, Buttons);
	}
}

void FMenuStageShotTool::AppendRecord(const TCHAR* Name, bool bOk, const FString& Note, UMainMenuWidget* Menu)
{
	FStageShotTool::FShotRecord Rec;
	Rec.Name = Name;
	Rec.bReadyOk = bOk;
	Rec.ReadyNote = Note;
	const FString Path = StageShotsDir() / FString::Printf(TEXT("%s.png"), Name);
	if (IFileManager::Get().FileExists(*Path))
	{
		Rec.FileBytes = IFileManager::Get().FileSize(*Path);
		if (!LastShotPath.IsEmpty())
		{
			Rec.DiffPct = PikeGetStageShotTool().ComputePngDiffPct(LastShotPath, Path);
			Rec.bIdenticalWarn = Rec.DiffPct >= 0.f && Rec.DiffPct < 0.05f;
		}
		LastShotPath = Path;
	}
	FString UiNote;
	bool bUiWarn = false;
	CollectMenuUiNotes(Menu, UiNote, bUiWarn);
	Rec.UiNote = UiNote;
	Rec.bUiWarn = bUiWarn;
	if (bUiWarn)
	{
		UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: WARNING ui %s %s"), Name, *UiNote);
	}
	Records.Add(Rec);
}

void FMenuStageShotTool::WriteReportFile() const
{
	const FString Path = StageShotsDir() / TEXT("report.txt");
	FString Out;
	Out += TEXT("Pike Hunter menu stage shots report (pike.shots 2)\n");
	Out += FString::Printf(TEXT("shots=%d\n"), Records.Num());
	for (const FStageShotTool::FShotRecord& Rec : Records)
	{
		Out += FString::Printf(
			TEXT("%s ready=%s bytes=%lld diffPct=%.3f%s%s note=%s ui=%s\n"),
			*Rec.Name,
			Rec.bReadyOk ? TEXT("ok") : TEXT("WARN"),
			static_cast<long long>(Rec.FileBytes),
			Rec.DiffPct,
			Rec.bIdenticalWarn ? TEXT(" IDENTICAL") : TEXT(""),
			Rec.bUiWarn ? TEXT(" WARNING") : TEXT(""),
			*Rec.ReadyNote,
			*Rec.UiNote);
	}
	FFileHelper::SaveStringToFile(Out, *Path);
	UE_LOG(LogPikeShots, Log, TEXT("ShotTool: wrote %s"), *Path);
}

bool FMenuStageShotTool::TakeShot(UWorld* World, const TCHAR* Name)
{
	if (!World || !GEngine)
	{
		return false;
	}
	const FString Dir = StageShotsDir();
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString AbsPath = Dir / FString::Printf(TEXT("%s.png"), Name);
	if (UGameViewportClient* VPC = GEngine->GameViewport)
	{
		VPC->bDisableWorldRendering = false;
	}
	FScreenshotRequest::RequestScreenshot(AbsPath, /*bInShowUI=*/true, /*bAddFilenameSuffix=*/false);
	UE_LOG(LogPikeShots, Log, TEXT("ShotTool: requested %s (showUI=1)"), *AbsPath);
	return true;
}

bool FMenuStageShotTool::AdvanceAfterShot(double Now)
{
	auto Go = [&](EStep Next)
	{
		Step = Next;
		Phase = EPhase::Cleanup;
		StepStart = Now;
		FramesInPhase = 0;
		bSetupDone = false;
		PendingShotName.Reset();
		if (Next != EStep::M10_MainWide && Next != EStep::M11_Main1080)
		{
			RestoreViewportSize();
		}
	};

	switch (Step)
	{
	case EStep::M01_Main: Go(EStep::M02_Continue); break;
	case EStep::M02_Continue: Go(EStep::M03_Settings); break;
	case EStep::M03_Settings: Go(EStep::M04_Multiplayer); break;
	case EStep::M04_Multiplayer: Go(EStep::M05_HostForm); break;
	case EStep::M05_HostForm: Go(EStep::M06_RoomList); break;
	case EStep::M06_RoomList: Go(EStep::M07_LobbyHost); break;
	case EStep::M07_LobbyHost: Go(EStep::M08_LobbyReady); break;
	case EStep::M08_LobbyReady: Go(EStep::M09_LobbyClient); break;
	case EStep::M09_LobbyClient: Go(EStep::M10_MainWide); break;
	case EStep::M10_MainWide: Go(EStep::M11_Main1080); break;
	case EStep::M11_Main1080: Go(EStep::WriteReport); break;
	default: Go(EStep::WriteReport); break;
	}
	return true;
}

void FMenuStageShotTool::StageScene(AMainMenuPlayerController* PC, UMainMenuWidget* Menu, FString& OutNote, bool& bOutOk)
{
	bOutOk = false;
	OutNote.Reset();
	if (!PC || !Menu)
	{
		OutNote = TEXT("no PC/menu");
		return;
	}

	Menu->ClearShotStaging();

	auto MakeSlot = [](const TCHAR* Name, int32 Level, bool bReady, bool bHost, bool bOcc) -> FLobbySlot
	{
		FLobbySlot S;
		S.PlayerName = Name;
		S.Level = Level;
		S.bReady = bReady;
		S.bHost = bHost;
		S.bOccupied = bOcc;
		return S;
	};

	switch (Step)
	{
	case EStep::M01_Main:
		Menu->ForceSimulatedSave(false);
		Menu->ShowMain();
		bOutOk = Menu->GetSelectableCount() == 4;
		OutNote = FString::Printf(TEXT("no-save Play buttons=%d"), Menu->GetSelectableCount());
		break;
	case EStep::M02_Continue:
		Menu->ForceSimulatedSave(true, 4, 1250, FName(TEXT("lake_01")));
		Menu->ShowMain();
		bOutOk = Menu->GetSelectableCount() == 4;
		OutNote = FString::Printf(TEXT("save Lv4 Continue buttons=%d"), Menu->GetSelectableCount());
		break;
	case EStep::M03_Settings:
		Menu->ForceSimulatedSave(false);
		Menu->ForceScreen(EMainMenuScreen::Settings);
		bOutOk = true;
		OutNote = TEXT("settings");
		break;
	case EStep::M04_Multiplayer:
		Menu->ForceScreen(EMainMenuScreen::Multiplayer);
		bOutOk = true;
		OutNote = TEXT("multiplayer");
		break;
	case EStep::M05_HostForm:
		// Level 1 → Misty/Deep locked (one+ locked lake cards).
		Menu->ForceSimulatedSave(true, 1, 50, FName(TEXT("lake_01")));
		Menu->ForceScreen(EMainMenuScreen::HostForm);
		bOutOk = true;
		OutNote = TEXT("host form lakes locked");
		break;
	case EStep::M06_RoomList:
	{
		TArray<FPikeSessionInfo> Sessions;
		{
			FPikeSessionInfo Full;
			Full.SessionId = TEXT("s1");
			Full.RoomName = TEXT("Crowded Dock");
			Full.HostName = TEXT("HostA");
			Full.LakeId = TEXT("lake_01");
			Full.CurPlayers = 4;
			Full.MaxPlayers = 4;
			Full.PingMs = 30;
			Full.bVersionOk = true;
			Sessions.Add(Full);
		}
		{
			FPikeSessionInfo Bad;
			Bad.SessionId = TEXT("s2");
			Bad.RoomName = TEXT("Old Build");
			Bad.HostName = TEXT("HostB");
			Bad.LakeId = TEXT("lake_02");
			Bad.CurPlayers = 1;
			Bad.MaxPlayers = 4;
			Bad.PingMs = 40;
			Bad.bVersionOk = false;
			Sessions.Add(Bad);
		}
		{
			FPikeSessionInfo Ok;
			Ok.SessionId = TEXT("s3");
			Ok.RoomName = TEXT("Quiet Bay");
			Ok.HostName = TEXT("HostC");
			Ok.LakeId = TEXT("lake_01");
			Ok.CurPlayers = 2;
			Ok.MaxPlayers = 4;
			Ok.PingMs = 25;
			Ok.bVersionOk = true;
			Sessions.Add(Ok);
		}
		Menu->ForceFakeSessions(Sessions);
		bOutOk = Sessions.Num() == 3;
		OutNote = TEXT("3 fake rooms (Full / Version mismatch / ok)");
		break;
	}
	case EStep::M07_LobbyHost:
	{
		TArray<FLobbySlot> Slots;
		Slots.Add(MakeSlot(TEXT("You"), 4, true, true, true));
		Slots.Add(MakeSlot(TEXT("ReadyFriend"), 3, true, false, true));
		Slots.Add(MakeSlot(TEXT("Waiting"), 2, false, false, true));
		Slots.Add(MakeSlot(TEXT(""), 1, false, false, false));
		Menu->ForceLobbySlots(Slots, /*bLocalHost=*/true, TEXT("Nordic Room"), FName(TEXT("lake_01")));
		bOutOk = true;
		OutNote = TEXT("lobby host Start disabled (1 not ready)");
		break;
	}
	case EStep::M08_LobbyReady:
	{
		TArray<FLobbySlot> Slots;
		Slots.Add(MakeSlot(TEXT("You"), 4, true, true, true));
		Slots.Add(MakeSlot(TEXT("ReadyFriend"), 3, true, false, true));
		Slots.Add(MakeSlot(TEXT("AlsoReady"), 2, true, false, true));
		Slots.Add(MakeSlot(TEXT(""), 1, false, false, false));
		Menu->ForceLobbySlots(Slots, /*bLocalHost=*/true, TEXT("Nordic Room"), FName(TEXT("lake_01")));
		bOutOk = true;
		OutNote = TEXT("lobby host Start enabled (all ready)");
		break;
	}
	case EStep::M09_LobbyClient:
	{
		TArray<FLobbySlot> Slots;
		Slots.Add(MakeSlot(TEXT("Host"), 5, true, true, true));
		Slots.Add(MakeSlot(TEXT("You"), 3, false, false, true));
		Slots.Add(MakeSlot(TEXT("Other"), 2, true, false, true));
		Slots.Add(MakeSlot(TEXT(""), 1, false, false, false));
		Menu->ForceLobbySlots(Slots, /*bLocalHost=*/false, TEXT("Nordic Room"), FName(TEXT("lake_01")));
		bOutOk = true;
		OutNote = TEXT("lobby client Ready");
		break;
	}
	case EStep::M10_MainWide:
	{
		Menu->ForceSimulatedSave(false);
		Menu->ShowMain();
		if (GEngine && GEngine->GameViewport)
		{
			if (TSharedPtr<SWindow> Win = GEngine->GameViewport->GetWindow())
			{
				if (!bResizedForWide)
				{
					FVector2D Cur = FVector2D::ZeroVector;
					GEngine->GameViewport->GetViewportSize(Cur);
					PrevViewportSize = Cur.X > 1.f ? Cur : FVector2D(1280.f, 720.f);
					Win->Resize(FVector2D(1600.f, 900.f));
					bResizedForWide = true;
				}
			}
		}
		// Advance camera sway to a different pose than early shots (no full Tick re-entry).
		for (int32 i = 0; i < 24; ++i)
		{
			PC->AdvanceMenuCameraSway(0.5f);
		}
		bOutOk = true;
		OutNote = TEXT("1600x900 main + sway");
		break;
	}
	case EStep::M11_Main1080:
	{
		Menu->ForceSimulatedSave(false);
		Menu->ShowMain();
		if (GEngine && GEngine->GameViewport)
		{
			if (TSharedPtr<SWindow> Win = GEngine->GameViewport->GetWindow())
			{
				FVector2D Cur = FVector2D::ZeroVector;
				GEngine->GameViewport->GetViewportSize(Cur);
				if (!bResizedForWide)
				{
					PrevViewportSize = Cur.X > 1.f ? Cur : FVector2D(1280.f, 720.f);
					bResizedForWide = true;
				}
				Win->Resize(FVector2D(1920.f, 1080.f));
				FPikeUITheme::SetForcedViewportHeight(1080.f);
			}
		}
		bOutOk = true;
		OutNote = TEXT("1920x1080 main DPI check");
		break;
	}
	default:
		OutNote = TEXT("unknown menu step");
		break;
	}
}

void FMenuStageShotTool::Tick(AMainMenuPlayerController* PC)
{
	if (!bActive || !PC)
	{
		return;
	}

	UWorld* World = PC->GetWorld();
	UMainMenuWidget* Menu = PC->GetMenuWidget();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	++FramesInPhase;

	auto BeginPhase = [&](EPhase Next)
	{
		Phase = Next;
		StepStart = Now;
		FramesInPhase = 0;
	};

	if (Step == EStep::Boot)
	{
		if (!Menu)
		{
			return;
		}
		Step = EStep::M01_Main;
		Phase = EPhase::Cleanup;
		StepStart = Now;
		FramesInPhase = 0;
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: boot → m01_main"));
		return;
	}

	if (Step == EStep::WriteReport)
	{
		RestoreViewportSize();
		WriteReportFile();
		Step = EStep::Done;
		return;
	}

	if (Step == EStep::Done)
	{
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: DONE"));
		bActive = false;
		FPlatformMisc::RequestExit(false);
		return;
	}

	if (!Menu)
	{
		return;
	}

	switch (Phase)
	{
	case EPhase::Cleanup:
		BeginPhase(EPhase::WaitCleanup);
		break;

	case EPhase::WaitCleanup:
		if (FramesInPhase >= 6 && (Now - StepStart) >= 0.3)
		{
			BeginPhase(EPhase::Setup);
		}
		break;

	case EPhase::Setup:
	{
		static const TCHAR* Names[] = {
			TEXT("m01_main"), TEXT("m02_main_continue"), TEXT("m03_settings"), TEXT("m04_multiplayer"),
			TEXT("m05_host_form"), TEXT("m06_room_list"), TEXT("m07_lobby_host"), TEXT("m08_lobby_ready"),
			TEXT("m09_lobby_client"), TEXT("m10_main_wide"), TEXT("m11_main_1080")
		};
		const int32 Idx = static_cast<int32>(Step) - static_cast<int32>(EStep::M01_Main);
		PendingShotName = (Idx >= 0 && Idx < 11) ? Names[Idx] : TEXT("m_unknown");
		StageScene(PC, Menu, PendingReadyNote, bPendingReadyOk);
		LogReady(*PendingShotName, bPendingReadyOk, PendingReadyNote);
		bSetupDone = true;
		BeginPhase(EPhase::Settle);
		break;
	}

	case EPhase::Settle:
		// ≥ 20 frames so Slate layout and camera settle (same pattern as mode 1).
		if (FramesInPhase >= 20 && (Now - StepStart) >= 0.35)
		{
			BeginPhase(EPhase::Fire);
		}
		break;

	case EPhase::Fire:
		TakeShot(World, *PendingShotName);
		BeginPhase(EPhase::WaitCapture);
		break;

	case EPhase::WaitCapture:
		if (!FScreenshotRequest::IsScreenshotRequested())
		{
			BeginPhase(EPhase::WaitExtra);
		}
		else if ((Now - StepStart) > 8.0)
		{
			UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: WARNING screenshot timeout %s"), *PendingShotName);
			BeginPhase(EPhase::WaitExtra);
		}
		break;

	case EPhase::WaitExtra:
		if (FramesInPhase >= 3)
		{
			AppendRecord(*PendingShotName, bPendingReadyOk, PendingReadyNote, Menu);
			AdvanceAfterShot(Now);
		}
		break;
	}
}

FMenuStageShotTool& PikeGetMenuStageShotTool()
{
	return GMenuStageShots;
}

void PikeTryStartMenuStageShots(AMainMenuPlayerController* PC)
{
	if (CVarPikeShots.GetValueOnGameThread() != 2)
	{
		return;
	}
	if (!GMenuStageShots.bActive && PC && PC->IsLocalController())
	{
		GMenuStageShots.Reset();
		GMenuStageShots.bActive = true;
		GMenuStageShots.StepStart = PC->GetWorld() ? PC->GetWorld()->GetTimeSeconds() : 0.0;
		IFileManager::Get().MakeDirectory(*StageShotsDir(), true);
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: starting menu staged screenshots (mode 2)"));
	}
}

void PikeTickMenuStageShots(AMainMenuPlayerController* PC, float /*DeltaTime*/)
{
	PikeTryStartMenuStageShots(PC);
	if (GMenuStageShots.bActive)
	{
		GMenuStageShots.Tick(PC);
	}
}

// ---------------------------------------------------------------------------
// pike.shots 3 — world close-ups (rocks, shore, dock, forest, water)
// ---------------------------------------------------------------------------

namespace WorldShotPrivate
{
	static const TCHAR* RockKeys[3] = {
		TEXT("SM_Granite_Rock"),
		TEXT("SM_Mossy_Rock_Formation"),
		TEXT("SM_Nordic_Forest_Cluster_Rock_Small")
	};

	static const TCHAR* ShotNames720[] = {
		TEXT("w01_rock_close_a"), TEXT("w01_rock_close_b"), TEXT("w01_rock_close_c"),
		TEXT("w02_shore_ring"), TEXT("w03_dock_close"), TEXT("w04_wide_lake"),
		TEXT("w05_forest_edge"), TEXT("w06_water_close")
	};

	static const TCHAR* ShotNames1080[] = {
		TEXT("w01_rock_close_a_1080"), TEXT("w01_rock_close_b_1080"), TEXT("w01_rock_close_c_1080"),
		TEXT("w02_shore_ring_1080"), TEXT("w03_dock_close_1080"), TEXT("w04_wide_lake_1080"),
		TEXT("w05_forest_edge_1080"), TEXT("w06_water_close_1080")
	};

	static bool IsRockMeshName(const FString& MeshName, int32& OutKeyIdx)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			if (MeshName.Contains(RockKeys[i]))
			{
				OutKeyIdx = i;
				return true;
			}
		}
		// Broader fallback for renamed real-rock assets.
		if (MeshName.Contains(TEXT("SM_")) && MeshName.Contains(TEXT("Rock")))
		{
			OutKeyIdx = -1;
			return true;
		}
		return false;
	}

	static bool IsTreeMeshName(const FString& MeshName)
	{
		return MeshName.Contains(TEXT("Spruce"), ESearchCase::IgnoreCase)
			|| MeshName.Contains(TEXT("Tree"), ESearchCase::IgnoreCase)
			|| MeshName.Contains(TEXT("Pine"), ESearchCase::IgnoreCase);
	}
}

void FWorldStageShotTool::Reset()
{
	Step = EStep::Boot;
	Phase = EPhase::Cleanup;
	StepStart = 0.0;
	FramesInPhase = 0;
	bActive = false;
	bSetupDone = false;
	Records.Reset();
	LastShotPath.Reset();
	PendingShotName.Reset();
	PendingReadyNote.Reset();
	bPendingReadyOk = false;
	PrevViewportSize = FVector2D::ZeroVector;
	bResizedFor1080 = false;
	if (ACameraActor* Cam = ShotCamera.Get())
	{
		Cam->Destroy();
	}
	ShotCamera.Reset();
	PlayerStartLoc = FVector::ZeroVector;
	for (int32 i = 0; i < 3; ++i)
	{
		Rocks[i] = FRockPick();
	}
	MaterialErrors = MaterialWarnings = ShaderErrors = ShaderWarnings = InstancedUsageWarns = 0;
	FPikeUITheme::SetForcedViewportHeight(0.f);
}

void FWorldStageShotTool::RestoreViewportSize()
{
	if (!bResizedFor1080)
	{
		return;
	}
	if (GEngine && GEngine->GameViewport)
	{
		if (TSharedPtr<SWindow> Win = GEngine->GameViewport->GetWindow())
		{
			const FVector2D Size = PrevViewportSize.X > 1.f ? PrevViewportSize : FVector2D(1280.f, 720.f);
			Win->Resize(Size);
		}
	}
	FPikeUITheme::SetForcedViewportHeight(0.f);
	bResizedFor1080 = false;
}

void FWorldStageShotTool::LogReady(const TCHAR* Scene, bool bOk, const FString& Detail)
{
	if (bOk)
	{
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: ready ok %s %s"), Scene, *Detail);
	}
	else
	{
		UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: ready WARN %s %s"), Scene, *Detail);
	}
}

void FWorldStageShotTool::AppendRecord(const TCHAR* Name, bool bOk, const FString& Note)
{
	FStageShotTool::FShotRecord Rec;
	Rec.Name = Name;
	Rec.bReadyOk = bOk;
	Rec.ReadyNote = Note;
	const FString Path = StageShotsDir() / FString::Printf(TEXT("%s.png"), Name);
	if (IFileManager::Get().FileExists(*Path))
	{
		Rec.FileBytes = IFileManager::Get().FileSize(*Path);
		if (!LastShotPath.IsEmpty())
		{
			Rec.DiffPct = PikeGetStageShotTool().ComputePngDiffPct(LastShotPath, Path);
			Rec.bIdenticalWarn = Rec.DiffPct >= 0.f && Rec.DiffPct < 0.15f;
		}
		LastShotPath = Path;
	}
	Records.Add(Rec);
}

void FWorldStageShotTool::WriteReportFile() const
{
	const FString Path = StageShotsDir() / TEXT("report.txt");
	FString Out;
	Out += TEXT("Pike Hunter world stage shots report (pike.shots 3)\n");
	Out += FString::Printf(TEXT("shots=%d\n"), Records.Num());
	Out += FString::Printf(
		TEXT("materials errors=%d warnings=%d shaders errors=%d warnings=%d instancedUsageWarns=%d\n"),
		MaterialErrors, MaterialWarnings, ShaderErrors, ShaderWarnings, InstancedUsageWarns);
	for (const FStageShotTool::FShotRecord& Rec : Records)
	{
		Out += FString::Printf(
			TEXT("%s ready=%s bytes=%lld note=%s\n"),
			*Rec.Name,
			Rec.bReadyOk ? TEXT("ok") : TEXT("WARN"),
			static_cast<long long>(Rec.FileBytes),
			*Rec.ReadyNote);
	}
	FFileHelper::SaveStringToFile(Out, *Path);
	UE_LOG(LogPikeShots, Log, TEXT("ShotTool: wrote %s"), *Path);
	UE_LOG(LogPikeShots, Log,
		TEXT("ShotTool: rock materials errors=%d warnings=%d shaders errors=%d warnings=%d instancedUsage=%d"),
		MaterialErrors, MaterialWarnings, ShaderErrors, ShaderWarnings, InstancedUsageWarns);
}

bool FWorldStageShotTool::TakeShot(UWorld* World, const TCHAR* Name)
{
	if (!World || !GEngine)
	{
		return false;
	}
	const FString Dir = StageShotsDir();
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString AbsPath = Dir / FString::Printf(TEXT("%s.png"), Name);
	if (UGameViewportClient* VPC = GEngine->GameViewport)
	{
		VPC->bDisableWorldRendering = false;
	}
	// World close-ups: no HUD chrome.
	FScreenshotRequest::RequestScreenshot(AbsPath, /*bInShowUI=*/false, /*bAddFilenameSuffix=*/false);
	UE_LOG(LogPikeShots, Log, TEXT("ShotTool: requested %s (showUI=0)"), *AbsPath);
	return true;
}

void FWorldStageShotTool::EnsureCamera(UWorld* World)
{
	if (!World)
	{
		return;
	}
	if (ShotCamera.IsValid())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACameraActor* Cam = World->SpawnActor<ACameraActor>(
		ACameraActor::StaticClass(),
		PlayerStartLoc + FVector(0.f, 0.f, 170.f),
		FRotator(-10.f, 90.f, 0.f),
		Params);
	if (Cam)
	{
		Cam->Tags.Add(FName(TEXT("WorldShotCamera")));
		ShotCamera = Cam;
	}
}

FVector FWorldStageShotTool::SnapGroundZ(UWorld* World, FVector Loc, float FallbackZ) const
{
	if (!World)
	{
		Loc.Z = FallbackZ;
		return Loc;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WorldShotGround), true);
	if (World->LineTraceSingleByChannel(
		Hit,
		Loc + FVector(0.f, 0.f, 2000.f),
		Loc + FVector(0.f, 0.f, -5000.f),
		ECC_Visibility,
		Params))
	{
		Loc.Z = Hit.ImpactPoint.Z;
	}
	else
	{
		Loc.Z = FallbackZ;
	}
	return Loc;
}

void FWorldStageShotTool::PlaceCameraLookAt(
	UWorld* World, APlayerController* PC, const FVector& LookAt, const FVector& CamLoc)
{
	EnsureCamera(World);
	ACameraActor* Cam = ShotCamera.Get();
	if (!Cam || !PC)
	{
		return;
	}
	const FVector Dir = (LookAt - CamLoc).GetSafeNormal();
	FRotator Rot = Dir.Rotation();
	Rot.Roll = 0.f;
	Cam->SetActorLocationAndRotation(CamLoc, Rot);
	if (UCameraComponent* Comp = Cam->GetCameraComponent())
	{
		Comp->SetWorldLocationAndRotation(CamLoc, Rot);
	}
	PC->SetViewTarget(Cam);
}

void FWorldStageShotTool::DiscoverRocks(UWorld* World, const FVector& Origin)
{
	using namespace WorldShotPrivate;
	for (int32 i = 0; i < 3; ++i)
	{
		Rocks[i] = FRockPick();
	}

	struct FCand
	{
		FRockPick Pick;
		float DistSq = TNumericLimits<float>::Max();
	};
	FCand BestKeyed[3];
	FCand BestAny[3]; // fallback slots when keyed mesh missing
	int32 AnyFilled = 0;

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TInlineComponentArray<UInstancedStaticMeshComponent*> ISMs(*It);
		for (UInstancedStaticMeshComponent* ISM : ISMs)
		{
			if (!ISM || !ISM->GetStaticMesh())
			{
				continue;
			}
			const FString MeshName = ISM->GetStaticMesh()->GetName();
			int32 KeyIdx = -1;
			if (!IsRockMeshName(MeshName, KeyIdx))
			{
				continue;
			}
			const FBoxSphereBounds MeshBounds = ISM->GetStaticMesh()->GetBounds();
			const int32 Count = ISM->GetInstanceCount();
			for (int32 Idx = 0; Idx < Count; ++Idx)
			{
				FTransform Xform;
				if (!ISM->GetInstanceTransform(Idx, Xform, true))
				{
					continue;
				}
				const FVector Center = Xform.TransformPosition(MeshBounds.Origin);
				const float DistSq = FVector::DistSquared(Origin, Center);
				FRockPick Pick;
				Pick.MeshName = MeshName;
				Pick.Center = Center;
				Pick.Scale = Xform.GetScale3D();
				Pick.BoxExtent = MeshBounds.BoxExtent * Xform.GetScale3D().GetAbs();
				const float HorizR = FMath::Max(Pick.BoxExtent.X, Pick.BoxExtent.Y);
				Pick.CamDistCm = FMath::Clamp(HorizR * 2.2f + 80.f, 250.f, 400.f);
				Pick.bValid = true;

				if (KeyIdx >= 0 && KeyIdx < 3)
				{
					if (DistSq < BestKeyed[KeyIdx].DistSq)
					{
						BestKeyed[KeyIdx].Pick = Pick;
						BestKeyed[KeyIdx].DistSq = DistSq;
					}
				}
				else if (AnyFilled < 3)
				{
					// collect first few unkeyed for fallback fill
					BestAny[AnyFilled].Pick = Pick;
					BestAny[AnyFilled].DistSq = DistSq;
					++AnyFilled;
				}
				else
				{
					// replace farthest if closer
					int32 Far = 0;
					for (int32 a = 1; a < 3; ++a)
					{
						if (BestAny[a].DistSq > BestAny[Far].DistSq)
						{
							Far = a;
						}
					}
					if (DistSq < BestAny[Far].DistSq)
					{
						BestAny[Far].Pick = Pick;
						BestAny[Far].DistSq = DistSq;
					}
				}
			}
		}
	}

	for (int32 i = 0; i < 3; ++i)
	{
		if (BestKeyed[i].Pick.bValid)
		{
			Rocks[i] = BestKeyed[i].Pick;
		}
	}
	// Fill missing slots from nearest other rocks so a/b/c still fire.
	TArray<FCand> Pool;
	for (int32 i = 0; i < 3; ++i)
	{
		if (BestAny[i].Pick.bValid)
		{
			Pool.Add(BestAny[i]);
		}
		if (BestKeyed[i].Pick.bValid)
		{
			Pool.Add(BestKeyed[i]);
		}
	}
	Pool.Sort([](const FCand& A, const FCand& B) { return A.DistSq < B.DistSq; });
	for (int32 i = 0; i < 3; ++i)
	{
		if (Rocks[i].bValid)
		{
			continue;
		}
		for (const FCand& C : Pool)
		{
			bool bDup = false;
			for (int32 j = 0; j < 3; ++j)
			{
				if (Rocks[j].bValid && FVector::DistSquared(Rocks[j].Center, C.Pick.Center) < 100.f)
				{
					bDup = true;
					break;
				}
			}
			if (!bDup && C.Pick.bValid)
			{
				Rocks[i] = C.Pick;
				break;
			}
		}
	}
}

void FWorldStageShotTool::LogRockChecklist() const
{
	for (int32 i = 0; i < 3; ++i)
	{
		const FRockPick& R = Rocks[i];
		if (!R.bValid)
		{
			UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: rock[%d] MISSING"), i);
			continue;
		}
		UE_LOG(LogPikeShots, Log,
			TEXT("ShotTool: rock[%d] mesh=%s scale=(%.2f,%.2f,%.2f) boundsExtent=(%.0f,%.0f,%.0f) camDist=%.0f center=(%.0f,%.0f,%.0f)"),
			i, *R.MeshName,
			R.Scale.X, R.Scale.Y, R.Scale.Z,
			R.BoxExtent.X, R.BoxExtent.Y, R.BoxExtent.Z,
			R.CamDistCm,
			R.Center.X, R.Center.Y, R.Center.Z);
	}
}

bool FWorldStageShotTool::StageScene(UFishingComponent* Fish, APikeHunterCharacter* Char, FString& OutNote)
{
	OutNote.Reset();
	if (!Fish || !Char)
	{
		OutNote = TEXT("no fish/char");
		return false;
	}
	UWorld* World = Fish->GetWorld();
	APlayerController* PC = Cast<APlayerController>(Char->GetController());
	if (!World || !PC)
	{
		OutNote = TEXT("no world/pc");
		return false;
	}

	EnsureCamera(World);

	const bool b1080 = Step >= EStep::RockA_1080 && Step <= EStep::WaterClose_1080;
	if (b1080 && !bResizedFor1080)
	{
		if (GEngine && GEngine->GameViewport)
		{
			if (TSharedPtr<SWindow> Win = GEngine->GameViewport->GetWindow())
			{
				FVector2D Cur = FVector2D::ZeroVector;
				GEngine->GameViewport->GetViewportSize(Cur);
				PrevViewportSize = Cur.X > 1.f ? Cur : FVector2D(1280.f, 720.f);
				Win->Resize(FVector2D(1920.f, 1080.f));
				FPikeUITheme::SetForcedViewportHeight(1080.f);
				bResizedFor1080 = true;
			}
		}
	}

	auto StageRock = [&](int32 RockIdx) -> bool
	{
		if (RockIdx < 0 || RockIdx >= 3 || !Rocks[RockIdx].bValid)
		{
			OutNote = FString::Printf(TEXT("rock[%d] missing"), RockIdx);
			return false;
		}
		const FRockPick& R = Rocks[RockIdx];
		const FVector ToStart = PlayerStartLoc - R.Center;
		FVector Horiz = FVector(ToStart.X, ToStart.Y, 0.f).GetSafeNormal();
		if (Horiz.IsNearlyZero())
		{
			Horiz = FVector(0.f, -1.f, 0.f);
		}
		FVector CamXY = R.Center + Horiz * R.CamDistCm;
		CamXY = SnapGroundZ(World, CamXY, R.Center.Z);
		const FVector CamLoc(CamXY.X, CamXY.Y, CamXY.Z + 170.f);
		FVector LookAt = R.Center;
		LookAt.Z = CamLoc.Z; // horizontal look at rock center height ≈ eye
		// Prefer true rock center vertically a bit so the bulk fills frame.
		LookAt.Z = FMath::Lerp(CamLoc.Z, R.Center.Z, 0.35f);
		PlaceCameraLookAt(World, PC, LookAt, CamLoc);
		OutNote = FString::Printf(
			TEXT("mesh=%s dist=%.0f scale=(%.2f,%.2f,%.2f) extent=(%.0f,%.0f,%.0f)%s"),
			*R.MeshName, R.CamDistCm, R.Scale.X, R.Scale.Y, R.Scale.Z,
			R.BoxExtent.X, R.BoxExtent.Y, R.BoxExtent.Z,
			b1080 ? TEXT(" res=1080") : TEXT(" res=720"));
		return true;
	};

	auto FindWater = [&]() -> AFishingWater*
	{
		for (TActorIterator<AFishingWater> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	};

	EStep Base = Step;
	if (b1080)
	{
		Base = static_cast<EStep>(static_cast<uint8>(Step) - (static_cast<uint8>(EStep::RockA_1080) - static_cast<uint8>(EStep::RockA)));
	}

	switch (Base)
	{
	case EStep::RockA: return StageRock(0);
	case EStep::RockB: return StageRock(1);
	case EStep::RockC: return StageRock(2);
	case EStep::ShoreRing:
	{
		AFishingWater* Water = FindWater();
		const float WaterZ = Water ? Water->GetSurfaceWorldZ() : PlayerStartLoc.Z - 50.f;
		const FVector LakeCenter = Water ? Water->GetActorLocation() : PlayerStartLoc + FVector(0.f, 3000.f, 0.f);
		// Prefer a rock near the shoreline; else stand on shore looking along it.
		FVector Focus = PlayerStartLoc;
		float Best = TNumericLimits<float>::Max();
		for (int32 i = 0; i < 3; ++i)
		{
			if (!Rocks[i].bValid)
			{
				continue;
			}
			const float ShoreScore = FMath::Abs(Rocks[i].Center.Z - WaterZ) + FVector::Dist2D(Rocks[i].Center, PlayerStartLoc) * 0.05f;
			if (ShoreScore < Best)
			{
				Best = ShoreScore;
				Focus = Rocks[i].Center;
			}
		}
		FVector Inland = PlayerStartLoc - LakeCenter;
		Inland.Z = 0.f;
		Inland = Inland.GetSafeNormal();
		if (Inland.IsNearlyZero())
		{
			Inland = FVector(0.f, -1.f, 0.f);
		}
		const FVector AlongShore = FVector(-Inland.Y, Inland.X, 0.f); // parallel to shore
		FVector CamXY = Focus + Inland * 280.f;
		CamXY = SnapGroundZ(World, CamXY, WaterZ + 20.f);
		const FVector CamLoc(CamXY.X, CamXY.Y, CamXY.Z + 170.f);
		const FVector LookAt = Focus + AlongShore * 200.f;
		PlaceCameraLookAt(World, PC, FVector(LookAt.X, LookAt.Y, CamLoc.Z - 20.f), CamLoc);
		OutNote = FString::Printf(TEXT("shore lookAlong focus=(%.0f,%.0f,%.0f)%s"),
			Focus.X, Focus.Y, Focus.Z, b1080 ? TEXT(" res=1080") : TEXT(" res=720"));
		return true;
	}
	case EStep::DockClose:
	{
		ABoatDock* Dock = ABoatDock::FindNearest(World, PlayerStartLoc, 200000.f);
		if (!Dock)
		{
			OutNote = TEXT("no BoatDock");
			return false;
		}
		const FBox Bounds = Dock->GetDockBounds();
		const FVector Center = Bounds.IsValid ? Bounds.GetCenter() : Dock->GetActorLocation();
		FVector Inland = PlayerStartLoc - Center;
		Inland.Z = 0.f;
		Inland = Inland.GetSafeNormal();
		if (Inland.IsNearlyZero())
		{
			Inland = FVector(0.f, -1.f, 0.f);
		}
		FVector CamXY = Center + Inland * 220.f;
		CamXY = SnapGroundZ(World, CamXY, Center.Z);
		const FVector CamLoc(CamXY.X, CamXY.Y, FMath::Max(CamXY.Z, Center.Z) + 140.f);
		PlaceCameraLookAt(World, PC, Center + FVector(0.f, 0.f, 40.f), CamLoc);
		OutNote = FString::Printf(TEXT("dock center=(%.0f,%.0f,%.0f)%s"),
			Center.X, Center.Y, Center.Z, b1080 ? TEXT(" res=1080") : TEXT(" res=720"));
		return true;
	}
	case EStep::WideLake:
	{
		AFishingWater* Water = FindWater();
		const FVector LakeCenter = Water ? Water->GetActorLocation() : PlayerStartLoc + FVector(0.f, 4000.f, 0.f);
		FVector CamXY = PlayerStartLoc;
		CamXY = SnapGroundZ(World, CamXY, PlayerStartLoc.Z);
		const FVector CamLoc(CamXY.X, CamXY.Y, CamXY.Z + 170.f);
		const FVector LookAt(LakeCenter.X, LakeCenter.Y, CamLoc.Z + 80.f);
		PlaceCameraLookAt(World, PC, LookAt, CamLoc);
		OutNote = FString::Printf(TEXT("wide from start look lake%s"),
			b1080 ? TEXT(" res=1080") : TEXT(" res=720"));
		return true;
	}
	case EStep::ForestEdge:
	{
		using namespace WorldShotPrivate;
		FVector TreeLoc = FVector::ZeroVector;
		float BestDist = TNumericLimits<float>::Max();
		bool bFound = false;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TInlineComponentArray<UInstancedStaticMeshComponent*> ISMs(*It);
			for (UInstancedStaticMeshComponent* ISM : ISMs)
			{
				if (!ISM || !ISM->GetStaticMesh())
				{
					continue;
				}
				const FString MeshName = ISM->GetStaticMesh()->GetName();
				if (!IsTreeMeshName(MeshName))
				{
					continue;
				}
				const FBoxSphereBounds MeshBounds = ISM->GetStaticMesh()->GetBounds();
				const int32 Count = ISM->GetInstanceCount();
				const int32 StepN = FMath::Max(1, Count / 40);
				for (int32 Idx = 0; Idx < Count; Idx += StepN)
				{
					FTransform Xform;
					if (!ISM->GetInstanceTransform(Idx, Xform, true))
					{
						continue;
					}
					const FVector Center = Xform.TransformPosition(MeshBounds.Origin);
					const float D = FVector::DistSquared(PlayerStartLoc, Center);
					// Prefer trees a bit inland / near start (20–80 m).
					const float Dist2D = FVector::Dist2D(PlayerStartLoc, Center);
					if (Dist2D < 1500.f || Dist2D > 9000.f)
					{
						continue;
					}
					if (D < BestDist)
					{
						BestDist = D;
						TreeLoc = Center;
						bFound = true;
					}
				}
			}
		}
		if (!bFound)
		{
			TreeLoc = PlayerStartLoc + FVector(-2500.f, 0.f, 0.f);
		}
		FVector CamXY = TreeLoc + (PlayerStartLoc - TreeLoc).GetSafeNormal2D() * 350.f;
		CamXY = SnapGroundZ(World, CamXY, PlayerStartLoc.Z);
		const FVector CamLoc(CamXY.X, CamXY.Y, CamXY.Z + 160.f);
		PlaceCameraLookAt(World, PC, TreeLoc + FVector(0.f, 0.f, 200.f), CamLoc);
		OutNote = FString::Printf(TEXT("forest tree=(%.0f,%.0f,%.0f) found=%d%s"),
			TreeLoc.X, TreeLoc.Y, TreeLoc.Z, bFound ? 1 : 0,
			b1080 ? TEXT(" res=1080") : TEXT(" res=720"));
		return true;
	}
	case EStep::WaterClose:
	{
		AFishingWater* Water = FindWater();
		const float WaterZ = Water ? Water->GetSurfaceWorldZ() : PlayerStartLoc.Z - 40.f;
		const FVector LakeCenter = Water ? Water->GetActorLocation() : PlayerStartLoc + FVector(0.f, 3000.f, 0.f);
		FVector ToLake = LakeCenter - PlayerStartLoc;
		ToLake.Z = 0.f;
		ToLake = ToLake.GetSafeNormal();
		if (ToLake.IsNearlyZero())
		{
			ToLake = FVector(0.f, 1.f, 0.f);
		}
		// Walk toward lake until near the waterline.
		FVector Shore = PlayerStartLoc;
		for (float D = 200.f; D <= 4000.f; D += 100.f)
		{
			FVector Cand = PlayerStartLoc + ToLake * D;
			Cand = SnapGroundZ(World, Cand, WaterZ + 10.f);
			if (Cand.Z <= WaterZ + 25.f)
			{
				Shore = Cand;
				break;
			}
			Shore = Cand;
		}
		const FVector CamLoc = Shore - ToLake * 80.f + FVector(0.f, 0.f, 90.f);
		const FVector LookAt = Shore + ToLake * 120.f + FVector(0.f, 0.f, -20.f);
		PlaceCameraLookAt(World, PC, LookAt, CamLoc);
		OutNote = FString::Printf(TEXT("water shore=(%.0f,%.0f,%.0f) waterZ=%.0f%s"),
			Shore.X, Shore.Y, Shore.Z, WaterZ, b1080 ? TEXT(" res=1080") : TEXT(" res=720"));
		return true;
	}
	default:
		OutNote = TEXT("unknown step");
		return false;
	}
}

bool FWorldStageShotTool::AdvanceAfterShot(double Now)
{
	auto Go = [&](EStep Next)
	{
		Step = Next;
		Phase = EPhase::Cleanup;
		StepStart = Now;
		FramesInPhase = 0;
		bSetupDone = false;
		PendingShotName.Reset();
	};

	switch (Step)
	{
	case EStep::RockA: Go(EStep::RockB); break;
	case EStep::RockB: Go(EStep::RockC); break;
	case EStep::RockC: Go(EStep::ShoreRing); break;
	case EStep::ShoreRing: Go(EStep::DockClose); break;
	case EStep::DockClose: Go(EStep::WideLake); break;
	case EStep::WideLake: Go(EStep::ForestEdge); break;
	case EStep::ForestEdge: Go(EStep::WaterClose); break;
	case EStep::WaterClose: Go(EStep::RockA_1080); break;
	case EStep::RockA_1080: Go(EStep::RockB_1080); break;
	case EStep::RockB_1080: Go(EStep::RockC_1080); break;
	case EStep::RockC_1080: Go(EStep::ShoreRing_1080); break;
	case EStep::ShoreRing_1080: Go(EStep::DockClose_1080); break;
	case EStep::DockClose_1080: Go(EStep::WideLake_1080); break;
	case EStep::WideLake_1080: Go(EStep::ForestEdge_1080); break;
	case EStep::ForestEdge_1080: Go(EStep::WaterClose_1080); break;
	case EStep::WaterClose_1080: Go(EStep::WriteReport); break;
	default: Go(EStep::WriteReport); break;
	}
	return true;
}

void FWorldStageShotTool::Tick(UFishingComponent* Fish, float /*DeltaTime*/)
{
	if (!Fish || !bActive)
	{
		return;
	}

	UWorld* World = Fish->GetWorld();
	APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(Fish->GetOwner());
	if (!World || !Char || !Char->HasAuthority())
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Char->GetController());
	const double Now = World->GetTimeSeconds();
	++FramesInPhase;

	auto BeginPhase = [&](EPhase Next)
	{
		Phase = Next;
		StepStart = Now;
		FramesInPhase = 0;
	};

	if (Step == EStep::Boot)
	{
		PlayerStartLoc = Char->GetActorLocation();
		for (TActorIterator<APlayerStart> It(World); It; ++It)
		{
			PlayerStartLoc = It->GetActorLocation();
			break;
		}
		DiscoverRocks(World, PlayerStartLoc);
		LogRockChecklist();
		EnsureCamera(World);
		if (PC && ShotCamera.IsValid())
		{
			PC->SetViewTarget(ShotCamera.Get());
		}
		// Hide first-person hands / mesh while we use the free camera.
		if (Char->GetMesh())
		{
			Char->GetMesh()->SetHiddenInGame(true);
		}
		Fish->NetTest_CancelToIdle();
		Step = EStep::RockA;
		Phase = EPhase::Cleanup;
		StepStart = Now;
		FramesInPhase = 0;
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: boot → world RockA (mode 3)"));
		return;
	}

	if (Step == EStep::WriteReport)
	{
		if (GWorldShotLogCounter)
		{
			MaterialErrors = GWorldShotLogCounter->MaterialErrors;
			MaterialWarnings = GWorldShotLogCounter->MaterialWarnings;
			ShaderErrors = GWorldShotLogCounter->ShaderErrors;
			ShaderWarnings = GWorldShotLogCounter->ShaderWarnings;
			InstancedUsageWarns = GWorldShotLogCounter->InstancedUsageWarns;
			if (GLog)
			{
				GLog->RemoveOutputDevice(GWorldShotLogCounter.Get());
			}
			GWorldShotLogCounter.Reset();
		}
		RestoreViewportSize();
		if (PC)
		{
			PC->SetViewTarget(Char);
		}
		if (ACameraActor* Cam = ShotCamera.Get())
		{
			Cam->Destroy();
		}
		ShotCamera.Reset();
		WriteReportFile();
		Step = EStep::Done;
		return;
	}

	if (Step == EStep::Done)
	{
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: DONE"));
		bActive = false;
		FPlatformMisc::RequestExit(false);
		return;
	}

	switch (Phase)
	{
	case EPhase::Cleanup:
		BeginPhase(EPhase::WaitCleanup);
		break;

	case EPhase::WaitCleanup:
		if (FramesInPhase >= 6 && (Now - StepStart) >= 0.3)
		{
			BeginPhase(EPhase::Setup);
		}
		break;

	case EPhase::Setup:
	{
		using namespace WorldShotPrivate;
		const bool b1080 = Step >= EStep::RockA_1080 && Step <= EStep::WaterClose_1080;
		const int32 Idx = b1080
			? (static_cast<int32>(Step) - static_cast<int32>(EStep::RockA_1080))
			: (static_cast<int32>(Step) - static_cast<int32>(EStep::RockA));
		PendingShotName = (Idx >= 0 && Idx < 8)
			? (b1080 ? ShotNames1080[Idx] : ShotNames720[Idx])
			: TEXT("w_unknown");
		bPendingReadyOk = StageScene(Fish, Char, PendingReadyNote);
		LogReady(*PendingShotName, bPendingReadyOk, PendingReadyNote);
		bSetupDone = true;
		BeginPhase(EPhase::Settle);
		break;
	}

	case EPhase::Settle:
		if (FramesInPhase >= 20 && (Now - StepStart) >= 0.4)
		{
			BeginPhase(EPhase::Fire);
		}
		break;

	case EPhase::Fire:
		TakeShot(World, *PendingShotName);
		BeginPhase(EPhase::WaitCapture);
		break;

	case EPhase::WaitCapture:
		if (!FScreenshotRequest::IsScreenshotRequested())
		{
			BeginPhase(EPhase::WaitExtra);
		}
		else if ((Now - StepStart) > 8.0)
		{
			UE_LOG(LogPikeShots, Warning, TEXT("ShotTool: WARNING screenshot timeout %s"), *PendingShotName);
			BeginPhase(EPhase::WaitExtra);
		}
		break;

	case EPhase::WaitExtra:
		if (FramesInPhase >= 3)
		{
			AppendRecord(*PendingShotName, bPendingReadyOk, PendingReadyNote);
			AdvanceAfterShot(Now);
		}
		break;
	}
}

FWorldStageShotTool& PikeGetWorldStageShotTool()
{
	return GWorldStageShots;
}

void PikeTryStartWorldStageShots(UFishingComponent* Fish)
{
	if (CVarPikeShots.GetValueOnGameThread() != 3)
	{
		return;
	}
	if (!GWorldStageShots.bActive && Fish && Fish->GetOwner() && Fish->GetOwner()->HasAuthority())
	{
		GWorldStageShots.Reset();
		GWorldStageShots.bActive = true;
		GWorldStageShots.StepStart = Fish->GetWorld() ? Fish->GetWorld()->GetTimeSeconds() : 0.0;
		IFileManager::Get().MakeDirectory(*StageShotsDir(), true);
		if (!GWorldShotLogCounter)
		{
			GWorldShotLogCounter = MakeUnique<FWorldShotLogCounter>();
			if (GLog)
			{
				GLog->AddOutputDevice(GWorldShotLogCounter.Get());
			}
		}
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: starting world close-up screenshots (mode 3)"));
	}
}

#endif
