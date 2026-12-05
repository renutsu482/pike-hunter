// Pike Hunter - world audio subsystem implementation (step 13.1).

#include "Audio/PikeAudioSubsystem.h"

#include "Boats/Boat.h"
#include "Boats/BoatCatalog.h"
#include "Boats/BoatDock.h"
#include "Boats/BoatRiderComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SplineComponent.h"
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
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "WaterBodyTypes.h"
#include "WaterSplineComponent.h"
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

	constexpr float CacheSeconds = 0.5f;
	constexpr float CacheMoveCm = 50.f;
	const double Now = World->GetTimeSeconds();
	if (bWaterDistCacheValid
		&& (Now - WaterDistCacheTime) <= CacheSeconds
		&& FVector::DistSquared2D(WorldLoc, WaterDistCacheLoc) <= FMath::Square(CacheMoveCm))
	{
		return WaterDistCacheValue;
	}

	const float Dist = ComputeDistanceToWaterCm(WorldLoc);
	bWaterDistCacheValid = true;
	WaterDistCacheTime = Now;
	WaterDistCacheLoc = WorldLoc;
	WaterDistCacheValue = Dist;
	return Dist;
}

float UPikeAudioSubsystem::ComputeDistanceToWaterCm(const FVector& WorldLoc) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 1.e9f;
	}

	const float WaterZ = ABoat::ResolveWaterSurfaceZ(World, WorldLoc);
	if (ABoat::IsWaterAt(World, FVector2D(WorldLoc.X, WorldLoc.Y), WaterZ, nullptr))
	{
		return 0.f;
	}

	float Best = 1.e9f;
	bool bUsedWaterBody = false;

	for (TActorIterator<AWaterBody> It(World); It; ++It)
	{
		const AWaterBody* Body = *It;
		if (!IsValid(Body))
		{
			continue;
		}

		UWaterBodyComponent* Comp = Body->GetWaterBodyComponent();
		if (!Comp)
		{
			continue;
		}

		bUsedWaterBody = true;

		const EWaterBodyQueryFlags Flags =
			EWaterBodyQueryFlags::ComputeLocation | EWaterBodyQueryFlags::ComputeImmersionDepth;
		const TValueOrError<FWaterBodyQueryResult, EWaterBodyQueryError> Query =
			Comp->TryQueryWaterInfoClosestToWorldLocation(WorldLoc, Flags);
		if (Query.HasValue())
		{
			const FWaterBodyQueryResult& Result = Query.GetValue();
			if (Result.IsInWater())
			{
				return 0.f;
			}
		}

		if (const UWaterSplineComponent* Spline = Comp->GetWaterSpline())
		{
			const float Key = Comp->FindInputKeyClosestToWorldLocation(WorldLoc);
			const FVector ShorePt = Spline->GetLocationAtSplineInputKey(Key, ESplineCoordinateSpace::World);
			Best = FMath::Min(Best, FVector::Dist2D(WorldLoc, ShorePt));
		}
		else if (Query.HasValue())
		{
			const FVector Surf = Query.GetValue().GetWaterSurfaceLocation();
			Best = FMath::Min(Best, FVector::Dist2D(WorldLoc, Surf));
		}
	}

	if (bUsedWaterBody && Best < 1.e8f)
	{
		return Best;
	}

	// Fallback: radial visibility probes — find nearest sample whose ground is under the water surface.
	constexpr float ProbeMaxCm = 10000.f;
	constexpr float StepCm = 100.f;
	constexpr int32 NumDirs = 8;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PikeAudioShoreDist), false);
	for (TActorIterator<ABoat> BoatIt(World); BoatIt; ++BoatIt)
	{
		Params.AddIgnoredActor(*BoatIt);
	}

	for (int32 Dir = 0; Dir < NumDirs; ++Dir)
	{
		const float Ang = static_cast<float>(Dir) * (2.f * PI / static_cast<float>(NumDirs));
		const FVector Horiz(FMath::Cos(Ang), FMath::Sin(Ang), 0.f);
		for (float Dist = StepCm; Dist <= ProbeMaxCm + KINDA_SMALL_NUMBER; Dist += StepCm)
		{
			const FVector Sample = FVector(WorldLoc.X, WorldLoc.Y, 0.f) + Horiz * Dist;
			if (ABoat::IsWaterAt(World, FVector2D(Sample.X, Sample.Y), WaterZ, nullptr))
			{
				Best = FMath::Min(Best, Dist);
				break;
			}
		}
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
	ThrashPlaysLeft = 1; // at most one thrash (calm mix)
	ThrashCooldownLeft = 0.f; // play first immediately
	bThrashPlay2D = bPlay2D;
}

float UPikeAudioSubsystem::GetTableVolume(EPikeSound Sound) const
{
	if (const FPikeSoundDef* Def = GetDef(Sound))
	{
		return Def->Volume;
	}
	return 0.f;
}

EPikeSound UPikeAudioSubsystem::ClassifyFootstepAt(const FVector& FeetLoc) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return EPikeSound::FootstepGrassA;
	}

	// Wood: near dock deck (closest surface point, same zone as boarding).
	if (ABoatDock* Dock = ABoatDock::FindNearest(World, FeetLoc, 2000.f))
	{
		if (Dock->IsLocationInZone(FeetLoc))
		{
			const FVector DockLoc = Dock->GetActorLocation();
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
	// Calm mix: no continuous wind / birds / water loops. Rain starts on demand.
	// Shore wave laps are one-shots driven by UpdateAmbience.
	WaveLapCooldownLeft = FMath::FRandRange(2.f, 6.f);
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

	// Keep legacy loops silent / stopped.
	if (IsLoopActive(EPikeSound::AmbWindLoop))
	{
		StopLoop(EPikeSound::AmbWindLoop, 0.1f);
	}
	if (IsLoopActive(EPikeSound::AmbWaterLoop))
	{
		StopLoop(EPikeSound::AmbWaterLoop, 0.1f);
	}
	if (IsLoopActive(EPikeSound::AmbBirdsLoop))
	{
		StopLoop(EPikeSound::AmbBirdsLoop, 0.1f);
	}

	if (AmbRainTarget > 0.f)
	{
		if (!IsLoopActive(EPikeSound::AmbRainLoop))
		{
			StartLoop(EPikeSound::AmbRainLoop, nullptr);
		}
		SetLoopVolume(EPikeSound::AmbRainLoop, AmbRainCurrent * Bus);
	}
	else if (IsLoopActive(EPikeSound::AmbRainLoop))
	{
		SetLoopVolume(EPikeSound::AmbRainLoop, 0.f);
	}
}

void UPikeAudioSubsystem::ForceAmbienceUpdate()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const UTimeWeatherSubsystem* TimeWeather = UTimeWeatherSubsystem::Get(World);
	const FName WeatherId = TimeWeather ? TimeWeather->GetWeatherId() : FName(TEXT("clear"));
	const bool bRain = WeatherId == FName(TEXT("rain"));

	// Continuous wind / birds / water ambience disabled (calm shore wave-laps only).
	AmbWindTarget = 0.f;
	AmbBirdsTarget = 0.f;
	AmbWaterTarget = 0.f;
	AmbRainTarget = bRain ? 0.12f : 0.f;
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

	if (IsLoopActive(EPikeSound::AmbWindLoop))
	{
		StopLoop(EPikeSound::AmbWindLoop, 0.15f);
	}
	if (IsLoopActive(EPikeSound::AmbWaterLoop))
	{
		StopLoop(EPikeSound::AmbWaterLoop, 0.15f);
	}
	if (IsLoopActive(EPikeSound::AmbBirdsLoop))
	{
		StopLoop(EPikeSound::AmbBirdsLoop, 0.15f);
	}

	if (AmbRainTarget > 0.f || AmbRainCurrent > 0.01f)
	{
		if (!IsLoopActive(EPikeSound::AmbRainLoop) && AmbRainTarget > 0.f)
		{
			StartLoop(EPikeSound::AmbRainLoop, nullptr);
		}
		if (IsLoopActive(EPikeSound::AmbRainLoop))
		{
			SetLoopVolume(EPikeSound::AmbRainLoop, AmbRainCurrent * Bus);
		}
	}
	else if (IsLoopActive(EPikeSound::AmbRainLoop))
	{
		StopLoop(EPikeSound::AmbRainLoop, 0.4f);
	}

	// Shore wave-lap one-shots near water; silence beyond 60 m.
	UWorld* World = GetWorld();
	if (!World || !IsAudioWorld())
	{
		return;
	}

	APawn* LocalPawn = nullptr;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		LocalPawn = PC->GetPawn();
	}
	if (!LocalPawn)
	{
		return;
	}

	const FVector PawnLoc = LocalPawn->GetActorLocation();
	const float DistWater = GetDistanceToWaterCm(PawnLoc);
	bool bOnBoat = false;
	if (const APikeHunterCharacter* Char = Cast<APikeHunterCharacter>(LocalPawn))
	{
		if (const UBoatRiderComponent* Rider = Char->FindComponentByClass<UBoatRiderComponent>())
		{
			bOnBoat = Rider->IsOnBoat();
		}
	}

	const float MaxDist = 6000.f;
	if (DistWater > MaxDist)
	{
		WaveLapCooldownLeft = FMath::Max(WaveLapCooldownLeft, 1.f);
		return;
	}

	WaveLapCooldownLeft -= DeltaTime;
	if (WaveLapCooldownLeft > 0.f)
	{
		return;
	}

	const float IntervalMin = bOnBoat ? 10.f : 8.f;
	const float IntervalMax = bOnBoat ? 18.f : 16.f;
	WaveLapCooldownLeft = FMath::FRandRange(IntervalMin, IntervalMax);

	// Pick shore point: nearest water rim, 6–25 m from player with slight lateral jitter.
	AFishingWater* Water = nullptr;
	FVector WaterOrigin = FVector::ZeroVector;
	FVector WaterExtent = FVector::ZeroVector;
	float Best = 1.e9f;
	for (TActorIterator<AFishingWater> It(World); It; ++It)
	{
		AFishingWater* Candidate = *It;
		if (!Candidate)
		{
			continue;
		}
		FVector OriginB, ExtentB;
		Candidate->GetActorBounds(false, OriginB, ExtentB);
		const float Dx = FMath::Max(0.f, FMath::Abs(PawnLoc.X - OriginB.X) - ExtentB.X);
		const float Dy = FMath::Max(0.f, FMath::Abs(PawnLoc.Y - OriginB.Y) - ExtentB.Y);
		const float D = FMath::Sqrt(Dx * Dx + Dy * Dy);
		if (D < Best)
		{
			Best = D;
			Water = Candidate;
			WaterOrigin = OriginB;
			WaterExtent = ExtentB;
		}
	}
	if (!Water)
	{
		return;
	}

	FVector Toward = PawnLoc - WaterOrigin;
	Toward.Z = 0.f;
	if (Toward.SizeSquared() < 1.f)
	{
		Toward = FVector(1.f, 0.f, 0.f);
	}
	Toward.Normalize();
	const FVector Lateral(-Toward.Y, Toward.X, 0.f);
	const float EdgeX = FMath::Clamp(PawnLoc.X, WaterOrigin.X - WaterExtent.X, WaterOrigin.X + WaterExtent.X);
	const float EdgeY = FMath::Clamp(PawnLoc.Y, WaterOrigin.Y - WaterExtent.Y, WaterOrigin.Y + WaterExtent.Y);
	FVector Shore(EdgeX, EdgeY, Water->GetSurfaceWorldZ());
	// Push slightly offshore along rim, then offset toward player distance band.
	const float Along = FMath::FRandRange(600.f, 2500.f);
	Shore = Shore + Toward * FMath::FRandRange(-200.f, 200.f) + Lateral * FMath::FRandRange(-400.f, 400.f);
	Shore.Z = Water->GetSurfaceWorldZ();
	const FVector ToPawn = (PawnLoc - Shore).GetSafeNormal2D();
	Shore = Shore + ToPawn * FMath::FRandRange(0.f, 100.f);
	(void)Along;

	float WeatherMul = 1.f;
	const UTimeWeatherSubsystem* TimeWeather = UTimeWeatherSubsystem::Get(World);
	const FName WeatherId = TimeWeather ? TimeWeather->GetWeatherId() : FName(TEXT("clear"));
	if (WeatherId == FName(TEXT("fog")))
	{
		WeatherMul = 0.8f;
	}
	else if (WeatherId == FName(TEXT("rain")))
	{
		WeatherMul = 1.2f;
	}

	const float Dist01 = 1.f - FMath::Clamp(DistWater / MaxDist, 0.f, 1.f);
	float VolMul = FMath::Lerp(0.55f, 1.0f, Dist01) * WeatherMul;
	if (bOnBoat)
	{
		VolMul *= 0.7f;
	}
	if (bMenuOpen)
	{
		VolMul *= 0.5f;
	}

	int32 Variant = FMath::RandRange(0, 2);
	if (Variant == LastWaveLapVariant)
	{
		Variant = (Variant + 1 + FMath::RandRange(0, 1)) % 3;
	}
	LastWaveLapVariant = Variant;
	const EPikeSound WaveSound = static_cast<EPikeSound>(
		static_cast<int32>(EPikeSound::AmbWaveLapA) + Variant);

	PlayAt(WaveSound, Shore, VolMul, 1.f);
	++WaveLapPlayCount;
	UE_LOG(LogPikeAudio, Log, TEXT("PikeAudio: wave lap %s at %s volMul=%.2f dist=%.0f"),
		PikeAudioTable::ToString(WaveSound), *Shore.ToCompactString(), VolMul, DistWater);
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
		// Match camera view-bob half-cycle (APikeHunterCharacter::WalkStepLengthCm).
		constexpr float StepCm = APikeHunterCharacter::WalkStepLengthCm;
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
		const float ReelBase = GetTableVolume(EPikeSound::ReelLoop);
		const float Vol = ReelBase * MasterVolume * SfxVolume;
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
		const float CreakBase = GetTableVolume(EPikeSound::LineCreakLoop);
		const float Vol = T * CreakBase * MasterVolume * SfxVolume;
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
	WaveLapPlayCount = 0;
	LastWaveLapVariant = -1;
	WaveLapCooldownLeft = 0.5f;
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
