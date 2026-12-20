// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicTypes.h"
#include "GameplayTagContainer.h"

class UAdaptiveMusicSongDefinition;

/** What one side (player or focus) of the music context looks like at a moment in time. */
struct FAdaptiveMusicSideContext
{
	FGameplayTagContainer Tags;
	TMap<FGameplayTag, float> Values;

	/** False for the focus side when no focus component is engaged: rules reading that side never match. */
	bool bPresent = true;

	void Reset()
	{
		Tags.Reset();
		Values.Reset();
	}
};

/** Both sides of the music context. */
struct FAdaptiveMusicContext
{
	FAdaptiveMusicSideContext Player;
	FAdaptiveMusicSideContext Focus;

	const FAdaptiveMusicSideContext& GetSide(EAdaptiveMusicRuleSide Side) const
	{
		return (Side == EAdaptiveMusicRuleSide::Player) ? Player : Focus;
	}
};

/** Per-rule runtime memory (release delay and latch). */
struct FAdaptiveMusicRuleRuntimeState
{
	/** Time (seconds) the rule last matched. Very negative = never. */
	double LastMatchTime = -1.0e18;

	/** bLatch rule that has matched since the song started. */
	bool bLatched = false;

	/** Result of the last evaluation (for debug). */
	bool bActive = false;
};

/** Runtime state of all rules used while one song is playing. Reset when the song changes. */
struct FAdaptiveMusicRuleStates
{
	TArray<FAdaptiveMusicRuleRuntimeState> Global;
	TArray<FAdaptiveMusicRuleRuntimeState> Song;

	void Reset()
	{
		Global.Reset();
		Song.Reset();
	}
};

/** Pure rule evaluation, with no world or subsystem dependencies (unit-testable). */
struct ADAPTIVEMUSIC_API FAdaptiveMusicRuleEvaluator
{
	/** True if the tag query and ALL value conditions hold on the given side. An absent side never matches. */
	static bool MatchesConditions(const FAdaptiveMusicSideContext& Side, const FGameplayTagQuery& TagQuery, const TArray<FAdaptiveMusicValueCondition>& ValueConditions);

	/** Evaluates one comparison. */
	static bool CompareValue(float Value, EAdaptiveMusicCompare Compare, float Threshold);

	/**
	 * Computes the mix of a song.
	 * @param GlobalRules  Director config global rules (pass nullptr or Song.bIgnoreGlobalRules is honoured here too).
	 * @param States       Rule memory; resized as needed. Must be Reset() when the song changes.
	 * @param Now          Current time in seconds (any monotonic clock).
	 */
	static FAdaptiveMusicMixState Evaluate(const UAdaptiveMusicSongDefinition& Song, const TArray<FAdaptiveMusicLayerRule>* GlobalRules, const FAdaptiveMusicContext& Context, FAdaptiveMusicRuleStates& States, double Now);
};
