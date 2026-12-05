// Copyright Epic Games, Inc. All Rights Reserved.

#include "PikeHunter.h"
#include "Menu/PikeLanguageSettings.h"
#include "Modules/ModuleManager.h"
#include "Misc/CoreDelegates.h"
#include "Progression/PlayerProfileComponent.h"

class FPikeHunterGameModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FDefaultGameModuleImpl::StartupModule();
		FCoreDelegates::GetOnPostEngineInit().AddLambda([]()
		{
			FPikeLanguageSettings::EnsureAppliedAtStartup();
#if !UE_BUILD_SHIPPING
			UPlayerProfileComponent::MaybeSeedNetClientSaveFromCommandLine();
#endif
		});
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPikeHunterGameModule, PikeHunter, "PikeHunter");

DEFINE_LOG_CATEGORY(LogPikeHunter)
