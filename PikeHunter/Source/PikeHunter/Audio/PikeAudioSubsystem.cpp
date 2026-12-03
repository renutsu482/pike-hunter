// Pike Hunter - world audio subsystem implementation (step 13.1).

#include "Audio/PikeAudioSubsystem.h"

#include "Boats/Boat.h"
#include "Boats/BoatCatalog.h"
#include "Boats/BoatDock.h"
#include "Boats/BoatRiderComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fishing/FishingComponent.h"
#include "Fishing/FishingTypes.h"
#include "Fishing/FishingWater.h"
#include "Fishing/Lure.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Lake/LakeCatalog.h"
#include "Misc/ConfigCacheIni.h"
#include "PikeHunterCharacter.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "Weather/TimeWeatherSubsystem.h"

DEFINE_LOG_CATEGORY(LogPikeAudio);

namespace PikeAudioPrivate
{
	static bool IsAutoTestRunning()
	{
		if (const IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.fishing.autotest")))
		{
			if (CVar->GetInt() != 0)
			{
				return true;
			}
		}
		if (const IConsoleVariable* NetCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.net.autotest")))
		{
			if (NetCVar->GetInt() != 0)
			{
				return true;
			}
		}
		return false;
	}

	static void GetLakeAmbientMults(FName LakeId, float& OutWind, float& OutBirds, float& OutWater)
	{
		OutWind = 1.f;
		OutBirds = 1.f;
		OutWater = 1.f;
		if (LakeId == FName(TEXT("lake_02")))
		{
			OutWind = 0.6f;
			OutBirds = 0.7f;
			OutWater = 0.8f;
		}
		else if (LakeId == FName(TEXT("lake_03")))
		{
			OutWind = 1.3f;
			OutBirds = 0.5f;
			OutWater = 1.2f;
		}
	}

	static float Smooth01(float X)
	{
		X = FMath::Clamp(X, 0.f, 1.f);
		return X * X * (3.f - 2.f * X);
	}
}

bool UPikeAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		if (World->WorldType == EWorldType::Editor || World->WorldType == EWorldType::EditorPreview)
		{
			return false;
		}
		return true;
	}
	return false;
}

void UPikeAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PikeAudioTable::BuildDefaults(SoundDefs);

	if (PikeAudioPrivate::IsAutoTestRunning())
	{
		bPersistVolumes = false;
	}
	else
	{
		LoadVolumesFromConfig();
	}

	static bool bConsoleRegistered = false;
	if (!bConsoleRegistered)
	{
		bConsoleRegistered = true;
		IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("pike.audio.volume"),
			TEXT("pike.audio.volume <master|ui|sfx|ambient> <0..1>"),
			FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
			{
				if (Args.Num() < 2 || !GEngine)
				{
					UE_LOG(LogPikeAudio, Warning, TEXT("Usage: pike.audio.volume <master|ui|sfx|ambient> <0..1>"));
					return;
				}
				UWorld* World = nullptr;
				for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
				{
					if (Ctx.World() && (Ctx.WorldType == EWorldType::Game || Ctx.WorldType == EWorldType::PIE))
					{
						World = Ctx.World();
						break;
					}
				}
				UPikeAudioSubsystem* Audio = Get(World);
				if (!Audio)
				{
					return;
				}
				const float V = FMath::Clamp(FCString::Atof(*Args[1]), 0.f, 1.f);
				const FString Key = Args[0].ToLower();
				if (Key == TEXT("master"))
				{
					Audio->SetMasterVolume(V);
				}
				else if (Key == TEXT("ui"))
				{
					Audio->SetUiVolume(V);
				}
				else if (Key == TEXT("sfx"))
				{
					Audio->SetSfxVolume(V);
				}
				else if (Key == TEXT("ambient"))
				{
					Audio->SetAmbientVolume(V);
				}
				else
				{
					UE_LOG(LogPikeAudio, Warning, TEXT("Unknown bus '%s'"), *Args[0]);
				}
			}),
			ECVF_Default);

		IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("pike.audio.dump"),
			TEXT("Dump Pike audio play counters"),
			FConsoleCommandDelegate::CreateLambda([]()
			{
				if (!GEngine)
				{
					return;
				}
				for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
				{
					if (UPikeAudioSubsystem* Audio = Get(Ctx.World()))
					{
						Audio->DumpPlayCounts();
					}
				}
			}),
			ECVF_Default);
	}
}

void UPikeAudioSubsystem::Deinitialize()
{
	for (auto& Pair : Loops)
	{
		if (Pair.Value.Component)
		{
			Pair.Value.Component->Stop();
			Pair.Value.Component->DestroyComponent();
			Pair.Value.Component = nullptr;
		}
	}
	Loops.Empty();
	Super::Deinitialize();
}

UPikeAudioSubsystem* UPikeAudioSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UPikeAudioSubsystem>() : nullptr;
}

bool UPikeAudioSubsystem::IsAudioWorld() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const ENetMode Mode = World->GetNetMode();
	return Mode != NM_DedicatedServer;
}

bool UPikeAudioSubsystem::IsTickable() const
{
	return IsAudioWorld();
}

TStatId UPikeAudioSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPikeAudioSubsystem, STATGROUP_Tickables);
}

void UPikeAudioSubsystem::Tick(float DeltaTime)
{
	if (!IsAudioWorld())
	{
		return;
	}

	EnsureAmbienceLoops();
	UpdateAmbience(DeltaTime);
	UpdateFootsteps(DeltaTime);
	UpdateBoatAudio(DeltaTime);
	UpdateFightLoops(DeltaTime);
	UpdateThrash(DeltaTime);

	// Apply loop fade-outs.
	TArray<uint8> ToRemove;
	for (auto& Pair : Loops)
	{
		FPikeLoopRecord& Loop = Pair.Value;
		if (!Loop.bActive || !Loop.Component)
		{
			continue;
		}
		if (Loop.FadeOutLeft >= 0.f)
		{
			Loop.FadeOutLeft -= DeltaTime;
			const float Alpha = Loop.FadeOutSeconds > KINDA_SMALL_NUMBER
				? FMath::Clamp(Loop.FadeOutLeft / Loop.FadeOutSeconds, 0.f, 1.f)
				: 0.f;
			const float Vol = Loop.TargetVolume * Alpha;
			Loop.CurrentVolume = Vol;
			Loop.Component->SetVolumeMultiplier(Vol);
			if (Loop.FadeOutLeft <= 0.f)
			{
				Loop.Component->Stop();
				Loop.Component->DestroyComponent();
				Loop.Component = nullptr;
				Loop.bActive = false;
				ToRemove.Add(Pair.Key);
			}
		}
	}
	for (uint8 Key : ToRemove)
	{
		Loops.Remove(Key);
	}
}

const FPikeSoundDef* UPikeAudioSubsystem::GetDef(EPikeSound Sound) const
{
	const int32 Idx = static_cast<int32>(Sound);
	if (Idx < 0 || Idx >= static_cast<int32>(EPikeSound::COUNT))
	{
		return nullptr;
	}
	return &SoundDefs[Idx];
}

USoundBase* UPikeAudioSubsystem::ResolveSound(EPikeSound Sound)
{
	const FPikeSoundDef* Def = GetDef(Sound);
	if (!Def || !Def->Path.IsValid())
	{
		return nullptr;
	}

	USoundBase* Loaded = Cast<USoundBase>(Def->Path.ResolveObject());
	if (!Loaded)
	{
		Loaded = Cast<USoundBase>(Def->Path.TryLoad());
	}
	if (!Loaded)
	{
		const int32 Idx = static_cast<int32>(Sound);
		if (!bMissingLogged[Idx])
		{
			bMissingLogged[Idx] = true;
			UE_LOG(LogPikeAudio, Warning, TEXT("Missing sound asset '%s' (%s) — skipping"),
				*Def->Path.ToString(), PikeAudioTable::ToString(Sound));
		}
		return nullptr;
	}
	return Loaded;
}

float UPikeAudioSubsystem::BusMul(EPikeSoundBus Bus) const
{
	switch (Bus)
	{
	case EPikeSoundBus::Ui: return UiVolume;
	case EPikeSoundBus::Ambient: return AmbientVolume;
	case EPikeSoundBus::Boat: return SfxVolume;
	case EPikeSoundBus::Sfx:
	default: return SfxVolume;
	}
}

float UPikeAudioSubsystem::ComputeFinalVolume(const FPikeSoundDef& Def, float VolMul) const
{
	float Rand = 1.f;
	if (Def.VolumeRand > KINDA_SMALL_NUMBER)
	{
		Rand = 1.f + FMath::FRandRange(-Def.VolumeRand, Def.VolumeRand);
	}
	return FMath::Max(0.f, Def.Volume * VolMul * MasterVolume * BusMul(Def.Bus) * Rand);
}

float UPikeAudioSubsystem::ComputePitch(const FPikeSoundDef& Def, float PitchMul) const
{
	const float Base = (Def.PitchMin >= Def.PitchMax)
		? Def.PitchMin
		: FMath::FRandRange(Def.PitchMin, Def.PitchMax);
	return FMath::Max(0.1f, Base * PitchMul);
}

void UPikeAudioSubsystem::RecordPlay(EPikeSound Sound, float FinalVolume, float Pitch, const FVector& Loc)
{
	const int32 Idx = static_cast<int32>(Sound);
	if (Idx < 0 || Idx >= static_cast<int32>(EPikeSound::COUNT))
	{
		return;
	}
	FPikeSoundPlayRecord& Rec = PlayRecords[Idx];
	++Rec.PlayCount;
	Rec.LastVolume = FinalVolume;
	Rec.LastPitch = Pitch;
	Rec.LastLocation = Loc;
	if (const UWorld* World = GetWorld())
	{
		Rec.LastPlayWorldTime = World->GetTimeSeconds();
	}
}

USoundAttenuation* UPikeAudioSubsystem::GetOrCreateAttenuation()
{
	if (SharedAttenuation)
	{
		return SharedAttenuation;
	}

	SharedAttenuation = NewObject<USoundAttenuation>(this, TEXT("PikeAttenuation"));
	FSoundAttenuationSettings& S = SharedAttenuation->Attenuation;
	S.bAttenuate = true;
	S.bSpatialize = true;
	S.AttenuationShape = EAttenuationShape::Sphere;
	S.AttenuationShapeExtents = FVector(300.f, 0.f, 0.f); // inner radius
	S.FalloffDistance = 4500.f;
	S.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;
	return SharedAttenuation;
}

void UPikeAudioSubsystem::Play2D(EPikeSound Sound, float VolMul, float Pitch)
{
	if (!IsAudioWorld())
	{
		return;
	}
	const FPikeSoundDef* Def = GetDef(Sound);
	if (!Def)
	{
		return;
	}

	const float FinalVol = ComputeFinalVolume(*Def, VolMul);
	const float FinalPitch = ComputePitch(*Def, Pitch);
	RecordPlay(Sound, FinalVol, FinalPitch, FVector::ZeroVector);

	if (USoundBase* Wave = ResolveSound(Sound))
	{
		UGameplayStatics::PlaySound2D(GetWorld(), Wave, FinalVol, FinalPitch);
	}
}

void UPikeAudioSubsystem::PlayAt(EPikeSound Sound, const FVector& Location, float VolMul, float Pitch)
{
	if (!IsAudioWorld())
	{
		return;
	}
	const FPikeSoundDef* Def = GetDef(Sound);
	if (!Def)
	{
		return;
	}

	const float FinalVol = ComputeFinalVolume(*Def, VolMul);
	const float FinalPitch = ComputePitch(*Def, Pitch);
	RecordPlay(Sound, FinalVol, FinalPitch, Location);

	if (USoundBase* Wave = ResolveSound(Sound))
	{
		UGameplayStatics::PlaySoundAtLocation(
			GetWorld(), Wave, Location, FinalVol, FinalPitch, 0.f, GetOrCreateAttenuation());
	}
}

FPikeLoopRecord* UPikeAudioSubsystem::FindLoop(EPikeSound Sound)
{
	return Loops.Find(static_cast<uint8>(Sound));
}

const FPikeLoopRecord* UPikeAudioSubsystem::FindLoop(EPikeSound Sound) const
{
	return Loops.Find(static_cast<uint8>(Sound));
}

UAudioComponent* UPikeAudioSubsystem::StartLoop(EPikeSound Sound, AActor* Attach)
{
	if (!IsAudioWorld())
	{
		return nullptr;
	}

	if (FPikeLoopRecord* Existing = FindLoop(Sound))
	{
		if (Existing->bActive)
		{
			Existing->FadeOutLeft = -1.f;
			Existing->AttachActor = Attach;
			if (Attach && Existing->Component && Attach->GetRootComponent())
			{
				Existing->Component->AttachToComponent(
					Attach->GetRootComponent(),
					FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			}
			return Existing->Component;
		}
	}

	const FPikeSoundDef* Def = GetDef(Sound);
	if (!Def)
	{
		return nullptr;
	}

	USoundBase* Wave = ResolveSound(Sound);

	// Even without a wave (missing asset / -nosound), keep a loop record for counters/tests.
	FPikeLoopRecord Loop;
	Loop.AttachActor = Attach;
	Loop.TargetVolume = 0.f;
	Loop.CurrentVolume = 0.f;
	Loop.Pitch = 1.f;
	Loop.bActive = true;
	Loop.FadeOutLeft = -1.f;

	if (Wave && GetWorld())
	{
		UAudioComponent* Comp = nullptr;
		if (Attach && Attach->GetRootComponent() && Def->b3D)
		{
			Comp = UGameplayStatics::SpawnSoundAttached(
				Wave,
				Attach->GetRootComponent(),
				NAME_None,
				FVector::ZeroVector,
				EAttachLocation::KeepRelativeOffset,
				false,
				0.f,
				1.f,
				0.f,
				GetOrCreateAttenuation(),
				nullptr,
				false);
		}
		else
		{
			Comp = UGameplayStatics::SpawnSound2D(GetWorld(), Wave, 0.f, 1.f, 0.f, nullptr, false, false);
		}

		if (!Comp)
		{
			Comp = NewObject<UAudioComponent>(GetWorld()->GetWorldSettings());
			Comp->bAutoActivate = false;
			Comp->bAutoDestroy = false;
			Comp->SetSound(Wave);
			if (Attach && Attach->GetRootComponent())
			{
				Comp->AttachToComponent(Attach->GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			}
			Comp->RegisterComponent();
			Comp->Play();
		}

		if (Comp)
		{
			Comp->bIsUISound = !Def->b3D;
			Comp->bAllowSpatialization = Def->b3D;
			Comp->SetVolumeMultiplier(0.f);
			Comp->SetPitchMultiplier(1.f);
			if (!Comp->IsPlaying())
			{
				Comp->Play();
			}
			Loop.Component = Comp;
		}
	}

	Loops.Add(static_cast<uint8>(Sound), Loop);
	RecordPlay(Sound, 0.f, 1.f, Attach ? Attach->GetActorLocation() : FVector::ZeroVector);
	return Loop.Component;
}

void UPikeAudioSubsystem::SetLoopVolume(EPikeSound Sound, float Volume, float FadeSeconds)
{
	FPikeLoopRecord* Loop = FindLoop(Sound);
	if (!Loop || !Loop->bActive)
	{
		return;
	}
	Loop->FadeOutLeft = -1.f;
	Loop->TargetVolume = FMath::Max(0.f, Volume);
	if (FadeSeconds <= KINDA_SMALL_NUMBER)
	{
		Loop->CurrentVolume = Loop->TargetVolume;
		if (Loop->Component)
		{
			Loop->Component->SetVolumeMultiplier(Loop->CurrentVolume);
		}
	}
	else
	{
		// Immediate set for simplicity; fade handled by caller SmoothToward on Target.
		Loop->CurrentVolume = Loop->TargetVolume;
		if (Loop->Component)
		{
			Loop->Component->SetVolumeMultiplier(Loop->CurrentVolume);
		}
	}
}

void UPikeAudioSubsystem::SetLoopPitch(EPikeSound Sound, float Pitch)
{
	FPikeLoopRecord* Loop = FindLoop(Sound);
	if (!Loop || !Loop->bActive)
	{
		return;
	}
	Loop->Pitch = FMath::Max(0.1f, Pitch);
	if (Loop->Component)
	{
		Loop->Component->SetPitchMultiplier(Loop->Pitch);
	}
}

void UPikeAudioSubsystem::StopLoop(EPikeSound Sound, float FadeOutSeconds)
{
	FPikeLoopRecord* Loop = FindLoop(Sound);
	if (!Loop || !Loop->bActive)
	{
		return;
	}
	if (FadeOutSeconds <= KINDA_SMALL_NUMBER)
	{
		if (Loop->Component)
		{
			Loop->Component->Stop();
			Loop->Component->DestroyComponent();
			Loop->Component = nullptr;
		}
		Loop->bActive = false;
		Loops.Remove(static_cast<uint8>(Sound));
		return;
	}
	Loop->FadeOutSeconds = FadeOutSeconds;
	Loop->FadeOutLeft = FadeOutSeconds;
	Loop->TargetVolume = Loop->CurrentVolume;
}

bool UPikeAudioSubsystem::IsLoopActive(EPikeSound Sound) const
{
	const FPikeLoopRecord* Loop = FindLoop(Sound);
	return Loop && Loop->bActive && Loop->FadeOutLeft < 0.f;
}

float UPikeAudioSubsystem::GetLoopVolume(EPikeSound Sound) const
{
	const FPikeLoopRecord* Loop = FindLoop(Sound);
	return (Loop && Loop->bActive) ? Loop->CurrentVolume : 0.f;
}

void UPikeAudioSubsystem::SetMasterVolume(float V)
{
	MasterVolume = FMath::Clamp(V, 0.f, 1.f);
	RefreshAmbientVolumes();
	SaveVolumesToConfig();
}

void UPikeAudioSubsystem::SetUiVolume(float V)
{
	UiVolume = FMath::Clamp(V, 0.f, 1.f);
	SaveVolumesToConfig();
}

void UPikeAudioSubsystem::SetSfxVolume(float V)
{
	SfxVolume = FMath::Clamp(V, 0.f, 1.f);
	RefreshAmbientVolumes();
	SaveVolumesToConfig();
}

void UPikeAudioSubsystem::SetAmbientVolume(float V)
{
	AmbientVolume = FMath::Clamp(V, 0.f, 1.f);
	RefreshAmbientVolumes();
	SaveVolumesToConfig();
}

void UPikeAudioSubsystem::SetPersistVolumesToDisk(bool bPersist)
{
	bPersistVolumes = bPersist;
}

void UPikeAudioSubsystem::SetMenuOpen(bool bOpen)
{
	bMenuOpen = bOpen;
	RefreshAmbientVolumes();
}

void UPikeAudioSubsystem::LoadVolumesFromConfig()
{
	if (!GConfig)
	{
		return;
	}
	GConfig->GetFloat(TEXT("Pike.Audio"), TEXT("Master"), MasterVolume, GGameUserSettingsIni);
	GConfig->GetFloat(TEXT("Pike.Audio"), TEXT("Ui"), UiVolume, GGameUserSettingsIni);
	GConfig->GetFloat(TEXT("Pike.Audio"), TEXT("Sfx"), SfxVolume, GGameUserSettingsIni);
	GConfig->GetFloat(TEXT("Pike.Audio"), TEXT("Ambient"), AmbientVolume, GGameUserSettingsIni);
	MasterVolume = FMath::Clamp(MasterVolume, 0.f, 1.f);
	UiVolume = FMath::Clamp(UiVolume, 0.f, 1.f);
	SfxVolume = FMath::Clamp(SfxVolume, 0.f, 1.f);
	AmbientVolume = FMath::Clamp(AmbientVolume, 0.f, 1.f);
}

void UPikeAudioSubsystem::SaveVolumesToConfig() const
{
	if (!bPersistVolumes || !GConfig)
	{
		return;
	}
	GConfig->SetFloat(TEXT("Pike.Audio"), TEXT("Master"), MasterVolume, GGameUserSettingsIni);
	GConfig->SetFloat(TEXT("Pike.Audio"), TEXT("Ui"), UiVolume, GGameUserSettingsIni);
	GConfig->SetFloat(TEXT("Pike.Audio"), TEXT("Sfx"), SfxVolume, GGameUserSettingsIni);
	GConfig->SetFloat(TEXT("Pike.Audio"), TEXT("Ambient"), AmbientVolume, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

uint32 UPikeAudioSubsystem::GetPlayCount(EPikeSound Sound) const
{
	const int32 Idx = static_cast<int32>(Sound);
	if (Idx < 0 || Idx >= static_cast<int32>(EPikeSound::COUNT))
	{
		return 0;
	}
	return PlayRecords[Idx].PlayCount;
}

float UPikeAudioSubsystem::GetLastVolume(EPikeSound Sound) const
{
	const int32 Idx = static_cast<int32>(Sound);
	if (Idx < 0 || Idx >= static_cast<int32>(EPikeSound::COUNT))
	{
		return 0.f;
	}
	return PlayRecords[Idx].LastVolume;
}

FVector UPikeAudioSubsystem::GetLastLocation(EPikeSound Sound) const
{
	const int32 Idx = static_cast<int32>(Sound);
	if (Idx < 0 || Idx >= static_cast<int32>(EPikeSound::COUNT))
	{
		return FVector::ZeroVector;
	}
	return PlayRecords[Idx].LastLocation;
}

bool UPikeAudioSubsystem::VerifyAllAssetsLoaded(int32& OutLoaded, int32& OutMissing) const
{
	OutLoaded = 0;
	OutMissing = 0;
	for (int32 i = 0; i < static_cast<int32>(EPikeSound::COUNT); ++i)
	{
		const FPikeSoundDef& Def = SoundDefs[i];
		UObject* Obj = Def.Path.ResolveObject();
		if (!Obj)
		{
			Obj = Def.Path.TryLoad();
		}
		if (Obj)
		{
			++OutLoaded;
		}
		else
		{
			++OutMissing;
			UE_LOG(LogPikeAudio, Warning, TEXT("Verify: missing '%s'"), *Def.Path.ToString());
		}
	}
	return OutMissing == 0;
}

void UPikeAudioSubsystem::DumpPlayCounts() const
{
	UE_LOG(LogPikeAudio, Log, TEXT("=== Pike audio dump (master=%.2f ui=%.2f sfx=%.2f amb=%.2f) ==="),
		MasterVolume, UiVolume, SfxVolume, AmbientVolume);
	for (int32 i = 0; i < static_cast<int32>(EPikeSound::COUNT); ++i)
	{
		const EPikeSound S = static_cast<EPikeSound>(i);
		const FPikeSoundPlayRecord& R = PlayRecords[i];
		if (R.PlayCount == 0)
		{
			continue;
		}
		UE_LOG(LogPikeAudio, Log, TEXT("  %s count=%u lastVol=%.3f lastPitch=%.3f"),
			PikeAudioTable::ToString(S), R.PlayCount, R.LastVolume, R.LastPitch);
	}
}

FName UPikeAudioSubsystem::ResolveLakeId() const
{
#if !UE_BUILD_SHIPPING
	if (LakeIdOverride != NAME_None)
	{
		return LakeIdOverride;
	}
#endif
	if (const FLakeDef* Lake = ULakeCatalog::GetCurrent(GetWorld()))
	{
		return Lake->LakeId;
	}
	return FName(TEXT("lake_01"));
}

float UPikeAudioSubsystem::GetDistanceToWaterCm(const FVector& WorldLoc) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 1.e9f;
	}

	float Best = 1.e9f;
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		const AFishingWater* Water = *It;
		if (!Water)
		{
			continue;
		}
		const FVector Origin = Water->GetActorLocation();
		const FVector Extent = Water->GetActorScale3D() * 50.f; // default box half-size approx
		// Prefer collision bounds if available.
		FVector OriginB, ExtentB;
		Water->GetActorBounds(false, OriginB, ExtentB);
		const float Dx = FMath::Max(0.f, FMath::Abs(WorldLoc.X - OriginB.X) - ExtentB.X);
		const float Dy = FMath::Max(0.f, FMath::Abs(WorldLoc.Y - OriginB.Y) - ExtentB.Y);
		Best = FMath::Min(Best, FMath::Sqrt(Dx * Dx + Dy * Dy));
	}
	return Best;
}

EPikeSound UPikeAudioSubsystem::ClassifyFootstep(const APawn* Pawn) const
{
	if (!Pawn)
	{
		return EPikeSound::FootstepGrassA;
	}
	return ClassifyFootstepAt(Pawn->GetActorLocation());
}

void UPikeAudioSubsystem::ScheduleLandThrash(const FVector& Location, bool bPlay2D)
{
	ThrashLocation = Location;
	ThrashPlaysLeft = 2;
	ThrashCooldownLeft = 0.f; // play first immediately
	bThrashPlay2D = bPlay2D;
}

EPikeSound UPikeAudioSubsystem::ClassifyFootstepAt(const FVector& FeetLoc) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return EPikeSound::FootstepGrassA;
	}

	// Wood: near dock deck.
	if (ABoatDock* Dock = ABoatDock::FindNearest(World, FeetLoc, 1000.f))
	{
		const FVector DockLoc = Dock->GetActorLocation();
		const float DistXY = FVector::Dist2D(FeetLoc, DockLoc);
		if (DistXY <= Dock->DockZoneRadiusCm)
		{
			const float DeckZ = DockLoc.Z;
			if (FeetLoc.Z >= DeckZ - 20.f && FeetLoc.Z <= DeckZ + 80.f)
			{
				return EPikeSound::FootstepWood;
			}
		}
	}

	// Sand: close to shore and near water height.
	const float DistWater = GetDistanceToWaterCm(FeetLoc);
	const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, FeetLoc);
	if (DistWater <= 300.f && (FeetLoc.Z - WaterZ) <= 60.f && (FeetLoc.Z - WaterZ) >= -20.f)
	{
		return EPikeSound::FootstepSand;
	}

	return EPikeSound::FootstepGrassA;
}

void UPikeAudioSubsystem::EnsureAmbienceLoops()
{
	if (bAmbienceStarted)
	{
		return;
	}
	bAmbienceStarted = true;
	StartLoop(EPikeSound::AmbWindLoop, nullptr);
	StartLoop(EPikeSound::AmbWaterLoop, nullptr);
	StartLoop(EPikeSound::AmbBirdsLoop, nullptr);
	StartLoop(EPikeSound::AmbRainLoop, nullptr);
	RefreshAmbientVolumes();
}

void UPikeAudioSubsystem::SmoothToward(float& Current, float Target, float Seconds, float DeltaTime)
{
	if (Seconds <= KINDA_SMALL_NUMBER)
	{
		Current = Target;
		return;
	}
	// Critical damping-style: ~95%+ in `Seconds` (exp decay with tau = Seconds/3).
	const float Tau = Seconds / 3.f;
	const float Alpha = 1.f - FMath::Exp(-DeltaTime / FMath::Max(Tau, KINDA_SMALL_NUMBER));
	Current = FMath::Lerp(Current, Target, FMath::Clamp(Alpha, 0.f, 1.f));
}

void UPikeAudioSubsystem::RefreshAmbientVolumes()
{
	ForceAmbienceUpdate();
	const float MenuMul = bMenuOpen ? 0.5f : 1.f;
	const float Bus = MasterVolume * AmbientVolume * MenuMul;

	auto Apply = [this, Bus](EPikeSound Sound, float CurrentTarget)
	{
		if (!IsLoopActive(Sound) && CurrentTarget > 0.f)
		{
			StartLoop(Sound, nullptr);
		}
		SetLoopVolume(Sound, CurrentTarget * Bus);
	};

	Apply(EPikeSound::AmbWindLoop, AmbWindCurrent > 0.f ? AmbWindCurrent : AmbWindTarget);
	Apply(EPikeSound::AmbWaterLoop, AmbWaterCurrent > 0.f ? AmbWaterCurrent : AmbWaterTarget);
	Apply(EPikeSound::AmbBirdsLoop, AmbBirdsCurrent > 0.f ? AmbBirdsCurrent : AmbBirdsTarget);
	Apply(EPikeSound::AmbRainLoop, AmbRainCurrent > 0.f ? AmbRainCurrent : AmbRainTarget);
}

void UPikeAudioSubsystem::ForceAmbienceUpdate()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	float WindMul, BirdMul, WaterMul;
	PikeAudioPrivate::GetLakeAmbientMults(ResolveLakeId(), WindMul, BirdMul, WaterMul);

	const UTimeWeatherSubsystem* TimeWeather = UTimeWeatherSubsystem::Get(World);
	const float Hours = TimeWeather ? TimeWeather->GetGameHours() : 12.f;
	const FName WeatherId = TimeWeather ? TimeWeather->GetWeatherId() : FName(TEXT("clear"));
	const bool bRain = WeatherId == FName(TEXT("rain"));
	const bool bFog = WeatherId == FName(TEXT("fog"));
	const bool bDayBirds = (Hours >= 6.f && Hours < 19.f) && !bRain;

	AmbWindTarget = 0.35f * WindMul * (bFog ? 1.4f : 1.f);
	AmbRainTarget = bRain ? 0.55f : 0.f;
	AmbBirdsTarget = bDayBirds ? (0.28f * BirdMul) : 0.f;

	// Water by distance / boat.
	APawn* LocalPawn = nullptr;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		LocalPawn = PC->GetPawn();
	}

	bool bOnBoat = false;
	FVector PawnLoc = FVector::ZeroVector;
	if (LocalPawn)
	{
		PawnLoc = LocalPawn->GetActorLocation();
		if (const APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(LocalPawn))
		{
			if (UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>())
			{
				bOnBoat = Rider->IsOnBoat();
			}
		}
	}

	if (bOnBoat)
	{
		AmbWaterTarget = 0.5f * WaterMul;
	}
	else
	{
		const float Dist = GetDistanceToWaterCm(PawnLoc);
		if (Dist <= 1500.f)
		{
			const float T = Dist / 1500.f;
			AmbWaterTarget = FMath::Lerp(0.6f, 0.15f, T) * WaterMul;
		}
		else if (Dist <= 3000.f)
		{
			const float T = (Dist - 1500.f) / 1500.f;
			AmbWaterTarget = FMath::Lerp(0.15f, 0.05f, T) * WaterMul;
		}
		else
		{
			AmbWaterTarget = 0.05f * WaterMul;
		}
	}
}

void UPikeAudioSubsystem::UpdateAmbience(float DeltaTime)
{
	ForceAmbienceUpdate();
	SmoothToward(AmbWindCurrent, AmbWindTarget, 3.f, DeltaTime);
	SmoothToward(AmbWaterCurrent, AmbWaterTarget, 3.f, DeltaTime);
	SmoothToward(AmbBirdsCurrent, AmbBirdsTarget, 3.f, DeltaTime);
	SmoothToward(AmbRainCurrent, AmbRainTarget, 3.f, DeltaTime);

	const float MenuMul = bMenuOpen ? 0.5f : 1.f;
	const float Bus = MasterVolume * AmbientVolume * MenuMul;

	auto Apply = [this, Bus](EPikeSound Sound, float Current)
	{
		if (!IsLoopActive(Sound))
		{
			StartLoop(Sound, nullptr);
		}
		SetLoopVolume(Sound, Current * Bus);
	};

	Apply(EPikeSound::AmbWindLoop, AmbWindCurrent);
	Apply(EPikeSound::AmbWaterLoop, AmbWaterCurrent);
	Apply(EPikeSound::AmbBirdsLoop, AmbBirdsCurrent);
	Apply(EPikeSound::AmbRainLoop, AmbRainCurrent);
}

void UPikeAudioSubsystem::UpdateFootsteps(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<APikeHunterCharacter> It(World); It; ++It)
	{
		APikeHunterCharacter* Char = *It;
		if (!Char)
		{
			continue;
		}

		const uint32 Id = Char->GetUniqueID();
		if (UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>())
		{
			if (Rider->IsOnBoat())
			{
				FootstepDistanceAccum.FindOrAdd(Id) = 0.f;
				continue;
			}
		}

		UCharacterMovementComponent* Move = Char->GetCharacterMovement();
		if (!Move || Move->IsFalling())
		{
			continue;
		}

		const float Speed = Char->GetVelocity().Size2D();
		if (Speed < 50.f)
		{
			continue;
		}

		float& Accum = FootstepDistanceAccum.FindOrAdd(Id);
		Accum += Speed * DeltaTime;
		constexpr float StepCm = 165.f;
		while (Accum >= StepCm)
		{
			Accum -= StepCm;
			EPikeSound Step = ClassifyFootstep(Char);
			if (Step == EPikeSound::FootstepGrassA)
			{
				bool& Toggle = FootstepGrassToggle.FindOrAdd(Id);
				Step = Toggle ? EPikeSound::FootstepGrassB : EPikeSound::FootstepGrassA;
				Toggle = !Toggle;
			}

			const bool bLocal = Char->IsLocallyControlled();
			if (bLocal)
			{
				Play2D(Step, 1.f, 1.f);
			}
			else
			{
				PlayAt(Step, Char->GetActorLocation(), 1.f, 1.f);
			}
		}
	}
}

void UPikeAudioSubsystem::UpdateBoatAudio(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TSet<uint32> ActiveBoats;

	for (TActorIterator<ABoat> It(World); It; ++It)
	{
		ABoat* Boat = *It;
		if (!Boat || !Boat->RiderPawn)
		{
			continue;
		}

		const UBoatCatalog* Catalog = UBoatCatalog::Get();
		const FBoatDef* Def = Catalog ? Catalog->Find(Boat->BoatId) : nullptr;
		if (!Def)
		{
			continue;
		}

		const bool bLocalRider = Boat->RiderPawn->IsLocallyControlled();
		const float AbsSpeed = Boat->GetAbsSpeed();
		const float MaxSpeed = FMath::Max(1.f, UBoatCatalog::EffectiveMaxSpeed(*Def));
		const float SpeedRatio = FMath::Clamp(AbsSpeed / MaxSpeed, 0.f, 1.f);
		const uint32 BoatId = Boat->GetUniqueID();
		ActiveBoats.Add(BoatId);

		if (Def->bMotorized)
		{
			if (!IsLoopActive(EPikeSound::BoatMotorLoop))
			{
				StartLoop(EPikeSound::BoatMotorLoop, Boat);
			}
			else
			{
				// Keep attach updated.
				StartLoop(EPikeSound::BoatMotorLoop, Boat);
			}

			const float VolBase = 0.15f + 0.6f * SpeedRatio;
			const float Pitch = 0.8f + 0.7f * SpeedRatio;
			const float FinalVol = VolBase * MasterVolume * SfxVolume;
			SetLoopVolume(EPikeSound::BoatMotorLoop, FinalVol);
			SetLoopPitch(EPikeSound::BoatMotorLoop, Pitch);

			if (!bLocalRider)
			{
				// 3D already via attach; ensure attenuation path recorded.
			}
		}
		else
		{
			if (IsLoopActive(EPikeSound::BoatMotorLoop))
			{
				StopLoop(EPikeSound::BoatMotorLoop, 0.2f);
			}

			if (AbsSpeed > 80.f)
			{
				float& Accum = OarSplashAccum.FindOrAdd(BoatId);
				const float Interval = FMath::Clamp(1.6f * (320.f / FMath::Max(AbsSpeed, 80.f)), 0.8f, 2.2f);
				Accum += DeltaTime;
				if (Accum >= Interval)
				{
					Accum = 0.f;
					if (bLocalRider)
					{
						Play2D(EPikeSound::OarSplash, 1.f, 1.f);
					}
					else
					{
						PlayAt(EPikeSound::OarSplash, Boat->GetActorLocation(), 1.f, 1.f);
					}
				}
			}
			else
			{
				OarSplashAccum.FindOrAdd(BoatId) = 0.f;
			}
		}
	}

	// Stop motor if no ridden motor boat.
	bool bAnyMotor = false;
	for (TActorIterator<ABoat> It(World); It; ++It)
	{
		if (It->RiderPawn)
		{
			const UBoatCatalog* Catalog = UBoatCatalog::Get();
			if (const FBoatDef* Def = Catalog ? Catalog->Find(It->BoatId) : nullptr)
			{
				if (Def->bMotorized)
				{
					bAnyMotor = true;
					break;
				}
			}
		}
	}
	if (!bAnyMotor && IsLoopActive(EPikeSound::BoatMotorLoop))
	{
		StopLoop(EPikeSound::BoatMotorLoop, 0.25f);
	}
}

void UPikeAudioSubsystem::UpdateFightLoops(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	UFishingComponent* Fishing = Pawn ? Pawn->FindComponentByClass<UFishingComponent>() : nullptr;
	if (!Fishing || Fishing->GetState() != EFishingState::Fighting)
	{
		if (IsLoopActive(EPikeSound::ReelLoop))
		{
			StopLoop(EPikeSound::ReelLoop, 0.15f);
		}
		if (IsLoopActive(EPikeSound::LineCreakLoop))
		{
			StopLoop(EPikeSound::LineCreakLoop, 0.25f);
		}
		return;
	}

	// Reel loop while reeling.
	if (Fishing->bReelHeld)
	{
		if (!IsLoopActive(EPikeSound::ReelLoop))
		{
			StartLoop(EPikeSound::ReelLoop, nullptr);
		}
		const float Pitch = 0.8f + 0.5f * 1.f; // simple: full reel rate while held
		const float Vol = 0.6f * MasterVolume * SfxVolume;
		SetLoopVolume(EPikeSound::ReelLoop, Vol);
		SetLoopPitch(EPikeSound::ReelLoop, Pitch);
		FightReelFadeLeft = -1.f;
	}
	else if (IsLoopActive(EPikeSound::ReelLoop))
	{
		StopLoop(EPikeSound::ReelLoop, 0.15f);
	}

	// Line creak when tension > 0.6.
	const float Tension = Fishing->FightTension;
	if (Tension > 0.6f)
	{
		if (!IsLoopActive(EPikeSound::LineCreakLoop))
		{
			StartLoop(EPikeSound::LineCreakLoop, nullptr);
		}
		const float T = PikeAudioPrivate::Smooth01((Tension - 0.6f) / 0.4f);
		const float Vol = T * 0.7f * MasterVolume * SfxVolume;
		const float Pitch = 1.f + 0.3f * (Tension - 0.6f);
		SetLoopVolume(EPikeSound::LineCreakLoop, Vol);
		SetLoopPitch(EPikeSound::LineCreakLoop, Pitch);
	}
	else if (IsLoopActive(EPikeSound::LineCreakLoop))
	{
		StopLoop(EPikeSound::LineCreakLoop, 0.25f);
	}
}

void UPikeAudioSubsystem::UpdateThrash(float DeltaTime)
{
	if (ThrashPlaysLeft <= 0)
	{
		return;
	}
	ThrashCooldownLeft -= DeltaTime;
	if (ThrashCooldownLeft > 0.f)
	{
		return;
	}

	if (bThrashPlay2D)
	{
		Play2D(EPikeSound::FishThrash, 1.f, 1.f);
	}
	else
	{
		PlayAt(EPikeSound::FishThrash, ThrashLocation, 1.f, 1.f);
	}

	--ThrashPlaysLeft;
	ThrashCooldownLeft = 1.2f;
}

#if !UE_BUILD_SHIPPING
void UPikeAudioSubsystem::AutoTest_ResetCounters()
{
	for (int32 i = 0; i < static_cast<int32>(EPikeSound::COUNT); ++i)
	{
		PlayRecords[i] = FPikeSoundPlayRecord();
	}
}

void UPikeAudioSubsystem::AutoTest_SetLakeIdOverride(FName LakeId)
{
	LakeIdOverride = LakeId;
	ForceAmbienceUpdate();
}

void UPikeAudioSubsystem::AutoTest_ClearLakeIdOverride()
{
	LakeIdOverride = NAME_None;
	ForceAmbienceUpdate();
}
#endif
