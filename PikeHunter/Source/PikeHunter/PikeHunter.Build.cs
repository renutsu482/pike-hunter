// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class PikeHunter : ModuleRules
{
	public PikeHunter(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"Slate",
			"SlateCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });

		PublicIncludePaths.AddRange(new string[] {
			"PikeHunter",
			"PikeHunter/Variant_Horror",
			"PikeHunter/Variant_Horror/UI",
			"PikeHunter/Variant_Shooter",
			"PikeHunter/Variant_Shooter/AI",
			"PikeHunter/Variant_Shooter/UI",
			"PikeHunter/Variant_Shooter/Weapons"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
