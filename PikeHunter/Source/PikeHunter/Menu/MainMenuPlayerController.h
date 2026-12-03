// Pike Hunter - main menu player controller (camera sway, UI, lobby RPCs).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MainMenuPlayerController.generated.h"

class ACameraActor;
class ALobbyState;
class UMainMenuWidget;

UCLASS()
class AMainMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

public:

	AMainMenuPlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupInputComponent() override;

	ALobbyState* FindLobbyState() const;
	UMainMenuWidget* GetMenuWidget() const { return MenuWidget; }

	/** Resolved continue / play target map package path (no OpenLevel). */
	FString ResolveContinueMapPath() const;
	bool HasSaveProfile() const;

	struct FMenuProfileSnapshot
	{
		bool bHasSave = false;
		int32 Level = 1;
		int32 Money = 0;
		FName LastLakeId = FName(TEXT("lake_01"));
		FString PlayerName = TEXT("Angler");
	};
	FMenuProfileSnapshot LoadMenuProfile() const;

	/** Autotest: last OpenLevel target recorded instead of traveling. */
	FString AutoTestPendingTravelMap;
	bool bAutoTestBlockTravel = false;
	bool bAutoTestQuitRequested = false;

	void RequestOpenLevel(const FString& MapPath);

	UFUNCTION(Server, Reliable)
	void Server_LobbyReportProfile(const FString& PlayerName, int32 Level);

	UFUNCTION(Server, Reliable)
	void Server_LobbySetReady(bool bReady);

	UFUNCTION(Server, Reliable)
	void Server_LobbySetLake(FName LakeId);

	UFUNCTION(Server, Reliable)
	void Server_LobbyStartGame();

	UFUNCTION(Client, Reliable)
	void Client_OnJoinedMenu();

	void HandleEscape();
	void HandleMenuNavigate(int32 Delta);
	void HandleMenuConfirm();

	/** Camera sway sampling for autotest / stage shots (does not re-enter Tick). */
	FVector GetMenuCameraLocation() const;
	FRotator GetMenuCameraRotation() const;
	void AdvanceMenuCameraSway(float DeltaSeconds);

#if !UE_BUILD_SHIPPING
	void AutoTest_TickMainMenu(float DeltaTime);
#endif

protected:

	UPROPERTY()
	TObjectPtr<UMainMenuWidget> MenuWidget;

	UPROPERTY()
	TObjectPtr<ACameraActor> MenuCamera;

	FVector CameraBaseLocation = FVector::ZeroVector;
	FRotator CameraBaseRotation = FRotator::ZeroRotator;
	float CameraSwayTime = 0.f;
	bool bCameraReady = false;

	void SetupMenuCamera();
	void ApplyCameraSway(float DeltaSeconds);
	void ApplyGoldenHour();
	void EnsureMenuWidget();
	void StartMenuAmbience();
	void StopMenuAmbience();
	void ReportProfileToLobby();

#if !UE_BUILD_SHIPPING
	bool bAutoTestQueued = false;
	bool bAutoTestFinished = false;
	int32 AutoTestPhase = 0;
	double AutoTestPhaseStart = 0.0;
#endif
};
