// Pike Hunter - default sound table for synthesized /Game/Audio assets.

#include "Audio/PikeAudioTypes.h"

namespace PikeAudioTable
{
	static FSoftObjectPath MakeWave(const TCHAR* Name)
	{
		// Imported assets: /Game/Audio/SW_<name>.SW_<name>
		return FSoftObjectPath(FString::Printf(TEXT("/Game/Audio/SW_%s.SW_%s"), Name, Name));
	}

	static void Set(
		FPikeSoundDef& Def,
		const TCHAR* Name,
		float Volume,
		EPikeSoundBus Bus,
		bool b3D,
		bool bLooping,
		float PitchMin = 1.f,
		float PitchMax = 1.f,
		float VolumeRand = 0.05f)
	{
		Def.Path = MakeWave(Name);
		Def.Volume = Volume;
		Def.Bus = Bus;
		Def.b3D = b3D;
		Def.bLooping = bLooping;
		Def.PitchMin = PitchMin;
		Def.PitchMax = PitchMax;
		Def.VolumeRand = VolumeRand;
	}

	void BuildDefaults(FPikeSoundDef OutDefs[static_cast<int32>(EPikeSound::COUNT)])
	{
		for (int32 i = 0; i < static_cast<int32>(EPikeSound::COUNT); ++i)
		{
			OutDefs[i] = FPikeSoundDef();
		}

		Set(OutDefs[static_cast<int32>(EPikeSound::UiClick)], TEXT("ui_click"), 0.22f, EPikeSoundBus::Ui, false, false, 0.95f, 1.05f);
		Set(OutDefs[static_cast<int32>(EPikeSound::UiOpen)], TEXT("ui_open"), 0.25f, EPikeSoundBus::Ui, false, false);
		Set(OutDefs[static_cast<int32>(EPikeSound::UiClose)], TEXT("ui_close"), 0.22f, EPikeSoundBus::Ui, false, false);
		Set(OutDefs[static_cast<int32>(EPikeSound::UiConfirm)], TEXT("ui_confirm"), 0.28f, EPikeSoundBus::Ui, false, false);
		Set(OutDefs[static_cast<int32>(EPikeSound::UiError)], TEXT("ui_error"), 0.25f, EPikeSoundBus::Ui, false, false);
		Set(OutDefs[static_cast<int32>(EPikeSound::Coin)], TEXT("coin"), 0.30f, EPikeSoundBus::Ui, false, false, 0.97f, 1.03f);

		Set(OutDefs[static_cast<int32>(EPikeSound::CastWhoosh)], TEXT("cast_whoosh"), 0.30f, EPikeSoundBus::Sfx, false, false, 0.9f, 1.1f, 0.f);
		Set(OutDefs[static_cast<int32>(EPikeSound::ReelLoop)], TEXT("reel_loop"), 0.18f, EPikeSoundBus::Sfx, false, true, 0.8f, 1.3f, 0.f);
		Set(OutDefs[static_cast<int32>(EPikeSound::LineCreakLoop)], TEXT("line_creak_loop"), 0.16f, EPikeSoundBus::Sfx, false, true, 1.0f, 1.3f, 0.f);
		Set(OutDefs[static_cast<int32>(EPikeSound::SplashLure)], TEXT("splash_lure"), 0.35f, EPikeSoundBus::Sfx, true, false, 0.95f, 1.05f);
		Set(OutDefs[static_cast<int32>(EPikeSound::SplashBig)], TEXT("splash_big"), 0.55f, EPikeSoundBus::Sfx, true, false, 0.9f, 1.05f);
		Set(OutDefs[static_cast<int32>(EPikeSound::BitePlop)], TEXT("bite_plop"), 0.35f, EPikeSoundBus::Sfx, true, false);
		Set(OutDefs[static_cast<int32>(EPikeSound::HookSet)], TEXT("hook_set"), 0.35f, EPikeSoundBus::Sfx, false, false);
		Set(OutDefs[static_cast<int32>(EPikeSound::FishThrash)], TEXT("fish_thrash"), 0.30f, EPikeSoundBus::Sfx, true, false, 0.95f, 1.08f);
		Set(OutDefs[static_cast<int32>(EPikeSound::CatchFanfare)], TEXT("catch_fanfare"), 0.30f, EPikeSoundBus::Ui, false, false);
		Set(OutDefs[static_cast<int32>(EPikeSound::LevelUp)], TEXT("level_up"), 0.35f, EPikeSoundBus::Ui, false, false);
		Set(OutDefs[static_cast<int32>(EPikeSound::LineSnap)], TEXT("line_snap"), 0.50f, EPikeSoundBus::Sfx, true, false);

		Set(OutDefs[static_cast<int32>(EPikeSound::FootstepGrassA)], TEXT("footstep_grass_a"), 0.16f, EPikeSoundBus::Sfx, true, false, 0.92f, 1.08f, 0.08f);
		Set(OutDefs[static_cast<int32>(EPikeSound::FootstepGrassB)], TEXT("footstep_grass_b"), 0.16f, EPikeSoundBus::Sfx, true, false, 0.92f, 1.08f, 0.08f);
		Set(OutDefs[static_cast<int32>(EPikeSound::FootstepSand)], TEXT("footstep_sand"), 0.16f, EPikeSoundBus::Sfx, true, false, 0.94f, 1.06f, 0.08f);
		Set(OutDefs[static_cast<int32>(EPikeSound::FootstepWood)], TEXT("footstep_wood"), 0.16f, EPikeSoundBus::Sfx, true, false, 0.95f, 1.05f, 0.06f);

		// Legacy ambient loops kept in table but not started (wave laps replace continuous water).
		Set(OutDefs[static_cast<int32>(EPikeSound::AmbWindLoop)], TEXT("amb_wind_loop"), 0.35f, EPikeSoundBus::Ambient, false, true, 1.f, 1.f, 0.f);
		Set(OutDefs[static_cast<int32>(EPikeSound::AmbWaterLoop)], TEXT("amb_water_loop"), 0.6f, EPikeSoundBus::Ambient, false, true, 1.f, 1.f, 0.f);
		Set(OutDefs[static_cast<int32>(EPikeSound::AmbBirdsLoop)], TEXT("amb_birds_loop"), 0.28f, EPikeSoundBus::Ambient, false, true, 1.f, 1.f, 0.f);
		Set(OutDefs[static_cast<int32>(EPikeSound::AmbRainLoop)], TEXT("amb_rain_loop"), 0.12f, EPikeSoundBus::Ambient, false, true, 1.f, 1.f, 0.f);

		Set(OutDefs[static_cast<int32>(EPikeSound::AmbWaveLapA)], TEXT("amb_wave_lap_a"), 0.28f, EPikeSoundBus::Ambient, true, false, 0.93f, 1.07f, 0.f);
		Set(OutDefs[static_cast<int32>(EPikeSound::AmbWaveLapB)], TEXT("amb_wave_lap_b"), 0.28f, EPikeSoundBus::Ambient, true, false, 0.93f, 1.07f, 0.f);
		Set(OutDefs[static_cast<int32>(EPikeSound::AmbWaveLapC)], TEXT("amb_wave_lap_c"), 0.28f, EPikeSoundBus::Ambient, true, false, 0.93f, 1.07f, 0.f);

		Set(OutDefs[static_cast<int32>(EPikeSound::BoatMotorLoop)], TEXT("boat_motor_loop"), 0.35f, EPikeSoundBus::Boat, true, true, 0.8f, 1.5f, 0.f);
		Set(OutDefs[static_cast<int32>(EPikeSound::OarSplash)], TEXT("oar_splash"), 0.2f, EPikeSoundBus::Boat, true, false, 0.95f, 1.05f);
	}

	const TCHAR* ToString(EPikeSound Sound)
	{
		switch (Sound)
		{
		case EPikeSound::UiClick: return TEXT("ui_click");
		case EPikeSound::UiOpen: return TEXT("ui_open");
		case EPikeSound::UiClose: return TEXT("ui_close");
		case EPikeSound::UiConfirm: return TEXT("ui_confirm");
		case EPikeSound::UiError: return TEXT("ui_error");
		case EPikeSound::Coin: return TEXT("coin");
		case EPikeSound::CastWhoosh: return TEXT("cast_whoosh");
		case EPikeSound::ReelLoop: return TEXT("reel_loop");
		case EPikeSound::LineCreakLoop: return TEXT("line_creak_loop");
		case EPikeSound::SplashLure: return TEXT("splash_lure");
		case EPikeSound::SplashBig: return TEXT("splash_big");
		case EPikeSound::BitePlop: return TEXT("bite_plop");
		case EPikeSound::HookSet: return TEXT("hook_set");
		case EPikeSound::FishThrash: return TEXT("fish_thrash");
		case EPikeSound::CatchFanfare: return TEXT("catch_fanfare");
		case EPikeSound::LevelUp: return TEXT("level_up");
		case EPikeSound::LineSnap: return TEXT("line_snap");
		case EPikeSound::FootstepGrassA: return TEXT("footstep_grass_a");
		case EPikeSound::FootstepGrassB: return TEXT("footstep_grass_b");
		case EPikeSound::FootstepSand: return TEXT("footstep_sand");
		case EPikeSound::FootstepWood: return TEXT("footstep_wood");
		case EPikeSound::AmbWindLoop: return TEXT("amb_wind_loop");
		case EPikeSound::AmbWaterLoop: return TEXT("amb_water_loop");
		case EPikeSound::AmbBirdsLoop: return TEXT("amb_birds_loop");
		case EPikeSound::AmbRainLoop: return TEXT("amb_rain_loop");
		case EPikeSound::AmbWaveLapA: return TEXT("amb_wave_lap_a");
		case EPikeSound::AmbWaveLapB: return TEXT("amb_wave_lap_b");
		case EPikeSound::AmbWaveLapC: return TEXT("amb_wave_lap_c");
		case EPikeSound::BoatMotorLoop: return TEXT("boat_motor_loop");
		case EPikeSound::OarSplash: return TEXT("oar_splash");
		default: return TEXT("unknown");
		}
	}
}
