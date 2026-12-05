// Pike Hunter - main menu / settings / multiplayer / lobby / pause UI.

#include "Menu/MainMenuWidget.h"
#include "Menu/LobbyState.h"
#include "Menu/MainMenuGameMode.h"
#include "Menu/MainMenuPlayerController.h"
#include "Audio/PikeAudioSubsystem.h"
#include "Audio/PikeAudioTypes.h"
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Lake/LakeCatalog.h"
#include "Fishing/UnderwaterSettings.h"
#include "Menu/PikeGraphicsSettings.h"
#include "Menu/PikeLanguageSettings.h"
#include "Net/PikeSessionSubsystem.h"
#include "UI/PikeUITheme.h"
#include "UI/PikeWidgets.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

UMainMenuWidget::UMainMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

void UMainMenuWidget::SetOwningMenuPC(AMainMenuPlayerController* InPC)
{
	MenuPC = InPC;
}

void UMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	FPikeUITheme::EnsureInitialized();
	FPikeLanguageSettings::EnsureAppliedAtStartup();
	FPikeGraphicsSettings::EnsureAppliedAtStartup();
	if (UPikeSessionSubsystem* Sess = GetSessions())
	{
		Sess->OnSessionsFound.AddDynamic(this, &UMainMenuWidget::HandleSessionsFound);
	}
	if (ALobbyState* Lobby = GetLobby())
	{
		Lobby->OnLobbyToast.AddUniqueDynamic(this, &UMainMenuWidget::HandleLobbyToast);
	}
	SetKeyboardFocus();
}

void UMainMenuWidget::NativeDestruct()
{
	if (UPikeSessionSubsystem* Sess = GetSessions())
	{
		Sess->OnSessionsFound.RemoveDynamic(this, &UMainMenuWidget::HandleSessionsFound);
	}
	if (ALobbyState* Lobby = GetLobby())
	{
		Lobby->OnLobbyToast.RemoveDynamic(this, &UMainMenuWidget::HandleLobbyToast);
	}
	Super::NativeDestruct();
}

void UMainMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (ToastTime > 0.f)
	{
		ToastTime -= InDeltaTime;
		if (ToastTime <= 0.f && Toast.IsValid())
		{
			Toast->SetOpacity(0.f);
		}
	}
	if (CurrentScreen == EMainMenuScreen::Lobby)
	{
		LobbyRefreshAccumulator += InDeltaTime;
		if (LobbyRefreshAccumulator > 0.5f)
		{
			LobbyRefreshAccumulator = 0.f;
			RefreshScreen();
		}
	}
}

TSharedRef<SWidget> UMainMenuWidget::RebuildWidget()
{
	FPikeUITheme::EnsureInitialized();
	return SAssignNew(RootHost, SBox)
	[
		BuildCurrentScreen()
	];
}

void UMainMenuWidget::ShowMain()
{
	SetScreen(EMainMenuScreen::Main);
}

void UMainMenuWidget::ShowLobby()
{
	SetScreen(EMainMenuScreen::Lobby);
}

UMainMenuWidget* UMainMenuWidget::ShowPause(APlayerController* InPC)
{
	if (!InPC || !InPC->IsLocalController())
	{
		return nullptr;
	}
	UMainMenuWidget* W = CreateWidget<UMainMenuWidget>(InPC, UMainMenuWidget::StaticClass());
	if (!W)
	{
		return nullptr;
	}
	W->AddToViewport(120);
	W->SetScreen(EMainMenuScreen::Pause);
	InPC->bShowMouseCursor = true;
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	InPC->SetInputMode(Mode);
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(InPC->GetWorld()))
	{
		Audio->SetMenuOpen(true);
		Audio->Play2D(EPikeSound::UiOpen);
	}
	return W;
}

void UMainMenuWidget::ForceScreen(EMainMenuScreen InScreen)
{
	SetScreen(InScreen);
}

void UMainMenuWidget::RefreshAfterLanguageChange()
{
	RefreshScreen();
}

void UMainMenuWidget::ForceSimulatedSave(bool bHasSave, int32 Level, int32 Money, FName LakeId)
{
	bUseSimulatedSave = true;
	SimulatedProfile.bHasSave = bHasSave;
	SimulatedProfile.Level = FMath::Max(1, Level);
	SimulatedProfile.Money = Money;
	SimulatedProfile.LakeId = LakeId.IsNone() ? FName(TEXT("lake_01")) : LakeId;
	RefreshScreen();
}

void UMainMenuWidget::ForceFakeSessions(const TArray<FPikeSessionInfo>& InSessions)
{
	bUseFakeSessions = true;
	FakeSessions = InSessions;
	SetScreen(EMainMenuScreen::RoomList);
}

void UMainMenuWidget::ForceLobbySlots(const TArray<FLobbySlot>& InSlots, bool bLocalHost,
	const FString& InRoomName, FName InLakeId)
{
	bUseFakeLobby = true;
	FakeLobbySlots = InSlots;
	bFakeLocalHost = bLocalHost;
	FakeRoomName = InRoomName;
	FakeLobbyLakeId = InLakeId;
	SetScreen(EMainMenuScreen::Lobby);
}

void UMainMenuWidget::ClearShotStaging()
{
	bUseFakeSessions = false;
	bUseFakeLobby = false;
	FakeSessions.Reset();
	FakeLobbySlots.Reset();
	bFakeLocalHost = true;
}

void UMainMenuWidget::RequestQuit()
{
	if (MenuPC && MenuPC->bAutoTestBlockTravel)
	{
		MenuPC->bAutoTestQuitRequested = true;
		return;
	}
	if (APlayerController* PC = GetOwningPlayer())
	{
		UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
	}
}

void UMainMenuWidget::SetScreen(EMainMenuScreen InScreen)
{
	CurrentScreen = InScreen;
	SelectedIndex = 0;
	RefreshScreen();
}

void UMainMenuWidget::RefreshScreen()
{
	SelectableButtons.Reset();
	SelectableActions.Reset();
	SelectableCycleActions.Reset();
	SelectableCount = 0;
	if (RootHost.IsValid())
	{
		RootHost->SetContent(BuildCurrentScreen());
	}
	RefreshSelection();
}

void UMainMenuWidget::RefreshSelection()
{
	for (int32 i = 0; i < SelectableButtons.Num(); ++i)
	{
		if (SelectableButtons[i].IsValid())
		{
			SelectableButtons[i]->SetSelected(i == SelectedIndex);
		}
	}
}

TSharedRef<SWidget> UMainMenuWidget::BuildCurrentScreen()
{
	switch (CurrentScreen)
	{
	case EMainMenuScreen::Settings: return BuildSettingsScreen();
	case EMainMenuScreen::Multiplayer: return BuildMultiplayerScreen();
	case EMainMenuScreen::HostForm: return BuildHostFormScreen();
	case EMainMenuScreen::RoomList: return BuildRoomListScreen();
	case EMainMenuScreen::Lobby: return BuildLobbyScreen();
	case EMainMenuScreen::Pause: return BuildPauseScreen();
	default: return BuildMainScreen();
	}
}

UMainMenuWidget::FProfileView UMainMenuWidget::GetProfileView() const
{
	if (bUseSimulatedSave)
	{
		return SimulatedProfile;
	}
	if (MenuPC)
	{
		const auto Snap = MenuPC->LoadMenuProfile();
		FProfileView V;
		V.bHasSave = Snap.bHasSave;
		V.Level = Snap.Level;
		V.Money = Snap.Money;
		V.LakeId = Snap.LastLakeId;
		V.PlayerName = Snap.PlayerName;
		return V;
	}
	return FProfileView();
}

FString UMainMenuWidget::GetLakeName(FName LakeId) const
{
	if (const FLakeDef* Def = ULakeCatalog::Get() ? ULakeCatalog::Get()->Find(LakeId) : nullptr)
	{
		return Def->DisplayName.ToString();
	}
	return LakeId.ToString();
}

UPikeSessionSubsystem* UMainMenuWidget::GetSessions() const
{
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UPikeSessionSubsystem>() : nullptr;
}

ALobbyState* UMainMenuWidget::GetLobby() const
{
	if (MenuPC)
	{
		return MenuPC->FindLobbyState();
	}
	for (TActorIterator<ALobbyState> It(GetWorld()); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void UMainMenuWidget::PlayUiSound(uint8 SoundIndex)
{
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Audio->Play2D(static_cast<EPikeSound>(SoundIndex));
	}
}

TSharedRef<SWidget> UMainMenuWidget::MakeButton(FName Icon, const FText& Label, TFunction<void()> Action,
	const FText& Subtitle, bool bEnabled, bool bPrimary)
{
	const int32 Index = SelectableButtons.Num();
	TSharedPtr<SPikeMenuButton> Btn;
	SAssignNew(Btn, SPikeMenuButton)
		.Icon(Icon)
		.Label(Label)
		.Subtitle(Subtitle)
		.bEnabled(bEnabled)
		.bPrimary(bPrimary)
		.OnClicked_Lambda([this, Index]()
		{
			SelectedIndex = Index;
			RefreshSelection();
			PlayUiSound(static_cast<uint8>(EPikeSound::UiConfirm));
			if (SelectableActions.IsValidIndex(SelectedIndex))
			{
				SelectableActions[SelectedIndex]();
			}
		})
		.OnHovered_Lambda([this, Index]()
		{
			if (SelectedIndex != Index)
			{
				SelectedIndex = Index;
				RefreshSelection();
				PlayUiSound(static_cast<uint8>(EPikeSound::UiClick));
			}
		});
	SelectableButtons.Add(Btn);
	SelectableActions.Add(MoveTemp(Action));
	SelectableCycleActions.Add(TFunction<void(int32)>());
	SelectableCount = SelectableButtons.Num();
	return Btn.ToSharedRef();
}

TSharedRef<SWidget> UMainMenuWidget::BuildMainScreen()
{
	const FProfileView Profile = GetProfileView();
	TSharedRef<SVerticalBox> Buttons = SNew(SVerticalBox);

	auto AddBtn = [&](const TSharedRef<SWidget>& W)
	{
		Buttons->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(12.f))[W];
	};

	if (Profile.bHasSave)
	{
		AddBtn(MakeButton(FName(TEXT("play_arrow")), NSLOCTEXT("PikeUI", "Continue", "Continue"),
			[this]() { OpenSelectedLake(); }, FText::GetEmpty(), true, true));
	}
	else
	{
		AddBtn(MakeButton(FName(TEXT("play_arrow")), NSLOCTEXT("PikeUI", "Play", "Play"),
			[this]()
			{
				if (MenuPC) { MenuPC->RequestOpenLevel(TEXT("/Game/Lake/Lvl_Lake01")); }
				PlayUiSound(static_cast<uint8>(EPikeSound::UiConfirm));
			}, FText::GetEmpty(), true, true));
	}
	AddBtn(MakeButton(FName(TEXT("public")), NSLOCTEXT("PikeUI", "Multiplayer", "Multiplayer"),
		[this]() { SetScreen(EMainMenuScreen::Multiplayer); PlayUiSound(static_cast<uint8>(EPikeSound::UiOpen)); }));
	AddBtn(MakeButton(FName(TEXT("settings")), NSLOCTEXT("PikeUI", "Settings", "Settings"),
		[this]() { SetScreen(EMainMenuScreen::Settings); PlayUiSound(static_cast<uint8>(EPikeSound::UiOpen)); }));
	AddBtn(MakeButton(FName(TEXT("logout")), NSLOCTEXT("PikeUI", "Quit", "Quit"),
		[this]() { RequestQuit(); }));

	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(10.f))
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("PikeUI", "Logo", "PIKE HUNTER"))
			.Font(FPikeUITheme::FontDisplay(FPikeUITheme::LogoPx))
			.ColorAndOpacity(FSlateColor(FLinearColor::White))
			.ShadowOffset(FVector2D(0.f, 2.f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(28.f))
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("PikeUI", "Tagline", "A chill-competitive fishing game"))
			.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Buttons
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNullWidget::NullWidget
		];

	if (Profile.bHasSave)
	{
		Column->AddSlot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(16.f), 0.f, 0.f)
		[
			SNew(SBorder)
			.BorderImage(&FPikeUITheme::PanelFillBrush())
			.BorderBackgroundColor(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.08f)))
			.Padding(FMargin(FPikeUITheme::Scaled(14.f), FPikeUITheme::Scaled(12.f)))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("Lv %d"), Profile.Level)))
					.Font(FPikeUITheme::FontNumber(FPikeUITheme::EmphasisPx))
					.ColorAndOpacity(FSlateColor(FPikeUITheme::Accent()))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(4.f), 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(GetLakeName(Profile.LakeId)))
					.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
					.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
					.AutoWrapText(true)
				]
			]
		];
	}

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Fill)
		[
			SNew(SBox)
			.WidthOverride_Lambda([]()
			{
				float W = 1920.f;
				if (GEngine && GEngine->GameViewport)
				{
					FVector2D Size = FVector2D::ZeroVector;
					GEngine->GameViewport->GetViewportSize(Size);
					if (Size.X > 1.f)
					{
						W = Size.X;
					}
				}
				return FMath::Max(320.f, W * 0.30f);
			})
			[
				SNew(SBorder)
				.BorderImage(&FPikeUITheme::WhiteBrush())
				.BorderBackgroundColor(FSlateColor(FPikeUITheme::GlassPanelBg()))
				.Padding(FMargin(FPikeUITheme::Scaled(40.f), FPikeUITheme::Scaled(48.f),
					FPikeUITheme::Scaled(32.f), FPikeUITheme::Scaled(36.f)))
				[
					Column
				]
			]
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(FPikeUITheme::Scaled(28.f)))
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("PikeUI", "Version", "v0.9 · UE 5.8"))
			.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
		];
}

TSharedRef<SWidget> UMainMenuWidget::MakeSettingRow(const FText& Label, float Value, int32 Bus)
{
	return SNew(SBox)
		.MinDesiredHeight(FPikeUITheme::Scaled(FPikeUITheme::SettingsRowHeightPx))
		.Padding(FMargin(0.f, 0.f, 0.f, FPikeUITheme::Scaled(10.f)))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.38f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
				.AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().FillWidth(0.62f).VAlign(VAlign_Center)
			[
				SNew(SPikeSlider)
				.Value(Value)
				.OnValueChanged_Lambda([this, Bus](float V) { SetAudioVolume(Bus, V); })
			]
		];
}

TSharedRef<SWidget> UMainMenuWidget::MakeUnderwaterViewRow()
{
	const EUnderwaterViewMode Current = FPikeUnderwaterSettings::Get();
	auto MakeOpt = [this, Current](EUnderwaterViewMode Mode, const FText& Label) -> TSharedRef<SWidget>
	{
		const bool bOn = Current == Mode;
		return SNew(SBox)
			.Padding(FMargin(0.f, 0.f, FPikeUITheme::Scaled(8.f), 0.f))
			[
				SNew(SPikeMenuButton)
				.Icon(NAME_None)
				.Label(Label)
				.bSelected(bOn)
				.OnClicked_Lambda([this, Mode]()
				{
					FPikeUnderwaterSettings::Set(Mode);
					PlayUiSound(static_cast<uint8>(EPikeSound::UiClick));
					RefreshScreen();
				})
			];
	};

	// Label on its own row, options below — avoids clipping inside the pause card.
	return SNew(SBox)
		.Padding(FMargin(0.f, 0.f, 0.f, FPikeUITheme::Scaled(8.f)))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(6.f))
			[
				SNew(STextBlock)
				.Text(NSLOCTEXT("PikeUI", "UnderwaterView", "Underwater view"))
				.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeOpt(EUnderwaterViewMode::Off, NSLOCTEXT("PikeUI", "UwOff", "Off"))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeOpt(EUnderwaterViewMode::Corner, NSLOCTEXT("PikeUI", "UwCorner", "Corner"))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					MakeOpt(EUnderwaterViewMode::FullscreenFlash, NSLOCTEXT("PikeUI", "UwFlash", "Fullscreen flash"))
				]
			]
		];
}

TSharedRef<SWidget> UMainMenuWidget::MakeControlRow(const FText& Action, const FText& Keyboard, const FText& Gamepad)
{
	return SNew(SBox)
		.MinDesiredHeight(FPikeUITheme::Scaled(FPikeUITheme::SettingsRowHeightPx))
		.Padding(FMargin(0.f, 0.f, 0.f, FPikeUITheme::Scaled(8.f)))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.42f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Action)
				.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
				.AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().FillWidth(0.32f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Keyboard)
				.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
			]
			+ SHorizontalBox::Slot().FillWidth(0.26f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Gamepad)
				.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
				.ColorAndOpacity(FSlateColor(FPikeUITheme::Accent()))
			]
		];
}

TSharedRef<SWidget> UMainMenuWidget::MakeGraphicsCycleRow(const FText& Label, const FText& ValueText, TFunction<void(int32)> OnCycle)
{
	const int32 Index = SelectableButtons.Num();
	TSharedPtr<SPikeMenuButton> Btn;
	const FText Combined = FText::Format(
		NSLOCTEXT("PikeUI", "GfxCycleFmt", "{0}:  ◀  {1}  ▶"),
		Label, ValueText);
	SAssignNew(Btn, SPikeMenuButton)
		.Icon(NAME_None)
		.Label(Combined)
		.bSelected(false)
		.OnClicked_Lambda([this, Index]()
		{
			SelectedIndex = Index;
			RefreshSelection();
			PlayUiSound(static_cast<uint8>(EPikeSound::UiClick));
			if (SelectableCycleActions.IsValidIndex(SelectedIndex) && SelectableCycleActions[SelectedIndex])
			{
				SelectableCycleActions[SelectedIndex](+1);
			}
		})
		.OnHovered_Lambda([this, Index]()
		{
			if (SelectedIndex != Index)
			{
				SelectedIndex = Index;
				RefreshSelection();
				PlayUiSound(static_cast<uint8>(EPikeSound::UiClick));
			}
		});
	SelectableButtons.Add(Btn);
	SelectableActions.Add([this, Index]()
	{
		if (SelectableCycleActions.IsValidIndex(Index) && SelectableCycleActions[Index])
		{
			SelectableCycleActions[Index](+1);
		}
	});
	SelectableCycleActions.Add(MoveTemp(OnCycle));
	SelectableCount = SelectableButtons.Num();

	return SNew(SBox)
		.MinDesiredHeight(FPikeUITheme::Scaled(FPikeUITheme::SettingsRowHeightPx))
		.Padding(FMargin(0.f, 0.f, 0.f, FPikeUITheme::Scaled(8.f)))
		[
			Btn.ToSharedRef()
		];
}

TSharedRef<SWidget> UMainMenuWidget::MakeSettingsTabButton(int32 TabIndex, FName Icon, const FText& Label)
{
	const bool bOn = SettingsTab == TabIndex;
	return MakeButton(Icon, Label,
		[this, TabIndex]()
		{
			SettingsTab = TabIndex;
			SelectedIndex = 0;
			RefreshScreen();
			PlayUiSound(static_cast<uint8>(EPikeSound::UiClick));
		},
		FText::GetEmpty(), true, bOn);
}

TSharedRef<SWidget> UMainMenuWidget::BuildGraphicsSettingsBody()
{
	FPikeGraphicsSettings::EnsureAppliedAtStartup();

	auto CycleAndRefresh = [this](TFunction<void(int32)> Cycle)
	{
		return TFunction<void(int32)>([this, Cycle](int32 Delta)
		{
			Cycle(Delta);
			PlayUiSound(static_cast<uint8>(EPikeSound::UiClick));
			RefreshScreen();
		});
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "GfxQuality", "Quality"),
				FPikeGraphicsSettings::OverallQualityLabel(),
				CycleAndRefresh([](int32 Delta)
				{
					int32 Q = FPikeGraphicsSettings::GetOverallQuality();
					if (Q < 0)
					{
						Q = 2;
					}
					Q = (Q + Delta) % 4;
					if (Q < 0) { Q += 4; }
					FPikeGraphicsSettings::SetOverallQuality(Q);
				}))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "GfxWindow", "Window mode"),
				FPikeGraphicsSettings::WindowModeLabel(),
				CycleAndRefresh([](int32 Delta) { FPikeGraphicsSettings::CycleWindowMode(Delta); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "GfxResolution", "Resolution"),
				FPikeGraphicsSettings::ResolutionLabel(),
				CycleAndRefresh([](int32 Delta) { FPikeGraphicsSettings::CycleResolution(Delta); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "GfxVSync", "VSync"),
				FPikeGraphicsSettings::VSyncLabel(),
				CycleAndRefresh([](int32 Delta) { FPikeGraphicsSettings::CycleVSync(Delta); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "GfxFpsCap", "FPS limit"),
				FPikeGraphicsSettings::FrameRateLimitLabel(),
				CycleAndRefresh([](int32 Delta) { FPikeGraphicsSettings::CycleFrameRateLimit(Delta); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "GfxShadows", "Shadows"),
				FPikeGraphicsSettings::QualityLevelLabel(FPikeGraphicsSettings::GetShadowQuality()),
				CycleAndRefresh([](int32 Delta) { FPikeGraphicsSettings::CycleShadowQuality(Delta); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "GfxFoliage", "Foliage"),
				FPikeGraphicsSettings::QualityLevelLabel(FPikeGraphicsSettings::GetFoliageQuality()),
				CycleAndRefresh([](int32 Delta) { FPikeGraphicsSettings::CycleFoliageQuality(Delta); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "GfxViewDist", "View distance"),
				FPikeGraphicsSettings::QualityLevelLabel(FPikeGraphicsSettings::GetViewDistanceQuality()),
				CycleAndRefresh([](int32 Delta) { FPikeGraphicsSettings::CycleViewDistanceQuality(Delta); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "GfxAA", "Anti-aliasing"),
				FPikeGraphicsSettings::QualityLevelLabel(FPikeGraphicsSettings::GetAntiAliasingQuality()),
				CycleAndRefresh([](int32 Delta) { FPikeGraphicsSettings::CycleAntiAliasingQuality(Delta); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "GfxScreenPct", "Render scale"),
				FPikeGraphicsSettings::ScreenPercentageLabel(),
				CycleAndRefresh([](int32 Delta) { FPikeGraphicsSettings::CycleScreenPercentage(Delta); }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(10.f), 0.f, 0.f)
		[
			MakeButton(FName(TEXT("refresh")), NSLOCTEXT("PikeUI", "GfxReset", "Reset to defaults"),
				[this]()
				{
					FPikeGraphicsSettings::ResetToDefaults();
					PlayUiSound(static_cast<uint8>(EPikeSound::UiConfirm));
					RefreshScreen();
				})
		];
}

TSharedRef<SWidget> UMainMenuWidget::BuildAudioSettingsBody()
{
	float Master = 80.f, Ui = 70.f, Sfx = 90.f, Amb = 60.f;
	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
	{
		Master = Audio->GetMasterVolume() * 100.f;
		Ui = Audio->GetUiVolume() * 100.f;
		Sfx = Audio->GetSfxVolume() * 100.f;
		Amb = Audio->GetAmbientVolume() * 100.f;
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingRow(NSLOCTEXT("PikeUI", "VolMaster", "Master"), Master, 0)]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingRow(NSLOCTEXT("PikeUI", "VolUi", "Interface"), Ui, 1)]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingRow(NSLOCTEXT("PikeUI", "VolSfx", "Effects"), Sfx, 2)]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingRow(NSLOCTEXT("PikeUI", "VolAmb", "Ambience"), Amb, 3)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(12.f), 0.f, 0.f)
		[
			MakeUnderwaterViewRow()
		];
}

TSharedRef<SWidget> UMainMenuWidget::BuildLanguageSettingsBody()
{
	FPikeLanguageSettings::EnsureAppliedAtStartup();
	auto CycleAndRefresh = [this](TFunction<void(int32)> Cycle)
	{
		return TFunction<void(int32)>([this, Cycle](int32 Delta)
		{
			Cycle(Delta);
			PlayUiSound(static_cast<uint8>(EPikeSound::UiClick));
			RefreshScreen();
		});
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeGraphicsCycleRow(
				NSLOCTEXT("PikeUI", "Language", "Language"),
				FPikeLanguageSettings::CultureLabel(),
				CycleAndRefresh([](int32 Delta) { FPikeLanguageSettings::CycleCulture(Delta); }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(12.f), 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("PikeUI", "LangHint", "Use Left / Right to switch. Turkish and English are supported."))
			.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
			.AutoWrapText(true)
		];
}

TSharedRef<SWidget> UMainMenuWidget::BuildControlsSettingsBody()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeControlRow(
				NSLOCTEXT("PikeUI", "CtrlCast", "Cast"),
				NSLOCTEXT("PikeUI", "CtrlCastKb", "LMB hold"),
				NSLOCTEXT("PikeUI", "CtrlCastPad", "RT"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeControlRow(
				NSLOCTEXT("PikeUI", "CtrlReel", "Reel"),
				NSLOCTEXT("PikeUI", "CtrlReelKb", "LMB"),
				NSLOCTEXT("PikeUI", "CtrlReelPad", "A"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeControlRow(
				NSLOCTEXT("PikeUI", "CtrlPayOut", "Pay out line"),
				NSLOCTEXT("PikeUI", "CtrlPayOutKb", "RMB"),
				NSLOCTEXT("PikeUI", "CtrlPayOutPad", "B"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeControlRow(
				NSLOCTEXT("PikeUI", "CtrlCounter", "Counter pressure"),
				NSLOCTEXT("PikeUI", "CtrlCounterKb", "A / D"),
				NSLOCTEXT("PikeUI", "CtrlCounterPad", "D-pad"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeControlRow(
				NSLOCTEXT("PikeUI", "CtrlMenu", "Menu"),
				NSLOCTEXT("PikeUI", "CtrlMenuKb", "Tab"),
				NSLOCTEXT("PikeUI", "CtrlMenuPad", "Menu"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeControlRow(
				NSLOCTEXT("PikeUI", "CtrlBoat", "Boat"),
				NSLOCTEXT("PikeUI", "CtrlBoatKb", "B"),
				NSLOCTEXT("PikeUI", "CtrlBoatPad", "Back"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeControlRow(
				NSLOCTEXT("PikeUI", "CtrlCatch", "Sell / Trophy / Release"),
				NSLOCTEXT("PikeUI", "CtrlCatchKb", "F / T / G"),
				NSLOCTEXT("PikeUI", "CtrlCatchPad", "Y / X / B"))
		];
}

TSharedRef<SWidget> UMainMenuWidget::BuildSettingsScreen()
{
	TSharedRef<SVerticalBox> Tabs = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(8.f))
		[
			MakeSettingsTabButton(0, FName(TEXT("tune")), NSLOCTEXT("PikeUI", "GfxTab", "Graphics"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(8.f))
		[
			MakeSettingsTabButton(1, FName(TEXT("volume_up")), NSLOCTEXT("PikeUI", "AudioTab", "Audio"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(8.f))
		[
			MakeSettingsTabButton(2, FName(TEXT("language")), NSLOCTEXT("PikeUI", "LangTab", "Language"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSettingsTabButton(3, FName(TEXT("sports_esports")), NSLOCTEXT("PikeUI", "ControlsTab", "Controls"))
		];

	TSharedRef<SWidget> TabBody = SNullWidget::NullWidget;
	switch (SettingsTab)
	{
	case 1: TabBody = BuildAudioSettingsBody(); break;
	case 2: TabBody = BuildLanguageSettingsBody(); break;
	case 3: TabBody = BuildControlsSettingsBody(); break;
	default: TabBody = BuildGraphicsSettingsBody(); break;
	}

	TSharedRef<SHorizontalBox> ContentRow = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, FPikeUITheme::Scaled(20.f), 0.f)
		[
			SNew(SBox)
			.WidthOverride(FPikeUITheme::Scaled(280.f))
			[
				Tabs
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SBox)
			[
				SNew(SScrollBox)
				.Orientation(Orient_Vertical)
				.ScrollBarAlwaysVisible(true)
				+ SScrollBox::Slot()
				[
					TabBody
				]
			]
		];

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			ContentRow
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(16.f), 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, FPikeUITheme::Scaled(12.f), 0.f)
			[
				MakeButton(FName(TEXT("arrow_back")), NSLOCTEXT("PikeUI", "Back", "Back"),
					[this]() { SetScreen(EMainMenuScreen::Main); PlayUiSound(static_cast<uint8>(EPikeSound::UiClose)); })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				MakeButton(FName(TEXT("check")), NSLOCTEXT("PikeUI", "ApplySave", "Apply / Save"),
					[this]()
					{
						FPikeGraphicsSettings::EnsureAppliedAtStartup();
						FPikeLanguageSettings::EnsureAppliedAtStartup();
						if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
						{
							Audio->RefreshAmbientVolumes();
						}
						ShowToast(NSLOCTEXT("PikeUI", "SettingsSaved", "Settings saved").ToString());
						PlayUiSound(static_cast<uint8>(EPikeSound::UiConfirm));
					},
					FText::GetEmpty(), true, true)
			]
		];

	// >=55% of 1600px at 900p UI scale (Scaled clamp uses H/1080): 1400 * (900/1080) ≈ 1167 px.
	return BuildScreenFrame(NSLOCTEXT("PikeUI", "SettingsTitle", "Settings"), Body, 1400.f, 820.f);
}

TSharedRef<SWidget> UMainMenuWidget::BuildMultiplayerScreen()
{
	TSharedRef<SHorizontalBox> Cards = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, FPikeUITheme::Scaled(16.f), 0.f)
		[
			SNew(SPikePanel).Padding(FMargin(18.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("PikeUI", "HostCard", "Host a room"))
					.Font(FPikeUITheme::FontDisplay(FPikeUITheme::TitlePx))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(16.f), 0.f, 0.f)
				[
					MakeButton(FName(TEXT("add")), NSLOCTEXT("PikeUI", "HostSetup", "Set up room"),
						[this]()
						{
							const FProfileView P = GetProfileView();
							RoomNameText = FString::Printf(TEXT("%s's room"), *P.PlayerName);
							SetScreen(EMainMenuScreen::HostForm);
						})
				]
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SPikePanel).Padding(FMargin(18.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("PikeUI", "JoinCard", "Join a room"))
					.Font(FPikeUITheme::FontDisplay(FPikeUITheme::TitlePx))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(16.f), 0.f, 0.f)
				[
					MakeButton(FName(TEXT("search")), NSLOCTEXT("PikeUI", "FindRooms", "Find rooms"),
						[this]() { FindRooms(); })
				]
			]
		];

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Cards]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(24.f), 0.f, 0.f)
		[
			MakeButton(FName(TEXT("arrow_back")), NSLOCTEXT("PikeUI", "Back", "Back"),
				[this]() { SetScreen(EMainMenuScreen::Main); PlayUiSound(static_cast<uint8>(EPikeSound::UiClose)); })
		];
	return BuildScreenFrame(NSLOCTEXT("PikeUI", "MultiplayerTitle", "Multiplayer"), Body, 1000.f, 560.f);
}

TSharedRef<SWidget> UMainMenuWidget::MakeLakeCard(FName LakeId, int32 AllowedLevel, bool bForLobby)
{
	const FLakeDef* Def = ULakeCatalog::Get() ? ULakeCatalog::Get()->Find(LakeId) : nullptr;
	const bool bLocked = !Def || Def->MinLevel > AllowedLevel;
	const bool bSelected = HostLakeId == LakeId;
	const FText Title = Def ? Def->DisplayName : FText::FromName(LakeId);
	const FText Badge = bLocked
		? FText::FromString(FString::Printf(TEXT("Lv %d"), Def ? Def->MinLevel : 99))
		: FText();

	return SNew(SBox)
		.WidthOverride(FPikeUITheme::Scaled(200.f))
		.HeightOverride(FPikeUITheme::Scaled(100.f))
		.Padding(FMargin(0.f, 0.f, FPikeUITheme::Scaled(12.f), 0.f))
		[
			SNew(SPikeMenuCard)
			.Title(Title)
			.Icon(FName(TEXT("water")))
			.Badge(bLocked ? SPikeMenuCard::EBadge::Locked : (bSelected ? SPikeMenuCard::EBadge::Here : SPikeMenuCard::EBadge::None))
			.BadgeLabel(Badge)
			.bSelected(bSelected)
			.bDimmed(bLocked)
			.CardWidth1080(200.f)
			.CardHeight1080(100.f)
			.OnClicked_Lambda([this, LakeId, bLocked, bForLobby]()
			{
				if (bLocked) { PlayUiSound(static_cast<uint8>(EPikeSound::UiError)); return; }
				HostLakeId = LakeId;
				if (bForLobby && MenuPC)
				{
					MenuPC->Server_LobbySetLake(LakeId);
				}
				PlayUiSound(static_cast<uint8>(EPikeSound::UiClick));
				RefreshScreen();
			})
		];
}

TSharedRef<SWidget> UMainMenuWidget::BuildHostFormScreen()
{
	const FProfileView Profile = GetProfileView();
	if (RoomNameText.IsEmpty())
	{
		RoomNameText = FString::Printf(TEXT("%s's room"), *Profile.PlayerName);
	}

	TSharedRef<SHorizontalBox> Lakes = SNew(SHorizontalBox);
	for (const FLakeDef& Lake : ULakeCatalog::Get()->Lakes)
	{
		Lakes->AddSlot().AutoWidth()[MakeLakeCard(Lake.LakeId, Profile.Level, false)];
	}

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(NSLOCTEXT("PikeUI", "RoomName", "Room name"))
			.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(4.f), 0.f, FPikeUITheme::Scaled(12.f))
		[
			SAssignNew(RoomNameInput, SEditableTextBox)
			.Text(FText::FromString(RoomNameText))
			.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
			.OnTextChanged_Lambda([this](const FText& T) { RoomNameText = T.ToString(); })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(NSLOCTEXT("PikeUI", "Players", "Players"))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(4.f), 0.f, FPikeUITheme::Scaled(12.f))
		[
			SAssignNew(MaxPlayersStepper, SPikeStepper)
			.Value(HostMaxPlayers)
			.MinValue(2)
			.MaxValue(4)
			.OnValueChanged_Lambda([this](int32 V) { HostMaxPlayers = V; })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(NSLOCTEXT("PikeUI", "Lake", "Lake"))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(8.f), 0.f, FPikeUITheme::Scaled(16.f))
		[
			Lakes
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeButton(FName(TEXT("add")), NSLOCTEXT("PikeUI", "CreateRoom", "Create room"),
				[this]() { CreateRoom(); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(12.f), 0.f, 0.f)
		[
			MakeButton(FName(TEXT("arrow_back")), NSLOCTEXT("PikeUI", "Back", "Back"),
				[this]() { SetScreen(EMainMenuScreen::Multiplayer); PlayUiSound(static_cast<uint8>(EPikeSound::UiClose)); })
		];

	return BuildScreenFrame(NSLOCTEXT("PikeUI", "HostTitle", "Host a room"), Body, 900.f);
}

TSharedRef<SWidget> UMainMenuWidget::BuildRoomListScreen()
{
	TArray<FPikeSessionInfo> Sessions = bUseFakeSessions ? FakeSessions
		: (GetSessions() ? GetSessions()->GetFoundSessions() : TArray<FPikeSessionInfo>());

	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (int32 i = 0; i < Sessions.Num(); ++i)
	{
		const FPikeSessionInfo& S = Sessions[i];
		const bool bFull = S.MaxPlayers > 0 && S.CurPlayers >= S.MaxPlayers;
		const bool bBad = !S.bVersionOk;
		const bool bCanJoin = !bFull && !bBad;
		FText Status;
		if (bBad) { Status = NSLOCTEXT("PikeUI", "VerMismatch", "Version mismatch"); }
		else if (bFull) { Status = NSLOCTEXT("PikeUI", "Full", "Full"); }
		else
		{
			Status = FText::FromString(FString::Printf(TEXT("%d/%d · %d ms"), S.CurPlayers, S.MaxPlayers, S.PingMs));
		}
		const FText Label = FText::FromString(FString::Printf(TEXT("%s · %s · %s"),
			*S.RoomName, *S.HostName, *S.LakeId));
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(8.f))
		[
			MakeButton(FName(TEXT("login")), Label,
				[this, i, bCanJoin]() { if (bCanJoin) { JoinRoom(i); } else { PlayUiSound(static_cast<uint8>(EPikeSound::UiError)); } },
				Status, bCanJoin)
		];
	}
	if (Sessions.Num() == 0)
	{
		List->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("PikeUI", "NoRooms", "No rooms found"))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
		];
	}

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeButton(FName(TEXT("refresh")), NSLOCTEXT("PikeUI", "Refresh", "Find rooms"),
				[this]() { FindRooms(); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(12.f))
		[
			List
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(8.f))
		[
			SNew(STextBlock).Text(NSLOCTEXT("PikeUI", "JoinIp", "Join by IP"))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(4.f))
		[
			SAssignNew(AddressInput, SEditableTextBox)
			.Text(FText::FromString(AddressText))
			.OnTextChanged_Lambda([this](const FText& T) { AddressText = T.ToString(); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(8.f))
		[
			MakeButton(FName(TEXT("lan")), NSLOCTEXT("PikeUI", "Connect", "Connect"),
				[this]() { ConnectAddress(); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(20.f), 0.f, 0.f)
		[
			MakeButton(FName(TEXT("arrow_back")), NSLOCTEXT("PikeUI", "Back", "Back"),
				[this]() { SetScreen(EMainMenuScreen::Multiplayer); PlayUiSound(static_cast<uint8>(EPikeSound::UiClose)); })
		];
	return BuildScreenFrame(NSLOCTEXT("PikeUI", "RoomListTitle", "Join a room"), Body, 900.f);
}

TSharedRef<SWidget> UMainMenuWidget::MakeLobbySlot(const FLobbySlot& LobbySlot)
{
	if (!LobbySlot.bOccupied)
	{
		return SNew(SBox)
			.MinDesiredHeight(FPikeUITheme::Scaled(56.f))
			[
				SNew(SPikePanel).Padding(FMargin(FPikeUITheme::Scaled(14.f), FPikeUITheme::Scaled(12.f)))
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("PikeUI", "Waiting", "Waiting for player..."))
					.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
					.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.35f)))
				]
			];
	}
	const FText Ready = LobbySlot.bReady
		? NSLOCTEXT("PikeUI", "Ready", "READY")
		: NSLOCTEXT("PikeUI", "NotReady", "Not ready");
	return SNew(SBox)
		.MinDesiredHeight(FPikeUITheme::Scaled(56.f))
		[
			SNew(SPikePanel).Padding(FMargin(FPikeUITheme::Scaled(14.f), FPikeUITheme::Scaled(10.f)))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, FPikeUITheme::Scaled(12.f), 0.f)
				[
					SNew(SPikeIcon).Icon(FName(TEXT("person"))).Size1080(28.f)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(STextBlock)
							.Text(FText::FromString(LobbySlot.PlayerName))
							.Font(FPikeUITheme::FontBody(FPikeUITheme::EmphasisPx))
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(FPikeUITheme::Scaled(8.f), 0.f, 0.f, 0.f)
						[
							SNew(SPikeIcon)
							.Icon(FName(TEXT("star")))
							.Size1080(18.f)
							.Color(FPikeUITheme::Warning())
							.Visibility(LobbySlot.bHost ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("Lv %d · %s"), LobbySlot.Level, *Ready.ToString())))
						.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
						.ColorAndOpacity(FSlateColor(LobbySlot.bReady ? FPikeUITheme::Success() : FPikeUITheme::TextSecondary()))
					]
				]
			]
		];
}

bool UMainMenuWidget::IsLocalHost() const
{
	if (bUseFakeLobby)
	{
		return bFakeLocalHost;
	}
	if (ALobbyState* Lobby = GetLobby())
	{
		return Lobby->IsPlayerHost(GetOwningPlayer());
	}
	return GetWorld() && GetWorld()->GetNetMode() != NM_Client;
}

int32 UMainMenuWidget::GetLocalLobbySlotIndex() const
{
	ALobbyState* Lobby = GetLobby();
	APlayerController* PC = GetOwningPlayer();
	return Lobby ? Lobby->FindSlotIndexForController(PC) : INDEX_NONE;
}

TSharedRef<SWidget> UMainMenuWidget::BuildLobbyScreen()
{
	FString Room = FakeRoomName;
	FName Lake = FakeLobbyLakeId;
	TArray<FLobbySlot> Slots = FakeLobbySlots;
	bool bAllReady = true;
	if (!bUseFakeLobby)
	{
		if (ALobbyState* Lobby = GetLobby())
		{
			Room = Lobby->RoomName;
			Lake = Lobby->LakeId;
			Slots = Lobby->Slots;
			bAllReady = Lobby->AreAllClientsReady();
			HostLakeId = Lake;
		}
	}
	else
	{
		for (const FLobbySlot& S : Slots)
		{
			if (S.bOccupied && !S.bHost && !S.bReady) { bAllReady = false; }
		}
	}

	int32 MinLevel = MAX_int32;
	for (const FLobbySlot& S : Slots)
	{
		if (S.bOccupied)
		{
			MinLevel = FMath::Min(MinLevel, S.Level);
		}
	}
	if (MinLevel == MAX_int32)
	{
		MinLevel = 1;
	}

	TSharedRef<SVerticalBox> SlotCol = SNew(SVerticalBox);
	const int32 MaxSlots = FMath::Max(Slots.Num(), 4);
	for (int32 i = 0; i < MaxSlots; ++i)
	{
		FLobbySlot LobbySlot = Slots.IsValidIndex(i) ? Slots[i] : FLobbySlot();
		SlotCol->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(10.f))
		[
			MakeLobbySlot(LobbySlot)
		];
	}

	TSharedRef<SHorizontalBox> Lakes = SNew(SHorizontalBox);
	if (IsLocalHost() && ULakeCatalog::Get())
	{
		for (const FLakeDef& LakeDef : ULakeCatalog::Get()->Lakes)
		{
			Lakes->AddSlot().AutoWidth()[MakeLakeCard(LakeDef.LakeId, MinLevel, true)];
		}
	}

	TSharedRef<SHorizontalBox> Actions = SNew(SHorizontalBox);
	if (IsLocalHost())
	{
		Actions->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, FPikeUITheme::Scaled(12.f), 0.f)
		[
			MakeButton(FName(TEXT("play_arrow")), NSLOCTEXT("PikeUI", "Start", "Start"),
				[this]()
				{
					if (MenuPC) { MenuPC->Server_LobbyStartGame(); }
					PlayUiSound(static_cast<uint8>(EPikeSound::UiConfirm));
				}, FText(), bAllReady)
		];
		Actions->AddSlot().FillWidth(1.f)
		[
			MakeButton(FName(TEXT("close")), NSLOCTEXT("PikeUI", "CloseRoom", "Close room"),
				[this]() { LeaveLobby(true); })
		];
	}
	else
	{
		Actions->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, FPikeUITheme::Scaled(12.f), 0.f)
		[
			MakeButton(FName(TEXT("check")), NSLOCTEXT("PikeUI", "ReadyToggle", "Ready"),
				[this]() { ToggleReady(); })
		];
		Actions->AddSlot().FillWidth(1.f)
		[
			MakeButton(FName(TEXT("logout")), NSLOCTEXT("PikeUI", "Leave", "Leave"),
				[this]() { LeaveLobby(true); })
		];
	}

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("Room: %s · %s"), *Room, *GetLakeName(Lake))))
			.Font(FPikeUITheme::FontBody(FPikeUITheme::BodyPx))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
			.AutoWrapText(false)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(20.f), 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("PikeUI", "LobbyLake", "Lake"))
			.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(8.f), 0.f, 0.f)
		[
			Lakes
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(20.f), 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("PikeUI", "LobbyPlayers", "Players"))
			.Font(FPikeUITheme::FontBody(FPikeUITheme::SecondaryPx))
			.ColorAndOpacity(FSlateColor(FPikeUITheme::TextSecondary()))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(8.f), 0.f, 0.f)
		[
			SlotCol
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, FPikeUITheme::Scaled(24.f), 0.f, 0.f)
		[
			Actions
		];

	return BuildScreenFrame(NSLOCTEXT("PikeUI", "LobbyTitle", "Lobby"), Body, 900.f);
}

TSharedRef<SWidget> UMainMenuWidget::BuildPauseScreen()
{
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(10.f))
		[
			MakeButton(FName(TEXT("play_arrow")), NSLOCTEXT("PikeUI", "Resume", "Resume"),
				[this]()
				{
					PlayUiSound(static_cast<uint8>(EPikeSound::UiClose));
					if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
					{
						Audio->SetMenuOpen(false);
					}
					RemoveFromParent();
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(10.f))
		[
			MakeUnderwaterViewRow()
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(10.f))
		[
			MakeButton(FName(TEXT("home")), NSLOCTEXT("PikeUI", "MainMenu", "Main menu"),
				[this]()
				{
					if (UPikeSessionSubsystem* Sess = GetSessions())
					{
						Sess->LeaveSessionToMenu();
					}
					else
					{
						UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Menu/Lvl_MainMenu")));
					}
				})
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeButton(FName(TEXT("logout")), NSLOCTEXT("PikeUI", "Quit", "Quit"),
				[this]() { RequestQuit(); })
		];

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(&FPikeUITheme::WhiteBrush())
			.BorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.45f)))
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(FPikeUITheme::Scaled(560.f))
			[
				SNew(SPikePanel).Padding(FMargin(FPikeUITheme::Scaled(28.f)))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(20.f))
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("PikeUI", "Paused", "Paused"))
						.Font(FPikeUITheme::FontDisplay(FPikeUITheme::BannerPx))
						.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						Body
					]
				]
			]
		];
}

TSharedRef<SWidget> UMainMenuWidget::BuildScreenFrame(const FText& Title, const TSharedRef<SWidget>& Content, float Width1080, float Height1080)
{
	const TAttribute<FOptionalSize> HeightAttr = (Height1080 > 1.f)
		? TAttribute<FOptionalSize>(FOptionalSize(FPikeUITheme::Scaled(Height1080)))
		: TAttribute<FOptionalSize>();

	return SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		.Padding(FMargin(FPikeUITheme::Scaled(24.f)))
		[
			SNew(SBox)
			.WidthOverride(FPikeUITheme::Scaled(Width1080))
			.HeightOverride(HeightAttr)
			[
				SNew(SBorder)
				.BorderImage(&FPikeUITheme::PanelFillBrush())
				.BorderBackgroundColor(FSlateColor(FPikeUITheme::GlassPanelBg()))
				.Padding(FMargin(FPikeUITheme::Scaled(32.f), FPikeUITheme::Scaled(28.f)))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, FPikeUITheme::Scaled(20.f))
					[
						SNew(STextBlock)
						.Text(Title)
						.Font(FPikeUITheme::FontDisplay(FPikeUITheme::BannerPx))
						.ColorAndOpacity(FSlateColor(FPikeUITheme::TextPrimary()))
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						Content
					]
				]
			]
		];
}

void UMainMenuWidget::SetAudioVolume(int32 Bus, float Value100)
{
	UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld());
	if (!Audio)
	{
		return;
	}
	const float V = FMath::Clamp(Value100, 0.f, 100.f) / 100.f;
	switch (Bus)
	{
	case 0: Audio->SetMasterVolume(V); break;
	case 1: Audio->SetUiVolume(V); break;
	case 2: Audio->SetSfxVolume(V); break;
	case 3: Audio->SetAmbientVolume(V); break;
	default: break;
	}
	Audio->Play2D(EPikeSound::UiClick);
}

void UMainMenuWidget::OpenSelectedLake()
{
	if (!MenuPC)
	{
		return;
	}
	const FProfileView Profile = GetProfileView();
	FString TargetMap = TEXT("/Game/Lake/Lvl_Lake01");
	if (Profile.bHasSave)
	{
		if (const FLakeDef* Lake = ULakeCatalog::Get() ? ULakeCatalog::Get()->Find(Profile.LakeId) : nullptr)
		{
			if (Lake->MinLevel <= Profile.Level && !Lake->MapPath.IsEmpty())
			{
				TargetMap = Lake->MapPath;
			}
		}
	}
	MenuPC->RequestOpenLevel(TargetMap);
}

void UMainMenuWidget::CreateRoom()
{
	if (UPikeSessionSubsystem* Sess = GetSessions())
	{
		Sess->CreateRoom(RoomNameText, HostMaxPlayers, HostLakeId, true);
	}
	if (ALobbyState* Lobby = GetLobby())
	{
		Lobby->Auth_InitRoom(RoomNameText, HostMaxPlayers, HostLakeId);
		if (MenuPC)
		{
			const FProfileView P = GetProfileView();
			Lobby->Auth_RegisterPlayer(MenuPC, P.PlayerName, P.Level);
		}
	}
	PlayUiSound(static_cast<uint8>(EPikeSound::UiConfirm));
	SetScreen(EMainMenuScreen::Lobby);
}

void UMainMenuWidget::FindRooms()
{
	if (UPikeSessionSubsystem* Sess = GetSessions())
	{
		Sess->FindSessions(true);
	}
	SetScreen(EMainMenuScreen::RoomList);
	PlayUiSound(static_cast<uint8>(EPikeSound::UiClick));
}

void UMainMenuWidget::ConnectAddress()
{
	if (UPikeSessionSubsystem* Sess = GetSessions())
	{
		Sess->ConnectByAddress(AddressText);
	}
}

void UMainMenuWidget::JoinRoom(int32 SessionIndex)
{
	if (UPikeSessionSubsystem* Sess = GetSessions())
	{
		Sess->JoinSession(SessionIndex);
	}
	PlayUiSound(static_cast<uint8>(EPikeSound::UiConfirm));
}

void UMainMenuWidget::LeaveLobby(bool bToMenu)
{
	if (UPikeSessionSubsystem* Sess = GetSessions())
	{
		if (bToMenu)
		{
			Sess->LeaveSessionToMenu();
		}
		else
		{
			Sess->LeaveSession();
		}
	}
	SetScreen(EMainMenuScreen::Main);
	PlayUiSound(static_cast<uint8>(EPikeSound::UiClose));
}

void UMainMenuWidget::ToggleReady()
{
	if (!MenuPC)
	{
		return;
	}
	bool bReady = true;
	if (ALobbyState* Lobby = GetLobby())
	{
		const int32 Idx = Lobby->FindSlotIndexForController(MenuPC);
		if (Idx != INDEX_NONE)
		{
			bReady = !Lobby->Slots[Idx].bReady;
		}
	}
	MenuPC->Server_LobbySetReady(bReady);
	PlayUiSound(static_cast<uint8>(EPikeSound::UiConfirm));
	RefreshScreen();
}

void UMainMenuWidget::HandleSessionsFound(const TArray<FPikeSessionInfo>& /*Results*/)
{
	if (CurrentScreen == EMainMenuScreen::RoomList)
	{
		RefreshScreen();
	}
}

void UMainMenuWidget::HandleLobbyToast(const FString& Message)
{
	ShowToast(Message);
}

void UMainMenuWidget::HandleLobbyChanged()
{
	if (CurrentScreen == EMainMenuScreen::Lobby)
	{
		RefreshScreen();
	}
}

void UMainMenuWidget::ShowToast(const FString& Text)
{
	if (Toast.IsValid())
	{
		Toast->SetContent(FText::FromString(Text), NAME_None, FPikeUITheme::Accent());
		Toast->SetOpacity(1.f);
		ToastTime = 2.5f;
	}
}

void UMainMenuWidget::HandleEscape()
{
	PlayUiSound(static_cast<uint8>(EPikeSound::UiClose));
	switch (CurrentScreen)
	{
	case EMainMenuScreen::Main:
		break;
	case EMainMenuScreen::Pause:
		RemoveFromParent();
		if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(GetWorld()))
		{
			Audio->SetMenuOpen(false);
		}
		break;
	case EMainMenuScreen::Settings:
	case EMainMenuScreen::Multiplayer:
		SetScreen(EMainMenuScreen::Main);
		break;
	case EMainMenuScreen::HostForm:
	case EMainMenuScreen::RoomList:
		SetScreen(EMainMenuScreen::Multiplayer);
		break;
	case EMainMenuScreen::Lobby:
		break;
	default:
		SetScreen(EMainMenuScreen::Main);
		break;
	}
}

void UMainMenuWidget::Navigate(int32 Delta)
{
	if (SelectableCount <= 0)
	{
		return;
	}
	SelectedIndex = (SelectedIndex + Delta) % SelectableCount;
	if (SelectedIndex < 0)
	{
		SelectedIndex += SelectableCount;
	}
	RefreshSelection();
	PlayUiSound(static_cast<uint8>(EPikeSound::UiClick));
}

void UMainMenuWidget::NavigateHorizontal(int32 Delta)
{
	if (SelectableCycleActions.IsValidIndex(SelectedIndex) && SelectableCycleActions[SelectedIndex])
	{
		SelectableCycleActions[SelectedIndex](Delta);
		return;
	}
	Navigate(Delta);
}

void UMainMenuWidget::ConfirmSelection()
{
	if (SelectableActions.IsValidIndex(SelectedIndex))
	{
		PlayUiSound(static_cast<uint8>(EPikeSound::UiConfirm));
		SelectableActions[SelectedIndex]();
	}
}

FReply UMainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape)
	{
		HandleEscape();
		return FReply::Handled();
	}
	if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up)
	{
		Navigate(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down)
	{
		Navigate(+1);
		return FReply::Handled();
	}
	if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left)
	{
		NavigateHorizontal(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right)
	{
		NavigateHorizontal(+1);
		return FReply::Handled();
	}
	if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		ConfirmSelection();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

TArray<FText> UMainMenuWidget::GetMainButtonLabels() const
{
	TArray<FText> Out;
	const FProfileView P = GetProfileView();
	if (P.bHasSave)
	{
		Out.Add(NSLOCTEXT("PikeUI", "Continue", "Continue"));
	}
	else
	{
		Out.Add(NSLOCTEXT("PikeUI", "Play", "Play"));
	}
	Out.Add(NSLOCTEXT("PikeUI", "Multiplayer", "Multiplayer"));
	Out.Add(NSLOCTEXT("PikeUI", "Settings", "Settings"));
	Out.Add(NSLOCTEXT("PikeUI", "Quit", "Quit"));
	return Out;
}

#if !UE_BUILD_SHIPPING
void UMainMenuWidget::AutoTest_RunMainMenu()
{
	if (bAutoTestRan)
	{
		return;
	}
	bAutoTestRan = true;
	bAutoTestRunning = true;

	auto Fail = [](const FString& Why)
	{
		UE_LOG(LogTemp, Error, TEXT("AutoTest: MAINMENU FAIL %s"), *Why);
		UE_LOG(LogTemp, Log, TEXT("AutoTest: DONE"));
	};

	UWorld* World = GetWorld();
	if (!World)
	{
		Fail(TEXT("no world"));
		return;
	}
	if (!World->GetAuthGameMode<AMainMenuGameMode>())
	{
		Fail(TEXT("game mode"));
		return;
	}
	if (APlayerController* PC = GetOwningPlayer())
	{
		if (PC->GetPawn() != nullptr)
		{
			Fail(TEXT("pawn should be null"));
			return;
		}
		if (!Cast<ACameraActor>(PC->GetViewTarget()))
		{
			Fail(TEXT("MenuCamera view target"));
			return;
		}
	}

	ForceSimulatedSave(false);
	ShowMain();
	{
		const TArray<FText> Labels = GetMainButtonLabels();
		if (Labels.Num() != 4 || !Labels[0].EqualTo(NSLOCTEXT("PikeUI", "Play", "Play")))
		{
			Fail(TEXT("buttons without save"));
			return;
		}
	}

	if (MenuPC)
	{
		MenuPC->bAutoTestBlockTravel = true;
		MenuPC->AutoTestPendingTravelMap.Reset();
		MenuPC->bAutoTestQuitRequested = false;
		SelectedIndex = 0;
		ConfirmSelection(); // Play → Lvl_Lake01 (blocked travel)
		if (!MenuPC->AutoTestPendingTravelMap.Contains(TEXT("Lvl_Lake01")))
		{
			Fail(TEXT("play lake_01"));
			return;
		}
	}

	ForceSimulatedSave(true, 4, 1250, FName(TEXT("lake_01")));
	ShowMain();
	{
		const TArray<FText> Labels = GetMainButtonLabels();
		if (Labels.Num() != 4 || !Labels[0].EqualTo(NSLOCTEXT("PikeUI", "Continue", "Continue")))
		{
			Fail(TEXT("buttons with save"));
			return;
		}
	}

	if (MenuPC)
	{
		MenuPC->bAutoTestBlockTravel = true;
		ForceSimulatedSave(true, 5, 100, FName(TEXT("lake_02")));
		MenuPC->AutoTestPendingTravelMap.Reset();
		OpenSelectedLake();
		if (!MenuPC->AutoTestPendingTravelMap.Contains(TEXT("Lvl_Lake02")))
		{
			Fail(TEXT("continue lake_02"));
			return;
		}
		ForceSimulatedSave(true, 2, 100, FName(TEXT("lake_02")));
		MenuPC->AutoTestPendingTravelMap.Reset();
		OpenSelectedLake();
		if (!MenuPC->AutoTestPendingTravelMap.Contains(TEXT("Lvl_Lake01")))
		{
			Fail(TEXT("continue fallback lake_01"));
			return;
		}
	}

	if (UPikeAudioSubsystem* Audio = UPikeAudioSubsystem::Get(World))
	{
		Audio->SetPersistVolumesToDisk(false);
		SetAudioVolume(0, 55.f); // master
		SetAudioVolume(2, 42.f); // sfx
		if (!FMath::IsNearlyEqual(Audio->GetMasterVolume(), 0.55f, 0.02f)
			|| !FMath::IsNearlyEqual(Audio->GetSfxVolume(), 0.42f, 0.02f))
		{
			Fail(TEXT("sfx volume"));
			return;
		}
		// In-memory "persist" round-trip: rewrite + re-read without touching ini.
		const float SavedSfx = Audio->GetSfxVolume();
		SetAudioVolume(2, 10.f);
		SetAudioVolume(2, SavedSfx * 100.f);
		if (!FMath::IsNearlyEqual(Audio->GetSfxVolume(), SavedSfx, 0.02f))
		{
			Fail(TEXT("volume persist memory"));
			return;
		}
	}

	if (MenuPC)
	{
		const FVector A = MenuPC->GetMenuCameraLocation();
		for (int32 i = 0; i < 20; ++i)
		{
			MenuPC->AdvanceMenuCameraSway(0.5f);
		}
		const FVector B = MenuPC->GetMenuCameraLocation();
		if (A.Equals(B, 0.1f))
		{
			Fail(TEXT("camera sway"));
			return;
		}
		const float Dist = FVector::Dist(A, B);
		if (Dist > 200.f)
		{
			Fail(TEXT("camera sway bounds"));
			return;
		}
	}

	ShowMain();
	const int32 N = SelectableCount;
	Navigate(-1);
	if (SelectedIndex != N - 1)
	{
		Fail(TEXT("nav wrap up"));
		return;
	}
	Navigate(+1);
	if (SelectedIndex != 0)
	{
		Fail(TEXT("nav wrap down"));
		return;
	}

	SetScreen(EMainMenuScreen::Settings);
	HandleEscape();
	if (CurrentScreen != EMainMenuScreen::Main)
	{
		Fail(TEXT("esc from settings"));
		return;
	}
	const EMainMenuScreen Before = CurrentScreen;
	HandleEscape();
	if (CurrentScreen != Before)
	{
		Fail(TEXT("esc on main"));
		return;
	}

	if (MenuPC)
	{
		MenuPC->bAutoTestQuitRequested = false;
		ShowMain();
		SelectedIndex = SelectableCount - 1; // Quit
		RefreshSelection();
		ConfirmSelection();
		if (!MenuPC->bAutoTestQuitRequested)
		{
			Fail(TEXT("quit request"));
			return;
		}
	}

	UE_LOG(LogTemp, Log, TEXT("AutoTest: MAINMENU OK"));
	UE_LOG(LogTemp, Log, TEXT("AutoTest: DONE"));
	bAutoTestRunning = false;
}
#endif
