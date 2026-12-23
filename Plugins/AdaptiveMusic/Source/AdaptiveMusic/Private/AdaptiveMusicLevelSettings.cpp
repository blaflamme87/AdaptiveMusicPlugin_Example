// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicLevelSettings.h"

#include "AdaptiveMusicSettings.h"
#include "AdaptiveMusicSongDefinition.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicLevelSettings)

int32 UAdaptiveMusicLevelSettings::GetPriority() const
{
	return bOverridePriority ? Priority : UAdaptiveMusicSettings::Get()->GetStatePriority(State);
}

FAdaptiveMusicTransition UAdaptiveMusicLevelSettings::GetTransition() const
{
	if (bOverrideTransition || !Song)
	{
		return Transition;
	}
	return Song->TransitionIn;
}

UAdaptiveMusicLevelSettings* UAdaptiveMusicLevelSettings::FindForWorld(const UWorld* World, FString* OutSource)
{
	if (OutSource)
	{
		OutSource->Reset();
	}
	if (!World)
	{
		return nullptr;
	}

	if (AGameStateBase* GameState = World->GetGameState())
	{
		if (GameState->GetClass()->ImplementsInterface(UAdaptiveMusicLevelSettingsProvider::StaticClass()))
		{
			if (UAdaptiveMusicLevelSettings* FromGameState = IAdaptiveMusicLevelSettingsProvider::Execute_GetAdaptiveMusicLevelSettings(GameState))
			{
				if (OutSource)
				{
					*OutSource = TEXT("game state");
				}
				return FromGameState;
			}
		}
	}

	return FindInProjectSettings(World, OutSource);
}

UAdaptiveMusicLevelSettings* UAdaptiveMusicLevelSettings::FindInProjectSettings(const UWorld* World, FString* OutSource)
{
	if (OutSource)
	{
		OutSource->Reset();
	}
	if (!World)
	{
		return nullptr;
	}

	const UAdaptiveMusicSettings* Settings = UAdaptiveMusicSettings::Get();

	// Play In Editor worlds carry a UEDPIE_N_ prefix in their package name.
	const FString LevelPackage = UWorld::RemovePIEPrefix(World->GetPackage()->GetName());
	for (const TPair<TSoftObjectPtr<UWorld>, TSoftObjectPtr<UAdaptiveMusicLevelSettings>>& Pair : Settings->LevelMusic)
	{
		if (Pair.Key.ToSoftObjectPath().GetLongPackageName() == LevelPackage)
		{
			if (OutSource)
			{
				*OutSource = TEXT("Project Settings");
			}
			return Pair.Value.LoadSynchronous();
		}
	}

	if (UAdaptiveMusicLevelSettings* Default = Settings->DefaultLevelMusic.LoadSynchronous())
	{
		if (OutSource)
		{
			*OutSource = TEXT("Default Level Music");
		}
		return Default;
	}
	return nullptr;
}
