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
			"SlateCore",
			"OnlineSubsystem",
			"OnlineSubsystemUtils",
			"Json",
			"JsonUtilities"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"ImageWrapper",
			"Water"
		});

		PublicIncludePaths.AddRange(new string[] {
			"PikeHunter",
			"PikeHunter/Variant_Horror",
			"PikeHunter/Variant_Horror/UI",
			"PikeHunter/Variant_Shooter",
			"PikeHunter/Variant_Shooter/AI",
			"PikeHunter/Variant_Shooter/UI",
			"PikeHunter/Variant_Shooter/Weapons"
		});

		// OnlineSubsystemNull is loaded via DefaultPlatformService=Null (plugin).
		// Steam stays disabled until phase 7 (config-only switch).
	}
}
