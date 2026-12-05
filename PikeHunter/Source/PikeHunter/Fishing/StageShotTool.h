// Pike Hunter - non-shipping staged screenshot tool (pike.shots 1 = lake, 2 = main menu, 3 = world close-ups).

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Fishing/FishingTypes.h"
#include "Progression/PlayerProfileComponent.h"

class UWorld;
class UFishingComponent;
class APikeHunterCharacter;
class AMainMenuPlayerController;
class UMainMenuWidget;
class ACameraActor;
class UInstancedStaticMeshComponent;

/** Drive pike.shots 1 staging from the fishing component tick. */
struct FStageShotTool
{
	enum class EStep : uint8
	{
		Boot = 0,
		Idle,
		CastFlight,
		LureWater,
		Bite,
		FightTaut,
		FishJump,
		Landed,
		Escaped,
		MenuPages,
		HudIdleClose,
		TensionLow,
		TensionHigh,
		HudPromptIdle,
		CastPower,
		HudCoinGain,
		FightHudFull,
		FightWarning,
		UiScale720,
		UiScale1440,
		CatchCard,
		CatchCardTrophyFull,
		LevelUp,
		RewardToast,
		QuestToast,
		ShopLockedCard,
		ShopNotEnough,
		InventoryEquipped,
		MenuScale720,
		MenuScale1440,
		HandsIdle,
		HandsFight,
		LookDown,
		Hands720,
		PauseCard,
		UnderwaterApproach,
		UnderwaterBite,
		UnderwaterFight,
		UnderwaterClose,
		CastBackswing,
		CastWhip,
		WriteReport,
		Done
	};

	enum class EPhase : uint8
	{
		Cleanup = 0,
		WaitCleanup,
		Setup,
		Settle,
		Fire,
		WaitCapture,
		WaitExtra
	};

	struct FShotRecord
	{
		FString Name;
		FString ReadyNote;
		bool bReadyOk = false;
		int64 FileBytes = 0;
		float DiffPct = -1.f;
		bool bIdenticalWarn = false;
		bool bUiWarn = false;
		FString UiNote;
	};

	EStep Step = EStep::Boot;
	EPhase Phase = EPhase::Cleanup;
	int32 MenuPageIndex = 0;
	double StepStart = 0.0;
	int32 FramesInPhase = 0;
	bool bActive = false;
	bool bSetupDone = false;
	bool bReadyLogged = false;
	TWeakObjectPtr<AActor> FrozenJump;
	TArray<FShotRecord> Records;
	FString LastShotPath;
	FString PendingShotName;
	FString PendingReadyNote;
	bool bPendingReadyOk = false;

	/** Profile / inventory values saved before menu staging mutates them (restored afterwards, never saved to disk). */
	bool bProfileSnapshot = false;
	int32 SnapMoney = 0;
	int32 SnapLevel = 1;
	int32 SnapTotalCatches = 0;
	TArray<FCaughtFish> SnapTrophies;
	TArray<FSpeciesRecord> SnapSpeciesRecords;
	TMap<FName, int32> SnapCatchCounts;
	TMap<FName, float> SnapBestLengths;
	TArray<FName> SnapOwnedItems;
	TArray<FName> SnapEquippedItems;

	void Reset();
	void SnapshotMenuState(APikeHunterCharacter* Char);
	void RestoreMenuState(APikeHunterCharacter* Char);
	void StageMenuPage(UFishingComponent* Fish, APikeHunterCharacter* Char, FString& OutNote, bool& bOutOk);
	void StageMenuExtra(UFishingComponent* Fish, APikeHunterCharacter* Char, FString& OutNote, bool& bOutOk);
	static bool IsMenuStep(EStep InStep);
	void Tick(UFishingComponent* Fish, float DeltaTime);
	bool TakeShot(UWorld* World, const TCHAR* Name);
	void FaceLake(APawn* Pawn, float PitchDeg = -10.f);
	void ClearSceneResidue(UFishingComponent* Fish, APikeHunterCharacter* Char);
	bool ProjectActorScreen(APlayerController* PC, const FVector& WorldLoc, FVector2D& OutScreen, float& OutApproxPx) const;
	void LogReady(const TCHAR* Scene, bool bOk, const FString& Detail);
	void AppendRecord(const TCHAR* Name, bool bOk, const FString& Note);
	float ComputePngDiffPct(const FString& PrevPath, const FString& CurPath) const;
	void WriteReportFile() const;
	bool AdvanceAfterShot(UFishingComponent* Fish, APikeHunterCharacter* Char, double Now);
	void StageFightScene(UFishingComponent* Fish, APikeHunterCharacter* Char, float Tension, float ForcedHeight);
	void CollectUiNotes(UFishingComponent* Fish, APikeHunterCharacter* Char, FString& OutNote, bool& bWarn) const;
};

FStageShotTool& PikeGetStageShotTool();
void PikeTryStartStageShots(UFishingComponent* Fish);
void PikeRegisterStageShotCVar();

/** Drive pike.shots 2 staging from the main-menu player controller (no FishingComponent on Lvl_MainMenu). */
struct FMenuStageShotTool
{
	enum class EStep : uint8
	{
		Boot = 0,
		M01_Main,
		M02_Continue,
		M03_Settings,
		M04_Multiplayer,
		M05_HostForm,
		M06_RoomList,
		M07_LobbyHost,
		M08_LobbyReady,
		M09_LobbyClient,
		M10_MainWide,
		M11_Main1080,
		WriteReport,
		Done
	};

	enum class EPhase : uint8
	{
		Cleanup = 0,
		WaitCleanup,
		Setup,
		Settle,
		Fire,
		WaitCapture,
		WaitExtra
	};

	EStep Step = EStep::Boot;
	EPhase Phase = EPhase::Cleanup;
	double StepStart = 0.0;
	int32 FramesInPhase = 0;
	bool bActive = false;
	bool bSetupDone = false;
	TArray<FStageShotTool::FShotRecord> Records;
	FString LastShotPath;
	FString PendingShotName;
	FString PendingReadyNote;
	bool bPendingReadyOk = false;
	FVector2D PrevViewportSize = FVector2D::ZeroVector;
	bool bResizedForWide = false;

	void Reset();
	void Tick(AMainMenuPlayerController* PC);
	bool TakeShot(UWorld* World, const TCHAR* Name);
	void LogReady(const TCHAR* Scene, bool bOk, const FString& Detail);
	void AppendRecord(const TCHAR* Name, bool bOk, const FString& Note, UMainMenuWidget* Menu);
	void CollectMenuUiNotes(UMainMenuWidget* Menu, FString& OutNote, bool& bWarn) const;
	void WriteReportFile() const;
	bool AdvanceAfterShot(double Now);
	void StageScene(AMainMenuPlayerController* PC, UMainMenuWidget* Menu, FString& OutNote, bool& bOutOk);
	void RestoreViewportSize();
};

FMenuStageShotTool& PikeGetMenuStageShotTool();
void PikeTryStartMenuStageShots(AMainMenuPlayerController* PC);
void PikeTickMenuStageShots(AMainMenuPlayerController* PC, float DeltaTime);

/** Drive pike.shots 3 world close-ups (rocks / shore / dock / forest / water) from FishingComponent. */
struct FWorldStageShotTool
{
	enum class EStep : uint8
	{
		Boot = 0,
		RockA,
		RockB,
		RockC,
		ShoreRing,
		DockClose,
		WideLake,
		ForestEdge,
		WaterClose,
		// Second pass at 1920x1080 (same scenes).
		RockA_1080,
		RockB_1080,
		RockC_1080,
		ShoreRing_1080,
		DockClose_1080,
		WideLake_1080,
		ForestEdge_1080,
		WaterClose_1080,
		WriteReport,
		Done
	};

	enum class EPhase : uint8
	{
		Cleanup = 0,
		WaitCleanup,
		Setup,
		Settle,
		Fire,
		WaitCapture,
		WaitExtra
	};

	struct FRockPick
	{
		FString MeshName;
		FVector Center = FVector::ZeroVector;
		FVector Scale = FVector::OneVector;
		FVector BoxExtent = FVector::ZeroVector;
		float CamDistCm = 300.f;
		bool bValid = false;
	};

	EStep Step = EStep::Boot;
	EPhase Phase = EPhase::Cleanup;
	double StepStart = 0.0;
	int32 FramesInPhase = 0;
	bool bActive = false;
	bool bSetupDone = false;
	TArray<FStageShotTool::FShotRecord> Records;
	FString LastShotPath;
	FString PendingShotName;
	FString PendingReadyNote;
	bool bPendingReadyOk = false;
	FVector2D PrevViewportSize = FVector2D::ZeroVector;
	bool bResizedFor1080 = false;
	TWeakObjectPtr<ACameraActor> ShotCamera;
	FVector PlayerStartLoc = FVector::ZeroVector;
	FRockPick Rocks[3];
	int32 MaterialErrors = 0;
	int32 MaterialWarnings = 0;
	int32 ShaderErrors = 0;
	int32 ShaderWarnings = 0;
	int32 InstancedUsageWarns = 0;

	void Reset();
	void Tick(UFishingComponent* Fish, float DeltaTime);
	bool TakeShot(UWorld* World, const TCHAR* Name);
	void LogReady(const TCHAR* Scene, bool bOk, const FString& Detail);
	void AppendRecord(const TCHAR* Name, bool bOk, const FString& Note);
	void WriteReportFile() const;
	bool AdvanceAfterShot(double Now);
	void RestoreViewportSize();
	void EnsureCamera(UWorld* World);
	void PlaceCameraLookAt(UWorld* World, APlayerController* PC, const FVector& LookAt, const FVector& CamLoc);
	void DiscoverRocks(UWorld* World, const FVector& Origin);
	void LogRockChecklist() const;
	bool StageScene(UFishingComponent* Fish, APikeHunterCharacter* Char, FString& OutNote);
	FVector SnapGroundZ(UWorld* World, FVector Loc, float FallbackZ) const;
};

FWorldStageShotTool& PikeGetWorldStageShotTool();
void PikeTryStartWorldStageShots(UFishingComponent* Fish);

#endif
