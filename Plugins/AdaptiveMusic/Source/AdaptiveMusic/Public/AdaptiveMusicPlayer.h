// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicTypes.h"
#include "GameplayTagContainer.h"
#include "UObject/ObjectPtr.h"

#include "AdaptiveMusicPlayer.generated.h"

class UAudioComponent;
class UMusicClockComponent;
class UAdaptiveMusicSongDefinition;

/** Where a freshly created player is in its start sequence (Seek, then Play, then verification). */
enum class EAdaptiveMusicPlayerStage : uint8
{
	/** Component created and playing, waiting to send Seek. */
	WaitingForSeek,
	/** Seek sent, waiting to send the Play trigger. */
	WaitingForPlay,
	/** Play trigger sent, waiting for the clock to start running. */
	Verifying,
	Running
};

/**
 * One playing song: its audio component, its music clock and everything playback applied to it.
 * Held by UAdaptiveMusicSubsystem (at most two: Current and Outgoing).
 */
USTRUCT()
struct FAdaptiveMusicPlayer
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UAdaptiveMusicSongDefinition> Song = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Component = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMusicClockComponent> Clock = nullptr;

	/** What was last sent to the MetaSound (layers) and what rules want now lives in the subsystem's MixState. */
	UPROPERTY(Transient)
	FAdaptiveMusicMixState AppliedMix;

	UPROPERTY(Transient)
	FGameplayTag CurrentSection;

	/** PendingSection of the mix that was already acted on (edge trigger). */
	UPROPERTY(Transient)
	FGameplayTag HandledPendingSection;

	/** Section jump waiting for its quantization boundary. */
	UPROPERTY(Transient)
	FGameplayTag WaitingSection;

	UPROPERTY(Transient)
	EAdaptiveMusicQuantization WaitingSectionQuantization = EAdaptiveMusicQuantization::Immediate;

	int32 StartBar = 1;

	/** Last clock reading (1-based bar, 1-based beat). Bar 0 = never read. */
	int32 Bar = 0;
	float Beat = 0.0f;
	int32 PrevBar = 0;
	int32 PrevBeatInt = 0;

	EAdaptiveMusicPlayerStage Stage = EAdaptiveMusicPlayerStage::Running;
	double StageTime = 0.0;
	int32 KickAttempts = 0;

	/** Region loop values last sent to the MetaSound (avoids resending). */
	bool bSentRegionLoop = false;
	int32 SentRegionStart = 0;
	int32 SentRegionEnd = 0;
	bool bRegionSent = false;

	/** Section detection from the clock is paused until this world time (right after a section jump). */
	double SectionHoldUntil = -1.0;

	/** > 0: world time at which this (outgoing) player is destroyed. */
	double DestroyTime = -1.0;

	bool IsValid() const { return Song != nullptr && Component != nullptr; }
};
