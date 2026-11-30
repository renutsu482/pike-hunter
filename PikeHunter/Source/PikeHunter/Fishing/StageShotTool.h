// Pike Hunter - non-shipping staged screenshot tool (pike.shots).

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

class UWorld;
class UFishingComponent;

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
		Done
	};

	EStep Step = EStep::Boot;
	int32 MenuPageIndex = 0;
	double StepStart = 0.0;
	int32 FramesInStep = 0;
	bool bShotTaken = false;
	bool bActive = false;
	TWeakObjectPtr<AActor> FrozenJump;

	void Reset();
	void Tick(UFishingComponent* Fish, float DeltaTime);
	bool TakeShot(UWorld* World, const TCHAR* Name);
	void FaceLake(APawn* Pawn);
};

FStageShotTool& PikeGetStageShotTool();
void PikeTryStartStageShots(UFishingComponent* Fish);

#endif
