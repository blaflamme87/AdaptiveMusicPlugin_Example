// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"

#include "AdaptiveMusicSettings.generated.h"

class USoundClass;
class UAdaptiveMusicLevelSettings;
class UWorld;

/** Project settings of the adaptive music system (Project Settings > Plugins > Adaptive Music). */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Adaptive Music"))
class ADAPTIVEMUSIC_API UAdaptiveMusicSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UAdaptiveMusicSettings();

	static const UAdaptiveMusicSettings* Get() { return GetDefault<UAdaptiveMusicSettings>(); }

	/**
	 * Music States and their priorities: when several songs are asked for, the highest priority wins.
	 * Defaults: Explore 0, Puzzle 50, Combat 75, Boss 100 (the states the plugin ships, see AdaptiveMusicTags.h). Add your
	 * own Music.State tags here. A state missing from this table counts as 0.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (Categories = "Music.State", ForceInlineRow))
	TMap<FGameplayTag, int32> MusicStates;

	/** Priority of a Music State (0 if it isn't in MusicStates). */
	int32 GetStatePriority(const FGameplayTag& State) const;

	/**
	 * The music of each level: level -> Adaptive Music Level Settings asset (its song, Music State...). A game state
	 * that implements Adaptive Music Level Settings Provider can override this per game mode.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Level Music")
	TMap<TSoftObjectPtr<UWorld>, TSoftObjectPtr<UAdaptiveMusicLevelSettings>> LevelMusic;

	/** Level music for every level that isn't in Level Music. Empty = those levels have no level music. */
	UPROPERTY(Config, EditAnywhere, Category = "Level Music")
	TSoftObjectPtr<UAdaptiveMusicLevelSettings> DefaultLevelMusic;

	/** Sound class the generated music MetaSounds play on (volume / modulation). Empty = the MetaSound's own class. */
	UPROPERTY(Config, EditAnywhere, Category = "Music")
	TSoftObjectPtr<USoundClass> MusicSoundClass;

	/**
	 * After a level change, the song that was playing keeps playing this long while nothing asks for a song yet
	 * (the new level's Music components may stream in a little later). After that, with no request, it fades out.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "0", Units = "s"))
	float LevelChangeGraceSeconds = 3.0f;

	/**
	 * Shows the music HUD in a corner while playing: a short feed of what the music just did and why.
	 * Console: AdaptiveMusic.HUD 1/0 (-1 = back to this setting).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Debug")
	bool bShowMusicHUD = false;

	/** Widget used for the music HUD. Empty = the built-in UAdaptiveMusicHUDWidget (top-right corner). */
	UPROPERTY(Config, EditAnywhere, Category = "Debug", meta = (MetaClass = "/Script/UMG.UserWidget"))
	FSoftClassPath MusicHUDWidgetClass;

	/**
	 * Editor: when you save a song whose stems or clock changed, its music MetaSound is regenerated (and saved) right
	 * after. Off = only by hand (right-click the song > Generate Music MetaSound).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Editor")
	bool bRegenerateMetaSoundOnSave = true;

	/** Song validation warns above this many stems (each stem decodes continuously). */
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "1"))
	int32 StemWarningThreshold = 48;
};
