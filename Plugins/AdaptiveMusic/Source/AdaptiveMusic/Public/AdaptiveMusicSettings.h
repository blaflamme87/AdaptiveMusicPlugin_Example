// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Engine/DeveloperSettings.h"

#include "AdaptiveMusicSettings.generated.h"

class UAdaptiveMusicContextSource;
class USoundClass;

/** Project settings of the adaptive music system (Project Settings > Plugins > Adaptive Music). */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Adaptive Music"))
class ADAPTIVEMUSIC_API UAdaptiveMusicSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UAdaptiveMusicSettings();

	static const UAdaptiveMusicSettings* Get() { return GetDefault<UAdaptiveMusicSettings>(); }

	/** Sound class the generated music MetaSounds play on (volume / modulation). Empty = the MetaSound's own class. */
	UPROPERTY(Config, EditAnywhere, Category = "Music")
	TSoftObjectPtr<USoundClass> MusicSoundClass;

	/** Context sources created for every client world (see UAdaptiveMusicContextSource). */
	UPROPERTY(Config, EditAnywhere, Category = "Music")
	TArray<TSoftClassPtr<UAdaptiveMusicContextSource>> ContextSources;

	/** Song validation warns above this many stems (each stem decodes continuously). */
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "1"))
	int32 StemWarningThreshold = 48;
};
