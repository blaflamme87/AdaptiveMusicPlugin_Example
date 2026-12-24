// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class AdaptiveMusicEditor : ModuleRules
{
	public AdaptiveMusicEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
			});

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"AdaptiveMusic",
				"GameplayTags",
				"GameplayTagsEditor",	// Music Overview: Music States table tag pickers
				"DeveloperSettings",	// UDeveloperSettings::OnSettingChanged (Music States table refresh)
				"UnrealEd",				// UEditorAssetSubsystem (delete / save)
				"AssetRegistry",		// RegenerateAllSongs: find every song asset
				"AssetTools",
				"ContentBrowser",		// UContentBrowserAssetContextMenuContext, ExtendToolMenu_AssetContextMenu
				"ToolMenus",
				"Slate",				// FSlateNotificationManager
				"SlateCore",
				"MetasoundEngine",		// UMetaSoundBuilderSubsystem, UMetaSoundSourceBuilder, UMetaSoundSource
				"MetasoundFrontend",	// FMetasoundFrontendLiteral, FMetasoundFrontendClassName
				"MetasoundGraphCore",
				"MetasoundEditor",		// UMetaSoundEditorSubsystem::BuildToAsset / FindOrRegisterHighestClass / SetNodeLocation
				"HarmonixMidi",			// UMidiFile (song tempo map -> MIDI Player "MIDI File" pin)
				"GameplayAbilities",	// Music Overview: FGameplayAttribute names
				"InputCore",
				"PropertyEditor",		// Music Overview: details panels
				"WorkspaceMenuStructure",	// Music Overview: Window > Tools entry
			});
	}
}
