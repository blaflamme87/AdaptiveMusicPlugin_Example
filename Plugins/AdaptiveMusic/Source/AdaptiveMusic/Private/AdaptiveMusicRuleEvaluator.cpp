// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicRuleEvaluator.h"

#include "AdaptiveMusicSongDefinition.h"
#include "AdaptiveMusicTags.h"

namespace AdaptiveMusicEvaluator
{
	/** One rule taking part in an evaluation. */
	struct FCandidate
	{
		const FAdaptiveMusicLayerRule* Rule = nullptr;
		FAdaptiveMusicRuleRuntimeState* State = nullptr;
		bool bFromSong = false;
	};

	static EAdaptiveMusicRuleSide DriverToSide(EAdaptiveMusicDriver Driver)
	{
		return (Driver == EAdaptiveMusicDriver::Player) ? EAdaptiveMusicRuleSide::Player : EAdaptiveMusicRuleSide::Focus;
	}

	/** True if the layer carries a lock tag (a parent such as Music.Lock locks everything). */
	static bool IsLocked(const FAdaptiveMusicLayer& Layer, const FGameplayTag& LockTag)
	{
		return LockTag.MatchesAny(Layer.LockTags);
	}

	static void NoteRule(FAdaptiveMusicLayerMixState& LayerState, const FAdaptiveMusicLayerRule& Rule)
	{
		LayerState.Quantization = Rule.Quantization;
		LayerState.FadeTime = Rule.FadeTime;
		LayerState.TouchedByRules.AddUnique(Rule.DebugName);
	}
}

bool FAdaptiveMusicRuleEvaluator::CompareValue(float Value, EAdaptiveMusicCompare Compare, float Threshold)
{
	switch (Compare)
	{
	case EAdaptiveMusicCompare::Less:           return Value < Threshold;
	case EAdaptiveMusicCompare::LessOrEqual:    return Value <= Threshold;
	case EAdaptiveMusicCompare::Greater:        return Value > Threshold;
	case EAdaptiveMusicCompare::GreaterOrEqual: return Value >= Threshold;
	}
	return false;
}

bool FAdaptiveMusicRuleEvaluator::MatchesConditions(const FAdaptiveMusicSideContext& Side, const FGameplayTagQuery& TagQuery, const TArray<FAdaptiveMusicValueCondition>& ValueConditions)
{
	if (!Side.bPresent)
	{
		return false;
	}

	// An empty query is always true.
	if (!TagQuery.IsEmpty() && !TagQuery.Matches(Side.Tags))
	{
		return false;
	}

	for (const FAdaptiveMusicValueCondition& Condition : ValueConditions)
	{
		const float* Value = Side.Values.Find(Condition.Value);
		if (!Value || !CompareValue(*Value, Condition.Compare, Condition.Threshold))
		{
			// A value that doesn't exist yet never satisfies a condition.
			return false;
		}
	}
	return true;
}

FAdaptiveMusicMixState FAdaptiveMusicRuleEvaluator::Evaluate(const UAdaptiveMusicSongDefinition& Song, const TArray<FAdaptiveMusicLayerRule>* GlobalRules, const FAdaptiveMusicContext& Context, FAdaptiveMusicRuleStates& States, double Now)
{
	using namespace AdaptiveMusicEvaluator;

	FAdaptiveMusicMixState Mix;

	// 1. Song defaults.
	Mix.Layers.SetNum(Song.Layers.Num());
	for (int32 LayerIndex = 0; LayerIndex < Song.Layers.Num(); ++LayerIndex)
	{
		const FAdaptiveMusicLayer& Layer = Song.Layers[LayerIndex];
		FAdaptiveMusicLayerMixState& State = Mix.Layers[LayerIndex];
		State.bEnabled = Layer.bStartEnabled;
		State.VariantIndex = Layer.DefaultVariant.IsValid() ? Song.FindVariantIndex(LayerIndex, Layer.DefaultVariant) : INDEX_NONE;
		if (State.VariantIndex == INDEX_NONE && !Layer.Variants.IsEmpty())
		{
			State.VariantIndex = 0;
		}
		State.CutoffHz = Layer.DefaultCutoffHz;
		State.GainDb = Layer.DefaultGainDb;
	}

	// 2. Candidate rules: global first, then the song's own. Rules for the other side are skipped unless bAlwaysApply.
	const EAdaptiveMusicRuleSide DriverSide = DriverToSide(Song.Driver);
	const int32 NumGlobal = (GlobalRules && !Song.bIgnoreGlobalRules) ? GlobalRules->Num() : 0;
	States.Global.SetNum(NumGlobal);
	States.Song.SetNum(Song.LayerRules.Num());

	TArray<FCandidate> Candidates;
	Candidates.Reserve(NumGlobal + Song.LayerRules.Num());
	for (int32 i = 0; i < NumGlobal; ++i)
	{
		const FAdaptiveMusicLayerRule& Rule = (*GlobalRules)[i];
		if (Rule.Side == DriverSide || Rule.bAlwaysApply)
		{
			Candidates.Add({ &Rule, &States.Global[i], false });
		}
	}
	for (int32 i = 0; i < Song.LayerRules.Num(); ++i)
	{
		const FAdaptiveMusicLayerRule& Rule = Song.LayerRules[i];
		if (Rule.Side == DriverSide || Rule.bAlwaysApply)
		{
			Candidates.Add({ &Rule, &States.Song[i], true });
		}
	}

	// 3. Which are active: matching now, inside the release delay, or latched.
	TArray<FCandidate> Active;
	for (const FCandidate& Candidate : Candidates)
	{
		const FAdaptiveMusicLayerRule& Rule = *Candidate.Rule;
		FAdaptiveMusicRuleRuntimeState& State = *Candidate.State;

		const bool bMatches = MatchesConditions(Context.GetSide(Rule.Side), Rule.TagQuery, Rule.ValueConditions);
		if (bMatches)
		{
			State.LastMatchTime = Now;
			if (Rule.bLatch)
			{
				State.bLatched = true;
			}
		}

		State.bActive = bMatches
			|| (Rule.ReleaseDelay > 0.0f && (Now - State.LastMatchTime) <= Rule.ReleaseDelay)
			|| (Rule.bLatch && State.bLatched);

		if (State.bActive)
		{
			Active.Add(Candidate);
		}
	}

	// 4. Apply in ascending priority; the stable sort keeps global before song rules at equal priority.
	Active.StableSort([](const FCandidate& A, const FCandidate& B) { return A.Rule->Priority < B.Rule->Priority; });

	for (const FCandidate& Candidate : Active)
	{
		const FAdaptiveMusicLayerRule& Rule = *Candidate.Rule;
		const bool bIgnoreLocks = Candidate.bFromSong && Rule.bIgnoreLocks;

		for (const FAdaptiveMusicLayerAction& Action : Rule.Actions)
		{
			for (int32 LayerIndex = 0; LayerIndex < Song.Layers.Num(); ++LayerIndex)
			{
				const FAdaptiveMusicLayer& Layer = Song.Layers[LayerIndex];
				if (!Action.TargetLayers.IsEmpty() && !Layer.LayerTag.MatchesAny(Action.TargetLayers))
				{
					continue;
				}

				FAdaptiveMusicLayerMixState& State = Mix.Layers[LayerIndex];
				bool bTouched = false;

				if (Action.bOverride_Enabled && (bIgnoreLocks || !IsLocked(Layer, AdaptiveMusicTags::Music_Lock_Enable)))
				{
					State.bEnabled = Action.bEnabled;
					bTouched = true;
				}
				if (Action.bOverride_Variant && (bIgnoreLocks || !IsLocked(Layer, AdaptiveMusicTags::Music_Lock_Variant)))
				{
					const int32 VariantIndex = Song.FindVariantIndex(LayerIndex, Action.Variant);
					if (VariantIndex != INDEX_NONE) // unknown variant tags are ignored
					{
						State.VariantIndex = VariantIndex;
						bTouched = true;
					}
				}
				if (Action.bOverride_CutoffHz && (bIgnoreLocks || !IsLocked(Layer, AdaptiveMusicTags::Music_Lock_Filter)))
				{
					State.CutoffHz = Action.CutoffHz;
					bTouched = true;
				}
				if (Action.bOverride_GainDb && (bIgnoreLocks || !IsLocked(Layer, AdaptiveMusicTags::Music_Lock_Gain)))
				{
					State.GainDb = Action.GainDb;
					bTouched = true;
				}

				if (bTouched)
				{
					NoteRule(State, Rule);
				}
			}
		}

		// 6. (done here while rules are in priority order) the last rule with a GoToSection is the highest priority one.
		if (Rule.GoToSection.IsValid())
		{
			Mix.PendingSection = Rule.GoToSection;
			Mix.PendingSectionQuantization = Rule.Quantization;
		}
	}

	// 5. Suppression, one pass after all rules. Suppressors are read from the rule results; a suppressed layer
	// keeps its own enabled/variant state (so it returns exactly as it was) and still suppresses others.
	const TArray<FAdaptiveMusicLayerMixState> BeforeSuppression = Mix.Layers;
	for (int32 SuppressorIndex = 0; SuppressorIndex < Song.Layers.Num(); ++SuppressorIndex)
	{
		const FAdaptiveMusicLayerMixState& Suppressor = BeforeSuppression[SuppressorIndex];
		const FAdaptiveMusicLayer& SuppressorLayer = Song.Layers[SuppressorIndex];
		if (!Suppressor.bEnabled || !SuppressorLayer.Variants.IsValidIndex(Suppressor.VariantIndex))
		{
			continue;
		}

		const FAdaptiveMusicLayerVariant& Variant = SuppressorLayer.Variants[Suppressor.VariantIndex];
		if (Variant.SuppressLayers.IsEmpty())
		{
			continue;
		}

		for (int32 TargetIndex = 0; TargetIndex < Song.Layers.Num(); ++TargetIndex)
		{
			const FAdaptiveMusicLayer& TargetLayer = Song.Layers[TargetIndex];
			if (TargetIndex == SuppressorIndex
				|| !TargetLayer.LayerTag.MatchesAny(Variant.SuppressLayers)
				|| IsLocked(TargetLayer, AdaptiveMusicTags::Music_Lock_Suppress))
			{
				continue;
			}

			FAdaptiveMusicLayerMixState& Target = Mix.Layers[TargetIndex];
			// Lowest SuppressGainDb wins when several variants hit one layer.
			if (Target.SuppressedBy == INDEX_NONE || Variant.SuppressGainDb < Target.SuppressGainDb)
			{
				Target.SuppressGainDb = Variant.SuppressGainDb;
				Target.SuppressedBy = SuppressorIndex;
				// The change belongs to the suppressor: use its quantization and fade.
				Target.Quantization = Suppressor.Quantization;
				Target.FadeTime = Suppressor.FadeTime;
			}
		}
	}

	return Mix;
}
