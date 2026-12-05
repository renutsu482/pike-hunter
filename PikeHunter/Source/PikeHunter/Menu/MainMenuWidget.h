// Pike Hunter - Slate-driven main menu, settings, multiplayer lobby and pause UI.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Menu/LobbyState.h"
#include "Net/PikeSessionSubsystem.h"
#include "MainMenuWidget.generated.h"

class AMainMenuPlayerController;
class SBox;
class SEditableTextBox;
class SPikeMenuButton;
class SPikeSlider;
class SPikeStepper;
class SPikeToast;
class SVerticalBox;

UENUM(BlueprintType)
enum class EMainMenuScreen : uint8
{
	Main,
	Settings,
	Multiplayer,
	HostForm,
	RoomList,
	Lobby,
	Pause
};

// Short staging-tool name requested by the shot API.
using EScreen = EMainMenuScreen;

UCLASS()
class UMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UMainMenuWidget(const FObjectInitializer& ObjectInitializer);

	void SetOwningMenuPC(AMainMenuPlayerController* InPC);
	void ShowMain();
	void ShowLobby();
	void HandleEscape();
	void Navigate(int32 Delta);
	void NavigateHorizontal(int32 Delta);
	void ConfirmSelection();

	/** Creates a pause-only instance usable by an in-game player controller. */
	static UMainMenuWidget* ShowPause(APlayerController* InPC);

	// Stage-shot controls. These never write a real save or create a real session.
	void ForceScreen(EMainMenuScreen InScreen);
	EMainMenuScreen GetCurrentScreen() const { return CurrentScreen; }
	/** Rebuild current screen after culture change so NSLOCTEXT labels refresh. */
	void RefreshAfterLanguageChange();
	void ForceSimulatedSave(bool bHasSave, int32 Level = 1, int32 Money = 0, FName LakeId = FName(TEXT("lake_01")));
	void ForceFakeSessions(const TArray<FPikeSessionInfo>& InSessions);
	void ForceLobbySlots(const TArray<FLobbySlot>& InSlots, bool bLocalHost = true,
		const FString& InRoomName = TEXT("Nordic Room"), FName InLakeId = FName(TEXT("lake_01")));
	void ClearShotStaging();
	int32 GetSelectableCount() const { return SelectableCount; }

	/** Autotest: record quit instead of leaving the process. */
	void RequestQuit();

#if !UE_BUILD_SHIPPING
	void AutoTest_RunMainMenu();
#endif

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	struct FProfileView
	{
		bool bHasSave = false;
		int32 Level = 1;
		int32 Money = 0;
		FName LakeId = FName(TEXT("lake_01"));
		FString PlayerName = TEXT("Angler");
	};

	TSharedRef<SWidget> BuildCurrentScreen();
	TSharedRef<SWidget> BuildMainScreen();
	TSharedRef<SWidget> BuildSettingsScreen();
	TSharedRef<SWidget> BuildMultiplayerScreen();
	TSharedRef<SWidget> BuildHostFormScreen();
	TSharedRef<SWidget> BuildRoomListScreen();
	TSharedRef<SWidget> BuildLobbyScreen();
	TSharedRef<SWidget> BuildPauseScreen();
	TSharedRef<SWidget> BuildScreenFrame(const FText& Title, const TSharedRef<SWidget>& Content,
		float Width1080 = 720.f, float Height1080 = 0.f);
	TSharedRef<SWidget> MakeButton(FName Icon, const FText& Label, TFunction<void()> Action,
		const FText& Subtitle = FText::GetEmpty(), bool bEnabled = true, bool bPrimary = false);
	TSharedRef<SWidget> MakeLakeCard(FName LakeId, int32 AllowedLevel, bool bForLobby);
	TSharedRef<SWidget> MakeLobbySlot(const FLobbySlot& LobbySlot);
	TSharedRef<SWidget> MakeSettingRow(const FText& Label, float Value, int32 Bus);
	TSharedRef<SWidget> MakeUnderwaterViewRow();
	TSharedRef<SWidget> MakeControlRow(const FText& Action, const FText& Keyboard, const FText& Gamepad);
	TSharedRef<SWidget> MakeGraphicsCycleRow(const FText& Label, const FText& ValueText, TFunction<void(int32)> OnCycle);
	TSharedRef<SWidget> BuildGraphicsSettingsBody();
	TSharedRef<SWidget> BuildAudioSettingsBody();
	TSharedRef<SWidget> BuildLanguageSettingsBody();
	TSharedRef<SWidget> BuildControlsSettingsBody();
	TSharedRef<SWidget> MakeSettingsTabButton(int32 TabIndex, FName Icon, const FText& Label);

	void RefreshScreen();
	void RefreshSelection();
	void SetScreen(EMainMenuScreen InScreen);
	void PlayUiSound(uint8 SoundIndex);
	void OpenSelectedLake();
	void CreateRoom();
	void FindRooms();
	void ConnectAddress();
	void JoinRoom(int32 SessionIndex);
	void LeaveLobby(bool bToMenu);
	void ToggleReady();
	void SetAudioVolume(int32 Bus, float Value100);
	void ShowToast(const FString& Text);
	FProfileView GetProfileView() const;
	FString GetLakeName(FName LakeId) const;
	TArray<FText> GetMainButtonLabels() const;
	UPikeSessionSubsystem* GetSessions() const;
	ALobbyState* GetLobby() const;
	bool IsLocalHost() const;
	int32 GetLocalLobbySlotIndex() const;

	UFUNCTION()
	void HandleSessionsFound(const TArray<FPikeSessionInfo>& Results);

	UFUNCTION()
	void HandleLobbyToast(const FString& Message);

	void HandleLobbyChanged();

	UPROPERTY()
	TObjectPtr<AMainMenuPlayerController> MenuPC;

	EMainMenuScreen CurrentScreen = EMainMenuScreen::Main;
	int32 SelectedIndex = 0;
	int32 SelectableCount = 0;
	/** 0 = Graphics, 1 = Audio, 2 = Language, 3 = Controls. */
	int32 SettingsTab = 0;
	int32 HostMaxPlayers = 4;
	FName HostLakeId = FName(TEXT("lake_01"));
	FString RoomNameText;
	FString AddressText = TEXT("127.0.0.1:7777");

	TSharedPtr<SBox> RootHost;
	TArray<TSharedPtr<SPikeMenuButton>> SelectableButtons;
	TArray<TFunction<void()>> SelectableActions;
	/** Parallel to SelectableActions: non-null = Left/Right cycles this row. */
	TArray<TFunction<void(int32)>> SelectableCycleActions;
	TSharedPtr<SEditableTextBox> RoomNameInput;
	TSharedPtr<SEditableTextBox> AddressInput;
	TSharedPtr<SPikeStepper> MaxPlayersStepper;
	TSharedPtr<SPikeToast> Toast;
	float ToastTime = 0.f;
	float LobbyRefreshAccumulator = 0.f;

	bool bUseSimulatedSave = false;
	FProfileView SimulatedProfile;
	bool bUseFakeSessions = false;
	TArray<FPikeSessionInfo> FakeSessions;
	bool bUseFakeLobby = false;
	TArray<FLobbySlot> FakeLobbySlots;
	bool bFakeLocalHost = true;
	FString FakeRoomName = TEXT("Nordic Room");
	FName FakeLobbyLakeId = FName(TEXT("lake_01"));

#if !UE_BUILD_SHIPPING
	bool bAutoTestRan = false;
	bool bAutoTestRunning = false;
#endif
};
