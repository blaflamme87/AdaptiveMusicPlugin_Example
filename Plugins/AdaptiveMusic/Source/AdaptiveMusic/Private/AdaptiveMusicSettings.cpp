// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicSettings.h"

#include "AdaptiveMusicTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicSettings)

namespace AdaptiveMusicTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Explore, "Music.State.Explore", "Music State: exploring (usually the level's own song). Priority in Project Settings > Adaptive Music > Music States.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Puzzle, "Music.State.Puzzle", "Music State: solving a puzzle.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat, "Music.State.Combat", "Music State: a regular fight.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Boss, "Music.State.Boss", "Music State: a boss fight.");
}

UAdaptiveMusicSettings::UAdaptiveMusicSettings()
{
	CategoryName = TEXT("Plugins");

	// Default priorities of the shipped states. The project's config replaces this table once it is saved.
	MusicStates.Add(AdaptiveMusicTags::State_Explore, 0);
	MusicStates.Add(AdaptiveMusicTags::State_Puzzle, 50);
	MusicStates.Add(AdaptiveMusicTags::State_Combat, 75);
	MusicStates.Add(AdaptiveMusicTags::State_Boss, 100);
}

int32 UAdaptiveMusicSettings::GetStatePriority(const FGameplayTag& State) const
{
	const int32* Found = State.IsValid() ? MusicStates.Find(State) : nullptr;
	return Found ? *Found : 0;
}
