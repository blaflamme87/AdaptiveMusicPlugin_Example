// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicTypes.h"
#include "Engine/DataAsset.h"

#include "AdaptiveMusicDirectorConfig.generated.h"

class UAdaptiveMusicSongDefinition;

/** Per-experience music setup: which song plays by default and which rules switch songs or change layers. */
UCLASS(BlueprintType)
class ADAPTIVEMUSIC_API UAdaptiveMusicDirectorConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Song that plays when no song rule is active. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TObjectPtr<UAdaptiveMusicSongDefinition> DefaultSong = nullptr;

	/**
	 * Where Default Song starts each time it comes back, e.g. after a boss fight or a song rule ends. Use Resume to
	 * continue the level music where it left off.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	FAdaptiveMusicStartOptions DefaultSongStart;

	/** Rules that switch songs. Highest Priority active rule wins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TArray<FAdaptiveMusicSongRule> SongRules;

	/** Layer rules applied to every song (unless the song sets bIgnoreGlobalRules). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TArray<FAdaptiveMusicLayerRule> GlobalLayerRules;
};
