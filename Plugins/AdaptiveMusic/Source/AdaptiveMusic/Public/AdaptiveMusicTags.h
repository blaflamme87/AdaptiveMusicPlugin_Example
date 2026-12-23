// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "NativeGameplayTags.h"

/**
 * The Music States the plugin ships with. They exist as soon as the plugin is enabled, and Project Settings > Adaptive
 * Music > Music States gives them default priorities (Explore 0, Puzzle 50, Combat 75, Boss 100). Add your own states
 * as gameplay tags under Music.State and give them a priority there.
 */
namespace AdaptiveMusicTags
{
	/** Exploring: usually the level's own song. Default priority 0. */
	ADAPTIVEMUSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Explore);
	/** Solving a puzzle. Default priority 50. */
	ADAPTIVEMUSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Puzzle);
	/** A regular fight. Default priority 75. */
	ADAPTIVEMUSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Combat);
	/** A boss fight. Default priority 100. */
	ADAPTIVEMUSIC_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Boss);
}
