// Pike Hunter - staged screenshot tool (pike.shots 1).

#include "Fishing/StageShotTool.h"

#if !UE_BUILD_SHIPPING

#include "Fishing/CatchEffects.h"
#include "Fishing/FishJumpActor.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/Lure.h"
#include "Equipment/InventoryComponent.h"
#include "PikeHunterCharacter.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogPikeShots, Log, All);

static TAutoConsoleVariable<int32> CVarPikeShots(
	TEXT("pike.shots"),
	0,
	TEXT("Non-shipping: 1 = run staged screenshot sequence then quit. Requires real render (not -nullrhi)."),
	ECVF_Default);

static FStageShotTool GStageShots;

void FStageShotTool::Reset()
{
	Step = EStep::Boot;
	MenuPageIndex = 0;
	StepStart = 0.0;
	FramesInStep = 0;
	bShotTaken = false;
	bActive = false;
	FrozenJump.Reset();
}

void FStageShotTool::FaceLake(APawn* Pawn)
{
	if (!Pawn)
	{
		return;
	}
	if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
	{
		// Pitch −8°, yaw toward +Y lake from south shore PlayerStart.
		PC->SetControlRotation(FRotator(-8.f, 90.f, 0.f));
	}
}

bool FStageShotTool::TakeShot(UWorld* World, const TCHAR* Name)
{
	if (!World || !GEngine)
	{
		return false;
	}

	const FString Dir = FPaths::ConvertRelativePathToFull(
		FPaths::ProjectSavedDir() / TEXT("StageShots"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString AbsPath = Dir / FString::Printf(TEXT("%s.png"), Name);

	// Prefer FScreenshotRequest so the path is honored (HighResShot filename= is flaky).
	FScreenshotRequest::RequestScreenshot(AbsPath, /*bShowUI=*/false, /*bAddUniqueSuffix=*/false);
	if (GEngine)
	{
		// Also nudge HighResShot at 1280x720 into the same folder as a fallback name.
		const FString Cmd = FString::Printf(
			TEXT("HighResShot 1280x720 filename=%s"), *AbsPath.Replace(TEXT(" "), TEXT("")));
		GEngine->Exec(World, *Cmd);
	}
	UE_LOG(LogPikeShots, Log, TEXT("ShotTool: requested %s"), *AbsPath);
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

	const double Now = World->GetTimeSeconds();
	++FramesInStep;

	auto Advance = [&](EStep Next)
	{
		Step = Next;
		StepStart = Now;
		FramesInStep = 0;
		bShotTaken = false;
	};

	auto ReadyForShot = [&]() -> bool
	{
		// HighResShot / FScreenshotRequest are async; give the GPU time to flush.
		return !bShotTaken && FramesInStep >= 30 && (Now - StepStart) >= 1.0;
	};

	FaceLake(Char);

	switch (Step)
	{
	case EStep::Boot:
		Fish->NetTest_CancelToIdle();
		FaceLake(Char);
		Advance(EStep::Idle);
		break;

	case EStep::Idle:
		if (ReadyForShot())
		{
			TakeShot(World, TEXT("s01_idle"));
			bShotTaken = true;
			Fish->NetTest_ForceCastIntoWater();
			Advance(EStep::CastFlight);
			// CastFlight: temporarily put lure in air for the shot.
			if (ALure* Lure = Fish->GetActiveLure())
			{
				const FVector Air = Char->GetActorLocation() + Char->GetActorForwardVector() * 600.f
					+ FVector(0.f, 0.f, 220.f);
				Lure->SetActorLocation(Air, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
		break;

	case EStep::CastFlight:
		if (ReadyForShot())
		{
			TakeShot(World, TEXT("s02_cast_flight"));
			bShotTaken = true;
			Fish->NetTest_EnsureLureInWater();
			Advance(EStep::LureWater);
		}
		break;

	case EStep::LureWater:
		if (ReadyForShot())
		{
			TakeShot(World, TEXT("s03_lure_water"));
			bShotTaken = true;
			Fish->NetTest_ForceBiteNow();
			Advance(EStep::Bite);
		}
		break;

	case EStep::Bite:
		if (ReadyForShot())
		{
			TakeShot(World, TEXT("s04_bite"));
			bShotTaken = true;
			Fish->NetTest_ForceStartFight();
			Fish->FightTension = 0.7f;
			Fish->RodBendQuantized = static_cast<uint8>(FMath::RoundToInt(0.7f * 255.f));
			Advance(EStep::FightTaut);
		}
		break;

	case EStep::FightTaut:
		Fish->FightTension = 0.7f;
		if (ReadyForShot())
		{
			TakeShot(World, TEXT("s05_fight_taut"));
			bShotTaken = true;
			{
				FVector Loc = Char->GetActorLocation() + Char->GetActorForwardVector() * 400.f;
				if (ALure* Lure = Fish->GetActiveLure())
				{
					Loc = Lure->GetActorLocation();
				}
				Fish->NetTest_ForceFishJump();
				for (TActorIterator<AFishJumpActor> It(World); It; ++It)
				{
					It->FreezeAtPeak(true);
					FrozenJump = *It;
					break;
				}
			}
			Advance(EStep::FishJump);
		}
		break;

	case EStep::FishJump:
		if (ReadyForShot())
		{
			TakeShot(World, TEXT("s06_fish_jump"));
			bShotTaken = true;
			if (AActor* J = FrozenJump.Get())
			{
				J->Destroy();
			}
			FrozenJump.Reset();
			Fish->NetTest_ForceLandCatch();
			Advance(EStep::Landed);
		}
		break;

	case EStep::Landed:
		if (ReadyForShot())
		{
			TakeShot(World, TEXT("s07_landed"));
			bShotTaken = true;
			Fish->NetTest_CancelToIdle();
			Fish->LastFightResultBanner = NSLOCTEXT("FishingHUD", "FishEscaped", "Fish escaped");
			// Present escaped banner without full fight.
			if (UCatchEffectsComponent* Fx = Char->GetCatchEffects())
			{
				Fx->ShowCatchBanner(
					NSLOCTEXT("FishingHUD", "FishEscaped", "Fish escaped"),
					FText::GetEmpty(),
					FLinearColor(0.55f, 0.55f, 0.55f),
					3.f);
			}
			Advance(EStep::Escaped);
		}
		break;

	case EStep::Escaped:
		// Wait ~1s into the banner then shoot.
		if (!bShotTaken && (Now - StepStart) >= 1.0 && FramesInStep >= 12)
		{
			TakeShot(World, TEXT("s08_escaped"));
			bShotTaken = true;
			if (UCatchEffectsComponent* Fx = Char->GetCatchEffects())
			{
				Fx->ClearCatchBanner();
			}
			if (UInventoryComponent* Inv = Char->FindComponentByClass<UInventoryComponent>())
			{
				if (!Inv->IsMenuOpen())
				{
					Inv->ToggleMenu();
				}
			}
			MenuPageIndex = 0;
			Advance(EStep::MenuPages);
		}
		break;

	case EStep::MenuPages:
		if (UInventoryComponent* Inv = Char->FindComponentByClass<UInventoryComponent>())
		{
			if (!Inv->IsMenuOpen())
			{
				Inv->ToggleMenu();
			}
			// Snap to desired page (CycleMenuPage wraps).
			for (int32 Guard = 0; Guard < 16 && static_cast<int32>(Inv->GetMenuPage()) != MenuPageIndex; ++Guard)
			{
				Inv->CycleMenuPage(+1);
			}
		}
		if (ReadyForShot())
		{
			const FString Name = FString::Printf(TEXT("s09_menu_p%d"), MenuPageIndex + 1);
			TakeShot(World, *Name);
			bShotTaken = true;
			++MenuPageIndex;
			if (MenuPageIndex >= 9)
			{
				Advance(EStep::Done);
			}
			else
			{
				StepStart = Now;
				FramesInStep = 0;
				bShotTaken = false;
			}
		}
		break;

	case EStep::Done:
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: DONE"));
		bActive = false;
		FPlatformMisc::RequestExit(false);
		break;
	}
}

void PikeRegisterStageShotCVar()
{
	// CVar is constructed statically; tick is driven from FishingComponent.
}

FStageShotTool& PikeGetStageShotTool()
{
	return GStageShots;
}

void PikeTryStartStageShots(UFishingComponent* Fish)
{
	if (CVarPikeShots.GetValueOnGameThread() != 1)
	{
		return;
	}
	if (!GStageShots.bActive && Fish && Fish->GetOwner() && Fish->GetOwner()->HasAuthority())
	{
		GStageShots.Reset();
		GStageShots.bActive = true;
		GStageShots.StepStart = Fish->GetWorld() ? Fish->GetWorld()->GetTimeSeconds() : 0.0;
		UE_LOG(LogPikeShots, Log, TEXT("ShotTool: starting staged screenshots"));
	}
}

#endif
