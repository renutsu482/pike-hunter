// Pike Hunter - non-shipping staged screenshot tool (pike.shots).

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Fishing/FishingTypes.h"
#include "Progression/PlayerProfileComponent.h"

class UWorld;
class UFishingComponent;
class APikeHunterCharacter;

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

#endif
