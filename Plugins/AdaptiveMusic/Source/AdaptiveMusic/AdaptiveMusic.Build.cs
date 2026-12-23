// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class AdaptiveMusic : ModuleRules
{
	public AdaptiveMusic(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"GameplayTags",			// GameplayTagContainer.h, NativeGameplayTags.h (public headers)
				"DeveloperSettings",	// UAdaptiveMusicSettings : UDeveloperSettings (public header)
				"GameplayAbilities",	// FGameplayAttribute in Music component attribute checks (public header)
			});

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Projects",				// IPluginManager: register the plugin's Config/Tags folder at startup
				"NetCore",				// DOREPLIFETIME in the Music component
				"AudioExtensions",		// UAudioComponent parameter setters (Set*Parameter, SetFloatArrayParameter)
				"Harmonix",
				"HarmonixMidi",			// HarmonixMidi/MidiFile.h, HarmonixMidi/BarMap.h
				"HarmonixMetasound",	// HarmonixMetasound/Components/MusicClockComponent.h
				"UMG",					// the music HUD widget
				"Slate",
				"SlateCore",
			});
	}
}
