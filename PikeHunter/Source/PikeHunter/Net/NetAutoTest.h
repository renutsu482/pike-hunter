// Pike Hunter - two/three-process listen server / client network autotest (phase 5).

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NetAutoTest.generated.h"

class ABoatDock;
class AFishVisual;
class ALure;
class APikeHunterCharacter;
class UFishingComponent;
class UPlayerProfileComponent;

DECLARE_LOG_CATEGORY_EXTERN(LogPikeNetTest, Log, All);

/**
 * Tickable world subsystem driven by CVar pike.net.autotest (non-shipping).
 * Mode 1: BASIC — pawns, weather, move, local-only UI, boat boarding.
 * Mode 2: FISHING — cast/bite/fight/catch sync with 1 host + 2 clients.
 * Mode 3: PROFILE — client disk profile upload + host snapshot round-trip (2 processes).
 * Mode 4: SESSION — HostSession / FindSessions / JoinSession / LeaveSession (LAN Null).
 *          Progress across OpenLevel/?listen/ClientTravel is kept in process statics
 *          (GameInstance subsystems also survive; world subsystem is recreated).
 * Mode 5: FOUR — 1 host + 3 clients: concurrent fish, dual boat, disconnect/reconnect,
 *          host lake travel, full-room PreLogin reject. Statics survive ServerTravel.
 * Mode 6: BOARD — host submits verified catch for client; client RPC fetch + local write reject.
 * Mode 7: TOURNAMENT — host + 2 clients: start reject, countdown/running sync, scores, rewards.
 * Mode 8: LOBBY — host + 2 clients on Lvl_MainMenu: CreateRoom/Find/Join, ALobbyState sync, ready/start.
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
		// Shared
		WaitPlayers,
		FinishOk,
		FinishFail,
		WaitClientLeave,
		Done,

		// Mode 1 host
		HostSetupWeather,
		HostMoveRemote,
		HostSetupDock,
		HostWaitBoard,

		// Mode 1 client
		ClientWaitWeather,
		ClientWaitMove,
		ClientBoatReject,
		ClientWaitDock,
		ClientBoard,
		ClientVerifyUI,

		// Mode 2 host
		HostFishPrep,
		HostFishWatchCast,
		HostFishForceBite,
		HostFishWatchFight,
		HostFishWatchSell,
		HostFishIsolation,
		HostFishVerify,

		// Mode 2 fisher client (PlayerId 1)
		FisherCast,
		FisherWaitBite,
		FisherHook,
		FisherWaitCatch,
		FisherSell,
		FisherDone,

		// Mode 2 observer client (PlayerId 2)
		ObserverWatchLure,
		ObserverCastOwn,
		ObserverVerify,
		ObserverDone,

		// Mode 3 host
		HostProfileWaitReady,
		HostProfileReward,
		HostProfileWaitPersist,
		HostProfileBadUpload,
		HostProfileVerify,

		// Mode 3 client
		ClientProfileWaitReady,
		ClientProfileWaitReward,
		ClientProfileCheckDisk,
		ClientProfileBadUpload,
		ClientProfileDone,

		// Mode 4 host / client (session)
		SessionHostCreate,
		SessionHostWaitPlayers,
		SessionHostVerify,
		SessionHostWaitLeave,
		SessionHostAfterLeave,
		SessionClientDelay,
		SessionClientFind,
		SessionClientJoinWait,
		SessionClientVerify,
		SessionClientLeave,
		SessionClientAfterLeave,

		// Mode 5 host / client (four-player stress)
		HostFourWaitReady,
		HostFourFish,
		HostFourBoat,
		HostFourWaitDisconnect,
		HostFourWaitReconnect,
		HostFourTravel,
		HostFourAfterTravel,
		HostFourFullRoom,
		ClientFourWaitReady,
		ClientFourFish,
		ClientFourBoat,
		ClientFourDisembark,
		ClientFourWaitTravel,
		ClientFourAfterTravel,
		ClientFourDisconnect,
		ClientFourReconnect,

		// Mode 6 host / client (leaderboard)
		HostBoardSubmit,
		HostBoardWaitClient,
		ClientBoardRequest,
		ClientBoardVerify,

		// Mode 7 host / client (tournament)
		HostTourneyRejectCheck,
		HostTourneyStart,
		HostTourneyRunning,
		HostTourneyScores,
		HostTourneyWaitFinish,
		HostTourneyIdleRestart,
		ClientTourneyReject,
		ClientTourneyWatch,
		ClientTourneyVerify
	};

	void TickHostBasic(float DeltaTime);
	void TickClientBasic(float DeltaTime);
	void TickHostFishing(float DeltaTime);
	void TickClientFishing(float DeltaTime);
	void TickHostProfile(float DeltaTime);
	void TickClientProfile(float DeltaTime);
	void TickHostSession(float DeltaTime);
	void TickClientSession(float DeltaTime);
	void TickHostFour(float DeltaTime);
	void TickClientFour(float DeltaTime);
	void TickHostBoard(float DeltaTime);
	void TickClientBoard(float DeltaTime);
	void TickHostTournament(float DeltaTime);
	void TickClientTournament(float DeltaTime);
	void TickHostLobby(float DeltaTime);
	void TickClientLobby(float DeltaTime);
	void SucceedSession();
	void SucceedFour();
	void SucceedBoard();
	void SucceedTournament();
	void SucceedLobby();
	void FinishDoneReconnect();
	void RunSessionUnitChecks();
	void RunFullRoomUnitCheck();
	bool AllProfilesReady(int32 ExpectedChars) const;
	void ResolveFourRemotes(
		APikeHunterCharacter*& OutA,
		APikeHunterCharacter*& OutB,
		APikeHunterCharacter*& OutC) const;

	void CollectCharacters(TArray<APikeHunterCharacter*>& OutChars) const;
	APikeHunterCharacter* FindLocalCharacter() const;
	APikeHunterCharacter* FindRemoteCharacter() const;
	APikeHunterCharacter* FindCharacterByPlayerId(int32 PlayerId) const;
	int32 GetLocalPlayerId() const;
	/** Sorted unique PlayerIds ascending; [0]=host typically, [1]=fisher, [2]=observer. */
	void CollectSortedPlayerIds(TArray<int32>& OutIds) const;
	/** 0=host-like, 1=fisher, 2=observer, -1=unknown. */
	int32 GetLocalClientRoleIndex() const;
	void ResolveFisherObserver(APikeHunterCharacter*& OutFisher, APikeHunterCharacter*& OutObserver) const;
	int32 CountPlayerControllers() const;
	int32 CountBoats() const;
	int32 CountLures() const;
	ALure* FindLureOwnedBy(const AActor* Owner) const;
	AFishVisual* FindFishVisualOwnedBy(const AActor* Owner) const;
	int32 CountFishVisualsOwnedBy(const AActor* Owner) const;
	UFishingComponent* GetFishing(APikeHunterCharacter* Char) const;
	UPlayerProfileComponent* GetProfile(APikeHunterCharacter* Char) const;
	FVector ResolveMoveTarget() const;
	FVector ResolveDockLocation() const;
	FVector ResolveCastSpot() const;
	ABoatDock* SpawnTempDock(const FVector& DockLoc);
	void PrepareClientBoatLoadout(APikeHunterCharacter* ClientChar);
	void FaceTowardWater(APikeHunterCharacter* Char) const;
	void Fail(const FString& Reason);
	void SucceedBasic();
	void SucceedFishing();
	void SucceedProfile();
	void FinishDone(bool bQuitProcess);

	EPhase Phase = EPhase::WaitPlayers;
	int32 ActiveMode = 0;
	double PhaseStartTime = 0.0;
	double TestStartTime = 0.0;
	bool bStarted = false;
	bool bFailed = false;
	/** Once true, Succeed* / FinishDone no longer re-log (stops tick spam). */
	bool bFinishedLogged = false;
	bool bBoatRejectTried = false;
	bool bLoggedWaiting = false;
	bool bCastStarted = false;
	bool bCastReleased = false;
	bool bHookSent = false;
	bool bSellSent = false;
	bool bObsCastStarted = false;
	bool bObsCastReleased = false;
	bool bHostForcedWater = false;
	bool bHostForcedBite = false;
	bool bHostForcedLand = false;
	bool bIsolationReady = false;
	bool bSawFisherProgress = false;
	bool bObsCancelChecked = false;
	bool bObsVisualChecked = false;
	bool bObsFishVisualSeen = false;
	bool bObsRodBendSeen = false;
	bool bObsFishJumpSeen = false;
	bool bObsSplashLureSeen = false;
	bool bObsSplashBigSeen = false;
	bool bObsUiOpenForbidden = false;
	bool bHostForcedJump = false;
	TWeakObjectPtr<AFishVisual> TrackedFisherFishVisual;

	int32 BaselineFisherMoney = 0;
	int32 BaselineFisherXp = 0;
	int32 BaselineObserverMoney = 0;
	int32 BaselineObserverXp = 0;
	int32 FisherMoneyBeforeSell = 0;
	float BaselineRemoteFightTension = -1.f;
	int32 ProfileMoneyAfterReady = 0;
	int32 ProfileXpAfterReady = 0;
	int32 ProfileMoneyAfterReward = 0;
	int32 ProfileXpAfterReward = 0;
	bool bProfileRewardApplied = false;
	bool bProfileBadUploadTried = false;
	bool bSessionHostRequested = false;
	bool bSessionJoinRequested = false;
	bool bSessionLeaveRequested = false;
	bool bSessionUnitChecked = false;
	bool bFourFishForced = false;
	bool bFourBoatSetup = false;
	bool bFourTravelRequested = false;
	bool bFourBoatInputSent = false;
	bool bFourDisembarkTried = false;
	bool bFourHostLevelBoosted = false;
	bool bBoardSubmitted = false;
	bool bBoardRequestSent = false;
	bool bBoardClientWriteTried = false;
	FString BoardClientPlayerName;
	bool bTourneyClientRejectTried = false;
	bool bTourneyHostStarted = false;
	bool bTourneyCatchesAdded = false;
	bool bTourneySecondStartTried = false;
	bool bTourneyRewardChecked = false;
	bool bTourneyRestartOk = false;
	int32 TourneyHostMoneyBefore = 0;
	int32 TourneyC1MoneyBefore = 0;
	int32 TourneyC2MoneyBefore = 0;
	int32 TourneyHostMoneyAfter = 0;
	int32 TourneyHostSeasonPtsBefore = 0;
	int32 TourneyC1SeasonPtsBefore = 0;
	int32 TourneyC2SeasonPtsBefore = 0;
	double SessionFindStartedAt = 0.0;
	double SessionLastFindAt = 0.0;

	FVector MoveTarget = FVector::ZeroVector;
	FVector DockLocation = FVector::ZeroVector;

	TWeakObjectPtr<ABoatDock> TempDock;
	TWeakObjectPtr<APikeHunterCharacter> TrackedRemote;
	TWeakObjectPtr<APikeHunterCharacter> TrackedFisher;
	TWeakObjectPtr<APikeHunterCharacter> TrackedObserver;
	TWeakObjectPtr<APikeHunterCharacter> TrackedRemoteB;
	TWeakObjectPtr<APikeHunterCharacter> TrackedRemoteC;
};
