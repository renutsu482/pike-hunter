// Pike Hunter - two-process listen server / client network autotest (phase 5.1).

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NetAutoTest.generated.h"

class ABoatDock;
class APikeHunterCharacter;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeNetTest, Log, All);

/**
 * Tickable world subsystem driven by CVar pike.net.autotest (non-shipping).
 * Mode 1: BASIC — two pawns visible, time/weather sync, movement, local-only UI,
 * server-authoritative boat boarding via Server_ToggleBoat.
 */
UCLASS()
class UNetAutoTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return false; }

private:

	enum class EPhase : uint8
	{
		WaitPlayers,
		HostSetupWeather,
		HostMoveRemote,
		HostSetupDock,
		HostWaitBoard,
		ClientWaitWeather,
		ClientWaitMove,
		ClientBoatReject,
		ClientWaitDock,
		ClientBoard,
		ClientVerifyUI,
		FinishOk,
		FinishFail,
		WaitClientLeave,
		Done
	};

	void TickHost(float DeltaTime);
	void TickClient(float DeltaTime);

	void CollectCharacters(TArray<APikeHunterCharacter*>& OutChars) const;
	APikeHunterCharacter* FindLocalCharacter() const;
	APikeHunterCharacter* FindRemoteCharacter() const;
	int32 CountPlayerControllers() const;
	int32 CountBoats() const;
	FVector ResolveMoveTarget() const;
	FVector ResolveDockLocation() const;
	ABoatDock* SpawnTempDock(const FVector& DockLoc);
	void PrepareClientBoatLoadout(APikeHunterCharacter* ClientChar);
	void Fail(const FString& Reason);
	void SucceedBasic();
	void FinishDone(bool bQuitProcess);

	EPhase Phase = EPhase::WaitPlayers;
	double PhaseStartTime = 0.0;
	double TestStartTime = 0.0;
	bool bStarted = false;
	bool bFailed = false;
	bool bBoatRejectTried = false;
	bool bLoggedWaiting = false;

	FVector MoveTarget = FVector::ZeroVector;
	FVector DockLocation = FVector::ZeroVector;

	TWeakObjectPtr<ABoatDock> TempDock;
	TWeakObjectPtr<APikeHunterCharacter> TrackedRemote;
};
