// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

using UnrealBuildTool;

public class AMP_Example : ModuleRules
{
	public AMP_Example(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"GameplayTasks",
			"NavigationSystem",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"Slate",
			// Music demo (Variant_MusicDemo + minotaur focus hookup)
			"AdaptiveMusic",
			"GameplayAbilities",
			"GameplayTags"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });

		PublicIncludePaths.AddRange(new string[] {
			"AMP_Example",
			"AMP_Example/Variant_Horror",
			"AMP_Example/Variant_Horror/UI",
			"AMP_Example/Variant_Shooter",
			"AMP_Example/Variant_Shooter/AI",
			"AMP_Example/Variant_Shooter/UI",
			"AMP_Example/Variant_Shooter/Weapons",
			"AMP_Example/Variant_Minotaur",
			"AMP_Example/Variant_Minotaur/AI",
			"AMP_Example/Variant_MusicDemo"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
