// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicTypes.h"
#include "Engine/DataAsset.h"
#include "UObject/Interface.h"

#include "AdaptiveMusicLevelSettings.generated.h"

class UAdaptiveMusicSongDefinition;
class UWorld;

/**
 * The music of a level: the song that plays there while nothing more important asks for one (an enemy's fight song
 * wins over it when its Music State has a higher priority).
 *
 * Which asset a level uses, first match wins:
 *  1. The game state, if it implements Adaptive Music Level Settings Provider and returns an asset.
 *  2. Project Settings > Adaptive Music > Level Music (level -> asset).
 *  3. Project Settings > Adaptive Music > Default Level Music.
 * Every machine works this out locally (the game state exists on clients too), so it needs no replication.
 */
UCLASS(BlueprintType)
class ADAPTIVEMUSIC_API UAdaptiveMusicLevelSettings : public UDataAsset
{
	GENERATED_BODY()

public:
	/** The level's song. Empty = no level music (silence unless something else asks for a song). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level Music")
	TObjectPtr<UAdaptiveMusicSongDefinition> Song = nullptr;

	/** What kind of music the song is (usually Explore); its priority comes from Project Settings > Adaptive Music > Music States. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level Music", meta = (Categories = "Music.State"))
	FGameplayTag State;

	/** Use Priority instead of the Music State's priority. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level Music", AdvancedDisplay, meta = (InlineEditConditionToggle))
	bool bOverridePriority = false;

	/** Priority used instead of the Music State's. Higher wins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level Music", AdvancedDisplay, meta = (EditCondition = "bOverridePriority"))
	int32 Priority = 0;

	/** Use Transition instead of the song's Transition In. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level Music", AdvancedDisplay, meta = (InlineEditConditionToggle))
	bool bOverrideTransition = false;

	/** How the music switches to the level song (also when it comes back after a fight). Default: the song's own Transition In. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level Music", AdvancedDisplay, meta = (EditCondition = "bOverrideTransition"))
	FAdaptiveMusicTransition Transition;

	/** Priority of the level song (Music State table, or the override). */
	int32 GetPriority() const;

	/** Transition to the level song (the override, or the song's Transition In). */
	FAdaptiveMusicTransition GetTransition() const;

	/**
	 * The level settings for a world, and where they came from ("game state", "Project Settings" or "Default Level Music";
	 * empty if none). Works in the editor too (no game state there, so only the Project Settings).
	 */
	static UAdaptiveMusicLevelSettings* FindForWorld(const UWorld* World, FString* OutSource = nullptr);

	/** Only the Project Settings part of FindForWorld (Level Music map, then Default Level Music). */
	static UAdaptiveMusicLevelSettings* FindInProjectSettings(const UWorld* World, FString* OutSource = nullptr);
};

UINTERFACE(MinimalAPI, BlueprintType, meta = (DisplayName = "Adaptive Music Level Settings Provider"))
class UAdaptiveMusicLevelSettingsProvider : public UInterface
{
	GENERATED_BODY()
};

/**
 * Add to a game state (Class Settings > Interfaces in a Blueprint) to pick the level music in code or per game mode,
 * instead of the Project Settings. The game state exists on every machine, so clients get the same answer.
 * Return nothing to fall back to the Project Settings. It's asked every tick, so it can change during play.
 */
class ADAPTIVEMUSIC_API IAdaptiveMusicLevelSettingsProvider
{
	GENERATED_BODY()

public:
	/** The level music settings to use now, or nothing for the Project Settings. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Music")
	UAdaptiveMusicLevelSettings* GetAdaptiveMusicLevelSettings() const;
};
